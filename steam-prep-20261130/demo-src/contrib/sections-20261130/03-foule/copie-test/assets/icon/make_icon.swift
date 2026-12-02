import AppKit
import CoreText
import Foundation

let S: CGFloat = 1024
let colorSpace = CGColorSpaceCreateDeviceRGB()
guard let ctx = CGContext(data: nil, width: Int(S), height: Int(S), bitsPerComponent: 8, bytesPerRow: 0,
                          space: colorSpace, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else {
    fputs("contexte\n", stderr); exit(1)
}
ctx.setAllowsAntialiasing(true)
ctx.setShouldAntialias(true)

func rgb(_ r: CGFloat, _ g: CGFloat, _ b: CGFloat, _ a: CGFloat = 1) -> CGColor {
    CGColor(srgbRed: r, green: g, blue: b, alpha: a)
}

// Fond dégradé violet nuit
let bg = CGGradient(colorsSpace: colorSpace, colors: [
    rgb(0.10, 0.02, 0.22), rgb(0.03, 0.00, 0.08), rgb(0.01, 0.00, 0.04)
] as CFArray, locations: [0, 0.55, 1])!
ctx.drawLinearGradient(bg, start: CGPoint(x: 0, y: S), end: CGPoint(x: 0, y: 0), options: [])

// Vignette
ctx.saveGState()
let vig = CGGradient(colorsSpace: colorSpace, colors: [
    rgb(0, 0, 0, 0), rgb(0, 0, 0, 0.55)
] as CFArray, locations: [0.45, 1])!
ctx.drawRadialGradient(vig, startCenter: CGPoint(x: S/2, y: S/2), startRadius: 0,
                       endCenter: CGPoint(x: S/2, y: S/2), endRadius: S * 0.75, options: [])
ctx.restoreGState()

// Grille en perspective
ctx.setStrokeColor(rgb(0.15, 0.95, 1.0, 0.35))
ctx.setLineWidth(4)
let horizon: CGFloat = S * 0.42
for i in 0..<14 {
    let t = CGFloat(i) / 13
    let y = horizon - pow(t, 1.4) * horizon * 0.85
    ctx.setStrokeColor(rgb(1.0, 0.2, 0.8, 0.18 + 0.25 * t))
    ctx.setLineWidth(3 + 4 * t)
    ctx.move(to: CGPoint(x: 0, y: y))
    ctx.addLine(to: CGPoint(x: S, y: y))
    ctx.strokePath()
}
ctx.setStrokeColor(rgb(0.15, 0.95, 1.0, 0.28))
ctx.setLineWidth(5)
for i in -10...10 {
    let x0 = S/2 + CGFloat(i) * 48
    ctx.move(to: CGPoint(x: S/2, y: horizon + 8))
    ctx.addLine(to: CGPoint(x: x0 * 2.2 - S/2, y: 0))
    ctx.strokePath()
}
// Ligne d'horizon
ctx.setStrokeColor(rgb(1.0, 0.25, 0.85, 0.9))
ctx.setLineWidth(8)
ctx.move(to: CGPoint(x: 0, y: horizon))
ctx.addLine(to: CGPoint(x: S, y: horizon))
ctx.strokePath()

func glowRect(_ r: CGRect, color: CGColor, glow: CGFloat) {
    ctx.saveGState()
    ctx.setShadow(offset: .zero, blur: glow, color: color)
    ctx.setFillColor(color)
    ctx.fill(r)
    ctx.setShadow(offset: .zero, blur: 0, color: nil)
    ctx.setFillColor(rgb(1, 1, 1, 0.55))
    ctx.fill(r.insetBy(dx: r.width * 0.18, dy: r.height * 0.18))
    ctx.restoreGState()
}

// Raquettes
let cyan = rgb(0.15, 0.95, 1.0)
let magenta = rgb(1.0, 0.25, 0.75)
glowRect(CGRect(x: 90, y: 210, width: 70, height: 280), color: cyan, glow: 36)
glowRect(CGRect(x: S - 160, y: 330, width: 70, height: 280), color: magenta, glow: 36)

// Balle
let bc = CGPoint(x: 620, y: 430)
ctx.saveGState()
ctx.setShadow(offset: .zero, blur: 48, color: rgb(1, 1, 0.7, 1))
ctx.setFillColor(rgb(1, 0.95, 0.55))
ctx.fillEllipse(in: CGRect(x: bc.x - 52, y: bc.y - 52, width: 104, height: 104))
ctx.setShadow(offset: .zero, blur: 0, color: nil)
ctx.setFillColor(rgb(1, 1, 1, 0.9))
ctx.fillEllipse(in: CGRect(x: bc.x - 18, y: bc.y + 8, width: 28, height: 22))
ctx.restoreGState()

// Titre PONG 3D
func drawTitle(_ text: String, y: CGFloat, size: CGFloat, color: CGColor, glow: CGFloat) {
    let fontURL = URL(fileURLWithPath: "assets/fonts/Audiowide-Regular.ttf")
    var font: CTFont
    if let prov = CGDataProvider(url: fontURL as CFURL),
       let descs = CTFontManagerCreateFontDescriptorsFromURL(fontURL as CFURL) as? [CTFontDescriptor],
       let d = descs.first {
        font = CTFontCreateWithFontDescriptor(d, size, nil)
        _ = prov
    } else {
        font = CTFontCreateWithName("AvenirNext-Heavy" as CFString, size, nil)
    }
    let attrs: [NSAttributedString.Key: Any] = [
        .font: font,
        .foregroundColor: NSColor(cgColor: color) ?? .white
    ]
    let attr = NSAttributedString(string: text, attributes: attrs)
    let line = CTLineCreateWithAttributedString(attr)
    let bounds = CTLineGetBoundsWithOptions(line, [.useGlyphPathBounds])
    let x = (S - bounds.width) / 2 - bounds.minX
    ctx.saveGState()
    ctx.setShadow(offset: .zero, blur: glow, color: color)
    ctx.textPosition = CGPoint(x: x, y: y)
    CTLineDraw(line, ctx)
    ctx.setShadow(offset: .zero, blur: glow * 0.4, color: rgb(1, 1, 1, 0.8))
    ctx.textPosition = CGPoint(x: x, y: y)
    CTLineDraw(line, ctx)
    ctx.restoreGState()
}
drawTitle("PONG 3D", y: 700, size: 168, color: rgb(0.3, 1.0, 1.0), glow: 28)

// Cadre néon
ctx.setStrokeColor(rgb(1.0, 0.25, 0.85, 0.85))
ctx.setLineWidth(14)
ctx.stroke(CGRect(x: 28, y: 28, width: S - 56, height: S - 56).insetBy(dx: 6, dy: 6))
ctx.setStrokeColor(rgb(0.15, 0.95, 1.0, 0.6))
ctx.setLineWidth(6)
ctx.stroke(CGRect(x: 48, y: 48, width: S - 96, height: S - 96))

guard let img = ctx.makeImage() else { fputs("image\n", stderr); exit(1) }
let url = URL(fileURLWithPath: "assets/icon/pong3d-1024.png")
let dest = CGImageDestinationCreateWithURL(url as CFURL, "public.png" as CFString, 1, nil)!
CGImageDestinationAddImage(dest, img, nil)
if !CGImageDestinationFinalize(dest) { fputs("png\n", stderr); exit(1) }
print(url.path)
