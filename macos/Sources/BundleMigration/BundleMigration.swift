import Foundation

/// Copie les préférences et les sauvegardes de l'ancien identifiant
/// `ca.crackheads.pong3d` vers `ca.krackhead.pong3d`.
/// Aucun fichier ni dossier source n'est effacé. Une valeur déjà présente
/// dans le nouveau domaine n'est jamais écrasée. Un fichier déjà présent
/// à destination n'est remplacé que si la source est plus récente.
public enum BundleMigration {
    public static let oldBundleID = "ca.crackheads.pong3d"
    public static let newBundleID = "ca.krackhead.pong3d"
    public static let oldWIPBundleID = "com.crackheads.pong3d.wip"
    public static let newWIPBundleID = "ca.krackhead.pong3d.wip"
    public static let flagKey = "pong3d.migratedFrom.ca.crackheads.pong3d"
    public static let currentSaveFolder = "Pong3D"
    public static let oldAppFolderNames = ["Pong 3D", "Pong3D"]

    public struct Report: Equatable, Sendable {
        public var defaultsCopied: Int
        public var filesCopied: Int
        public var filesSkipped: Int
        public var flagSet: Bool

        public init(defaultsCopied: Int = 0, filesCopied: Int = 0, filesSkipped: Int = 0, flagSet: Bool = false) {
            self.defaultsCopied = defaultsCopied
            self.filesCopied = filesCopied
            self.filesSkipped = filesSkipped
            self.flagSet = flagSet
        }
    }

    /// Magasin de préférences injectable, pour les tests sans AppKit.
    public protocol DefaultsStore: AnyObject {
        func persistentDomain(forName name: String) -> [String: Any]?
        func object(forKey key: String) -> Any?
        func set(_ value: Any?, forKey key: String)
        func bool(forKey key: String) -> Bool
    }

    /// Point d'entrée au lancement de l'app. Lit le bundle courant et le dossier Library réel.
    public static func migrateOnLaunch(
        bundleID: String? = Bundle.main.bundleIdentifier,
        libraryRoot: URL? = nil,
        store: DefaultsStore = UserDefaults.standard
    ) {
        let current = (bundleID?.isEmpty == false) ? bundleID! : newBundleID
        let library = libraryRoot ?? defaultLibraryRoot()
        _ = migrate(currentBundleID: current, libraryRoot: library, store: store)
    }

    public static func defaultLibraryRoot() -> URL {
        FileManager.default.urls(for: .libraryDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Library", isDirectory: true)
    }

    @discardableResult
    public static func migrate(
        currentBundleID: String,
        libraryRoot: URL,
        store: DefaultsStore,
        fileManager: FileManager = .default
    ) -> Report {
        var report = Report()
        let oldIDs = oldIdentifiers(for: currentBundleID)
        report.defaultsCopied = migrateDefaults(
            oldBundleIDs: oldIDs,
            currentBundleID: currentBundleID,
            libraryRoot: libraryRoot,
            store: store,
            fileManager: fileManager
        )
        report.flagSet = store.bool(forKey: flagKey)
        let files = migrateFiles(
            oldBundleIDs: oldIDs,
            currentBundleID: currentBundleID,
            libraryRoot: libraryRoot,
            fileManager: fileManager
        )
        report.filesCopied = files.copied
        report.filesSkipped = files.skipped
        return report
    }

    /// Copie les clés absentes du nouveau domaine. N'écrase jamais une valeur déjà là.
    /// Pose le drapeau une seule fois, même si l'ancien domaine est vide.
    @discardableResult
    public static func migrateDefaults(
        oldBundleIDs: [String],
        currentBundleID: String,
        libraryRoot: URL,
        store: DefaultsStore,
        fileManager: FileManager = .default
    ) -> Int {
        if store.bool(forKey: flagKey) { return 0 }
        var current = store.persistentDomain(forName: currentBundleID) ?? [:]
        var copied = 0
        for oldID in oldBundleIDs where oldID != currentBundleID {
            let domains = oldDefaultDomains(
                oldID: oldID,
                libraryRoot: libraryRoot,
                store: store,
                fileManager: fileManager
            )
            for domain in domains {
                for (key, value) in domain {
                    if key == flagKey { continue }
                    if current[key] != nil { continue }
                    if store.object(forKey: key) != nil { continue }
                    store.set(value, forKey: key)
                    current[key] = value
                    copied += 1
                }
            }
        }
        store.set(true, forKey: flagKey)
        return copied
    }

    public static func oldIdentifiers(for currentBundleID: String) -> [String] {
        if currentBundleID == newWIPBundleID || currentBundleID.hasSuffix(".wip") {
            return [oldWIPBundleID, oldBundleID + ".wip"]
        }
        return [oldBundleID]
    }

    static func oldDefaultDomains(
        oldID: String,
        libraryRoot: URL,
        store: DefaultsStore,
        fileManager: FileManager
    ) -> [[String: Any]] {
        var domains: [[String: Any]] = []
        if let live = store.persistentDomain(forName: oldID), !live.isEmpty {
            domains.append(live)
        }
        let plists = [
            libraryRoot.appendingPathComponent("Preferences/\(oldID).plist"),
            libraryRoot.appendingPathComponent("Containers/\(oldID)/Data/Library/Preferences/\(oldID).plist"),
        ]
        for url in plists {
            guard fileManager.fileExists(atPath: url.path),
                  let dict = readPlist(url) else { continue }
            domains.append(dict)
        }
        return domains
    }

    static func readPlist(_ url: URL) -> [String: Any]? {
        guard let data = try? Data(contentsOf: url),
              let obj = try? PropertyListSerialization.propertyList(from: data, options: [], format: nil),
              let dict = obj as? [String: Any] else { return nil }
        return dict
    }

    struct FileTally {
        var copied = 0
        var skipped = 0
    }

    /// Recopie les dossiers nommés d'après l'ancien identifiant ou l'ancien nom d'app.
    /// Les dossiers source restent en place.
    public static func migrateFiles(
        oldBundleIDs: [String],
        currentBundleID: String,
        libraryRoot: URL,
        fileManager: FileManager = .default
    ) -> (copied: Int, skipped: Int) {
        var tally = FileTally()
        let support = libraryRoot.appendingPathComponent("Application Support", isDirectory: true)
        let caches = libraryRoot.appendingPathComponent("Caches", isDirectory: true)
        let newSupport = support.appendingPathComponent(currentBundleID, isDirectory: true)
        let newCaches = caches.appendingPathComponent(currentBundleID, isDirectory: true)
        let liveSaves = support.appendingPathComponent(currentSaveFolder, isDirectory: true)

        var sources: [URL] = []
        for oldID in oldBundleIDs {
            sources.append(support.appendingPathComponent(oldID, isDirectory: true))
            sources.append(caches.appendingPathComponent(oldID, isDirectory: true))
            let container = libraryRoot.appendingPathComponent("Containers/\(oldID)/Data/Library", isDirectory: true)
            sources.append(container.appendingPathComponent("Application Support/\(oldID)", isDirectory: true))
            sources.append(container.appendingPathComponent("Application Support/\(currentSaveFolder)", isDirectory: true))
            sources.append(container.appendingPathComponent("Caches/\(oldID)", isDirectory: true))
            sources.append(container.appendingPathComponent("Caches/\(currentSaveFolder)", isDirectory: true))
            for name in oldAppFolderNames {
                sources.append(container.appendingPathComponent("Application Support/\(name)", isDirectory: true))
                sources.append(support.appendingPathComponent(name, isDirectory: true))
                sources.append(caches.appendingPathComponent(name, isDirectory: true))
            }
        }

        var seen = Set<String>()
        for source in sources {
            let path = source.standardizedFileURL.path
            if seen.contains(path) { continue }
            seen.insert(path)
            guard fileManager.fileExists(atPath: path) else { continue }
            let dest: URL
            if path.contains("/Caches/") {
                dest = newCaches
            } else if source.lastPathComponent == currentSaveFolder || oldAppFolderNames.contains(source.lastPathComponent) {
                dest = liveSaves
            } else {
                dest = newSupport
            }
            if source.standardizedFileURL.path == dest.standardizedFileURL.path { continue }
            copyMissingOrOlder(from: source, to: dest, fileManager: fileManager, tally: &tally)
            /* Les sauvegardes actuelles vivent encore dans Application Support/Pong3D. */
            if dest.standardizedFileURL.path != liveSaves.standardizedFileURL.path,
               !path.contains("/Caches/") {
                copyMissingOrOlder(from: source, to: liveSaves, fileManager: fileManager, tally: &tally)
            }
        }
        return (tally.copied, tally.skipped)
    }

    /// Copie un fichier seulement si la destination manque, ou si la source est plus récente.
    /// Ne remplace jamais une destination plus récente. N'efface jamais la source.
    static func copyMissingOrOlder(
        from source: URL,
        to dest: URL,
        fileManager: FileManager,
        tally: inout FileTally
    ) {
        var isDir: ObjCBool = false
        guard fileManager.fileExists(atPath: source.path, isDirectory: &isDir) else { return }
        if isDir.boolValue {
            var destIsDir: ObjCBool = false
            if fileManager.fileExists(atPath: dest.path, isDirectory: &destIsDir), !destIsDir.boolValue {
                tally.skipped += 1
                return
            }
            try? fileManager.createDirectory(at: dest, withIntermediateDirectories: true)
            let children = (try? fileManager.contentsOfDirectory(
                at: source,
                includingPropertiesForKeys: [.isDirectoryKey, .contentModificationDateKey],
                options: [.skipsHiddenFiles]
            )) ?? []
            for child in children {
                copyMissingOrOlder(
                    from: child,
                    to: dest.appendingPathComponent(child.lastPathComponent),
                    fileManager: fileManager,
                    tally: &tally
                )
            }
            return
        }

        if fileManager.fileExists(atPath: dest.path) {
            let srcDate = modificationDate(source, fileManager: fileManager)
            let dstDate = modificationDate(dest, fileManager: fileManager)
            if let srcDate, let dstDate, srcDate > dstDate {
                do {
                    try fileManager.removeItem(at: dest)
                    try fileManager.copyItem(at: source, to: dest)
                    tally.copied += 1
                } catch {
                    tally.skipped += 1
                }
            } else {
                tally.skipped += 1
            }
            return
        }

        do {
            try fileManager.createDirectory(at: dest.deletingLastPathComponent(), withIntermediateDirectories: true)
            try fileManager.copyItem(at: source, to: dest)
            tally.copied += 1
        } catch {
            tally.skipped += 1
        }
    }

    static func modificationDate(_ url: URL, fileManager: FileManager) -> Date? {
        (try? fileManager.attributesOfItem(atPath: url.path)[.modificationDate]) as? Date
    }
}

extension UserDefaults: BundleMigration.DefaultsStore {}
