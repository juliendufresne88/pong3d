import Foundation
import Metal
import simd

/// Spectaculaire « Hard as Fuck » uniquement : bloom HDR (seuil + 13 taps + chaîne
/// dual-Kawase), tone mapping ACES à teinte conservée avec marge EDR, étincelles,
/// scintillements et particules de titre. Léger et Moyen ne construisent pas cette classe.
///
/// Cibles et tampons alloués dans `arm` (changement de taille seulement). Aucune allocation
/// dans `step` / `encode`. `PONG3D_SPECTACLE=0` laisse le palier Hard tel qu'avant.
@MainActor
final class HardSpectacle {
    static let sparkCap = 768
    static let glintCap = 160
    static let titleCap = 128
    static let mips = 5
    /// Seuil du bright-pass : seuls les vrais éclats (> 1,35) fleurissent — jamais la table ni le public.
    static let threshold: Float = 1.35
    static let knee: Float = 0.20
    /// Intensité du bloom ajouté avant le tone mapping (doux, sans éblouissement).
    static let bloomGain: Float = 0.28
    static let contrast: Float = 1.03
    static let vibrance: Float = 0.14
    /// Plafond EDR doux : linéaire jusqu'à 0,80, épaule continue vers 1,35 max (confortable sur XDR).
    static let edrCeiling: Float = 1.35

    static var allowed: Bool {
        let e = ProcessInfo.processInfo.environment["PONG3D_SPECTACLE"]?.lowercased()
        return e != "0" && e != "off" && e != "false"
    }

    struct BloomPush {
        var texelX: Float
        var texelY: Float
        var threshold: Float
        var knee: Float
        var intensity: Float
        var contrast: Float
        var vibrance: Float
        var pad: Float
    }

    struct SparkGPU {
        var posLife: SIMD4<Float>
        var colorSize: SIMD4<Float>
    }

    struct DotGPU {
        var xyLifeSize: SIMD4<Float>
        var color: SIMD4<Float>
    }

    private struct P {
        var pos = SIMD3<Float>(repeating: 0)
        var vel = SIMD3<Float>(repeating: 0)
        var life: Float = 0
        var maxLife: Float = 1
        var color = SIMD3<Float>(repeating: 1)
        var size: Float = 0.08
    }

    private struct T {
        var pos = SIMD2<Float>(repeating: 0)
        var vel = SIMD2<Float>(repeating: 0)
        var life: Float = 0
        var maxLife: Float = 1
        var size: Float = 4
        var orbit: Float = -1
        var color = SIMD3<Float>(repeating: 1)
    }

    let device: MTLDevice
    let titleRing: RingBuffer
    private let sparkRing: RingBuffer
    private let dotRing: RingBuffer
    private let brightPipe: MTLRenderPipelineState
    private let downPipe: MTLRenderPipelineState
    private let upPipe: MTLRenderPipelineState
    private let gradePipe: MTLRenderPipelineState
    private let sparkPipe: MTLRenderPipelineState
    private let dotPipe: MTLRenderPipelineState
    private let depthOff: MTLDepthStencilState

    private var hdrResolved: MTLTexture?
    private var postDepth: MTLTexture?
    private var down: [MTLTexture] = []
    private var up: [MTLTexture] = []
    private var builtW = 0
    private var builtH = 0
    private var builtDiv = 0
    private(set) var ready = false

    private var sparks: [P]
    private var glints: [P]
    private var titles: [T]
    private var sparkUpload: [SparkGPU]
    private var dotUpload: [DotGPU]
    private var sparkCursor = 0
    private var rng: UInt32 = 0xC0FFEE01
    private var lamps = [SIMD3<Float>](repeating: .zero, count: 6)
    private var glintSeeded = false
    private var titleMode = 0
    private var anchor = SIMD2<Float>(repeating: 0)
    private var titleColor = SIMD3<Float>(1, 0.78, 0.35)
    private var didBurst = false
    private(set) var reveal: Float = 0

    /// Couleur vive selon la vitesse (0…30) et l'effet (0…9). `speed` et `spin` sont dans 0…1.
    static func ballLook(vel: SIMD3<Float>, spinX: Float, spinY: Float) -> (color: SIMD3<Float>, speed: Float, spin: Float) {
        let speed = min(simd_length(vel) / 30, 1)
        let spin = min((spinX * spinX + spinY * spinY).squareRoot() / 9, 1)
        let cool = SIMD3<Float>(0.12, 0.78, 1.0)
        let hot = SIMD3<Float>(1.0, 0.22, 0.05)
        let mag = SIMD3<Float>(0.95, 0.12, 1.0)
        var c = cool + (hot - cool) * speed
        c = c + (mag - c) * (spin * 0.75)
        let y = c.x * 0.2126 + c.y * 0.7152 + c.z * 0.0722
        c = SIMD3<Float>(repeating: y) + (c - SIMD3<Float>(repeating: y)) * 1.7
        c = simd_clamp(c, SIMD3<Float>(repeating: 0), SIMD3<Float>(repeating: 1.4))
        return (c, speed, spin)
    }

    init?(device: MTLDevice) {
        guard Self.allowed else { return nil }
        self.device = device
        guard let lib = try? device.makeLibrary(source: Self.shader, options: MTLCompileOptions()) else {
            fputs("Spectacle : compilation des nuanceurs refusée.\n", stderr)
            return nil
        }
        func full(_ frag: String, sample: Int, depth: Bool, blend: Bool) -> MTLRenderPipelineState? {
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = lib.makeFunction(name: "specVS")
            d.fragmentFunction = lib.makeFunction(name: frag)
            d.colorAttachments[0].pixelFormat = .rgba16Float
            if depth { d.depthAttachmentPixelFormat = .depth32Float }
            d.rasterSampleCount = sample
            if blend {
                d.colorAttachments[0].isBlendingEnabled = true
                d.colorAttachments[0].sourceRGBBlendFactor = .one
                d.colorAttachments[0].destinationRGBBlendFactor = .one
                d.colorAttachments[0].sourceAlphaBlendFactor = .zero
                d.colorAttachments[0].destinationAlphaBlendFactor = .one
            }
            return try? device.makeRenderPipelineState(descriptor: d)
        }
        func sparks(_ vs: String) -> MTLRenderPipelineState? {
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = lib.makeFunction(name: vs)
            d.fragmentFunction = lib.makeFunction(name: "sparkPS")
            d.colorAttachments[0].pixelFormat = .rgba16Float
            d.depthAttachmentPixelFormat = .depth32Float
            d.rasterSampleCount = RenderTarget.sampleCount
            d.colorAttachments[0].isBlendingEnabled = true
            d.colorAttachments[0].sourceRGBBlendFactor = .one
            d.colorAttachments[0].destinationRGBBlendFactor = .one
            d.colorAttachments[0].sourceAlphaBlendFactor = .zero
            d.colorAttachments[0].destinationAlphaBlendFactor = .one
            return try? device.makeRenderPipelineState(descriptor: d)
        }
        guard let brightPipe = full("brightPS", sample: 1, depth: false, blend: false),
              let downPipe = full("downPS", sample: 1, depth: false, blend: false),
              let upPipe = full("upPS", sample: 1, depth: false, blend: false),
              let gradePipe = full("gradePS", sample: 1, depth: true, blend: false),
              let sparkPipe = sparks("sparkVS"),
              let dotPipe = sparks("dotVS"),
              let titleRing = RingBuffer(device: device, length: 4096 * MemoryLayout<UIVert>.stride, label: "titreHDR"),
              let sparkRing = RingBuffer(device: device, length: (Self.sparkCap + Self.glintCap) * MemoryLayout<SparkGPU>.stride, label: "etincelles"),
              let dotRing = RingBuffer(device: device, length: Self.titleCap * MemoryLayout<DotGPU>.stride, label: "titrePoints")
        else {
            fputs("Spectacle : pipeline ou tampon refusé.\n", stderr)
            return nil
        }
        let off = MTLDepthStencilDescriptor()
        off.depthCompareFunction = .always
        off.isDepthWriteEnabled = false
        guard let depthOff = device.makeDepthStencilState(descriptor: off) else { return nil }
        self.brightPipe = brightPipe
        self.downPipe = downPipe
        self.upPipe = upPipe
        self.gradePipe = gradePipe
        self.sparkPipe = sparkPipe
        self.dotPipe = dotPipe
        self.depthOff = depthOff
        self.titleRing = titleRing
        self.sparkRing = sparkRing
        self.dotRing = dotRing
        self.sparks = Array(repeating: P(), count: Self.sparkCap)
        self.glints = Array(repeating: P(), count: Self.glintCap)
        self.titles = Array(repeating: T(), count: Self.titleCap)
        sparkUpload = Array(repeating: SparkGPU(posLife: .zero, colorSize: .zero), count: Self.sparkCap + Self.glintCap)
        dotUpload = Array(repeating: DotGPU(xyLifeSize: .zero, color: .zero), count: Self.titleCap)
        fputs(String(format: "Spectacle Hard as Fuck : bloom %d mips, 13 taps Karis + dual-Kawase, seuil %.2f, genou %.2f, gain %.2f, contraste %.2f, vibrance %.2f, EDR plafond %.2f, étincelles %d, scintilles %d, titre %d.\n",
                     Self.mips, Self.threshold, Self.knee, Self.bloomGain, Self.contrast, Self.vibrance,
                     Self.edrCeiling, Self.sparkCap, Self.glintCap, Self.titleCap), stderr)
    }

    /// Recrée les cibles si la taille change. Retourne faux si le GPU refuse une texture.
    func arm(width: Int, height: Int) -> Bool {
        guard width > 16, height > 16 else { ready = false; return false }
        let div = (width * height > 3456 * 2234) ? 4 : 2
        if ready, width == builtW, height == builtH, div == builtDiv { return true }
        guard let hdr = tex(width, height, "spectacleHDR"),
              let depth = depthTex(width, height) else { ready = false; return false }
        var downs: [MTLTexture] = []
        var ups: [MTLTexture] = []
        var w = max(1, width / div)
        var h = max(1, height / div)
        for i in 0..<Self.mips {
            guard let t = tex(w, h, "bloomDown\(i)") else { ready = false; return false }
            downs.append(t)
            if i < Self.mips - 1 {
                guard let u = tex(w, h, "bloomUp\(i)") else { ready = false; return false }
                ups.append(u)
            }
            w = max(1, w / 2)
            h = max(1, h / 2)
        }
        hdrResolved = hdr
        postDepth = depth
        down = downs
        up = ups
        builtW = width
        builtH = height
        builtDiv = div
        ready = true
        return true
    }

    /// La passe scène (MSAA) se résout dans la cible HDR, pas dans le drawable.
    func redirect(_ rpd: MTLRenderPassDescriptor) -> Bool {
        guard ready, let hdr = hdrResolved, let att = rpd.colorAttachments[0], let src = att.texture else { return false }
        guard src.width == hdr.width, src.height == hdr.height, src.pixelFormat == hdr.pixelFormat else { return false }
        if src.sampleCount > 1 {
            att.resolveTexture = hdr
            att.storeAction = .multisampleResolve
        } else {
            att.texture = hdr
            att.resolveTexture = nil
            att.storeAction = .store
        }
        return true
    }

    func beginFrame() { titleMode = 0 }

    func notePhase(dt: Float) {
        guard reveal > 0 else { return }
        let d = min(max(dt, 0), 0.05)
        reveal = max(0, reveal - d / 1.15)
    }

    func placeLamps(wid: Float, len: Float, ht: Float) {
        let y = ht + 3.4
        lamps[0] = SIMD3(-wid * 0.42, y, -len * 0.35)
        lamps[1] = SIMD3(wid * 0.42, y, -len * 0.35)
        lamps[2] = SIMD3(-wid * 0.42, y, len * 0.35)
        lamps[3] = SIMD3(wid * 0.42, y, len * 0.35)
        lamps[4] = SIMD3(0, y, -len * 0.15)
        lamps[5] = SIMD3(0, y, len * 0.15)
        if !glintSeeded {
            for i in 0..<Self.glintCap { resetGlint(i) }
            glintSeeded = true
        }
    }

    func step(dt: Float) {
        let d = min(max(dt, 0), 0.05)
        notePhase(dt: d)
        for i in 0..<Self.sparkCap {
            if sparks[i].life <= 0 { continue }
            sparks[i].life -= d
            sparks[i].pos += sparks[i].vel * d
            sparks[i].vel.y += 1.6 * d
            sparks[i].vel *= 0.992
            if sparks[i].pos.y < 0.03 && sparks[i].vel.y < 0 {
                sparks[i].vel.y = -sparks[i].vel.y * 0.45
                sparks[i].pos.y = 0.03
            }
        }
        for i in 0..<Self.glintCap {
            glints[i].life -= d
            glints[i].pos += glints[i].vel * d
            if glints[i].life <= 0 { resetGlint(i) }
        }
        var living = 0
        for i in 0..<Self.titleCap {
            if titles[i].life <= 0 { continue }
            living += 1
            titles[i].life -= d
            if titles[i].orbit >= 0 {
                titles[i].orbit += d * (1.1 + Float(i % 5) * 0.17)
                let rad: Float = (titleMode >= 2 ? 78 : 28) + sin(titles[i].orbit * 1.7) * (titleMode >= 2 ? 40 : 12)
                titles[i].pos = anchor + SIMD2<Float>(cos(titles[i].orbit), sin(titles[i].orbit * 0.85)) * rad
            } else {
                titles[i].pos += titles[i].vel * d
                titles[i].vel *= 0.985
                titles[i].vel.y -= 20 * d
            }
        }
        let want = titleMode >= 2 ? 96 : (titleMode == 1 ? 32 : 0)
        if living < want {
            var spawned = 0
            let cap = titleMode >= 2 ? 8 : 4
            for i in 0..<Self.titleCap where titles[i].life <= 0 && spawned < cap {
                titles[i].orbit = rnd() * 6.2831853
                titles[i].life = 0.9 + rnd() * 1.5
                titles[i].maxLife = titles[i].life
                titles[i].size = (titleMode >= 2 ? 3.5 : 2.0) + rnd() * 4.5
                titles[i].color = titleColor * (0.95 + rnd() * 0.65)
                titles[i].pos = anchor
                titles[i].vel = .zero
                spawned += 1
            }
        }
    }

    func burst(at p: SIMD3<Float>, color: SIMD3<Float>, count: Int, speed: Float) {
        let n = min(max(count, 0), 72)
        if n == 0 { return }
        for _ in 0..<n {
            let i = sparkCursor
            sparkCursor = (sparkCursor + 1) % Self.sparkCap
            let th = rnd() * 6.2831853
            let up = 0.2 + rnd() * 0.8
            let horiz = (max(0, 1 - up * up)).squareRoot()
            let dir = SIMD3<Float>(horiz * cos(th), up, horiz * sin(th))
            sparks[i].pos = p
            sparks[i].vel = dir * speed * (0.45 + rnd())
            sparks[i].life = 0.28 + rnd() * 0.38
            sparks[i].maxLife = sparks[i].life
            sparks[i].size = 0.07 + rnd() * 0.12
            sparks[i].color = color * (1.15 + rnd() * 0.75)
        }
    }

    /// `mode` 2 = titre plein écran (reflet, éclat), 1 = coin discret, 0 = rien.
    func setTitle(anchor: SIMD2<Float>, mode: Int, color: SIMD3<Float>) {
        self.anchor = anchor
        titleMode = mode
        titleColor = color
        if mode >= 2 && !didBurst {
            didBurst = true
            reveal = 1
            burstTitle()
        }
    }

    func encodeSparks(_ enc: MTLRenderCommandEncoder, uniforms: MTLBuffer,
                      depthRead: MTLDepthStencilState, screen: SIMD2<Float>) {
        let n = Self.sparkCap + Self.glintCap
        for i in 0..<Self.sparkCap {
            let p = sparks[i]
            let f = p.life > 0 && p.maxLife > 0 ? p.life / p.maxLife : 0
            sparkUpload[i] = SparkGPU(posLife: SIMD4(p.pos.x, p.pos.y, p.pos.z, f),
                                      colorSize: SIMD4(p.color.x, p.color.y, p.color.z, p.size))
        }
        for i in 0..<Self.glintCap {
            let p = glints[i]
            let f = p.life > 0 && p.maxLife > 0 ? max(p.life, 0) / p.maxLife : 0
            sparkUpload[Self.sparkCap + i] = SparkGPU(posLife: SIMD4(p.pos.x, p.pos.y, p.pos.z, f),
                                                      colorSize: SIMD4(p.color.x, p.color.y, p.color.z, p.size * (0.65 + 0.35 * f)))
        }
        sparkUpload.withUnsafeBytes { raw in
            if let base = raw.baseAddress {
                sparkRing.contents().copyMemory(from: base, byteCount: n * MemoryLayout<SparkGPU>.stride)
            }
        }
        enc.setRenderPipelineState(sparkPipe)
        enc.setDepthStencilState(depthRead)
        enc.setVertexBuffer(uniforms, offset: 0, index: 1)
        enc.setVertexBuffer(sparkRing.current, offset: 0, index: 2)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6, instanceCount: n)

        for i in 0..<Self.titleCap {
            let p = titles[i]
            let f = p.life > 0 && p.maxLife > 0 ? p.life / p.maxLife : 0
            dotUpload[i] = DotGPU(xyLifeSize: SIMD4(p.pos.x, p.pos.y, f, p.size),
                                  color: SIMD4(p.color.x, p.color.y, p.color.z, 1))
        }
        dotUpload.withUnsafeBytes { raw in
            if let base = raw.baseAddress {
                dotRing.contents().copyMemory(from: base, byteCount: Self.titleCap * MemoryLayout<DotGPU>.stride)
            }
        }
        var screen4 = SIMD4<Float>(screen.x, screen.y, 0, 0)
        enc.setRenderPipelineState(dotPipe)
        enc.setDepthStencilState(depthOff)
        enc.setVertexBuffer(dotRing.current, offset: 0, index: 2)
        enc.setVertexBytes(&screen4, length: MemoryLayout<SIMD4<Float>>.stride, index: 1)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6, instanceCount: Self.titleCap)
    }

    /// Bloom puis composite dans un encodeur dont la couleur est le drawable (échantillon 1).
    /// L'appelant dessine l'interface par-dessus, sans tone mapping.
    /// `bloomOption` : 0 = Désactivé (passe bloom sautée), 1 = Doux, 2 = Normal, 3 = Spectacle.
    func beginPresent(_ cmd: MTLCommandBuffer, target: MTLTexture, bloomOption: Int = 1) -> MTLRenderCommandEncoder? {
        guard ready, let hdr = hdrResolved, let depth = postDepth, down.count == Self.mips, up.count == Self.mips - 1 else { return nil }
        let gain: Float
        let headroom: Float
        switch bloomOption {
        case 0:  gain = 0.0;  headroom = 0.35
        case 2:  gain = 0.48; headroom = 0.70
        case 3:  gain = 0.72; headroom = 0.85
        default: gain = Self.bloomGain; headroom = 0.55
        }
        if gain > 0.001 {
            encodeBloom(cmd, source: hdr)
        }
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = target
        pass.colorAttachments[0].loadAction = .dontCare
        pass.colorAttachments[0].storeAction = .store
        pass.depthAttachment.texture = depth
        pass.depthAttachment.loadAction = .clear
        pass.depthAttachment.storeAction = .dontCare
        pass.depthAttachment.clearDepth = 1
        guard let enc = cmd.makeRenderCommandEncoder(descriptor: pass) else { return nil }
        enc.label = "SpectaclePresent"
        enc.setRenderPipelineState(gradePipe)
        enc.setDepthStencilState(depthOff)
        enc.setFragmentTexture(hdr, index: 0)
        enc.setFragmentTexture(up[0], index: 1)
        var p = push(texelX: 0, texelY: 0)
        p.intensity = gain
        p.contrast = Self.contrast
        p.vibrance = Self.vibrance
        p.pad = headroom
        enc.setFragmentBytes(&p, length: MemoryLayout<BloomPush>.stride, index: 0)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        return enc
    }

    // MARK: privé

    private func burstTitle() {
        for i in 0..<Self.titleCap {
            let ang = Float(i) / Float(Self.titleCap) * 6.2831853 + rnd() * 0.2
            titles[i].pos = anchor
            titles[i].vel = SIMD2<Float>(cos(ang), sin(ang)) * (60 + rnd() * 240)
            titles[i].life = 0.55 + rnd() * 0.7
            titles[i].maxLife = titles[i].life
            titles[i].size = 3.5 + rnd() * 8
            titles[i].orbit = -1
            let hot = SIMD3<Float>(1, 0.86, 0.42)
            titles[i].color = (i % 3 == 0 ? hot : titleColor) * (1.2 + rnd() * 0.8)
        }
    }

    private func resetGlint(_ i: Int) {
        let lamp = lamps[i % 6]
        glints[i].pos = lamp + SIMD3<Float>(rnd() * 2 - 1, rnd() * 1.4, rnd() * 2 - 1) * 0.85
        glints[i].vel = SIMD3<Float>((rnd() - 0.5) * 0.35, 0.12 + rnd() * 0.4, (rnd() - 0.5) * 0.35)
        glints[i].life = 0.7 + rnd() * 1.8
        glints[i].maxLife = glints[i].life
        glints[i].size = 0.035 + rnd() * 0.07
        glints[i].color = SIMD3<Float>(1, 0.9 + rnd() * 0.1, 0.65 + rnd() * 0.2) * (0.65 + rnd() * 0.45)
    }

    private func rnd() -> Float {
        rng ^= rng << 13
        rng ^= rng >> 17
        rng ^= rng << 5
        return Float(rng & 0xFFFFFF) / Float(0xFFFFFF)
    }

    private func tex(_ w: Int, _ h: Int, _ label: String) -> MTLTexture? {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba16Float, width: max(1, w), height: max(1, h), mipmapped: false)
        d.usage = [.renderTarget, .shaderRead]
        d.storageMode = .private
        let t = device.makeTexture(descriptor: d)
        t?.label = label
        return t
    }

    private func depthTex(_ w: Int, _ h: Int) -> MTLTexture? {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .depth32Float, width: w, height: h, mipmapped: false)
        d.usage = [.renderTarget]
        d.storageMode = .private
        let t = device.makeTexture(descriptor: d)
        t?.label = "spectacleDepth"
        return t
    }

    private func push(texelX: Float, texelY: Float) -> BloomPush {
        BloomPush(texelX: texelX, texelY: texelY, threshold: Self.threshold, knee: Self.knee,
                  intensity: Self.bloomGain, contrast: Self.contrast, vibrance: Self.vibrance, pad: 0)
    }

    private func pass(_ cmd: MTLCommandBuffer, _ target: MTLTexture, _ label: String, _ body: (MTLRenderCommandEncoder) -> Void) {
        let p = MTLRenderPassDescriptor()
        p.colorAttachments[0].texture = target
        p.colorAttachments[0].loadAction = .dontCare
        p.colorAttachments[0].storeAction = .store
        guard let enc = cmd.makeRenderCommandEncoder(descriptor: p) else { return }
        enc.label = label
        body(enc)
        enc.endEncoding()
    }

    private func encodeBloom(_ cmd: MTLCommandBuffer, source: MTLTexture) {
        pass(cmd, down[0], "bloomBright") { enc in
            enc.setRenderPipelineState(brightPipe)
            enc.setFragmentTexture(source, index: 0)
            var p = push(texelX: 1 / Float(source.width), texelY: 1 / Float(source.height))
            enc.setFragmentBytes(&p, length: MemoryLayout<BloomPush>.stride, index: 0)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        }
        for i in 1..<Self.mips {
            let prev = down[i - 1]
            pass(cmd, down[i], "bloomDown") { enc in
                enc.setRenderPipelineState(downPipe)
                enc.setFragmentTexture(prev, index: 0)
                var p = push(texelX: 1 / Float(prev.width), texelY: 1 / Float(prev.height))
                enc.setFragmentBytes(&p, length: MemoryLayout<BloomPush>.stride, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            }
        }
        for i in stride(from: Self.mips - 2, through: 0, by: -1) {
            let coarse: MTLTexture = (i == Self.mips - 2) ? down[Self.mips - 1] : up[i + 1]
            pass(cmd, up[i], "bloomUp") { enc in
                enc.setRenderPipelineState(upPipe)
                enc.setFragmentTexture(coarse, index: 0)
                enc.setFragmentTexture(down[i], index: 1)
                var p = push(texelX: 1 / Float(coarse.width), texelY: 1 / Float(coarse.height))
                enc.setFragmentBytes(&p, length: MemoryLayout<BloomPush>.stride, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            }
        }
    }

    private static let shader = """
    #include <metal_stdlib>
    using namespace metal;
    constexpr sampler lin(filter::linear, address::clamp_to_edge);

    struct BloomPush {
        float texelX, texelY, threshold, knee, intensity, contrast, vibrance, pad;
    };
    struct FSIn { float4 pos [[position]]; float2 uv; };
    vertex FSIn specVS(uint id [[vertex_id]]) {
        float2 p = float2(float((id << 1) & 2), float(id & 2));
        FSIn o;
        o.pos = float4(p * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
        o.uv = p;
        return o;
    }
    float3 karisSample(texture2d<float> tex, float2 uv, float baseW, thread float &wSum) {
        float3 c = min(max(tex.sample(lin, uv).rgb, float3(0.0)), float3(4.0));
        float l = max(c.r, max(c.g, c.b));
        float w = baseW / (1.0 + l);
        wSum += w;
        return c * w;
    }
    float3 tap13Karis(texture2d<float> tex, float2 uv, float2 t) {
        float wSum = 0.0;
        float3 c = karisSample(tex, uv, 0.125, wSum);
        c += karisSample(tex, uv + t * float2( 1, 0), 0.10, wSum);
        c += karisSample(tex, uv + t * float2(-1, 0), 0.10, wSum);
        c += karisSample(tex, uv + t * float2( 0, 1), 0.10, wSum);
        c += karisSample(tex, uv + t * float2( 0,-1), 0.10, wSum);
        c += karisSample(tex, uv + t * float2( 1, 1), 0.07, wSum);
        c += karisSample(tex, uv + t * float2(-1, 1), 0.07, wSum);
        c += karisSample(tex, uv + t * float2( 1,-1), 0.07, wSum);
        c += karisSample(tex, uv + t * float2(-1,-1), 0.07, wSum);
        c += karisSample(tex, uv + t * float2( 2, 0), 0.04875, wSum);
        c += karisSample(tex, uv + t * float2(-2, 0), 0.04875, wSum);
        c += karisSample(tex, uv + t * float2( 0, 2), 0.04875, wSum);
        c += karisSample(tex, uv + t * float2( 0,-2), 0.04875, wSum);
        return c / max(wSum, 1e-4);
    }
    fragment float4 brightPS(FSIn i [[stage_in]], texture2d<float> src [[texture(0)]], constant BloomPush &p [[buffer(0)]]) {
        float3 c = tap13Karis(src, i.uv, float2(p.texelX, p.texelY));
        float br = max(c.r, max(c.g, c.b));
        float knee = max(p.knee, 1e-3);
        float soft = clamp(br - p.threshold + knee, 0.0, 2.0 * knee);
        soft = (soft * soft) / (4.0 * knee);
        float w = max(br - p.threshold, soft) / max(br, 1e-4);
        return float4(min(c * w, float3(2.0)), 1.0);
    }
    float3 kawaseDown(texture2d<float> tex, float2 uv, float2 t) {
        float3 c = tex.sample(lin, uv).rgb * 4.0;
        c += tex.sample(lin, uv + t * float2(-1, -1)).rgb;
        c += tex.sample(lin, uv + t * float2( 1, -1)).rgb;
        c += tex.sample(lin, uv + t * float2(-1,  1)).rgb;
        c += tex.sample(lin, uv + t * float2( 1,  1)).rgb;
        return c * 0.125;
    }
    float3 kawaseUp(texture2d<float> tex, float2 uv, float2 t) {
        float3 c = tex.sample(lin, uv + t * float2(-1, -1)).rgb;
        c += tex.sample(lin, uv + t * float2( 1, -1)).rgb;
        c += tex.sample(lin, uv + t * float2(-1,  1)).rgb;
        c += tex.sample(lin, uv + t * float2( 1,  1)).rgb;
        c += tex.sample(lin, uv + t * float2(-2, 0)).rgb * 2.0;
        c += tex.sample(lin, uv + t * float2( 2, 0)).rgb * 2.0;
        c += tex.sample(lin, uv + t * float2(0, -2)).rgb * 2.0;
        c += tex.sample(lin, uv + t * float2(0,  2)).rgb * 2.0;
        return c * (1.0 / 12.0);
    }
    fragment float4 downPS(FSIn i [[stage_in]], texture2d<float> src [[texture(0)]], constant BloomPush &p [[buffer(0)]]) {
        return float4(kawaseDown(src, i.uv, float2(p.texelX, p.texelY)), 1.0);
    }
    fragment float4 upPS(FSIn i [[stage_in]], texture2d<float> coarse [[texture(0)]],
                         texture2d<float> detail [[texture(1)]], constant BloomPush &p [[buffer(0)]]) {
        float3 u = kawaseUp(coarse, i.uv, float2(p.texelX, p.texelY));
        float3 d = detail.sample(lin, i.uv).rgb;
        return float4(u * 0.5 + d * 0.5, 1.0);
    }
    float curveEDR(float x, float head) {
        /* C1 continu : linéaire 1:1 jusqu'à 0,80, puis épaule douce vers 0,80 + head. */
        if (x <= 0.80) return x;
        float h = max(head, 0.25);
        float over = x - 0.80;
        return 0.80 + h * (over / (over + h));
    }
    fragment float4 gradePS(FSIn i [[stage_in]], texture2d<float> scene [[texture(0)]],
                            texture2d<float> bloom [[texture(1)]], constant BloomPush &p [[buffer(0)]]) {
        float3 x = scene.sample(lin, i.uv).rgb;
        if (p.intensity > 0.001) {
            x += bloom.sample(lin, i.uv).rgb * p.intensity;
        }
        x = max((x - 0.18) * p.contrast + 0.18, 0.0);
        float y = max(dot(x, float3(0.2126, 0.7152, 0.0722)), 1e-5);
        float sat = length(x - y);
        float vib = 1.0 + p.vibrance * (1.0 - saturate(sat * 1.6));
        x = y + (x - y) * vib;
        y = max(dot(x, float3(0.2126, 0.7152, 0.0722)), 1e-5);
        float m = curveEDR(y, p.pad > 0.05 ? p.pad : 0.55);
        return float4(max((x / y) * m, 0.0), 1.0);
    }

    struct Cam { float4x4 viewProj; float4 camera; };
    struct SparkGPU { float4 posLife; float4 colorSize; };
    struct DotGPU { float4 xyLifeSize; float4 color; };
    struct SpOut { float4 pos [[position]]; float2 uv; float4 color; float life; };
    vertex SpOut sparkVS(uint vid [[vertex_id]], uint iid [[instance_id]],
                         constant Cam &u [[buffer(1)]], const device SparkGPU *s [[buffer(2)]]) {
        const float2 C[6] = { float2(-1,-1), float2(1,-1), float2(1,1), float2(-1,-1), float2(1,1), float2(-1,1) };
        SparkGPU p = s[iid];
        float2 k = C[vid];
        float3 pos = p.posLife.xyz;
        float3 toCam = u.camera.xyz - pos;
        float fl = length(toCam);
        float3 fwd = fl > 1e-4 ? toCam / fl : float3(0, 0, 1);
        float3 worldUp = abs(fwd.y) > 0.95 ? float3(1, 0, 0) : float3(0, 1, 0);
        float3 right = normalize(cross(worldUp, fwd));
        float3 up = cross(fwd, right);
        float rad = p.colorSize.w * (p.posLife.w > 0.0 ? 1.0 : 0.0);
        SpOut o;
        o.pos = u.viewProj * float4(pos + (right * k.x + up * k.y) * rad, 1.0);
        o.uv = k;
        o.color = p.colorSize;
        o.life = p.posLife.w;
        return o;
    }
    vertex SpOut dotVS(uint vid [[vertex_id]], uint iid [[instance_id]],
                       constant float4 &screen [[buffer(1)]], const device DotGPU *d [[buffer(2)]]) {
        const float2 C[6] = { float2(-1,-1), float2(1,-1), float2(1,1), float2(-1,-1), float2(1,1), float2(-1,1) };
        DotGPU p = d[iid];
        float2 k = C[vid];
        float rad = p.xyLifeSize.w * (p.xyLifeSize.z > 0.0 ? 1.0 : 0.0);
        float2 px = p.xyLifeSize.xy + k * rad;
        float2 ndc = float2((px.x / max(screen.x, 1.0)) * 2.0 - 1.0, 1.0 - (px.y / max(screen.y, 1.0)) * 2.0);
        SpOut o;
        o.pos = float4(ndc, 0.0, 1.0);
        o.uv = k;
        o.color = p.color;
        o.life = p.xyLifeSize.z;
        return o;
    }
    fragment float4 sparkPS(SpOut i [[stage_in]]) {
        if (i.life <= 0.001) discard_fragment();
        float r = length(i.uv);
        if (r > 1.0) discard_fragment();
        float a = exp(-r * r * 3.4);
        return float4(i.color.rgb * a * i.life, 0.0);
    }
    """
}
