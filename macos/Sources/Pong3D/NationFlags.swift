import CPong3D
import Foundation
import Metal
import simd

/// Drapeaux des 109 nations : atlas RGBA du cœur (`pg_flag_*`), posé sur les bandes
/// et sur les drapeaux de la foule. Le reste du rendu n'est pas modifié.
enum NationFlags {
    nonisolated(unsafe) private static var pipeline: MTLRenderPipelineState?
    nonisolated(unsafe) private static var texture: MTLTexture?
    nonisolated(unsafe) private static var sampler: MTLSamplerState?
    nonisolated(unsafe) private static var ring: [MTLBuffer] = []
    nonisolated(unsafe) private static var instanceCap = 0
    nonisolated(unsafe) private static var lastSlot = -1
    nonisolated(unsafe) private static var slotUsed = 0
    nonisolated(unsafe) static private(set) var isReady = false

    private static let shader = """
    #include <metal_stdlib>
    using namespace metal;

    struct FlagUniforms {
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
        float4x4 invViewProj;
        float4 cc0;
    };
    struct FlagIn {
        float3 pos [[attribute(0)]];
        float3 nrm [[attribute(1)]];
    };
    struct FlagInst {
        float4x4 model;
        float4 color;
        float4 extra;
    };
    struct FlagOut {
        float4 pos [[position]];
        float3 world;
        float2 uv;
        float4 color;
    };

    vertex FlagOut flagVS(FlagIn in [[stage_in]],
                          constant FlagUniforms &u [[buffer(1)]],
                          const device FlagInst *inst [[buffer(2)]],
                          uint iid [[instance_id]]) {
        FlagInst it = inst[iid];
        FlagOut o;
        float4 w = it.model * float4(in.pos, 1.0);
        o.pos = u.viewProj * w;
        o.world = w.xyz;
        float sx = length(it.model[0].xyz);
        float sz = length(it.model[2].xyz);
        float along = (sx >= sz) ? (in.pos.x + 0.5) : (in.pos.z + 0.5);
        float up = in.pos.y + 0.5;
        o.uv = float2(mix(it.extra.x, it.extra.z, along), mix(it.extra.w, it.extra.y, up));
        o.color = it.color;
        return o;
    }

    fragment float4 flagPS(FlagOut i [[stage_in]],
                           constant FlagUniforms &u [[buffer(1)]],
                           texture2d<float> atlas [[texture(0)]],
                           sampler smp [[sampler(0)]]) {
        float4 tex = atlas.sample(smp, i.uv);
        if (tex.a < 0.02) discard_fragment();
        float dist = length(u.camera.xyz - i.world);
        float f = saturate(1.0 - exp(-u.fog.w * max(dist - 6.0, 0.0)));
        float3 col = mix(tex.rgb, u.fog.rgb, f);
        return float4(col, tex.a * i.color.a);
    }
    """

    @discardableResult
    static func prepare(_ k: SectionKit) -> Bool {
        if isReady { return true }
        var aw: Int32 = 0, ah: Int32 = 0
        var ptr: UnsafePointer<UInt8>?
        let ok = pg_flag_atlas(&aw, &ah, &ptr)
        guard ok == 1, aw > 0, ah > 0, let ptr else {
            fputs("Drapeaux : atlas illisible\n", stderr)
            return false
        }
        let desc = MTLTextureDescriptor.texture2DDescriptor(
            pixelFormat: .rgba8Unorm, width: Int(aw), height: Int(ah), mipmapped: true)
        desc.usage = [.shaderRead]
        desc.storageMode = .shared
        guard let tex = k.device.makeTexture(descriptor: desc) else { return false }
        tex.label = "drapeaux-nations"
        tex.replace(region: MTLRegionMake2D(0, 0, Int(aw), Int(ah)), mipmapLevel: 0,
                    withBytes: ptr, bytesPerRow: Int(aw) * 4)
        if let blit = k.queue.makeCommandBuffer(), let enc = blit.makeBlitCommandEncoder() {
            enc.generateMipmaps(for: tex)
            enc.endEncoding()
            blit.commit()
        }
        let lib: MTLLibrary
        do {
            lib = try k.device.makeLibrary(source: shader, options: MTLCompileOptions())
        } catch {
            fputs("Drapeaux : nuanceur \(error)\n", stderr)
            return false
        }
        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3
        vd.attributes[0].offset = 0
        vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3
        vd.attributes[1].offset = 12
        vd.attributes[1].bufferIndex = 0
        vd.layouts[0].stride = 24
        let pipeDesc = MTLRenderPipelineDescriptor()
        pipeDesc.vertexFunction = lib.makeFunction(name: "flagVS")
        pipeDesc.fragmentFunction = lib.makeFunction(name: "flagPS")
        pipeDesc.vertexDescriptor = vd
        pipeDesc.colorAttachments[0].pixelFormat = k.colorFormat
        pipeDesc.depthAttachmentPixelFormat = k.depthFormat
        pipeDesc.rasterSampleCount = k.sampleCount
        pipeDesc.colorAttachments[0].isBlendingEnabled = true
        pipeDesc.colorAttachments[0].sourceRGBBlendFactor = .sourceAlpha
        pipeDesc.colorAttachments[0].destinationRGBBlendFactor = .oneMinusSourceAlpha
        pipeDesc.colorAttachments[0].sourceAlphaBlendFactor = .one
        pipeDesc.colorAttachments[0].destinationAlphaBlendFactor = .oneMinusSourceAlpha
        let sd = MTLSamplerDescriptor()
        sd.minFilter = .linear
        sd.magFilter = .linear
        sd.mipFilter = .linear
        sd.sAddressMode = .clampToEdge
        sd.tAddressMode = .clampToEdge
        guard let pipe = try? k.device.makeRenderPipelineState(descriptor: pipeDesc),
              let samp = k.device.makeSamplerState(descriptor: sd)
        else { return false }
        pipeline = pipe
        texture = tex
        sampler = samp
        isReady = true
        fputs(String(format: "Drapeaux : %d nations, atlas %d×%d\n", Int(pg_flag_count()), Int(aw), Int(ah)), stderr)
        return true
    }

    static func draw(_ enc: MTLRenderCommandEncoder, _ quads: [GPUInstance],
                     _ cube: MTLBuffer, _ cubeCount: Int, _ uniforms: MTLBuffer) {
        guard isReady, !quads.isEmpty, let pipe = pipeline, let tex = texture, let samp = sampler,
              cubeCount > 0 else { return }
        let slot = FrameRing.slot % FrameRing.count
        if slot != lastSlot {
            lastSlot = slot
            slotUsed = 0
        }
        let need = slotUsed + quads.count
        if ring.count != FrameRing.count || instanceCap < need {
            let cap = max(need * 2, 1024)
            let bytes = cap * MemoryLayout<GPUInstance>.stride
            var next: [MTLBuffer] = []
            for i in 0..<FrameRing.count {
                guard let b = tex.device.makeBuffer(length: bytes, options: .storageModeShared) else { return }
                b.label = "drapeaux-instances#\(i)"
                next.append(b)
            }
            ring = next
            instanceCap = cap
            slotUsed = 0
        }
        let buf = ring[slot]
        let stride = MemoryLayout<GPUInstance>.stride
        let byteOffset = slotUsed * stride
        quads.withUnsafeBytes { raw in
            if let base = raw.baseAddress {
                buf.contents().advanced(by: byteOffset).copyMemory(from: base, byteCount: quads.count * stride)
            }
        }
        slotUsed += quads.count
        enc.setRenderPipelineState(pipe)
        enc.setCullMode(.none)
        enc.setVertexBuffer(cube, offset: 0, index: 0)
        enc.setVertexBuffer(uniforms, offset: 0, index: 1)
        enc.setVertexBuffer(buf, offset: byteOffset, index: 2)
        enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
        enc.setFragmentTexture(tex, index: 0)
        enc.setFragmentSamplerState(samp, index: 0)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: cubeCount, instanceCount: quads.count)
    }

    static func quad(noc: Int, model: float4x4, alpha: Float) -> GPUInstance? {
        guard noc >= 0, noc < Int(pg_flag_count()) else { return nil }
        var uv = [Float](repeating: 0, count: 4)
        let ok = uv.withUnsafeMutableBufferPointer { pg_flag_uv(Int32(noc), $0.baseAddress) }
        guard ok == 1 else { return nil }
        return GPUInstance(model: model,
                           color: SIMD4<Float>(1, 1, 1, alpha),
                           extra: SIMD4<Float>(uv[0], uv[1], uv[2], uv[3]))
    }
}
