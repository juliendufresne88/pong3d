import Foundation
import Metal

/// Charge un `.metallib` précompilé s'il est à côté du binaire, dans le bundle,
/// ou dans `macos/Shaders/`. Sinon compile la source embarquée.
enum MetalShaderLibrary {
    struct Loaded {
        let library: MTLLibrary
        let origin: String
    }

    static func candidates(_ name: String) -> [URL] {
        var urls: [URL] = []
        if let u = Bundle.main.url(forResource: name, withExtension: "metallib") { urls.append(u) }
        if let r = Bundle.main.resourceURL { urls.append(r.appendingPathComponent("\(name).metallib")) }
        let exe = URL(fileURLWithPath: CommandLine.arguments.first ?? ".").deletingLastPathComponent()
        urls.append(exe.appendingPathComponent("\(name).metallib"))
        urls.append(exe.deletingLastPathComponent().appendingPathComponent("Resources/\(name).metallib"))
        let cwd = URL(fileURLWithPath: FileManager.default.currentDirectoryPath)
        urls.append(cwd.appendingPathComponent("macos/Shaders/\(name).metallib"))
        urls.append(cwd.appendingPathComponent("Shaders/\(name).metallib"))
        return urls
    }

    static func load(device: MTLDevice, source: String, resourceName: String) -> Loaded? {
        for url in candidates(resourceName) where FileManager.default.fileExists(atPath: url.path) {
            do {
                let lib = try device.makeLibrary(URL: url)
                fputs("Nuanceurs \(resourceName) : metallib \(url.path)\n", stderr)
                return Loaded(library: lib, origin: "metallib")
            } catch {
                fputs("Nuanceurs \(resourceName) : metallib illisible (\(error)), repli source\n", stderr)
            }
        }
        do {
            let lib = try device.makeLibrary(source: source, options: KrackheadM5Ceiling.compileOptions())
            fputs("Nuanceurs \(resourceName) : source (pas de .metallib)\n", stderr)
            return Loaded(library: lib, origin: "source")
        } catch {
            fputs("Nuanceurs \(resourceName) : \(error)\n", stderr)
            return nil
        }
    }
}
