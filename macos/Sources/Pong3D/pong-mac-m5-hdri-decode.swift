// Krackhead Productions.
// Lit le latlong.jpg que TextureLibrary charge déjà, et rend des demi-flottants linéaires.
// La texture de TextureLibrary est en storage private : les pixels ne se relisent pas sur le GPU.
// Le fichier est le même : TextureLibrary.hdriRoot + nom + "/latlong.jpg".
// Sortie largeur × hauteur × 4, prête pour KrackheadM5Ceiling.hdriFloat.
// Le JPEG est sRGB. La conversion vers le linéaire se fait ici. L'alpha reste 1.
//
//   if let half = KrackheadHdriDecode.linearHalf("hdri-stade") {
//       let tex = KrackheadM5Ceiling.hdriFloat(device, width: half.width, height: half.height, halfRGBA: half.rgba)
//   }

import CoreGraphics
import Foundation
import ImageIO

enum KrackheadHdriDecode {
    struct LinearHalf {
        var width: Int
        var height: Int
        var rgba: [UInt16]
    }

    /// `name` est le nom déjà passé à TextureLibrary.hdri. nil si le JPEG manque ou ne se décode pas.
    static func linearHalf(_ name: String) -> LinearHalf? {
        _ = TextureLibrary.hdri(name)
        let root = TextureLibrary.hdriRoot
        guard !root.isEmpty, !name.isEmpty else { return nil }
        let path = root + "/" + name + "/latlong.jpg"
        guard let src = CGImageSourceCreateWithURL(URL(fileURLWithPath: path) as CFURL, nil),
              let image = CGImageSourceCreateImageAtIndex(src, 0, nil) else { return nil }
        let width = image.width
        let height = image.height
        guard width > 0, height > 0 else { return nil }
        var bytes = [UInt8](repeating: 0, count: width * height * 4)
        let drew = bytes.withUnsafeMutableBytes { raw -> Bool in
            guard let ctx = CGContext(
                data: raw.baseAddress,
                width: width,
                height: height,
                bitsPerComponent: 8,
                bytesPerRow: width * 4,
                space: CGColorSpaceCreateDeviceRGB(),
                bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
            ) else { return false }
            ctx.draw(image, in: CGRect(x: 0, y: 0, width: width, height: height))
            return true
        }
        guard drew else { return nil }
        var rgba = [UInt16](repeating: 0, count: width * height * 4)
        for i in 0..<(width * height) {
            let o = i * 4
            rgba[o] = halfBits(linear(bytes[o]))
            rgba[o + 1] = halfBits(linear(bytes[o + 1]))
            rgba[o + 2] = halfBits(linear(bytes[o + 2]))
            rgba[o + 3] = halfBits(1)
        }
        return LinearHalf(width: width, height: height, rgba: rgba)
    }

    private static func linear(_ byte: UInt8) -> Float {
        let c = Float(byte) / 255
        if c <= 0.04045 { return c / 12.92 }
        return pow((c + 0.055) / 1.055, 2.4)
    }

    private static func halfBits(_ value: Float) -> UInt16 {
        Float16(value).bitPattern
    }
}
