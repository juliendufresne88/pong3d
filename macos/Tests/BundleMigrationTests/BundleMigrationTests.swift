import Foundation
import XCTest
@testable import BundleMigration

final class MemoryDefaults: BundleMigration.DefaultsStore {
    var domains: [String: [String: Any]] = [:]
    var currentName: String

    init(currentName: String = BundleMigration.newBundleID) {
        self.currentName = currentName
    }

    func persistentDomain(forName name: String) -> [String: Any]? {
        domains[name]
    }

    func object(forKey key: String) -> Any? {
        domains[currentName]?[key]
    }

    func set(_ value: Any?, forKey key: String) {
        var domain = domains[currentName] ?? [:]
        if let value {
            domain[key] = value
        } else {
            domain.removeValue(forKey: key)
        }
        domains[currentName] = domain
    }

    func bool(forKey key: String) -> Bool {
        (domains[currentName]?[key] as? Bool) ?? false
    }
}

final class BundleMigrationTests: XCTestCase {
    func testCopiesMissingDefaultKeysAndKeepsExistingNewValues() {
        let store = MemoryDefaults()
        store.domains[BundleMigration.oldBundleID] = [
            "pong3d.prefs": "old-prefs",
            "pong3d.succes": "old-succes",
            "pong3d.nibbles.highscore": 12,
        ]
        store.domains[BundleMigration.newBundleID] = [
            "pong3d.prefs": "already-new",
        ]
        let lib = temporaryLibrary()
        let copied = BundleMigration.migrateDefaults(
            oldBundleIDs: [BundleMigration.oldBundleID],
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(copied, 2)
        XCTAssertEqual(store.object(forKey: "pong3d.prefs") as? String, "already-new")
        XCTAssertEqual(store.object(forKey: "pong3d.succes") as? String, "old-succes")
        XCTAssertEqual(store.object(forKey: "pong3d.nibbles.highscore") as? Int, 12)
        XCTAssertTrue(store.bool(forKey: BundleMigration.flagKey))
        XCTAssertEqual(store.domains[BundleMigration.oldBundleID]?["pong3d.prefs"] as? String, "old-prefs")
    }

    func testDefaultsMigrationRunsOnce() {
        let store = MemoryDefaults()
        store.domains[BundleMigration.oldBundleID] = ["pong3d.prefs": "first"]
        let lib = temporaryLibrary()
        _ = BundleMigration.migrateDefaults(
            oldBundleIDs: [BundleMigration.oldBundleID],
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        store.domains[BundleMigration.oldBundleID]?["pong3d.succes"] = "later"
        let second = BundleMigration.migrateDefaults(
            oldBundleIDs: [BundleMigration.oldBundleID],
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(second, 0)
        XCTAssertNil(store.object(forKey: "pong3d.succes"))
        XCTAssertEqual(store.object(forKey: "pong3d.prefs") as? String, "first")
    }

    func testReadsOldPreferencesPlistWhenDomainIsMissing() throws {
        let store = MemoryDefaults()
        let lib = temporaryLibrary()
        let prefs = lib.appendingPathComponent("Preferences", isDirectory: true)
        try FileManager.default.createDirectory(at: prefs, withIntermediateDirectories: true)
        let plist = prefs.appendingPathComponent("\(BundleMigration.oldBundleID).plist")
        let data = try PropertyListSerialization.data(
            fromPropertyList: ["pong3d.prefs": "from-plist"],
            format: .xml,
            options: 0
        )
        try data.write(to: plist)
        let copied = BundleMigration.migrateDefaults(
            oldBundleIDs: [BundleMigration.oldBundleID],
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(copied, 1)
        XCTAssertEqual(store.object(forKey: "pong3d.prefs") as? String, "from-plist")
        XCTAssertTrue(FileManager.default.fileExists(atPath: plist.path))
    }

    func testCopiesMissingSaveFilesAndKeepsExistingDestination() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try fm.createDirectory(at: liveDir, withIntermediateDirectories: true)
        let oldSave = oldDir.appendingPathComponent("classement.json")
        let liveSave = liveDir.appendingPathComponent("classement.json")
        try "old-board".write(to: oldSave, atomically: true, encoding: .utf8)
        try "old-tour".write(to: oldDir.appendingPathComponent("tournoi.txt"), atomically: true, encoding: .utf8)
        try "new-board".write(to: liveSave, atomically: true, encoding: .utf8)
        try fm.setAttributes([.modificationDate: Date(timeIntervalSince1970: 300)], ofItemAtPath: oldSave.path)
        try fm.setAttributes([.modificationDate: Date(timeIntervalSince1970: 200)], ofItemAtPath: liveSave.path)

        let tally = BundleMigration.migrateFiles(
            oldBundleIDs: [BundleMigration.oldBundleID],
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(tally.copied, 1)
        XCTAssertEqual(try String(contentsOf: liveSave, encoding: .utf8), "new-board")
        XCTAssertEqual(try String(contentsOf: liveDir.appendingPathComponent("tournoi.txt"), encoding: .utf8), "old-tour")
        XCTAssertEqual(try String(contentsOf: oldSave, encoding: .utf8), "old-board")
        XCTAssertTrue(fm.fileExists(atPath: oldDir.path))
        XCTAssertTrue(store.bool(forKey: BundleMigration.filesFlagKey))
    }

    func testKeepsExistingDestinationEvenWhenSourceIsNewer() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/Pong 3D", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try fm.createDirectory(at: liveDir, withIntermediateDirectories: true)
        let src = oldDir.appendingPathComponent("classement.json")
        let dst = liveDir.appendingPathComponent("classement.json")
        try "newer-old-name".write(to: src, atomically: true, encoding: .utf8)
        try "kept".write(to: dst, atomically: true, encoding: .utf8)
        try fm.setAttributes([.modificationDate: Date(timeIntervalSince1970: 50)], ofItemAtPath: dst.path)
        try fm.setAttributes([.modificationDate: Date(timeIntervalSince1970: 80)], ofItemAtPath: src.path)

        _ = BundleMigration.migrateFiles(
            oldBundleIDs: [BundleMigration.oldBundleID],
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(try String(contentsOf: dst, encoding: .utf8), "kept")
        XCTAssertEqual(try String(contentsOf: src, encoding: .utf8), "newer-old-name")
        XCTAssertTrue(fm.fileExists(atPath: dst.path))
        XCTAssertTrue(fm.fileExists(atPath: src.path))
    }

    func testEmptyDestinationFolderDoesNotBlockMissingFiles() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try fm.createDirectory(at: liveDir, withIntermediateDirectories: true)
        try "from-old".write(to: oldDir.appendingPathComponent("classement.json"), atomically: true, encoding: .utf8)

        let tally = BundleMigration.migrateFiles(
            oldBundleIDs: [BundleMigration.oldBundleID],
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(tally.copied, 1)
        XCTAssertEqual(
            try String(contentsOf: liveDir.appendingPathComponent("classement.json"), encoding: .utf8),
            "from-old"
        )
        XCTAssertTrue(fm.fileExists(atPath: oldDir.appendingPathComponent("classement.json").path))
    }

    func testCopiesContainerCachesWithoutDeletingThem() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldCache = lib.appendingPathComponent(
            "Containers/\(BundleMigration.oldBundleID)/Data/Library/Caches/\(BundleMigration.oldBundleID)",
            isDirectory: true
        )
        try fm.createDirectory(at: oldCache, withIntermediateDirectories: true)
        try "cached".write(to: oldCache.appendingPathComponent("shader.bin"), atomically: true, encoding: .utf8)

        _ = BundleMigration.migrateFiles(
            oldBundleIDs: [BundleMigration.oldBundleID],
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        let copied = lib.appendingPathComponent("Caches/\(BundleMigration.newBundleID)/shader.bin")
        XCTAssertEqual(try String(contentsOf: copied, encoding: .utf8), "cached")
        XCTAssertTrue(fm.fileExists(atPath: oldCache.appendingPathComponent("shader.bin").path))
    }

    func testSecondLaunchDoesNotRerunFileMigration() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try "first".write(to: oldDir.appendingPathComponent("classement.json"), atomically: true, encoding: .utf8)

        let first = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(first.filesCopied, 1)
        XCTAssertTrue(first.filesFlagSet)
        XCTAssertEqual(
            try String(contentsOf: liveDir.appendingPathComponent("classement.json"), encoding: .utf8),
            "first"
        )

        try "later".write(to: oldDir.appendingPathComponent("tournoi.txt"), atomically: true, encoding: .utf8)
        let second = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(second.filesCopied, 0)
        XCTAssertEqual(second.filesSkipped, 0)
        XCTAssertFalse(fm.fileExists(atPath: liveDir.appendingPathComponent("tournoi.txt").path))
        XCTAssertTrue(fm.fileExists(atPath: oldDir.appendingPathComponent("tournoi.txt").path))
        XCTAssertTrue(fm.fileExists(atPath: oldDir.appendingPathComponent("classement.json").path))
        XCTAssertEqual(
            try String(contentsOf: liveDir.appendingPathComponent("classement.json"), encoding: .utf8),
            "first"
        )
    }

    func testPartialFailureLeavesFlagUnsetThenRetriesAfterRepair() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try fm.createDirectory(at: liveDir, withIntermediateDirectories: true)
        let oldBoard = oldDir.appendingPathComponent("classement.json")
        let oldTour = oldDir.appendingPathComponent("tournoi.txt")
        try "old-board".write(to: oldBoard, atomically: true, encoding: .utf8)
        try "old-tour".write(to: oldTour, atomically: true, encoding: .utf8)
        let kept = liveDir.appendingPathComponent("deja.txt")
        try "keep-me".write(to: kept, atomically: true, encoding: .utf8)
        let broken = liveDir.appendingPathComponent("classement.json")
        try fm.createSymbolicLink(atPath: broken.path, withDestinationPath: liveDir.appendingPathComponent("absent-cible").path)

        let first = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(first.filesCopied, 1)
        XCTAssertFalse(store.bool(forKey: BundleMigration.filesFlagKey))
        XCTAssertFalse(first.filesFlagSet)
        XCTAssertEqual(try String(contentsOf: liveDir.appendingPathComponent("tournoi.txt"), encoding: .utf8), "old-tour")
        XCTAssertEqual(try String(contentsOf: kept, encoding: .utf8), "keep-me")
        XCTAssertEqual(try fm.destinationOfSymbolicLink(atPath: broken.path), liveDir.appendingPathComponent("absent-cible").path)
        XCTAssertEqual(try String(contentsOf: oldBoard, encoding: .utf8), "old-board")
        XCTAssertEqual(try String(contentsOf: oldTour, encoding: .utf8), "old-tour")
        XCTAssertTrue(fm.fileExists(atPath: oldDir.path))

        try fm.removeItem(at: broken)
        let second = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(second.filesCopied, 1)
        XCTAssertTrue(store.bool(forKey: BundleMigration.filesFlagKey))
        XCTAssertTrue(second.filesFlagSet)
        XCTAssertEqual(try String(contentsOf: broken, encoding: .utf8), "old-board")
        XCTAssertEqual(try String(contentsOf: liveDir.appendingPathComponent("tournoi.txt"), encoding: .utf8), "old-tour")
        XCTAssertEqual(try String(contentsOf: kept, encoding: .utf8), "keep-me")
        XCTAssertEqual(try String(contentsOf: oldBoard, encoding: .utf8), "old-board")
        XCTAssertTrue(fm.fileExists(atPath: oldTour.path))
    }

    private var lockedDirectories: [URL] = []

    override func tearDown() {
        for url in lockedDirectories {
            try? FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: url.path)
        }
        lockedDirectories.removeAll()
        super.tearDown()
    }

    func testUnreadableSourceDirectoryLeavesFlagUnsetThenRetriesAfterChmod() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try fm.createDirectory(at: liveDir, withIntermediateDirectories: true)
        let oldBoard = oldDir.appendingPathComponent("classement.json")
        try "old-board".write(to: oldBoard, atomically: true, encoding: .utf8)
        let kept = liveDir.appendingPathComponent("deja.txt")
        try "keep-me".write(to: kept, atomically: true, encoding: .utf8)
        try fm.setAttributes([.posixPermissions: 0o000], ofItemAtPath: oldDir.path)
        lockedDirectories.append(oldDir)

        let first = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(first.filesCopied, 0)
        XCTAssertFalse(store.bool(forKey: BundleMigration.filesFlagKey))
        XCTAssertFalse(first.filesFlagSet)
        XCTAssertFalse(fm.fileExists(atPath: liveDir.appendingPathComponent("classement.json").path))
        XCTAssertEqual(try String(contentsOf: kept, encoding: .utf8), "keep-me")
        XCTAssertTrue(fm.fileExists(atPath: oldDir.path))

        try fm.setAttributes([.posixPermissions: 0o755], ofItemAtPath: oldDir.path)
        XCTAssertEqual(try String(contentsOf: oldBoard, encoding: .utf8), "old-board")
        let second = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(second.filesCopied, 1)
        XCTAssertTrue(store.bool(forKey: BundleMigration.filesFlagKey))
        XCTAssertTrue(second.filesFlagSet)
        XCTAssertEqual(
            try String(contentsOf: liveDir.appendingPathComponent("classement.json"), encoding: .utf8),
            "old-board"
        )
        XCTAssertEqual(try String(contentsOf: kept, encoding: .utf8), "keep-me")
        XCTAssertEqual(try String(contentsOf: oldBoard, encoding: .utf8), "old-board")
    }

    func testEmptySourceDirectorySetsFlagWithoutError() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)

        let report = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(report.filesCopied, 0)
        XCTAssertTrue(store.bool(forKey: BundleMigration.filesFlagKey))
        XCTAssertTrue(report.filesFlagSet)
        XCTAssertTrue(fm.fileExists(atPath: oldDir.path))
        let leftovers = try fm.contentsOfDirectory(atPath: oldDir.path)
        XCTAssertTrue(leftovers.isEmpty)
    }

    func testSymlinkedDestinationDirectoryReceivesMissingFiles() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let realDest = lib.appendingPathComponent("Application Support/saves-reelles", isDirectory: true)
        let liveLink = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try fm.createDirectory(at: realDest, withIntermediateDirectories: true)
        try "old-board".write(to: oldDir.appendingPathComponent("classement.json"), atomically: true, encoding: .utf8)
        try "keep-me".write(to: realDest.appendingPathComponent("deja.txt"), atomically: true, encoding: .utf8)
        try fm.createSymbolicLink(at: liveLink, withDestinationURL: realDest)

        let report = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(report.filesCopied, 1)
        XCTAssertTrue(report.filesFlagSet)
        XCTAssertEqual(try fm.destinationOfSymbolicLink(atPath: liveLink.path), realDest.path)
        XCTAssertEqual(
            try String(contentsOf: realDest.appendingPathComponent("classement.json"), encoding: .utf8),
            "old-board"
        )
        XCTAssertEqual(try String(contentsOf: realDest.appendingPathComponent("deja.txt"), encoding: .utf8), "keep-me")
        XCTAssertEqual(
            try String(contentsOf: oldDir.appendingPathComponent("classement.json"), encoding: .utf8),
            "old-board"
        )
    }

    func testSymlinkedSourceDirectoryCopiesRealFiles() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let realOld = lib.appendingPathComponent("Application Support/ancien-reel", isDirectory: true)
        let oldLink = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: realOld, withIntermediateDirectories: true)
        try "old-board".write(to: realOld.appendingPathComponent("classement.json"), atomically: true, encoding: .utf8)
        try fm.createSymbolicLink(at: oldLink, withDestinationURL: realOld)

        let report = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(report.filesCopied, 1)
        XCTAssertTrue(report.filesFlagSet)
        let copied = liveDir.appendingPathComponent("classement.json")
        XCTAssertEqual(try String(contentsOf: copied, encoding: .utf8), "old-board")
        XCTAssertNil(try? fm.destinationOfSymbolicLink(atPath: copied.path))
        XCTAssertNil(try? fm.destinationOfSymbolicLink(atPath: liveDir.path))
        try "nouveau".write(to: copied, atomically: true, encoding: .utf8)
        XCTAssertEqual(
            try String(contentsOf: realOld.appendingPathComponent("classement.json"), encoding: .utf8),
            "old-board"
        )
        XCTAssertEqual(try fm.destinationOfSymbolicLink(atPath: oldLink.path), realOld.path)
    }

    func testSymlinkedSourceFileCopiesBytes() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        let realFile = lib.appendingPathComponent("cible-classement.json")
        try "octets-reels".write(to: realFile, atomically: true, encoding: .utf8)
        let linked = oldDir.appendingPathComponent("classement.json")
        try fm.createSymbolicLink(at: linked, withDestinationURL: realFile)

        let report = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(report.filesCopied, 1)
        XCTAssertTrue(report.filesFlagSet)
        let copied = liveDir.appendingPathComponent("classement.json")
        XCTAssertEqual(try String(contentsOf: copied, encoding: .utf8), "octets-reels")
        XCTAssertNil(try? fm.destinationOfSymbolicLink(atPath: copied.path))
        try "autre".write(to: copied, atomically: true, encoding: .utf8)
        XCTAssertEqual(try String(contentsOf: realFile, encoding: .utf8), "octets-reels")
        XCTAssertEqual(try fm.destinationOfSymbolicLink(atPath: linked.path), realFile.path)
    }

    func testUnreadablePlistDoesNotSetDefaultsFlag() throws {
        let store = MemoryDefaults()
        let lib = temporaryLibrary()
        let prefs = lib.appendingPathComponent("Preferences", isDirectory: true)
        try FileManager.default.createDirectory(at: prefs, withIntermediateDirectories: true)
        let plist = prefs.appendingPathComponent("\(BundleMigration.oldBundleID).plist")
        try "ceci n'est pas un plist".write(to: plist, atomically: true, encoding: .utf8)

        _ = BundleMigration.migrateDefaults(
            oldBundleIDs: [BundleMigration.oldBundleID],
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertFalse(store.bool(forKey: BundleMigration.flagKey))
        XCTAssertEqual(try String(contentsOf: plist, encoding: .utf8), "ceci n'est pas un plist")
    }

    func testCopiedFilesKeepPOSIXPermissions() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        let secret = oldDir.appendingPathComponent("secret.json")
        let tool = oldDir.appendingPathComponent("outil")
        try "secret".write(to: secret, atomically: true, encoding: .utf8)
        try "outil".write(to: tool, atomically: true, encoding: .utf8)
        try fm.setAttributes([.posixPermissions: 0o600], ofItemAtPath: secret.path)
        try fm.setAttributes([.posixPermissions: 0o755], ofItemAtPath: tool.path)

        let report = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(report.filesCopied, 2)
        XCTAssertTrue(report.filesFlagSet)
        XCTAssertEqual(posixMode(liveDir.appendingPathComponent("secret.json")), 0o600)
        XCTAssertEqual(posixMode(liveDir.appendingPathComponent("outil")), 0o755)
        XCTAssertEqual(posixMode(secret), 0o600)
        XCTAssertEqual(posixMode(tool), 0o755)
    }

    func testDestinationInsideSourceIsRefused() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let support = lib.appendingPathComponent("Application Support", isDirectory: true)
        let oldLink = support.appendingPathComponent(BundleMigration.oldBundleID, isDirectory: true)
        try fm.createDirectory(at: support, withIntermediateDirectories: true)
        try "garde".write(to: support.appendingPathComponent("deja.txt"), atomically: true, encoding: .utf8)
        try fm.createSymbolicLink(at: oldLink, withDestinationURL: support)

        let report = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(report.filesCopied, 0)
        XCTAssertFalse(report.filesFlagSet)
        XCTAssertFalse(store.bool(forKey: BundleMigration.filesFlagKey))
        XCTAssertEqual(try String(contentsOf: support.appendingPathComponent("deja.txt"), encoding: .utf8), "garde")
        XCTAssertEqual(try fm.destinationOfSymbolicLink(atPath: oldLink.path), support.path)
        let nested = support.appendingPathComponent("Pong3D/Pong3D")
        XCTAssertFalse(fm.fileExists(atPath: nested.path))
        let created = (try? fm.contentsOfDirectory(atPath: support.path)) ?? []
        XCTAssertLessThan(created.count, 20)
    }

    func testSharedSymlinkedSubfoldersAreRefusedBeforeAnyCopy() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let shared = lib.appendingPathComponent("shared-x", isDirectory: true)
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: shared, withIntermediateDirectories: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try fm.createDirectory(at: liveDir, withIntermediateDirectories: true)
        try "dans-x".write(to: shared.appendingPathComponent("classement.json"), atomically: true, encoding: .utf8)
        try "source".write(to: oldDir.appendingPathComponent("tournoi.txt"), atomically: true, encoding: .utf8)
        try fm.createSymbolicLink(at: oldDir.appendingPathComponent("sub"), withDestinationURL: shared)
        try fm.createSymbolicLink(at: liveDir.appendingPathComponent("sub"), withDestinationURL: shared)

        let report = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(report.filesCopied, 0)
        XCTAssertFalse(report.filesFlagSet)
        XCTAssertFalse(store.bool(forKey: BundleMigration.filesFlagKey))
        XCTAssertFalse(fm.fileExists(atPath: liveDir.appendingPathComponent("tournoi.txt").path))
        XCTAssertEqual(try String(contentsOf: shared.appendingPathComponent("classement.json"), encoding: .utf8), "dans-x")
        XCTAssertEqual(try fm.destinationOfSymbolicLink(atPath: oldDir.appendingPathComponent("sub").path), shared.path)
        XCTAssertEqual(try fm.destinationOfSymbolicLink(atPath: liveDir.appendingPathComponent("sub").path), shared.path)
        let sharedKids = try fm.contentsOfDirectory(atPath: shared.path)
        XCTAssertEqual(sharedKids, ["classement.json"])
    }

    func testSourceRootLinkedToFileIsRefused() throws {
        for rootName in [BundleMigration.oldBundleID, "Pong3D"] {
            let lib = temporaryLibrary()
            let store = MemoryDefaults()
            let fm = FileManager.default
            let support = lib.appendingPathComponent("Application Support", isDirectory: true)
            try fm.createDirectory(at: support, withIntermediateDirectories: true)
            let target = lib.appendingPathComponent("fichier-source")
            try "pas-un-dossier".write(to: target, atomically: true, encoding: .utf8)
            let root = support.appendingPathComponent(rootName)
            try fm.createSymbolicLink(at: root, withDestinationURL: target)

            let report = BundleMigration.migrate(
                currentBundleID: BundleMigration.newBundleID,
                libraryRoot: lib,
                store: store
            )
            XCTAssertEqual(report.filesCopied, 0, rootName)
            XCTAssertFalse(report.filesFlagSet, rootName)
            XCTAssertFalse(store.bool(forKey: BundleMigration.filesFlagKey), rootName)
            XCTAssertEqual(try fm.destinationOfSymbolicLink(atPath: root.path), target.path)
            XCTAssertFalse(fm.fileExists(atPath: support.appendingPathComponent("Pong3D/classement.json").path))
            var isDir: ObjCBool = false
            let live = support.appendingPathComponent("Pong3D")
            if rootName != "Pong3D" {
                XCTAssertFalse(fm.fileExists(atPath: live.path, isDirectory: &isDir) && !isDir.boolValue)
            }
        }
    }

    func testPong3DLinkedToFileIsAnError() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let live = lib.appendingPathComponent("Application Support/Pong3D")
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try "old-board".write(to: oldDir.appendingPathComponent("classement.json"), atomically: true, encoding: .utf8)
        let target = lib.appendingPathComponent("pong3d-fichier")
        try "deja-fichier".write(to: target, atomically: true, encoding: .utf8)
        try fm.createSymbolicLink(at: live, withDestinationURL: target)

        let report = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(report.filesCopied, 0)
        XCTAssertFalse(report.filesFlagSet)
        XCTAssertFalse(store.bool(forKey: BundleMigration.filesFlagKey))
        XCTAssertEqual(try String(contentsOf: target, encoding: .utf8), "deja-fichier")
        XCTAssertEqual(try fm.destinationOfSymbolicLink(atPath: live.path), target.path)
        XCTAssertEqual(
            try String(contentsOf: oldDir.appendingPathComponent("classement.json"), encoding: .utf8),
            "old-board"
        )
        XCTAssertFalse(fm.fileExists(atPath: lib.appendingPathComponent("Application Support/\(BundleMigration.newBundleID)/classement.json").path))
    }

    func testOneOverlappingDestinationRefusesWholeMigration() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults()
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldBundleID)", isDirectory: true)
        let live = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try "old-board".write(to: oldDir.appendingPathComponent("classement.json"), atomically: true, encoding: .utf8)
        try fm.createSymbolicLink(at: live, withDestinationURL: oldDir)

        let report = BundleMigration.migrate(
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(report.filesCopied, 0)
        XCTAssertFalse(report.filesFlagSet)
        XCTAssertFalse(store.bool(forKey: BundleMigration.filesFlagKey))
        XCTAssertFalse(fm.fileExists(atPath: lib.appendingPathComponent("Application Support/\(BundleMigration.newBundleID)").path))
        XCTAssertEqual(try fm.destinationOfSymbolicLink(atPath: live.path), oldDir.path)
        XCTAssertEqual(
            try String(contentsOf: oldDir.appendingPathComponent("classement.json"), encoding: .utf8),
            "old-board"
        )
    }

    func testWIPIdentifiersStaySeparate() {
        XCTAssertEqual(
            BundleMigration.oldIdentifiers(for: BundleMigration.newWIPBundleID),
            [BundleMigration.oldWIPBundleID, BundleMigration.oldBundleID + ".wip"]
        )
        XCTAssertEqual(BundleMigration.oldIdentifiers(for: BundleMigration.newBundleID), [BundleMigration.oldBundleID])
        XCTAssertEqual(
            BundleMigration.oldIdentifiers(for: BundleMigration.newEmbeddedBundleID),
            [BundleMigration.oldEmbeddedBundleID, BundleMigration.oldEmbeddedBundleIDCA]
        )
    }

    func testEmbeddedCopiesMissingDefaultKeysAndKeepsExistingNewValues() {
        let store = MemoryDefaults(currentName: BundleMigration.newEmbeddedBundleID)
        store.domains[BundleMigration.oldEmbeddedBundleID] = [
            "pong3d.prefs": "old-embedded",
            "pong3d.succes": "old-succes",
            "pong3d.nibbles.highscore": 12,
        ]
        store.domains[BundleMigration.oldEmbeddedBundleIDCA] = [
            "pong3d.prefs": "ca-embedded",
            "pong3d.extra": "from-ca",
        ]
        store.domains[BundleMigration.newEmbeddedBundleID] = [
            "pong3d.prefs": "already-new",
        ]
        store.domains[BundleMigration.oldBundleID] = [
            "pong3d.prefs": "main-old",
            "pong3d.main-only": "ne-pas-copier",
        ]
        let copied = BundleMigration.migrateDefaults(
            oldBundleIDs: BundleMigration.oldIdentifiers(for: BundleMigration.newEmbeddedBundleID),
            currentBundleID: BundleMigration.newEmbeddedBundleID,
            libraryRoot: temporaryLibrary(),
            store: store
        )
        XCTAssertEqual(copied, 3)
        XCTAssertEqual(store.object(forKey: "pong3d.prefs") as? String, "already-new")
        XCTAssertEqual(store.object(forKey: "pong3d.succes") as? String, "old-succes")
        XCTAssertEqual(store.object(forKey: "pong3d.nibbles.highscore") as? Int, 12)
        XCTAssertEqual(store.object(forKey: "pong3d.extra") as? String, "from-ca")
        XCTAssertNil(store.object(forKey: "pong3d.main-only"))
        XCTAssertTrue(store.bool(forKey: BundleMigration.embeddedFlagKey))
        XCTAssertFalse(store.bool(forKey: BundleMigration.flagKey))
        XCTAssertEqual(store.domains[BundleMigration.oldEmbeddedBundleID]?["pong3d.prefs"] as? String, "old-embedded")
    }

    func testEmbeddedDefaultsMigrationRunsOnce() {
        let store = MemoryDefaults(currentName: BundleMigration.newEmbeddedBundleID)
        store.domains[BundleMigration.oldEmbeddedBundleID] = ["pong3d.prefs": "first"]
        let lib = temporaryLibrary()
        _ = BundleMigration.migrateDefaults(
            oldBundleIDs: BundleMigration.oldIdentifiers(for: BundleMigration.newEmbeddedBundleID),
            currentBundleID: BundleMigration.newEmbeddedBundleID,
            libraryRoot: lib,
            store: store
        )
        store.domains[BundleMigration.oldEmbeddedBundleID]?["pong3d.succes"] = "later"
        let second = BundleMigration.migrateDefaults(
            oldBundleIDs: BundleMigration.oldIdentifiers(for: BundleMigration.newEmbeddedBundleID),
            currentBundleID: BundleMigration.newEmbeddedBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(second, 0)
        XCTAssertNil(store.object(forKey: "pong3d.succes"))
        XCTAssertEqual(store.object(forKey: "pong3d.prefs") as? String, "first")
    }

    func testEmbeddedReadsOldPreferencesPlistWhenDomainIsMissing() throws {
        let store = MemoryDefaults(currentName: BundleMigration.newEmbeddedBundleID)
        let lib = temporaryLibrary()
        let prefs = lib.appendingPathComponent("Preferences", isDirectory: true)
        try FileManager.default.createDirectory(at: prefs, withIntermediateDirectories: true)
        let plist = prefs.appendingPathComponent("\(BundleMigration.oldEmbeddedBundleID).plist")
        let data = try PropertyListSerialization.data(
            fromPropertyList: ["pong3d.prefs": "from-embedded-plist"],
            format: .xml,
            options: 0
        )
        try data.write(to: plist)
        let copied = BundleMigration.migrateDefaults(
            oldBundleIDs: BundleMigration.oldIdentifiers(for: BundleMigration.newEmbeddedBundleID),
            currentBundleID: BundleMigration.newEmbeddedBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(copied, 1)
        XCTAssertEqual(store.object(forKey: "pong3d.prefs") as? String, "from-embedded-plist")
        XCTAssertTrue(FileManager.default.fileExists(atPath: plist.path))
        XCTAssertTrue(store.bool(forKey: BundleMigration.embeddedFlagKey))
    }

    func testEmbeddedUnreadablePlistDoesNotSetDefaultsFlag() throws {
        let store = MemoryDefaults(currentName: BundleMigration.newEmbeddedBundleID)
        let lib = temporaryLibrary()
        let prefs = lib.appendingPathComponent("Preferences", isDirectory: true)
        try FileManager.default.createDirectory(at: prefs, withIntermediateDirectories: true)
        let plist = prefs.appendingPathComponent("\(BundleMigration.oldEmbeddedBundleID).plist")
        try "pas-un-plist".write(to: plist, atomically: true, encoding: .utf8)
        let copied = BundleMigration.migrateDefaults(
            oldBundleIDs: BundleMigration.oldIdentifiers(for: BundleMigration.newEmbeddedBundleID),
            currentBundleID: BundleMigration.newEmbeddedBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(copied, 0)
        XCTAssertFalse(store.bool(forKey: BundleMigration.embeddedFlagKey))
        XCTAssertEqual(try String(contentsOf: plist, encoding: .utf8), "pas-un-plist")
    }

    func testEmbeddedCopiesMissingSaveFilesAndKeepsExistingDestination() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults(currentName: BundleMigration.newEmbeddedBundleID)
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldEmbeddedBundleID)", isDirectory: true)
        let liveDir = lib.appendingPathComponent("Application Support/Pong3D", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try fm.createDirectory(at: liveDir, withIntermediateDirectories: true)
        try "old-board".write(to: oldDir.appendingPathComponent("classement.json"), atomically: true, encoding: .utf8)
        try "old-tour".write(to: oldDir.appendingPathComponent("tournoi.txt"), atomically: true, encoding: .utf8)
        try "new-board".write(to: liveDir.appendingPathComponent("classement.json"), atomically: true, encoding: .utf8)

        let report = BundleMigration.migrate(
            currentBundleID: BundleMigration.newEmbeddedBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(report.filesCopied, 1)
        XCTAssertTrue(report.filesFlagSet)
        XCTAssertTrue(store.bool(forKey: BundleMigration.embeddedFilesFlagKey))
        XCTAssertFalse(store.bool(forKey: BundleMigration.filesFlagKey))
        XCTAssertEqual(try String(contentsOf: liveDir.appendingPathComponent("classement.json"), encoding: .utf8), "new-board")
        XCTAssertEqual(try String(contentsOf: liveDir.appendingPathComponent("tournoi.txt"), encoding: .utf8), "old-tour")
        XCTAssertEqual(
            try String(contentsOf: lib.appendingPathComponent("Application Support/\(BundleMigration.newEmbeddedBundleID)/tournoi.txt"), encoding: .utf8),
            "old-tour"
        )
        XCTAssertEqual(try String(contentsOf: oldDir.appendingPathComponent("classement.json"), encoding: .utf8), "old-board")
        XCTAssertTrue(fm.fileExists(atPath: oldDir.path))
    }

    func testEmbeddedSecondLaunchDoesNotRerunFileMigration() throws {
        let lib = temporaryLibrary()
        let store = MemoryDefaults(currentName: BundleMigration.newEmbeddedBundleID)
        let fm = FileManager.default
        let oldDir = lib.appendingPathComponent("Application Support/\(BundleMigration.oldEmbeddedBundleIDCA)", isDirectory: true)
        try fm.createDirectory(at: oldDir, withIntermediateDirectories: true)
        try "old-board".write(to: oldDir.appendingPathComponent("classement.json"), atomically: true, encoding: .utf8)

        let first = BundleMigration.migrate(
            currentBundleID: BundleMigration.newEmbeddedBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertGreaterThanOrEqual(first.filesCopied, 1)
        XCTAssertTrue(first.filesFlagSet)

        try "later".write(to: oldDir.appendingPathComponent("nouveau.txt"), atomically: true, encoding: .utf8)
        let second = BundleMigration.migrate(
            currentBundleID: BundleMigration.newEmbeddedBundleID,
            libraryRoot: lib,
            store: store
        )
        XCTAssertEqual(second.filesCopied, 0)
        XCTAssertFalse(fm.fileExists(atPath: lib.appendingPathComponent("Application Support/Pong3D/nouveau.txt").path))
        XCTAssertTrue(fm.fileExists(atPath: oldDir.appendingPathComponent("nouveau.txt").path))
    }

    func testMainMigrationDoesNotReadEmbeddedDomain() {
        let store = MemoryDefaults()
        store.domains[BundleMigration.oldEmbeddedBundleID] = ["pong3d.prefs": "embedded-only"]
        let copied = BundleMigration.migrateDefaults(
            oldBundleIDs: BundleMigration.oldIdentifiers(for: BundleMigration.newBundleID),
            currentBundleID: BundleMigration.newBundleID,
            libraryRoot: temporaryLibrary(),
            store: store
        )
        XCTAssertEqual(copied, 0)
        XCTAssertNil(store.object(forKey: "pong3d.prefs"))
        XCTAssertTrue(store.bool(forKey: BundleMigration.flagKey))
        XCTAssertEqual(store.domains[BundleMigration.oldEmbeddedBundleID]?["pong3d.prefs"] as? String, "embedded-only")
    }

    private func posixMode(_ url: URL) -> Int {
        let raw = (try? FileManager.default.attributesOfItem(atPath: url.path)[.posixPermissions]) as? NSNumber
        return raw?.intValue ?? -1
    }

    private func temporaryLibrary() -> URL {
        let url = FileManager.default.temporaryDirectory
            .appendingPathComponent("pong3d-migration-\(UUID().uuidString)", isDirectory: true)
        try! FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
        return url
    }
}
