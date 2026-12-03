import Foundation

/// Emplacements des ressources et des fichiers de test.
/// Release : le bundle (`Contents/Resources`), puis `PONG3D_ROOT`, puis le dossier courant.
/// Le dossier `~/Pong3D` n'est consulté qu'en DEBUG.
enum AppPaths {
    static var resourceDir: String? { Bundle.main.resourceURL?.path }

    /// Racines du dépôt candidates pour un lancement hors bundle (swift run, tests).
    static var repoRoots: [String] {
        var r: [String] = []
        if let e = ProcessInfo.processInfo.environment["PONG3D_ROOT"], !e.isEmpty { r.append(e) }
        let cwd = FileManager.default.currentDirectoryPath
        r.append(cwd)
        r.append(cwd + "/..")
        #if DEBUG
        r.append(NSHomeDirectory() + "/Pong3D")
        #endif
        return r
    }

    /// Dossiers candidats pour un sous-dossier d'assets (`textures-cc0`, `planete`, `text`, …), bundle d'abord.
    static func assetDirs(_ sub: String) -> [String] {
        var d: [String] = []
        if let r = resourceDir { d.append(r + "/" + sub) }
        for root in repoRoots { d.append(root + "/assets/" + sub) }
        return d
    }

    /// Dossier de capture explicite (`PONG3D_CAPTURE_DIR`). nil = aucune entrée / sortie de test.
    static let captureDir: String? = {
        guard let e = ProcessInfo.processInfo.environment["PONG3D_CAPTURE_DIR"], !e.isEmpty else { return nil }
        return e
    }()

    static func capturePath(_ name: String) -> String? {
        captureDir.map { $0 + "/" + name }
    }
}
