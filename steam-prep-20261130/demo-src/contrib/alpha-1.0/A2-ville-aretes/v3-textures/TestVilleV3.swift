// Test de la section 05-ville v3 (alpha 1.0, A2-ville-aretes/v3-textures).
// Lancer : bash test-ville-v3.sh — extrait la partie VILLE-GEN de SectionVille.swift,
// la compile avec ce fichier (swiftc -O) et l'exécute. Vérifie la logique, compile le
// nuanceur Metal et le pipeline, rend une image hors écran (PNG) et mesure le temps GPU.
// Les textures CC0 sont LUES (jamais écrites) dans ~/Pong3D/assets/textures-cc0 si présentes.
// Ne lance pas le jeu et ne touche à aucune source du projet.
import CoreGraphics
import MetalKit
import Foundation
import ImageIO
import Metal
import simd

var fails = 0, checks = 0
func check(_ c: Bool, _ msg: String, line: Int = #line) {
    checks += 1
    if !c { fails += 1; print("ECHEC ligne \(line) : \(msg)") }
}

// MARK: logique

let a = VilleGen(seed: 1234), b = VilleGen(seed: 1234), c = VilleGen(seed: 999)
check(a.buildings == b.buildings && a.cars == b.cars && a.boxes == b.boxes && a.statics == b.statics, "même graine => même ville")
check(a.buildings != c.buildings, "autre graine => autre ville")
check(a.buildings.count == 96 && a.cars.count == 48, "96 tours, 48 autos par défaut")
check(a.emit(12.5, beat: 0.3) == b.emit(12.5, beat: 0.3), "même image au même instant")

var big = VilleParams(); big.buildings = 1000; big.cars = 1000; big.detail = 9
let g9 = VilleGen(seed: 7, params: big)
check(g9.buildings.count == VilleGen.maxBuildings && g9.cars.count == VilleGen.maxCars && g9.p.detail == 2, "plafonds")
check(g9.boxes.count <= VilleGen.maxBoxes, "tampon des tours suffisant au maximum")

/* Couleurs des arêtes / côtés : proches du noir de nuit. */
func hex(_ c: SIMD3<Float>) -> String { String(format: "#%02x%02x%02x", Int((c.x * 255).rounded()), Int((c.y * 255).rounded()), Int((c.z * 255).rounded())) }
check(hex(VilleNuit.side) == "#0b0f18" && hex(VilleNuit.lit) == "#10141c" && hex(VilleNuit.rim) == "#2a3a5c", "couleurs de nuit exactes")
check(max(VilleNuit.side.x, VilleNuit.side.y, VilleNuit.side.z) < 0.1 && max(VilleNuit.lit.x, VilleNuit.lit.y, VilleNuit.lit.z) < 0.12, "faces presque noires")
check(VilleTowerPass.shaderSrc.contains("11.0, 15.0, 24.0") && VilleTowerPass.shaderSrc.contains("16.0, 20.0, 28.0")
      && VilleTowerPass.shaderSrc.contains("42.0, 58.0, 92.0"), "le nuanceur utilise les mêmes couleurs")

/* Budget du lot commun + densité, par niveau de détail. */
var shared: [Int] = [], boxesN: [Int] = [], wins: [Int] = [], ants: [Int] = []
for d in 0...2 {
    var p = VilleParams(); p.detail = d
    let g = VilleGen(seed: 7, params: p)
    var worst = 0
    var t: Float = 0
    while t < 120 { worst = max(worst, g.emit(t, beat: 1).count); t += 0.37 }
    shared.append(worst); boxesN.append(g.boxes.count); wins.append(g.windowCount); ants.append(g.antennaCount)
}
print("lot commun max/image : d0=\(shared[0]) d1=\(shared[1]) d2=\(shared[2]) (budget \(VilleGen.sharedBudget))")
print("passe tours (boîtes) : d0=\(boxesN[0]) d1=\(boxesN[1]) d2=\(boxesN[2]) (tampon \(VilleGen.maxBoxes))")
print("fenêtres (nuanceur) : d0=\(wins[0]) d1=\(wins[1]) d2=\(wins[2]) ; antennes : d0=\(ants[0]) d1=\(ants[1]) d2=\(ants[2])")
check(shared[2] <= VilleGen.sharedBudget, "budget 2 500 du lot commun respecté")
check(boxesN[0] < boxesN[1] && boxesN[1] < boxesN[2] && shared[0] < shared[2], "le détail augmente la densité")

/* Valeurs finies et positives. */
for t: Float in [0, 0.016, 7.3, 600, 86_400] {
    let bad = a.emit(t, beat: 1).filter { v in
        !(v.pos.x.isFinite && v.pos.y.isFinite && v.pos.z.isFinite && v.rotY.isFinite && v.glow.isFinite)
            || !(v.size.x > 0 && v.size.y > 0 && v.size.z > 0)
            || !(v.rgba.x >= 0 && v.rgba.y >= 0 && v.rgba.z >= 0 && v.rgba.w >= 0 && v.rgba.w <= 1)
    }
    check(bad.isEmpty, "instances valides à t=\(t)")
}
check(a.boxes.allSatisfy { $0.size.x > 0 && $0.size.y > 0 && $0.size.z > 0 && $0.pos.x.isFinite && $0.pos.z.isFinite }, "boîtes valides")

/* Tours hors de la salle et sans chevauchement. */
var inside = 0, overlap = 0
for (i, q) in a.buildings.enumerated() {
    let r = (q.x * q.x + q.z * q.z).squareRoot()
    let half = 0.5 * ((q.w * 1.25) * (q.w * 1.25) + (q.d * 1.15) * (q.d * 1.15)).squareRoot()
    if r - half < 30 || r > VilleGen.rMax + 1 { inside += 1 }
    for s in a.buildings[(i + 1)...] {
        let dist = ((q.x - s.x) * (q.x - s.x) + (q.z - s.z) * (q.z - s.z)).squareRoot()
        if dist < 0.5 * (min(q.w, q.d) + min(s.w, s.d)) { overlap += 1 }
    }
}
check(inside == 0, "aucune tour dans la salle (\(inside))")
check(overlap == 0, "aucune tour ne se chevauche (\(overlap))")

/* Autos. */
var moved = 0
for i in 0..<a.cars.count {
    guard let (p0, d) = a.carPose(i, 1.0), let (p1, _) = a.carPose(i, 1.5), let (p2, _) = a.carPose(i, 1.02) else { check(false, "pose \(i)"); continue }
    if simd_distance(p0, p1) > 3 { moved += 1 }
    check(p0.y >= 6, "auto \(i) en l'air")
    check((p0.x * p0.x + p0.z * p0.z).squareRoot() >= 22, "auto \(i) loin du terrain")
    let e = p2 - p0, el = simd_length(SIMD2(e.x, e.z))
    if el > 1e-4 && el < 5 { check((e.x * d.x + e.z * d.z) / el > 0.95, "auto \(i) orientée") }
}
check(moved == a.cars.count, "toutes les autos bougent")
check(a.emit(10, beat: 0) != a.emit(10.5, beat: 0), "la ville s'anime")
check(MemoryLayout<VilleTowerGPU>.stride == 112, "VilleTowerGPU = 112 octets (comme VTInst)")

/* Matériaux (v3). */
check(VilleMat.names.count == VilleMat.count && VilleMat.tile.count == VilleMat.count && VilleMat.labels.count == VilleMat.count, "tables de matériaux cohérentes")
check(a.boxes.allSatisfy { $0.mat >= 0 && $0.mat < VilleMat.count }, "couche de matériau valide pour chaque boîte")
var perMat = [Int](repeating: 0, count: VilleMat.count)
for x in a.boxes { perMat[x.mat] += 1 }
print("boîtes par matériau : " + zip(VilleMat.labels, perMat).map { "\($0)=\($1)" }.joined(separator: " "))
check(perMat.allSatisfy { $0 > 0 }, "les 7 matériaux sont utilisés")
check(a.boxes.allSatisfy { VilleGen.gpu($0).face.y == Float($0.mat) && VilleGen.gpu($0).face.z > 0 }, "matériau et tuile transmis au GPU")
/* Lisibilité : le plafond des faces texturées (#1d2330) reste sous le liseré #2a3a5c. */
let maxF = SIMD3<Float>(29, 35, 48) / 255
check(VilleTowerPass.shaderSrc.contains("29.0, 35.0, 48.0"), "plafond #1d2330 présent dans le nuanceur")
check(max(maxF.x, maxF.y, maxF.z) < 0.2 && VilleNuit.rim.z > maxF.z * 1.8, "liseré #2a3a5c nettement au-dessus des faces texturées")
print(String(format: "mémoire des tableaux de textures : %.1f Mo", Double(VilleTextureArray.bytes) / 1e6))
check(VilleTextureArray.bytes < 64_000_000, "tableaux < 64 Mo")

/* Coût CPU de la partie dynamique. */
var buf: [VilleInst] = []; var total = 0
let t0 = Date()
for f in 0..<600 { buf.removeAll(keepingCapacity: true); a.emitDynamic(Float(f) / 60, beat: 0.5, into: &buf); total += buf.count }
print(String(format: "CPU (lot commun dynamique, détail 2) : %.3f ms/image (%d instances)", Date().timeIntervalSince(t0) * 1000 / 600, total / 600))

// MARK: Metal : compilation, rendu hors écran, temps GPU

struct U {
    var viewProj: float4x4, camera: SIMD4<Float>, light: SIMD4<Float>, params: SIMD4<Float>, lightColor: SIMD4<Float>
    var fog: SIMD4<Float>, bgTop: SIMD4<Float>, bgBottom: SIMD4<Float>, accent: SIMD4<Float>, accent2: SIMD4<Float>, screen: SIMD4<Float>
}
func perspective(_ fovDeg: Float, _ aspect: Float, _ n: Float, _ f: Float) -> float4x4 {
    let y = 1 / tan(fovDeg * .pi / 360)
    return float4x4(SIMD4(y / aspect, 0, 0, 0), SIMD4(0, y, 0, 0), SIMD4(0, 0, f / (n - f), -1), SIMD4(0, 0, n * f / (n - f), 0))
}
func lookAt(_ e: SIMD3<Float>, _ t: SIMD3<Float>, _ up: SIMD3<Float>) -> float4x4 {
    let z = normalize(e - t), x = normalize(cross(up, z)), y = cross(z, x)
    return float4x4(SIMD4(x.x, y.x, z.x, 0), SIMD4(x.y, y.y, z.y, 0), SIMD4(x.z, y.z, z.z, 0),
                    SIMD4(-dot(x, e), -dot(y, e), -dot(z, e), 1))
}
func cubeVerts() -> [Float] {
    var v: [Float] = []
    let faces: [(SIMD3<Float>, SIMD3<Float>, SIMD3<Float>)] = [
        (SIMD3(1, 0, 0), SIMD3(0, 0, -1), SIMD3(0, 1, 0)), (SIMD3(-1, 0, 0), SIMD3(0, 0, 1), SIMD3(0, 1, 0)),
        (SIMD3(0, 1, 0), SIMD3(1, 0, 0), SIMD3(0, 0, -1)), (SIMD3(0, -1, 0), SIMD3(1, 0, 0), SIMD3(0, 0, 1)),
        (SIMD3(0, 0, 1), SIMD3(1, 0, 0), SIMD3(0, 1, 0)), (SIMD3(0, 0, -1), SIMD3(-1, 0, 0), SIMD3(0, 1, 0))]
    for (n, u, w) in faces {
        let c = n * 0.5
        let p = [c - u * 0.5 - w * 0.5, c + u * 0.5 - w * 0.5, c + u * 0.5 + w * 0.5, c - u * 0.5 + w * 0.5]
        for k in [0, 1, 2, 0, 2, 3] { v += [p[k].x, p[k].y, p[k].z, n.x, n.y, n.z] }
    }
    return v
}

let outDir = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : NSTemporaryDirectory()
if let dev = MTLCreateSystemDefaultDevice(), let queue = dev.makeCommandQueue() {
    do {
        let pso = try VilleTowerPass.makePipeline(device: dev, color: .bgra8Unorm, depth: .depth32Float)
        check(true, "nuanceur + pipeline compilés")
        let W = 1600, H = 900
        let cd = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: W, height: H, mipmapped: false)
        cd.usage = [.renderTarget, .shaderRead]; cd.storageMode = .shared
        let dd = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .depth32Float, width: W, height: H, mipmapped: false)
        dd.usage = .renderTarget; dd.storageMode = .private
        let ds = MTLDepthStencilDescriptor(); ds.depthCompareFunction = .less; ds.isDepthWriteEnabled = true
        guard let color = dev.makeTexture(descriptor: cd), let depth = dev.makeTexture(descriptor: dd),
              let dss = dev.makeDepthStencilState(descriptor: ds) else { throw NSError(domain: "t", code: 2) }
        let cv = cubeVerts()
        let cubeBuf = dev.makeBuffer(bytes: cv, length: cv.count * 4, options: .storageModeShared)!
        let boxes = a.boxes.map(VilleGen.gpu)
        /* Textures : lecture seule depuis la bibliothèque CC0 (mêmes options que TextureLibrary). */
        let root = NSHomeDirectory() + "/Pong3D/assets/textures-cc0"
        let loader = MTKTextureLoader(device: dev)
        func load(_ rel: String) -> MTLTexture? {
            let p = root + "/" + rel
            guard FileManager.default.fileExists(atPath: p) else { return nil }
            return try? loader.newTexture(URL: URL(fileURLWithPath: p), options: [.SRGB: false, .generateMipmaps: true,
                                          .allocateMipmaps: true, .textureStorageMode: MTLStorageMode.private.rawValue])
        }
        var albS: [MTLTexture?] = [], nrmS: [MTLTexture?] = [], flat: [Bool] = []
        for (i, n) in VilleMat.names.enumerated() {
            let al = load(n + "/albedo.jpg"), nr = al != nil ? load(n + "/normal.jpg") : nil
            albS.append(al); nrmS.append(nr); flat.append(al != nil && nr == nil)
            print("matériau \(VilleMat.labels[i]) (\(n)) : " + (al != nil ? "texture CC0 \(al!.width)x\(al!.height)" : "procédural (absent)"))
        }
        let tb0 = Date()
        let (albArr, nrmArr) = try VilleTextureArray.build(device: dev, queue: queue, albedo: albS, normal: nrmS, normalMissingIsFlat: flat)
        print(String(format: "construction des tableaux : %.0f ms (une fois, au setup)", Date().timeIntervalSince(tb0) * 1000))
        check(albArr.arrayLength == VilleMat.count && albArr.width == 1024 && albArr.mipmapLevelCount == 11, "tableau albédo 1K x 7, 11 mipmaps")
        check(nrmArr.arrayLength == VilleMat.count && nrmArr.width == 512 && nrmArr.mipmapLevelCount == 10, "tableau normales 512 x 7, 10 mipmaps")
        let (pAlb, pNrm) = try VilleTextureArray.build(device: dev, queue: queue, albedo: [MTLTexture?](repeating: nil, count: VilleMat.count),
                                                       normal: [MTLTexture?](repeating: nil, count: VilleMat.count),
                                                       normalMissingIsFlat: [Bool](repeating: false, count: VilleMat.count))
        check(pAlb.arrayLength == VilleMat.count && pNrm.arrayLength == VilleMat.count, "repli 100 % procédural construit")
        var useAlb = albArr, useNrm = nrmArr
        let instBuf = dev.makeBuffer(bytes: boxes, length: boxes.count * MemoryLayout<VilleTowerGPU>.stride, options: .storageModeShared)!
        /* Palette « Néon » (world.c) ; brouillard 0,025 comme Renderer.swift. */
        let eye = SIMD3<Float>(0, 9, 26), tgt = SIMD3<Float>(0, 14, -60)
        var u = U(viewProj: perspective(50, Float(W) / Float(H), 0.1, 300) * lookAt(eye, tgt, SIMD3(0, 1, 0)),
                  camera: SIMD4(eye, 1), light: SIMD4(normalize(SIMD3<Float>(0.4, 1, 0.3)), 1), params: SIMD4(0.2, 37, 0, 0),
                  lightColor: SIMD4(0.95, 0.85, 1.0, 1), fog: SIMD4(0.10, 0.02, 0.18, 0.025),
                  bgTop: SIMD4(0.06, 0.01, 0.14, 1), bgBottom: SIMD4(0.01, 0.0, 0.04, 1),
                  accent: SIMD4(1.0, 0.15, 0.75, 1), accent2: SIMD4(0.10, 0.95, 1.0, 1), screen: SIMD4(Float(W), Float(H), Float(W) / Float(H), 0))
        func frame(_ commit: Bool = true) -> MTLCommandBuffer {
            let rp = MTLRenderPassDescriptor()
            rp.colorAttachments[0].texture = color; rp.colorAttachments[0].loadAction = .clear
            rp.colorAttachments[0].clearColor = MTLClearColor(red: 0.03, green: 0.005, blue: 0.08, alpha: 1)
            rp.colorAttachments[0].storeAction = .store
            rp.depthAttachment.texture = depth; rp.depthAttachment.loadAction = .clear; rp.depthAttachment.clearDepth = 1
            let cb = queue.makeCommandBuffer()!
            let enc = cb.makeRenderCommandEncoder(descriptor: rp)!
            enc.setDepthStencilState(dss); enc.setCullMode(.none)
            enc.setRenderPipelineState(pso)
            enc.setVertexBuffer(cubeBuf, offset: 0, index: 0)
            enc.setVertexBytes(&u, length: MemoryLayout<U>.stride, index: 1)
            enc.setFragmentBytes(&u, length: MemoryLayout<U>.stride, index: 1)
            enc.setVertexBuffer(instBuf, offset: 0, index: 2)
            enc.setFragmentTexture(useAlb, index: 0)
            enc.setFragmentTexture(useNrm, index: 1)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 36, instanceCount: boxes.count)
            enc.endEncoding()
            cb.commit()
            return cb
        }
        _ = frame().waitUntilCompleted()
        var gpu: [Double] = []
        for _ in 0..<30 { let cb = frame(); cb.waitUntilCompleted(); gpu.append((cb.gpuEndTime - cb.gpuStartTime) * 1000) }
        gpu.sort()
        print(String(format: "GPU passe tours (%d boîtes, %dx%d) : médiane %.3f ms, max %.3f ms", boxes.count, W, H, gpu[gpu.count / 2], gpu.last!))
        check(gpu[gpu.count / 2] < 2.0, "passe tours < 2 ms GPU")
        /* Lecture de l'image : présence de pixels de façade sombres, de fenêtres et de liseré. */
        var px = [UInt8](repeating: 0, count: W * H * 4)
        color.getBytes(&px, bytesPerRow: W * 4, from: MTLRegionMake2D(0, 0, W, H), mipmapLevel: 0)
        var bright = 0, dark = 0
        for i in stride(from: 0, to: px.count, by: 4) {
            let m = max(px[i], px[i + 1], px[i + 2])
            if m > 140 { bright += 1 } else if m < 40 { dark += 1 }
        }
        print("pixels : fenêtres/liserés clairs=\(bright), sombres=\(dark) sur \(W * H)")
        check(bright > 2000, "des fenêtres allumées sont visibles")
        check(Double(dark) / Double(W * H) > 0.6, "l'image reste majoritairement quasi noire")
        /* PNG (BGRA -> RGBA). */
        func savePNG(_ name: String) {
            var q = [UInt8](repeating: 0, count: W * H * 4)
            color.getBytes(&q, bytesPerRow: W * 4, from: MTLRegionMake2D(0, 0, W, H), mipmapLevel: 0)
            for i in stride(from: 0, to: q.count, by: 4) { q.swapAt(i, i + 2) }
            let cs = CGColorSpaceCreateDeviceRGB()
            if let ctx = CGContext(data: &q, width: W, height: H, bitsPerComponent: 8, bytesPerRow: W * 4, space: cs,
                                   bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue), let img = ctx.makeImage() {
                let url = URL(fileURLWithPath: outDir).appendingPathComponent(name)
                if let dst = CGImageDestinationCreateWithURL(url as CFURL, "public.png" as CFString, 1, nil) {
                    CGImageDestinationAddImage(dst, img, nil)
                    check(CGImageDestinationFinalize(dst), "PNG écrit : \(name)")
                    print("image : \(url.path)")
                }
            }
        }
        savePNG("A2-v3-textures-large.png")
        /* Gros plan sur une tour (textures visibles). */
        let b0 = a.buildings[0]
        let toward = normalize(SIMD3<Float>(-b0.x, 0, -b0.z))
        let ce = SIMD3<Float>(b0.x, b0.h * 0.55, b0.z) + toward * (b0.d * 0.5 + 9) + SIMD3<Float>(3, 0, 0)
        u.viewProj = perspective(50, Float(W) / Float(H), 0.1, 300) * lookAt(ce, SIMD3<Float>(b0.x, b0.h * 0.6, b0.z), SIMD3(0, 1, 0))
        u.camera = SIMD4(ce, 1)
        frame().waitUntilCompleted()
        savePNG("A2-v3-textures-gros-plan.png")
        /* Même gros plan, repli 100 % procédural. */
        useAlb = pAlb; useNrm = pNrm
        frame().waitUntilCompleted()
        savePNG("A2-v3-textures-gros-plan-procedural.png")
    } catch {
        check(false, "Metal : \(error)")
    }
} else {
    print("(pas de GPU Metal : partie Metal sautée)")
}

if fails > 0 { print("VILLE v3 : \(fails) ECHEC(S) sur \(checks) vérifications"); exit(1) }
print("VILLE v3 : OK (\(checks) vérifications)")
