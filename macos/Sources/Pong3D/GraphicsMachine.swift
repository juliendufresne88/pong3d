import Darwin
import Foundation

enum MachineProbe {
    private static func withName<T>(_ name: String, _ body: (UnsafePointer<CChar>) -> T) -> T {
        name.withCString { body($0) }
    }

    static func sysString(_ name: String) -> String {
        withName(name) { cname in
            var size = 0
            if sysctlbyname(cname, nil, &size, nil, 0) != 0 || size <= 1 { return "" }
            var buf = [CChar](repeating: 0, count: size)
            let rc = buf.withUnsafeMutableBytes { raw in
                sysctlbyname(cname, raw.baseAddress, &size, nil, 0)
            }
            if rc != 0 { return "" }
            return String(cString: buf)
        }
    }

    static func sysInt(_ name: String) -> Int {
        withName(name) { cname in
            var v: Int32 = 0
            var size = MemoryLayout<Int32>.size
            if sysctlbyname(cname, &v, &size, nil, 0) != 0 { return 0 }
            return Int(v)
        }
    }

    static func sysU64(_ name: String) -> UInt64 {
        withName(name) { cname in
            var v: UInt64 = 0
            var size = MemoryLayout<UInt64>.size
            if sysctlbyname(cname, &v, &size, nil, 0) != 0 { return 0 }
            return v
        }
    }

    static func current(screenWidth: Int, screenHeight: Int, maxRefreshHz: Int) -> MachineSnapshot {
        MachineSnapshot(chip: sysString("machdep.cpu.brand_string"),
                        model: sysString("hw.model"),
                        cpuCores: sysInt("hw.ncpu"),
                        memoryBytes: sysU64("hw.memsize"),
                        screenWidth: screenWidth,
                        screenHeight: screenHeight,
                        maxRefreshHz: maxRefreshHz)
    }
}
