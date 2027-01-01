import Darwin
import Foundation

/// Copie les préférences et les sauvegardes de l'ancien identifiant
/// `ca.crackheads.pong3d` vers `ca.krackhead.pong3d`.
/// Aucun fichier ni dossier n'est effacé, ni à la source ni à destination.
/// Une valeur déjà présente dans le nouveau domaine n'est jamais écrasée.
/// Un fichier déjà présent à destination n'est jamais remplacé.
public enum BundleMigration {
    public static let oldBundleID = "ca.crackheads.pong3d"
    public static let newBundleID = "ca.krackhead.pong3d"
    public static let oldWIPBundleID = "com.crackheads.pong3d.wip"
    public static let newWIPBundleID = "ca.krackhead.pong3d.wip"
    /// L'app embarquée dans Bloc Fugère 3D a son propre CFBundleIdentifier,
    /// donc son propre domaine UserDefaults.standard. Pas de suite séparée.
    public static let oldEmbeddedBundleID = "com.crackheads.pong3d.embedded"
    public static let oldEmbeddedBundleIDCA = "ca.crackheads.pong3d.embedded"
    public static let newEmbeddedBundleID = "ca.krackhead.pong3d.embedded"
    public static let flagKey = "pong3d.migratedFrom.ca.crackheads.pong3d"
    public static let filesFlagKey = "pong3d.migratedFilesFrom.ca.crackheads.pong3d"
    public static let embeddedFlagKey = "pong3d.migratedFrom.com.crackheads.pong3d.embedded"
    public static let embeddedFilesFlagKey = "pong3d.migratedFilesFrom.com.crackheads.pong3d.embedded"
    public static let currentSaveFolder = "Pong3D"
    public static let oldAppFolderNames = ["Pong 3D", "Pong3D"]

    public struct Report: Equatable, Sendable {
        public var defaultsCopied: Int
        public var filesCopied: Int
        public var filesSkipped: Int
        public var flagSet: Bool
        public var filesFlagSet: Bool

        public init(
            defaultsCopied: Int = 0,
            filesCopied: Int = 0,
            filesSkipped: Int = 0,
            flagSet: Bool = false,
            filesFlagSet: Bool = false
        ) {
            self.defaultsCopied = defaultsCopied
            self.filesCopied = filesCopied
            self.filesSkipped = filesSkipped
            self.flagSet = flagSet
            self.filesFlagSet = filesFlagSet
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
        report.flagSet = store.bool(forKey: defaultsFlagKey(for: currentBundleID))
        let files = migrateFiles(
            oldBundleIDs: oldIDs,
            currentBundleID: currentBundleID,
            libraryRoot: libraryRoot,
            store: store,
            fileManager: fileManager
        )
        report.filesCopied = files.copied
        report.filesSkipped = files.skipped
        report.filesFlagSet = store.bool(forKey: filesMigrationFlagKey(for: currentBundleID))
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
        let flag = defaultsFlagKey(for: currentBundleID)
        if store.bool(forKey: flag) { return 0 }
        var current = store.persistentDomain(forName: currentBundleID) ?? [:]
        var copied = 0
        var errors = 0
        for oldID in oldBundleIDs where oldID != currentBundleID {
            let loaded = oldDefaultDomains(
                oldID: oldID,
                libraryRoot: libraryRoot,
                store: store,
                fileManager: fileManager
            )
            errors += loaded.errors
            for domain in loaded.domains {
                for (key, value) in domain {
                    if isMigrationFlag(key) { continue }
                    if current[key] != nil { continue }
                    if store.object(forKey: key) != nil { continue }
                    store.set(value, forKey: key)
                    current[key] = value
                    copied += 1
                }
            }
        }
        if errors == 0 {
            store.set(true, forKey: flag)
        } else {
            log("migration des préférences incomplète : \(errors) plist illisible(s)")
        }
        return copied
    }

    public static func oldIdentifiers(for currentBundleID: String) -> [String] {
        if currentBundleID == newWIPBundleID || currentBundleID.hasSuffix(".wip") {
            return [oldWIPBundleID, oldBundleID + ".wip"]
        }
        if isEmbeddedBundleID(currentBundleID) {
            return [oldEmbeddedBundleID, oldEmbeddedBundleIDCA]
        }
        return [oldBundleID]
    }

    public static func isEmbeddedBundleID(_ bundleID: String) -> Bool {
        bundleID == newEmbeddedBundleID || bundleID.hasSuffix(".embedded")
    }

    public static func defaultsFlagKey(for currentBundleID: String) -> String {
        isEmbeddedBundleID(currentBundleID) ? embeddedFlagKey : flagKey
    }

    public static func filesMigrationFlagKey(for currentBundleID: String) -> String {
        isEmbeddedBundleID(currentBundleID) ? embeddedFilesFlagKey : filesFlagKey
    }

    static func isMigrationFlag(_ key: String) -> Bool {
        key == flagKey || key == filesFlagKey || key == embeddedFlagKey || key == embeddedFilesFlagKey
    }

    static func oldDefaultDomains(
        oldID: String,
        libraryRoot: URL,
        store: DefaultsStore,
        fileManager: FileManager
    ) -> (domains: [[String: Any]], errors: Int) {
        var domains: [[String: Any]] = []
        var errors = 0
        if let live = store.persistentDomain(forName: oldID), !live.isEmpty {
            domains.append(live)
        }
        let plists = [
            libraryRoot.appendingPathComponent("Preferences/\(oldID).plist"),
            libraryRoot.appendingPathComponent("Containers/\(oldID)/Data/Library/Preferences/\(oldID).plist"),
        ]
        for url in plists {
            switch presence(of: url, fileManager: fileManager) {
            case .missing:
                continue
            case .unreadable(let error), .brokenLink(let error):
                errors += 1
                log("plist illisible : \(url.path) (\(error))")
            case .present:
                if let dict = readPlist(url) {
                    domains.append(dict)
                } else {
                    errors += 1
                    log("plist illisible : \(url.path)")
                }
            }
        }
        return (domains, errors)
    }

    static func readPlist(_ url: URL) -> [String: Any]? {
        let resolved = url.resolvingSymlinksInPath()
        guard let data = try? Data(contentsOf: resolved),
              let obj = try? PropertyListSerialization.propertyList(from: data, options: [], format: nil),
              let dict = obj as? [String: Any] else { return nil }
        return dict
    }

    struct FileTally {
        var copied = 0
        var skipped = 0
        var errors = 0
    }

    /// Recopie les dossiers nommés d'après l'ancien identifiant ou l'ancien nom d'app.
    /// Les dossiers source restent en place.
    /// Le drapeau n'est posé que si aucune copie n'a échoué. Sinon la passe
    /// est retentée au prochain lancement : seuls les fichiers absents sont copiés.
    public static func migrateFiles(
        oldBundleIDs: [String],
        currentBundleID: String,
        libraryRoot: URL,
        store: DefaultsStore,
        fileManager: FileManager = .default
    ) -> (copied: Int, skipped: Int) {
        let filesFlag = filesMigrationFlagKey(for: currentBundleID)
        if store.bool(forKey: filesFlag) { return (0, 0) }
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

        var planned: [(source: URL, dest: URL)] = []
        var seen = Set<String>()
        for source in sources {
            let path = source.standardizedFileURL.path
            if seen.contains(path) { continue }
            seen.insert(path)
            switch presence(of: source, fileManager: fileManager) {
            case .missing:
                continue
            case .unreadable(let error), .brokenLink(let error):
                tally.errors += 1
                log("source illisible : \(path) (\(error))")
                continue
            case .present(false):
                tally.errors += 1
                log("racine source qui n'est pas un dossier : \(path)")
                continue
            case .present(true):
                break
            }
            let dest: URL
            if path.contains("/Caches/") {
                dest = newCaches
            } else if source.lastPathComponent == currentSaveFolder || oldAppFolderNames.contains(source.lastPathComponent) {
                dest = liveSaves
            } else {
                dest = newSupport
            }
            if source.standardizedFileURL.path == dest.standardizedFileURL.path { continue }
            planned.append((source, dest))
            /* Les sauvegardes actuelles vivent encore dans Application Support/Pong3D. */
            if dest.standardizedFileURL.path != liveSaves.standardizedFileURL.path,
               !path.contains("/Caches/") {
                planned.append((source, liveSaves))
            }
        }

        /* Précontrôle complet : aucune copie tant qu'une racine ou un chevauchement est invalide. */
        for item in planned {
            switch presence(of: item.dest, fileManager: fileManager) {
            case .missing, .present(true):
                break
            case .present(false), .brokenLink, .unreadable:
                tally.errors += 1
                log("racine destination qui n'est pas un dossier : \(item.dest.path)")
            }
            var seenTrees = Set<String>()
            if treeConflicts(source: item.source, dest: item.dest, fileManager: fileManager, seen: &seenTrees) {
                tally.errors += 1
                log("destination contenue dans la source, ou l'inverse : \(item.source.path) -> \(item.dest.path)")
            }
        }
        if tally.errors > 0 {
            log("migration fichiers refusée avant toute copie : \(tally.errors) erreur(s)")
            return (0, 0)
        }

        for item in planned {
            var visiting = Set<String>()
            copyMissing(from: item.source, to: item.dest, fileManager: fileManager, tally: &tally, visiting: &visiting)
        }
        if tally.errors > 0 {
            log("migration fichiers partielle : \(tally.errors) copie(s) en échec, \(tally.copied) copiée(s)")
        } else {
            store.set(true, forKey: filesFlag)
        }
        return (tally.copied, tally.skipped)
    }

    /// Copie seulement les fichiers absents à destination, récursivement.
    /// Un dossier destination déjà présent, même vide, n'empêche pas la copie.
    /// N'écrase jamais un fichier existant. N'efface rien.
    static func copyMissing(
        from source: URL,
        to dest: URL,
        fileManager: FileManager,
        tally: inout FileTally,
        visiting: inout Set<String>
    ) {
        let sourcePresence = presence(of: source, fileManager: fileManager)
        let isDir: Bool
        switch sourcePresence {
        case .missing:
            return
        case .unreadable(let error), .brokenLink(let error):
            tally.errors += 1
            log("source illisible : \(source.path) (\(error))")
            return
        case .present(let directory):
            isDir = directory
        }
        if isDir {
            let resolved = source.resolvingSymlinksInPath().standardizedFileURL.path
            if visiting.contains(resolved) {
                tally.errors += 1
                log("boucle de liens ignorée : \(source.path)")
                return
            }
            if pathsOverlap(source, dest, fileManager: fileManager) {
                tally.errors += 1
                log("destination contenue dans la source, ou l'inverse : \(source.path) -> \(dest.path)")
                return
            }
            visiting.insert(resolved)
            defer { visiting.remove(resolved) }

            switch presence(of: dest, fileManager: fileManager) {
            case .unreadable(let error):
                tally.errors += 1
                log("destination illisible, dossier ignoré : \(dest.path) (\(error))")
                return
            case .brokenLink:
                tally.errors += 1
                tally.skipped += 1
                log("destination déjà occupée par un lien cassé, dossier non copié : \(dest.path)")
                return
            case .present(false):
                tally.errors += 1
                tally.skipped += 1
                log("destination déjà occupée par un fichier, dossier non copié : \(dest.path)")
                return
            case .missing, .present(true):
                break
            }
            do {
                /* createDirectory suit un lien valide vers un dossier et ne le remplace pas. */
                try fileManager.createDirectory(at: dest, withIntermediateDirectories: true)
            } catch {
                tally.errors += 1
                log("création du dossier impossible, destination inchangée : \(dest.path) (\(error))")
                return
            }
            let children: [URL]
            do {
                children = try fileManager.contentsOfDirectory(
                    at: source.resolvingSymlinksInPath(),
                    includingPropertiesForKeys: [.isDirectoryKey],
                    options: [.skipsHiddenFiles]
                )
            } catch {
                tally.errors += 1
                log("lecture du dossier source impossible : \(source.path) (\(error))")
                return
            }
            let resolvedDest = canonicalPath(dest, fileManager: fileManager)
            for child in children {
                let childTarget = canonicalPath(child, fileManager: fileManager)
                if childTarget == resolvedDest || isInside(childTarget, parent: resolvedDest) {
                    tally.errors += 1
                    log("cible enfant contenue dans la destination : \(child.path)")
                    continue
                }
                copyMissing(
                    from: child,
                    to: dest.appendingPathComponent(child.lastPathComponent),
                    fileManager: fileManager,
                    tally: &tally,
                    visiting: &visiting
                )
            }
            return
        }

        switch presence(of: dest, fileManager: fileManager) {
        case .present:
            tally.skipped += 1
            return
        case .brokenLink:
            tally.errors += 1
            tally.skipped += 1
            log("destination déjà occupée par un lien cassé, fichier non copié : \(dest.path)")
            return
        case .unreadable(let error):
            tally.errors += 1
            log("destination illisible, fichier non copié : \(dest.path) (\(error))")
            return
        case .missing:
            break
        }

        if pathsOverlap(source, dest, fileManager: fileManager) {
            tally.errors += 1
            log("destination contenue dans la source, ou l'inverse : \(source.path) -> \(dest.path)")
            return
        }

        do {
            try fileManager.createDirectory(at: dest.deletingLastPathComponent(), withIntermediateDirectories: true)
            try copyRegularFile(from: source, to: dest, fileManager: fileManager)
            tally.copied += 1
        } catch {
            tally.errors += 1
            tally.skipped += 1
            log("copie impossible, destination inchangée : \(source.path) -> \(dest.path) (\(error))")
        }
    }

    /// Copie la cible déjà résolue. copyItem sur le lien recopierait le lien ;
    /// sur le fichier réel, il conserve les permissions POSIX et n'exige pas
    /// de charger tout le fichier en mémoire.
    static func copyRegularFile(from source: URL, to dest: URL, fileManager: FileManager) throws {
        let resolved = source.resolvingSymlinksInPath()
        try fileManager.copyItem(at: resolved, to: dest)
    }

    /// Parcourt l'arbre avant toute copie. Un sous-dossier lié des deux côtés
    /// vers le même dossier réel est un chevauchement, même si les racines ne se touchent pas.
    static func treeConflicts(
        source: URL,
        dest: URL,
        fileManager: FileManager,
        seen: inout Set<String>
    ) -> Bool {
        if pathsOverlap(source, dest, fileManager: fileManager) { return true }
        var isDir: ObjCBool = false
        guard fileManager.fileExists(atPath: source.path, isDirectory: &isDir), isDir.boolValue else {
            return false
        }
        let resolved = canonicalPath(source, fileManager: fileManager)
        if seen.contains(resolved) { return false }
        seen.insert(resolved)
        let children = (try? fileManager.contentsOfDirectory(
            at: URL(fileURLWithPath: resolved, isDirectory: true),
            includingPropertiesForKeys: nil,
            options: [.skipsHiddenFiles]
        )) ?? []
        for child in children {
            let destChild = dest.appendingPathComponent(child.lastPathComponent)
            if treeConflicts(source: child, dest: destChild, fileManager: fileManager, seen: &seen) {
                return true
            }
        }
        return false
    }

    /// Vrai si l'un des chemins canoniques est l'autre, ou est contenu dedans.
    static func pathsOverlap(_ source: URL, _ dest: URL, fileManager: FileManager) -> Bool {
        let a = canonicalPath(source, fileManager: fileManager)
        let b = canonicalPath(dest, fileManager: fileManager)
        return a == b || isInside(a, parent: b) || isInside(b, parent: a)
    }

    /// `resolvingSymlinksInPath` ne suit pas un parent lié quand la feuille
    /// n'existe pas encore. On remonte au premier ancêtre existant, on le
    /// résout, puis on recolle les composants manquants.
    static func canonicalPath(_ url: URL, fileManager: FileManager) -> String {
        var missing: [String] = []
        var current = url.standardizedFileURL
        while !pathExists(current, fileManager: fileManager) {
            let parent = current.deletingLastPathComponent()
            if parent.path == current.path { break }
            missing.insert(current.lastPathComponent, at: 0)
            current = parent
        }
        var resolvedPath = realpathString(current.path)
            ?? current.resolvingSymlinksInPath().standardizedFileURL.path
        if let real = realpathString(resolvedPath) {
            resolvedPath = real
        }
        for part in missing {
            resolvedPath = (resolvedPath as NSString).appendingPathComponent(part)
        }
        /* standardizingPath ramène /private/var à /var et casserait la comparaison. */
        return resolvedPath
    }

    static func pathExists(_ url: URL, fileManager: FileManager) -> Bool {
        (try? fileManager.attributesOfItem(atPath: url.path)) != nil
    }

    static func realpathString(_ path: String) -> String? {
        path.withCString { cPath in
            guard let resolved = realpath(cPath, nil) else { return nil }
            defer { free(resolved) }
            return String(cString: resolved)
        }
    }

    static func isInside(_ path: String, parent: String) -> Bool {
        let prefix = parent.hasSuffix("/") ? parent : parent + "/"
        return path.hasPrefix(prefix)
    }

    enum PathPresence {
        case missing
        case present(Bool)
        case brokenLink(Error)
        case unreadable(Error)
    }

    /// Classe le chemin en suivant les liens. Un lien valide vers un dossier
    /// est un dossier. Un lien cassé est distingué d'un chemin absent.
    static func presence(of url: URL, fileManager: FileManager) -> PathPresence {
        do {
            _ = try fileManager.attributesOfItem(atPath: url.path)
        } catch {
            if isMissing(error) { return .missing }
            return .unreadable(error)
        }
        var isDir: ObjCBool = false
        if fileManager.fileExists(atPath: url.path, isDirectory: &isDir) {
            return .present(isDir.boolValue)
        }
        let broken = NSError(
            domain: NSCocoaErrorDomain,
            code: NSFileReadNoSuchFileError,
            userInfo: [NSFilePathErrorKey: url.path]
        )
        return .brokenLink(broken)
    }

    static func isMissing(_ error: Error) -> Bool {
        let ns = error as NSError
        if ns.domain == NSCocoaErrorDomain,
           ns.code == NSFileReadNoSuchFileError || ns.code == NSFileNoSuchFileError {
            return true
        }
        if ns.domain == NSPOSIXErrorDomain, ns.code == Int(ENOENT) {
            return true
        }
        if let underlying = ns.userInfo[NSUnderlyingErrorKey] as? NSError,
           underlying.domain == NSPOSIXErrorDomain, underlying.code == Int(ENOENT) {
            return true
        }
        return false
    }

    static func log(_ message: String) {
        let line = "BundleMigration: \(message)\n"
        guard let data = line.data(using: .utf8) else { return }
        FileHandle.standardError.write(data)
    }
}

extension UserDefaults: BundleMigration.DefaultsStore {}
