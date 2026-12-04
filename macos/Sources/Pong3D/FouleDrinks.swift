import CPong3D
import Foundation
import Metal
import MetalKit
import simd

/// Étiquette unique des bouteilles et berlingots.
/// `useBrandMark = 1` charge le look de marque (mot et éclair).
/// `useBrandMark = 0` charge l'étiquette générique « boisson sportive ».
/// Avant une build Steam, passer à 0 : le nom de marque est déposé.
enum FouleDrinkLabel {
    static let useBrandMark = 0
    static var fileName: String { useBrandMark != 0 ? "label-gatorade.png" : "label-sport.png" }
    static var band: SIMD3<Float> {
        useBrandMark != 0 ? SIMD3(0.93, 0.36, 0.05) : SIMD3(0.07, 0.18, 0.34)
    }
}

struct FouleDrinkPart {
    var x, y, z: Float
    var sx, sy, sz: Float
    var rx: Float
    var rgb: SIMD3<Float>
    var alpha: Float
    var glow: Float
    var trans: Bool
    var label: Bool
}

/// Bouteilles, gobelets, berlingots et glacières. Les positions au repos viennent
/// de `pg_crowd_drink_rest` (siège, plancher, garde-corps). Le verre tenu est
/// recollé sur la main par l'appelant.
enum FouleDrinks {
    static func liquid(_ id: Int) -> (rgb: SIMD3<Float>, alpha: Float) {
        switch id {
        case Int(PG_LIQ_G_ORANGE): return (SIMD3(1.15, 0.42, 0.04), 0.78)
        case Int(PG_LIQ_G_LEMON): return (SIMD3(0.70, 1.14, 0.16), 0.74)
        case Int(PG_LIQ_G_PUNCH): return (SIMD3(0.06, 0.30, 1.20), 0.76)
        case Int(PG_LIQ_J_ORANGE): return (SIMD3(1.12, 0.50, 0.05), 0.62)
        case Int(PG_LIQ_J_APPLE): return (SIMD3(1.06, 0.84, 0.34), 0.55)
        default: return (SIMD3(0.52, 0.05, 0.82), 0.72)
        }
    }

    static func parts(kind: Int, brand: Int, liquid: Int,
                      cx: Float, cy: Float, cz: Float,
                      height: Float, tilt: Float, lod: Int,
                      emit: (FouleDrinkPart) -> Void) {
        if kind == Int(PG_DRINK_NONE) || lod >= 4 || height < 0.01 { return }
        let full = lod == 0
        let juice = brand == Int(PG_DRINK_JUICE)
        let liq = FouleDrinks.liquid(liquid)
        let h = height
        let bottom = -h * 0.5
        func put(_ oy: Float, _ oz: Float, _ sx: Float, _ sy: Float, _ sz: Float,
                 _ rgb: SIMD3<Float>, _ alpha: Float, _ glow: Float, _ trans: Bool, _ label: Bool = false) {
            let c = cos(tilt), s = sin(tilt)
            let py = cy + c * oy - s * oz
            let pz = cz + s * oy + c * oz
            emit(FouleDrinkPart(x: cx, y: py, z: pz, sx: sx, sy: sy, sz: sz, rx: tilt,
                                rgb: rgb, alpha: alpha, glow: glow, trans: trans, label: label))
        }
        let plastic = SIMD3<Float>(0.94, 0.97, 0.99)
        if kind == Int(PG_DRINK_CUP) {
            let wall = juice ? plastic : SIMD3<Float>(0.98, 0.40, 0.05)
            let wallA: Float = juice ? 0.20 : 0.84
            put(bottom + 0.040, 0, 0.062, 0.070, 0.062, liq.rgb, liq.alpha, 0.22, true)
            put(bottom + h * 0.46, 0, 0.074, h * 0.92, 0.074, wall, wallA, juice ? 0.08 : 0.12, true)
            if full {
                put(bottom + h - 0.008, 0, 0.080, 0.012, 0.080, SIMD3(0.96, 0.96, 0.94), 0.95, 0.05, false)
                if !juice {
                    put(bottom + h * 0.55, 0.036, 0.050, 0.036, 0.008, FouleDrinkLabel.band, 1, 0, false)
                    put(bottom + h * 0.55, 0.042, 0.050, 0.036, 0.004, SIMD3(1, 1, 1), 1, 0, false, true)
                }
            }
            return
        }
        if kind == Int(PG_DRINK_CARTON) {
            put(bottom + 0.070, 0, 0.064, 0.128, 0.046, SIMD3(0.97, 0.94, 0.88), 1, 0, false)
            put(bottom + 0.055, 0.020, 0.040, 0.070, 0.008, liq.rgb, liq.alpha, 0.20, true)
            put(bottom + h - 0.016, 0, 0.058, 0.028, 0.040, SIMD3(0.96, 0.93, 0.86), 1, 0, false)
            put(bottom + h - 0.004, 0, 0.022, 0.010, 0.022, SIMD3(0.82, 0.84, 0.86), 1, 0.04, false)
            if full {
                put(bottom + 0.078, 0.022, 0.052, 0.062, 0.008, FouleDrinkLabel.band, 1, 0, false)
                put(bottom + 0.078, 0.028, 0.052, 0.062, 0.004, SIMD3(1, 1, 1), 1, 0, false, true)
            }
            return
        }
        /* Bouteille : corps translucide, liquide, goulot, bouchon. */
        put(bottom + 0.058, 0, 0.046, 0.100, 0.046, liq.rgb, liq.alpha, 0.24, true)
        put(bottom + 0.072, 0, 0.060, 0.142, 0.060, plastic, juice ? 0.20 : 0.24, 0.10, true)
        if full {
            put(bottom + 0.142 + 0.016, 0, 0.030, 0.032, 0.030, plastic, juice ? 0.22 : 0.26, 0.08, true)
            put(bottom + h - 0.012, 0, 0.034, 0.022, 0.034, SIMD3(0.96, 0.97, 0.95), 1, 0.06, false)
            put(bottom + h - 0.020, 0, 0.036, 0.006, 0.036, SIMD3(0.13, 0.50, 0.22), 1, 0.04, false)
            put(bottom + 0.070, 0.030, 0.048, 0.064, 0.008, FouleDrinkLabel.band, 1, 0, false)
            put(bottom + 0.070, 0.036, 0.048, 0.064, 0.004, SIMD3(1, 1, 1), 1, 0, false, true)
        } else {
            put(bottom + h - 0.014, 0, 0.034, 0.024, 0.034, SIMD3(0.96, 0.97, 0.95), 1, 0.05, false)
        }
    }

    static func cooler(floorX: Float, floorY: Float, floorZ: Float, emit: (FouleDrinkPart) -> Void) {
        let h: Float = 0.36
        let y = floorY + h * 0.5
        func put(_ oy: Float, _ oz: Float, _ sx: Float, _ sy: Float, _ sz: Float,
                 _ rgb: SIMD3<Float>, _ alpha: Float, _ label: Bool = false) {
            emit(FouleDrinkPart(x: floorX, y: y + oy, z: floorZ + oz, sx: sx, sy: sy, sz: sz, rx: 0,
                                rgb: rgb, alpha: alpha, glow: 0.06, trans: false, label: label))
        }
        put(-0.02, 0, 0.50, 0.30, 0.34, SIMD3(0.96, 0.38, 0.05), 1)
        put(0.155, 0, 0.48, 0.045, 0.32, SIMD3(0.96, 0.97, 0.95), 1)
        put(0.02, 0, 0.46, 0.06, 0.345, SIMD3(0.12, 0.46, 0.20), 1)
        put(0.0, 0.170, 0.24, 0.11, 0.010, FouleDrinkLabel.band, 1)
        put(0.0, 0.178, 0.22, 0.10, 0.004, SIMD3(1, 1, 1), 1, true)
        put(0.19, 0, 0.16, 0.025, 0.025, SIMD3(0.90, 0.91, 0.92), 1)
    }
}

/// Passe instanciée de l'étiquette. Une texture, choisie par `FouleDrinkLabel.useBrandMark`.
final class FouleDrinkLabels {
    private var pipeline: MTLRenderPipelineState?
    private var cube: MTLBuffer?
    private var cubeCount = 0
    private var texture: MTLTexture?
    private var bufs: [MTLBuffer] = []
    private let cap = 256

    func setup(_ k: SectionKit) {
        cube = k.cube
        cubeCount = k.cubeCount
        let len = cap * MemoryLayout<GPUInstance>.stride
        for _ in 0..<3 {
            if let b = k.device.makeBuffer(length: len, options: .storageModeShared) { bufs.append(b) }
        }
        texture = load(k.device)
        guard texture != nil, bufs.count == 3 else { pipeline = nil; return }
        do {
            pipeline = try makePipeline(k.device, color: k.colorFormat, depth: k.depthFormat, samples: k.sampleCount)
        } catch {
            pipeline = nil
        }
    }

    func draw(_ enc: MTLRenderCommandEncoder, _ c: SectionContext, _ items: [GPUInstance]) {
        guard let pipeline, let cube, let texture, !items.isEmpty, !bufs.isEmpty else { return }
        let n = min(items.count, cap)
        let buf = bufs[c.frameSlot % bufs.count]
        items.withUnsafeBytes { raw in
            if let p = raw.baseAddress {
                buf.contents().copyMemory(from: p, byteCount: n * MemoryLayout<GPUInstance>.stride)
            }
        }
        enc.setRenderPipelineState(pipeline)
        enc.setVertexBuffer(cube, offset: 0, index: 0)
        enc.setVertexBuffer(c.uniforms, offset: 0, index: 1)
        enc.setVertexBuffer(buf, offset: 0, index: 2)
        enc.setFragmentTexture(texture, index: 0)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: cubeCount, instanceCount: n)
    }

    private func load(_ device: MTLDevice) -> MTLTexture? {
        let loader = MTKTextureLoader(device: device)
        let opts: [MTKTextureLoader.Option: Any] = [
            .SRGB: true, .generateMipmaps: true, .allocateMipmaps: true
        ]
        for dir in AppPaths.assetDirs("drinks") {
            let path = dir + "/" + FouleDrinkLabel.fileName
            if FileManager.default.fileExists(atPath: path) {
                return try? loader.newTexture(URL: URL(fileURLWithPath: path), options: opts)
            }
        }
        return nil
    }

    private func makePipeline(_ device: MTLDevice, color: MTLPixelFormat, depth: MTLPixelFormat, samples: Int) throws -> MTLRenderPipelineState {
        let src = """
        #include <metal_stdlib>
        using namespace metal;
        struct U { float4x4 viewProj; };
        struct Inst { float4x4 model; float4 color; float4 extra; };
        struct VIn { float3 pos [[attribute(0)]]; float3 nrm [[attribute(1)]]; };
        struct VOut { float4 pos [[position]]; float3 lpos; float3 lnrm; float4 color; };
        vertex VOut drinkLabelVS(VIn in [[stage_in]], constant U &u [[buffer(1)]],
                                 const device Inst *inst [[buffer(2)]], uint iid [[instance_id]]) {
            Inst it = inst[iid];
            VOut o;
            o.pos = u.viewProj * (it.model * float4(in.pos, 1.0));
            o.lpos = in.pos;
            o.lnrm = in.nrm;
            o.color = it.color;
            return o;
        }
        fragment float4 drinkLabelPS(VOut in [[stage_in]], texture2d<float> tex [[texture(0)]]) {
            if (in.lnrm.z < 0.5) discard_fragment();
            constexpr sampler s(filter::linear, mip_filter::linear, address::clamp_to_edge);
            float2 uv = float2(in.lpos.x + 0.5, 0.5 - in.lpos.y);
            float4 t = tex.sample(s, uv);
            return float4(t.rgb * in.color.rgb, in.color.a);
        }
        """
        let lib = try device.makeLibrary(source: src, options: nil)
        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3
        vd.attributes[0].offset = 0
        vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3
        vd.attributes[1].offset = 12
        vd.attributes[1].bufferIndex = 0
        vd.layouts[0].stride = 24
        let d = MTLRenderPipelineDescriptor()
        d.vertexFunction = lib.makeFunction(name: "drinkLabelVS")
        d.fragmentFunction = lib.makeFunction(name: "drinkLabelPS")
        d.vertexDescriptor = vd
        d.colorAttachments[0].pixelFormat = color
        d.depthAttachmentPixelFormat = depth
        d.rasterSampleCount = samples
        return try device.makeRenderPipelineState(descriptor: d)
    }
}
