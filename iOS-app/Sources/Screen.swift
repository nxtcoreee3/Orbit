import CoreGraphics
import Foundation

/// The live screen from the T-Embed. The other half, with the message format, is Firmware/src/screenpkt.h.
struct ScreenDecoder {
    enum Result { case nothing, picture, lost, off }  // lost: a full picture has to be asked for. off: Orbit does not share its screen
    static let width = 320, height = 170, total = width * height
    private(set) var pixels = [UInt32](repeating: 0xFF000000, count: total)  // red in the lowest byte
    private var next = -1  // the number the next message must have, -1 while waiting for a full picture

    mutating func reset() { next = -1 }

    mutating func take(_ message: Data) -> Result {
        let d = [UInt8](message)
        guard d.count >= 4 else { return .nothing }
        let seq = Int(d[0]), flags = d[1]
        if flags & 8 != 0 { next = -1; return .off }
        if flags & 1 != 0 { next = seq }
        if next < 0 { return .nothing }
        if seq != next { next = -1; return .lost }
        next = (seq + 1) & 255
        var p = Int(d[2]) | Int(d[3]) << 8, i = 4
        while i < d.count {
            let c = Int(d[i]), op = c >> 6; var n = (c & 63) + 1
            i += 1
            if n == 63 { guard i + 1 <= d.count else { break }; n = Int(d[i]) + 63; i += 1 } else if n == 64 { guard i + 2 <= d.count else { break }; n = Int(d[i]) | Int(d[i + 1]) << 8; i += 2 }
            if p + n > Self.total || (op == 1 && p < 1) || (op == 2 && p < Self.width) || (op == 3 && i + n * 2 > d.count) { next = -1; return .lost }
            switch op {
            case 1: let v = pixels[p - 1]; for k in 0..<n { pixels[p + k] = v }
            case 2: for k in p..<(p + n) { pixels[k] = pixels[k - Self.width] }
            case 3: for k in 0..<n { pixels[p + k] = Self.color(UInt32(d[i + k * 2]) << 8 | UInt32(d[i + k * 2 + 1])) }; i += n * 2
            default: break
            }
            p += n
        }
        return flags & 2 != 0 ? .picture : .nothing
    }
    private static func color(_ v: UInt32) -> UInt32 {
        let r = v >> 11, g = v >> 5 & 63, b = v & 31
        return 0xFF000000 | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2)
    }

    func image() -> CGImage? {
        let bytes = pixels.withUnsafeBytes { Data($0) }
        guard let source = CGDataProvider(data: bytes as CFData) else { return nil }
        return CGImage(width: Self.width, height: Self.height, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: Self.width * 4, space: CGColorSpace(name: CGColorSpace.sRGB)!,
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipLast.rawValue), provider: source, decode: nil, shouldInterpolate: true, intent: .defaultIntent)
    }
}

/// The eight lights around the T-Embed's dial, as they shine right now. Empty while Orbit does not tell, the first one is on the right.
final class Ring: ObservableObject {
    struct Light: Equatable { var red = 0.0, green = 0.0, blue = 0.0, glow = 0.0 }
    @Published var colors: [Light] = []
    /// The lights look much brighter than their numbers, so dark colours are lifted and keep their hue.
    static func color(_ v: UInt16) -> Light {
        let r = Double(v >> 11) / 31, g = Double(v >> 5 & 63) / 63, b = Double(v & 31) / 31, most = max(r, g, b)
        return most == 0 ? Light() : Light(red: r / most, green: g / most, blue: b / most, glow: pow(most, 0.45))
    }
}

/// What the app shows of it. Apart from `Link`, so a new picture only redraws the picture.
final class LiveScreen: ObservableObject {
    enum State { case off, waiting, live, notShared, old }  // old: this Orbit has no live screen yet
    @Published var state: State = .off
    @Published var image: CGImage?
    var decoder = ScreenDecoder()
    func start() { decoder.reset(); state = .waiting }
    func stop() { decoder.reset(); image = nil; state = .off }
}
