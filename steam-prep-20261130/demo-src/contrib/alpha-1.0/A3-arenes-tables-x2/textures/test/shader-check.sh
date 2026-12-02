#!/bin/bash
# Compile le nuanceur Metal de A3Textures.swift sur le GPU de la machine et crée le pipeline (sans fenêtre).
set -e
D="$(cd "$(dirname "$0")" && pwd)"
W=/tmp/pong-latannante-x2-shader
mkdir -p "$W"
{ echo 'import Metal'; echo 'import Foundation'
  awk '/^private let a3TexShader = """/{p=1; print "let a3TexShader = \"\"\""; next} p&&/^"""/{print; p=0; next} p' "$D/../A3Textures.swift"
  cat <<'SW'
guard let dev = MTLCreateSystemDefaultDevice() else { print("pas de GPU"); exit(1) }
do {
    let lib = try dev.makeLibrary(source: a3TexShader, options: MTLCompileOptions())
    let d = MTLRenderPipelineDescriptor()
    d.vertexFunction = lib.makeFunction(name: "a3TexVS"); d.fragmentFunction = lib.makeFunction(name: "a3TexPS")
    d.colorAttachments[0].pixelFormat = .bgra8Unorm; d.depthAttachmentPixelFormat = .depth32Float
    d.colorAttachments[0].isBlendingEnabled = true
    d.colorAttachments[0].sourceRGBBlendFactor = .destinationColor; d.colorAttachments[0].destinationRGBBlendFactor = .sourceColor
    _ = try dev.makeRenderPipelineState(descriptor: d)
    print("Nuanceur A3 + pipeline : OK sur \(dev.name)")
} catch { print("ÉCHEC : \(error)"); exit(1) }
SW
} > "$W/check.swift"
swiftc "$W/check.swift" -o "$W/check" && "$W/check"
