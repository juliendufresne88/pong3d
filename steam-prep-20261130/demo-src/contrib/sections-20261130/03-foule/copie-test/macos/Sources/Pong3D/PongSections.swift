import CPong3D
import Foundation
import Metal
import simd

// Cadre d'intégration des sections livrées en parallèle (30 nov. 2026).
// Voir contrib/sections-20261130/CONTRAT.md.

struct SectionKit {
    let device: MTLDevice
    let queue: MTLCommandQueue
    let cube: MTLBuffer
    let cubeCount: Int
    let sphere: MTLBuffer
    let sphereCount: Int
    let uniforms: MTLBuffer
    let colorFormat: MTLPixelFormat = .bgra8Unorm
    let depthFormat: MTLPixelFormat = .depth32Float
}

struct SectionContext {
    let game: UnsafeMutablePointer<PgGame>
    let bv: PgView
    let phase: Int32
    let arena: Int
    let arenaName: String
    let region: String
    let country: String
    let flag: String
    let style: String
    let condition: String
    let kit: Int
    let seed: UInt32
    let arenaOffsetX: Float
    let arenaAlpha: Float
    let world: Int
    let time: Float
    let dt: Float
    let beat: Float
    let eye: SIMD3<Float>
    let target: SIMD3<Float>
    let viewProj: float4x4
    let screen: SIMD2<Float>
    var uiScale: Float { screen.y / 900 }
    let accent: SIMD3<Float>
    let accent2: SIMD3<Float>
    let uniforms: MTLBuffer

    func trs(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, ry: Float = 0) -> float4x4 {
        var m = [Float](repeating: 0, count: 16)
        m.withUnsafeMutableBufferPointer { pg_mat4_trs($0.baseAddress, x, y, z, 0, ry, 0, sx, sy, sz) }
        return mat4(m)
    }
    func inst(_ m: float4x4, _ c: SIMD3<Float>, _ a: Float, glow: Float = 0) -> GPUInstance {
        GPUInstance(model: m, color: SIMD4<Float>(c, a), extra: SIMD4<Float>(glow, 0, 0, 0))
    }
    /// Applique le glissement d'arène (menu) aux instances ajoutées depuis `from`.
    func place(_ arr: inout [GPUInstance], from: Int) {
        if from >= arr.count || (arenaOffsetX == 0 && arenaAlpha >= 1) { return }
        for i in from..<arr.count {
            arr[i].model.columns.3.x += arenaOffsetX
            arr[i].color.w *= arenaAlpha
        }
    }

    static func arenaInfo(_ ai: Int) -> (String, String, String, String, String, String, Int, UInt32) {
        guard ai >= 0 && ai < Int(PG_ARENA_COUNT) else { return ("", "", "", "", "", "", 0, 0) }
        let i = Int32(ai)
        func s(_ p: UnsafePointer<CChar>?) -> String { p.map { String(cString: $0) } ?? "" }
        return (s(pg_arena_name(i)), s(pg_arena_region(i)), s(pg_arena_country(i)), s(pg_arena_flag(i)),
                s(pg_arena_style(i)), s(pg_arena_condition(i)), Int(pg_arena_kit(i)), pg_arena_seed(i))
    }
}

struct SectionBatches {
    var opaqueCubes: [GPUInstance]
    var litSpheres: [GPUInstance]
    var transCubes: [GPUInstance]
    var transSpheres: [GPUInstance]
    var glow: [GPUInstance]
}

protocol PongSection: AnyObject {
    var id: String { get }
    var replaces: Set<String> { get }
    func setup(_ k: SectionKit) -> Bool
    func append(_ b: inout SectionBatches, _ c: SectionContext)
    func recolorTable(_ boxes: inout [GPUInstance], _ c: SectionContext)
    func drawSky(_ enc: MTLRenderCommandEncoder, _ c: SectionContext)
    func drawOpaque(_ enc: MTLRenderCommandEncoder, _ c: SectionContext)
    func drawAdditive(_ enc: MTLRenderCommandEncoder, _ c: SectionContext)
    func drawUI(_ ui: inout [UIVert], _ c: SectionContext)
}

extension PongSection {
    var replaces: Set<String> { [] }
    func setup(_ k: SectionKit) -> Bool { true }
    func append(_ b: inout SectionBatches, _ c: SectionContext) {}
    func recolorTable(_ boxes: inout [GPUInstance], _ c: SectionContext) {}
    func drawSky(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {}
    func drawOpaque(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {}
    func drawAdditive(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {}
    func drawUI(_ ui: inout [UIVert], _ c: SectionContext) {}
}

enum PongSectionRegistry {
    /// Ordre : 02-arenes, 08-tables, 03-foule, 04-etoiles, 05-ville, 06-phare.
    static func make() -> [PongSection] {
        var s: [PongSection] = []
        // INTEGRATION: ajouter les sections ici.
        _ = s.count
        s.append(SectionFoule())
        return s
    }
}
