#if canImport(Darwin)
import Darwin
#elseif canImport(Glibc)
import Glibc
#endif

// Compilé avec les sources MacInput (même module), hors cible SPM.
// swiftc -parse-as-library -o /tmp/macinput-checks Sources/MacInput/*.swift selftest/main.swift

@main
enum MacInputSelfTestMain {
    static func main() {
        let failed = MacInputChecks.run()
        exit(failed == 0 ? 0 : 1)
    }
}
