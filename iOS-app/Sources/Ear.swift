import AVFoundation

/// Plays the voices Orbit hears on its radio, on this phone or whatever earphones it uses.
/// A message is {0xA5, number, value low, value high, index, 240 samples of IMA ADPCM}, 30 ms at 8 kHz. See sound() in Firmware/src/phone.cpp.
final class Ear: ObservableObject {
    /// Where it plays, for example "AirPods Pro". Nil while Orbit does not want to be heard here.
    @Published private(set) var place: String?
    private let engine = AVAudioEngine(), node = AVAudioPlayerNode(), format = AVAudioFormat(standardFormatWithSampleRate: 8000, channels: 1)!
    private var pending = 0, round = 0, watcher: NSObjectProtocol?

    static func isVoice(_ d: Data) -> Bool { d.count == 125 && d.first == 0xA5 }

    /// False when this phone cannot play now, so Orbit keeps using its own speaker.
    func open() -> Bool {
        guard place == nil else { return true }
        if node.engine == nil { engine.attach(node); engine.connect(node, to: engine.mainMixerNode, format: format) }
        guard run() else { return false }
        watcher = NotificationCenter.default.addObserver(forName: AVAudioSession.routeChangeNotification, object: nil, queue: .main) { [weak self] _ in self?.look() }
        look(); return true
    }
    func close() {
        guard place != nil else { return }
        place = nil; round += 1; pending = 0; node.stop(); engine.stop()
        if let watcher { NotificationCenter.default.removeObserver(watcher) }; watcher = nil
        try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation)
    }
    private func run() -> Bool {
        round += 1; pending = 0; node.stop()
        do {
            // Together with other sound, because iOS lets an app start that way in the background
            try AVAudioSession.sharedInstance().setCategory(.playback, mode: .default, options: [.mixWithOthers, .duckOthers])
            try AVAudioSession.sharedInstance().setActive(true); try engine.start(); node.play(); return true
        } catch { return false }
    }
    private func look() { place = AVAudioSession.sharedInstance().currentRoute.outputs.first?.portName ?? "this iPhone" }

    func take(_ d: Data) {
        guard place != nil, Self.isVoice(d), engine.isRunning || run() else { return }  // iOS stops the engine when earphones come or go
        if pending == 0 { play([Float](repeating: 0, count: 960)) }  // a little in hand, because Bluetooth is not even
        if pending < 20 { play(Self.decode([UInt8](d))) }
    }
    private func play(_ s: [Float]) {
        guard let b = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(s.count)), let to = b.floatChannelData?[0] else { return }
        b.frameLength = b.frameCapacity; for i in s.indices { to[i] = s[i] }
        pending += 1; let mine = round
        node.scheduleBuffer(b, completionCallbackType: .dataConsumed) { [weak self] _ in DispatchQueue.main.async { if let self, self.round == mine { self.pending -= 1 } } }
    }
    static func decode(_ b: [UInt8]) -> [Float] {
        var value = Int(Int16(bitPattern: UInt16(b[2]) | UInt16(b[3]) << 8)), index = min(88, Int(b[4])), out: [Float] = []; out.reserveCapacity(240)
        for byte in b[5...] { for n in [Int(byte & 15), Int(byte >> 4)] {
            let s = steps[index]; var d = s >> 3; if n & 4 != 0 { d += s }; if n & 2 != 0 { d += s >> 1 }; if n & 1 != 0 { d += s >> 2 }
            value = max(-32768, min(32767, value + (n & 8 != 0 ? -d : d))); index = max(0, min(88, index + ((n & 7) < 4 ? -1 : ((n & 7) - 3) * 2))); out.append(Float(value) / 32768)
        } }
        return out
    }
    private static let steps = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
}
