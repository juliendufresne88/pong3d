import Foundation
#if canImport(Darwin)
import Darwin
#endif
import Metal
import simd

/// Matériau du phare : albédo obligatoire, cartes optionnelles, jamais nil sur l'albédo
/// (repli procédural si la bibliothèque CC0 ne connaît pas le nom).
struct PhareMatTex {
    var name: String
    var albedo: MTLTexture
    var normal: MTLTexture?
    var rough: MTLTexture?
    var ao: MTLTexture?
    var isFallback: Bool
}

/// Accès unique aux matériaux du phare.
/// `TextureLibrary.material("nom")` n'est **jamais** cité ici, pour que ce fichier
/// (et SectionPhare.swift) compilent même si TextureLibrary.swift n'est pas dans la cible.
/// Si PhareTextureHook.swift est aussi compilé, il branche le fournisseur au chargement
/// (symbole C `phare_bind_texture_library`, voir README).
enum PhareMats {
    /// Si non nil, on l'essaie d'abord. Nil ou échec → repli procédural (pierre, métal, verre, bois).
    nonisolated(unsafe) static var provider: ((String, MTLDevice) -> PhareMatTex?)?
    nonisolated(unsafe) static var sampler: MTLSamplerState?
    nonisolated(unsafe) private static var cache: [String: PhareMatTex] = [:]
    nonisolated(unsafe) private static var flatN: MTLTexture?
    nonisolated(unsafe) private static var flatR: MTLTexture?
    nonisolated(unsafe) private static var flatAO: MTLTexture?

    static func configure(device: MTLDevice) {
        if sampler != nil { return }
        let sd = MTLSamplerDescriptor()
        sd.minFilter = .linear; sd.magFilter = .linear; sd.mipFilter = .linear
        sd.sAddressMode = .repeat; sd.tAddressMode = .repeat; sd.maxAnisotropy = 8
        sampler = device.makeSamplerState(descriptor: sd)
        flatN = solid(device, 0xFFFF8080)   // normale plate (BGRA : 128,128,255)
        flatR = solid(device, 0xFFB0B0B0)
        flatAO = solid(device, 0xFFFFFFFF)
        bindLibrary(device)
    }

    /// Branche TextureLibrary si le hook a été compilé (dlsym), sinon no-op.
    static func bindLibrary(_ device: MTLDevice) {
        #if os(macOS)
        let RTLD_DEFAULT = UnsafeMutableRawPointer(bitPattern: -2)
        guard let sym = dlsym(RTLD_DEFAULT, "phare_bind_texture_library") else { return }
        typealias Fn = @convention(c) (UnsafeMutableRawPointer) -> Void
        let fn = unsafeBitCast(sym, to: Fn.self)
        fn(Unmanaged.passUnretained(device as AnyObject).toOpaque())
        #endif
    }

    static func material(_ name: String, device: MTLDevice) -> PhareMatTex {
        configure(device: device)
        if let m = cache[name] { return m }
        var m: PhareMatTex
        if let p = provider, let got = p(name, device) {
            m = got
        } else {
            m = procedural(name, device)
        }
        cache[name] = m
        return m
    }

    static func normalOrFlat(_ m: PhareMatTex) -> MTLTexture { m.normal ?? flatN! }
    static func roughOrFlat(_ m: PhareMatTex) -> MTLTexture { m.rough ?? flatR! }
    static func aoOrFlat(_ m: PhareMatTex) -> MTLTexture { m.ao ?? flatAO! }

    // MARK: repli procédural (128², unique par nom)

    private static func procedural(_ name: String, _ dev: MTLDevice) -> PhareMatTex {
        let n = name.lowercased()
        let albedo: MTLTexture
        if n.contains("verre") || n.contains("lanterne") || n.contains("glass") {
            albedo = generate(dev, seed: 11) { x, y, s, hash in
                let vx = Float(x) / Float(s) - 0.5, vy = Float(y) / Float(s) - 0.5
                let r = sqrt(vx * vx + vy * vy)
                let high = max(0, 1 - abs(vx * 0.7 + vy * 0.4) * 3) * 0.45
                let base: Float = 0.18 + 0.10 * hash(x, y)
                let w = min(1, base + high + (r < 0.05 ? 0.25 : 0))
                return rgb(0.55 * w + 0.12, 0.40 * w + 0.08, 0.18 * w + 0.05)
            }
        } else if n.contains("metal") || n.contains("toit") || n.contains("tole") || n.contains("fer") {
            albedo = generate(dev, seed: 23) { x, y, s, hash in
                let grain = hash(x, y / 3)
                let rust = hash(x / 5, y / 2) * 0.15
                let v = 0.28 + 0.22 * grain
                return rgb(v + rust * 0.4, v * 0.85 + rust * 0.15, v * 0.70)
            }
        } else if n.contains("porte") || n.contains("bois") || n.contains("wood") {
            albedo = generate(dev, seed: 37) { x, y, s, hash in
                let fy = Float(y) / Float(s)
                let vein = 0.5 + 0.5 * sin(fy * 28 + hash(x, 0) * 2)
                let nse = hash(x, y)
                let r = 0.28 + 0.18 * vein + 0.05 * nse
                let g = 0.16 + 0.10 * vein + 0.03 * nse
                return rgb(r, g, 0.08 + 0.04 * vein)
            }
        } else if n.contains("bande") || n.contains("brique") || n.contains("brick") {
            albedo = generate(dev, seed: 41) { x, y, s, hash in
                let bx = x / 16, by = y / 8
                let mortar = ((x % 16) == 0) || ((y % 8) == 0)
                if mortar { return rgb(0.45, 0.36, 0.30) }
                let nse = hash(bx, by) * 0.12
                return rgb(0.62 + nse, 0.16 + nse * 0.4, 0.12 + nse * 0.2)
            }
        } else {
            /* pierre / socle / défaut : granit clair un peu usé */
            albedo = generate(dev, seed: 7) { x, y, s, hash in
                let nse = 0.55 * hash(x, y) + 0.25 * hash(x / 3, y / 3) + 0.20 * hash(x / 8, y / 8)
                let crack = (hash(x / 2, y) > 0.97 && hash(x, y / 2) > 0.5) ? 0.15 : 0
                let v = 0.62 + 0.28 * nse - crack
                return rgb(v, v * 0.98, v * 0.94)
            }
        }
        return PhareMatTex(name: name, albedo: albedo, normal: nil, rough: nil, ao: nil, isFallback: true)
    }

    private static func rgb(_ r: Float, _ g: Float, _ b: Float) -> (UInt8, UInt8, UInt8, UInt8) {
        func u(_ v: Float) -> UInt8 { UInt8(max(0, min(255, v * 255))) }
        return (u(b), u(g), u(r), 255) /* BGRA */
    }

    private static func generate(_ dev: MTLDevice, seed: UInt32,
                                 px: (Int, Int, Int, (Int, Int) -> Float) -> (UInt8, UInt8, UInt8, UInt8)) -> MTLTexture {
        let s = 128
        func hash(_ x: Int, _ y: Int) -> Float {
            var n = UInt32(bitPattern: Int32(x) &* 374761393) &+ UInt32(bitPattern: Int32(y) &* 668265263) &+ seed &* 2246822519
            n = (n ^ (n >> 13)) &* 1274126177
            n ^= n >> 16
            return Float(n & 0x00FF_FFFF) / Float(0x00FF_FFFF)
        }
        var bytes = [UInt8](repeating: 0, count: s * s * 4)
        for y in 0..<s {
            for x in 0..<s {
                let c = px(x, y, s, hash)
                let i = (y * s + x) * 4
                bytes[i] = c.0; bytes[i + 1] = c.1; bytes[i + 2] = c.2; bytes[i + 3] = c.3
            }
        }
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: s, height: s, mipmapped: true)
        d.usage = [.shaderRead]
        d.storageMode = .shared
        let t = dev.makeTexture(descriptor: d)!
        t.replace(region: MTLRegionMake2D(0, 0, s, s), mipmapLevel: 0, withBytes: bytes, bytesPerRow: s * 4)
        return t
    }

    private static func solid(_ dev: MTLDevice, _ argb: UInt32) -> MTLTexture {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: 4, height: 4, mipmapped: false)
        let t = dev.makeTexture(descriptor: d)!
        var px = [UInt32](repeating: argb, count: 16)
        t.replace(region: MTLRegionMake2D(0, 0, 4, 4), mipmapLevel: 0, withBytes: &px, bytesPerRow: 16)
        return t
    }
}

// MARK: - Passe opaque texturée de la tour

/// Sommet de cube UV (32 octets) : position, normale, uv.
struct PhareTexVert {
    var px, py, pz, nx, ny, nz, u, v: Float
    init(_ p: SIMD3<Float>, _ n: SIMD3<Float>, _ uv: SIMD2<Float>) {
        px = p.x; py = p.y; pz = p.z; nx = n.x; ny = n.y; nz = n.z; u = uv.x; v = uv.y
    }
}

enum PhareTower {
    private struct Part {
        var mat: String
        var inst: GPUInstance
    }

    nonisolated(unsafe) private static var pipe: MTLRenderPipelineState?
    nonisolated(unsafe) private static var cube: MTLBuffer?
    nonisolated(unsafe) private static var cubeCount = 0
    nonisolated(unsafe) private static var ibuf: [MTLBuffer] = []
    nonisolated(unsafe) private static var irot = 0
    nonisolated(unsafe) private static var parts: [Part] = []
    nonisolated(unsafe) private static var mats: [String: PhareMatTex] = [:]
    nonisolated(unsafe) static var ready = false

    static func setup(_ k: SectionKit) -> Bool {
        PhareMats.configure(device: k.device)
        let names = ["phare_pierre", "phare_bande", "phare_lanterne", "phare_metal", "phare_toit", "phare_porte"]
        for n in names { mats[n] = PhareMats.material(n, device: k.device) }

        let verts = makeCube()
        cubeCount = verts.count
        let vb = verts.count * MemoryLayout<PhareTexVert>.stride
        guard MemoryLayout<PhareTexVert>.stride == 32,
              let cbuf = k.device.makeBuffer(length: vb, options: .storageModeShared) else { return false }
        verts.withUnsafeBytes { raw in
            if let b = raw.baseAddress { cbuf.contents().copyMemory(from: b, byteCount: vb) }
        }
        cube = cbuf
        ibuf = (0..<3).compactMap { _ in
            k.device.makeBuffer(length: MemoryLayout<GPUInstance>.stride * 16, options: .storageModeShared)
        }
        if ibuf.count < 3 { return false }

        let lib: MTLLibrary
        do {
            lib = try k.device.makeLibrary(source: phareTexShaderSrc, options: MTLCompileOptions())
        } catch {
            fputs("Section 06-phare : nuanceur texturé refusé : \(error)\n", stderr)
            return false
        }
        guard let vs = lib.makeFunction(name: "phareTexVS"),
              let ps = lib.makeFunction(name: "phareTexPS") else { return false }

        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3; vd.attributes[0].offset = 0;  vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3; vd.attributes[1].offset = 12; vd.attributes[1].bufferIndex = 0
        vd.attributes[2].format = .float2; vd.attributes[2].offset = 24; vd.attributes[2].bufferIndex = 0
        vd.layouts[0].stride = 32

        let d = MTLRenderPipelineDescriptor()
        d.vertexFunction = vs
        d.fragmentFunction = ps
        d.vertexDescriptor = vd
        d.label = "PhareTour"
        d.colorAttachments[0].pixelFormat = k.colorFormat
        d.depthAttachmentPixelFormat = k.depthFormat
        d.colorAttachments[0].isBlendingEnabled = false
        do {
            pipe = try k.device.makeRenderPipelineState(descriptor: d)
        } catch {
            fputs("Section 06-phare : pipeline texturé : \(error)\n", stderr)
            return false
        }
        ready = true
        return true
    }

    static func beginFrame() { parts = [] }

    static func append(_ c: SectionContext, x: Float, z: Float, height: Float, band: SIMD3<Float>) {
        let h = height
        let white = SIMD3<Float>(1, 1, 1)
        func add(_ name: String, _ m: float4x4, _ col: SIMD3<Float>, glow: Float = 0, uv: SIMD2<Float>) {
            var inst = c.inst(m, col, 1, glow: glow)
            inst.extra.y = uv.x
            inst.extra.z = uv.y
            parts.append(Part(mat: name, inst: inst))
        }
        add("phare_pierre",  c.trs(x, 0, z, 1.0, h * 0.35, 1.0), white, glow: 0.04, uv: SIMD2(1.2, max(1.2, h * 0.35)))
        add("phare_bande",   c.trs(x, h * 0.35, z, 0.85, h * 0.2, 0.85), band, glow: 0.05, uv: SIMD2(1.0, max(0.8, h * 0.2)))
        add("phare_pierre",  c.trs(x, h * 0.55, z, 0.75, h * 0.25, 0.75), white, glow: 0.04, uv: SIMD2(1.0, max(1.0, h * 0.25)))
        add("phare_lanterne", c.trs(x, h * 0.8, z, 0.7, 0.55, 0.7), SIMD3<Float>(1, 0.9, 0.5), glow: 1.4, uv: SIMD2(1.0, 1.0))
        add("phare_toit",    c.trs(x, h * 0.8 + 0.55, z, 0.9, 0.2, 0.9), band, glow: 0.08, uv: SIMD2(1.2, 0.6))
        add("phare_metal",   c.trs(x, h * 0.8 - 0.06, z, 1.05, 0.07, 1.05), SIMD3<Float>(0.85, 0.82, 0.78), uv: SIMD2(1.4, 0.4))
        add("phare_porte",   c.trs(x, 0, z + 0.52, 0.22, 0.55, 0.06), SIMD3<Float>(1, 1, 1), uv: SIMD2(0.6, 1.0))
    }

    static func draw(_ enc: MTLRenderCommandEncoder, _ c: SectionContext) {
        guard ready, let pipe, let cube, !parts.isEmpty, !ibuf.isEmpty else { return }
        var ordered = parts
        if c.arenaOffsetX != 0 || c.arenaAlpha < 1 {
            for i in 0..<ordered.count {
                ordered[i].inst.model.columns.3.x += c.arenaOffsetX
                ordered[i].inst.color.w *= c.arenaAlpha
            }
        }
        /* Grouper par matériau : au plus 6 appels de dessin, 7 cubes. */
        var groups: [(String, [GPUInstance])] = []
        var index: [String: Int] = [:]
        for p in ordered {
            if let i = index[p.mat] {
                groups[i].1.append(p.inst)
            } else {
                index[p.mat] = groups.count
                groups.append((p.mat, [p.inst]))
            }
        }
        enc.setRenderPipelineState(pipe)
        enc.setCullMode(.back)
        enc.setVertexBuffer(cube, offset: 0, index: 0)
        enc.setVertexBuffer(c.uniforms, offset: 0, index: 2)
        enc.setFragmentBuffer(c.uniforms, offset: 0, index: 2)
        if let s = PhareMats.sampler { enc.setFragmentSamplerState(s, index: 0) }

        let buf = ibuf[irot % ibuf.count]
        irot += 1
        var cursor = 0
        let stride = MemoryLayout<GPUInstance>.stride
        for (name, list) in groups {
            guard let mat = mats[name], cursor + list.count <= 16 else { continue }
            list.withUnsafeBytes { raw in
                if let b = raw.baseAddress {
                    buf.contents().advanced(by: cursor * stride).copyMemory(from: b, byteCount: list.count * stride)
                }
            }
            enc.setVertexBuffer(buf, offset: cursor * stride, index: 1)
            enc.setFragmentTexture(mat.albedo, index: 0)
            enc.setFragmentTexture(PhareMats.normalOrFlat(mat), index: 1)
            enc.setFragmentTexture(PhareMats.roughOrFlat(mat), index: 2)
            enc.setFragmentTexture(PhareMats.aoOrFlat(mat), index: 3)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: cubeCount, instanceCount: list.count)
            cursor += list.count
        }
    }

    /// Cube unité (côté 1, centre à l'origine), UV 0…1 par face.
    private static func makeCube() -> [PhareTexVert] {
        var v: [PhareTexVert] = []
        func face(_ n: SIMD3<Float>, _ a: SIMD3<Float>, _ b: SIMD3<Float>, _ c: SIMD3<Float>, _ d: SIMD3<Float>) {
            let uv = [SIMD2<Float>(0, 1), SIMD2<Float>(1, 1), SIMD2<Float>(1, 0), SIMD2<Float>(0, 0)]
            let p = [a, b, c, d]
            let idx = [0, 1, 2, 0, 2, 3]
            for i in idx { v.append(PhareTexVert(p[i], n, uv[i])) }
        }
        let h: Float = 0.5
        face(SIMD3(0, 0, 1),  SIMD3(-h, -h, h), SIMD3(h, -h, h), SIMD3(h, h, h), SIMD3(-h, h, h))
        face(SIMD3(0, 0, -1), SIMD3(h, -h, -h), SIMD3(-h, -h, -h), SIMD3(-h, h, -h), SIMD3(h, h, -h))
        face(SIMD3(1, 0, 0),  SIMD3(h, -h, h), SIMD3(h, -h, -h), SIMD3(h, h, -h), SIMD3(h, h, h))
        face(SIMD3(-1, 0, 0), SIMD3(-h, -h, -h), SIMD3(-h, -h, h), SIMD3(-h, h, h), SIMD3(-h, h, -h))
        face(SIMD3(0, 1, 0),  SIMD3(-h, h, h), SIMD3(h, h, h), SIMD3(h, h, -h), SIMD3(-h, h, -h))
        face(SIMD3(0, -1, 0), SIMD3(-h, -h, -h), SIMD3(h, -h, -h), SIMD3(h, -h, h), SIMD3(-h, -h, h))
        return v
    }
}

private let phareTexShaderSrc = """
#include <metal_stdlib>
using namespace metal;
struct Uniforms {
    float4x4 viewProj;
    float4 camera;
    float4 light;
    float4 params;
    float4 lightColor;
    float4 fog;
    float4 bgTop;
    float4 bgBottom;
    float4 accent;
    float4 accent2;
    float4 screen;
};
struct Instance {
    float4x4 model;
    float4 color;
    float4 extra;      // x lueur, y échelle U, z échelle V
};
struct VIn {
    float3 pos [[attribute(0)]];
    float3 nrm [[attribute(1)]];
    float2 uv  [[attribute(2)]];
};
struct VOut {
    float4 pos [[position]];
    float3 world;
    float3 nrm;
    float4 color;
    float2 uv;
    float glow;
};
vertex VOut phareTexVS(VIn in [[stage_in]],
                       constant Instance *inst [[buffer(1)]],
                       constant Uniforms &u [[buffer(2)]],
                       uint iid [[instance_id]]) {
    Instance it = inst[iid];
    float4 wp = it.model * float4(in.pos, 1.0);
    VOut o;
    o.pos = u.viewProj * wp;
    o.world = wp.xyz;
    o.nrm = normalize((it.model * float4(in.nrm, 0.0)).xyz);
    o.color = it.color;
    float su = max(it.extra.y, 0.25);
    float sv = max(it.extra.z, 0.25);
    o.uv = in.uv * float2(su, sv);
    o.glow = it.extra.x;
    return o;
}
fragment float4 phareTexPS(VOut i [[stage_in]],
                           constant Uniforms &u [[buffer(2)]],
                           texture2d<float> albedo [[texture(0)]],
                           texture2d<float> normalMap [[texture(1)]],
                           texture2d<float> roughMap [[texture(2)]],
                           texture2d<float> aoMap [[texture(3)]],
                           sampler smp [[sampler(0)]]) {
    float3 alb = albedo.sample(smp, i.uv).rgb * i.color.rgb;
    float ao = aoMap.sample(smp, i.uv).r;
    float rough = roughMap.sample(smp, i.uv).r;
    float3 n = normalize(i.nrm);
    /* Carte normale : on n'en fait qu'un léger pliage si elle n'est pas plate. */
    float3 nt = normalMap.sample(smp, i.uv).xyz * 2.0 - 1.0;
    n = normalize(n + float3(nt.x, 0.0, nt.y) * 0.35);
    float3 v = normalize(u.camera.xyz - i.world);
    float3 l = normalize(u.light.xyz);
    float ndl = saturate(dot(n, l));
    float3 h = normalize(l + v);
    float spec = pow(saturate(dot(n, h)), mix(32.0, 8.0, rough)) * (1.0 - 0.7 * rough);
    float3 lit = alb * (u.params.x * ao + ndl * u.lightColor.rgb * ao) + spec * u.lightColor.rgb * 0.25;
    lit += alb * i.glow * 0.35;
    float a = i.color.a;
    /* Brouillard de scène, comme le reste du décor. */
    float dist = length(u.camera.xyz - i.world);
    float fogA = saturate(1.0 - exp(-u.fog.w * dist));
    lit = mix(lit, u.fog.rgb, fogA);
    return float4(lit * a, a);
}
"""
