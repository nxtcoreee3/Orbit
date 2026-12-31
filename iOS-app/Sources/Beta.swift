import Foundation

/// The Beta Projects that need the phone: its camera, its songs and Spotify. Orbit says which one is open.
final class Beta: ObservableObject {
    enum See: UInt8 { case nothing, camera, screen, songs, spotify }
    @Published private(set) var see = See.nothing
    /// For the song card.
    struct Sending: Equatable { var name = "", more = 0, part = 0.0 }
    @Published private(set) var sending: Sending?
    @Published private(set) var result: String?
    @Published var opening = false
    /// What Orbit's dial asks for: zoom, recording. See aim() in Firmware/src/phone.h.
    private(set) var level = 0, on = 0
    var aimed: ((_ pressed: Bool) -> Void)?
    let spotify = Spotify()
    private let outbox = Outbox()
    private var presses: UInt8 = 0, report = Data([7, 0, 10, 0, 0, 0]), reportedAt = 0, cover: Data?, coverTries = 0, pump: Timer?
    /// Set by Link: `order` arrives for sure, `quick` says false when there is no room right now.
    var order: (Data) -> Void = { _ in }, quick: (Data) -> Bool = { _ in false }, room: () -> Int = { 20 }
    private var now: Int { Int(ProcessInfo.processInfo.systemUptime * 1000) }

    init() {
        spotify.tell = { [weak self] m in guard let self, self.see == .spotify else { return }; self.order(m.count > self.room() ? m.prefix(self.room()) : m) }
        spotify.cover = { [weak self] in self?.cover = $0; self?.coverTries = 0 }
    }
    func status(_ v: [UInt8]) {
        let what = v.count >= 15 ? See(rawValue: v[4]) ?? .nothing : .nothing, n = v.count >= 15 ? v[6] : 0, pressed = what == see && n != presses; presses = n
        if v.count >= 15 { level = Int(v[5]); on = Int(v[7]); outbox.status(v, now); show() }
        if what != see { open(what) }
        if pressed, see == .spotify { spotify.order(on, volume: level) }
        if see != .nothing { aimed?(pressed) }
        go()
    }
    /// The link is gone.
    func closed() { if see != .nothing { open(.nothing) } }
    private func open(_ what: See) {
        if see == .spotify { spotify.stop() }; if see == .songs { _ = outbox.cancel(.closed) }
        see = what; outbox.forget(); outbox.clearResult(); cover = nil; result = nil; reportedAt = 0; report = Data([7, what == .screen ? 3 : 0, 10, 0, 0, 0]); show(); pump?.invalidate(); pump = nil  // 3: an iPhone does not let an app share the whole screen this simply
        guard what != .nothing else { return }; if what == .spotify { spotify.start() }
        let t = Timer(timeInterval: 0.04, repeats: true) { [weak self] _ in self?.tick() }; RunLoop.main.add(t, forMode: .common); pump = t
    }
    private func tick() {
        if see == .camera || see == .screen, now - reportedAt > 1000 { reportedAt = now; order(report) }
        if let c = cover, outbox.free(now) { if (coverTries > 0 && outbox.arrived) || coverTries >= 5 { cover = nil } else { coverTries += 1; outbox.send(picture: c) } }
        go()
    }
    /// Sends as much as fits right now. Link calls it again when there is room for more.
    func go() {
        guard see != .nothing else { return }; outbox.room = max(20, min(244, room())); if let o = outbox.offer(now) { order(o) }; if !outbox.songs.isEmpty || sending != nil { show() }
        while let m = outbox.peek(now), quick(m) { outbox.sent(m, now) }
    }

    /// 0 waits for a tap in the app, 1 live, 2 not allowed.
    func report(_ state: UInt8, zoom: Double = 1, photos: Int = 0, seconds: Int = 0) {
        let m = Data([7, state, UInt8(min(255, (zoom * 10).rounded())), UInt8(photos & 255), UInt8(seconds & 255), UInt8(seconds >> 8 & 255)]); guard see != .nothing, m != report else { return }; report = m; reportedAt = now; order(m)
    }
    var pictureWanted: Bool { see == .camera && outbox.free(now) }
    func send(picture: Data) { if see == .camera { outbox.send(picture: picture); go() } }

    func cancelSongs() { if let m = outbox.cancel(nil) { order(m) }; show() }
    func add(_ files: [URL]) {
        opening = true; result = nil
        DispatchQueue.global(qos: .userInitiated).async {
            for u in files { let s = Self.song(u); DispatchQueue.main.async { if let s { if self.see == .songs { self.outbox.add(s); self.go() } else { s.close() } } else { self.result = "That file could not be opened." } } }
            DispatchQueue.main.async { self.opening = false; self.show() }
        }
    }
    /// A copy, because the picked file may live in iCloud and may only be read for a moment.
    private static func song(_ u: URL) -> Outbox.Song? {
        let mine = u.startAccessingSecurityScopedResource(); defer { if mine { u.stopAccessingSecurityScopedResource() } }
        let copy = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString); guard (try? FileManager.default.copyItem(at: u, to: copy)) != nil, let f = try? FileHandle(forReadingFrom: copy), let end = try? f.seekToEnd(), end > 0 else { return nil }
        return Outbox.Song(name: u.lastPathComponent, size: Int(end), read: { at, n in (try? f.seek(toOffset: UInt64(at))).flatMap { try? f.read(upToCount: n) } }, close: { try? f.close(); try? FileManager.default.removeItem(at: copy) })
    }
    private func show() {
        let s = outbox.songs.first.map { Sending(name: $0.name, more: outbox.songs.count - 1, part: (outbox.progress * 200).rounded() / 200) }; if s != sending { sending = s }
        guard s == nil else { return }
        let r: String? = switch outbox.problem {
        case .noCard: "There is no SD card in your T-Embed."
        case .cardFull: "The SD card in your T-Embed is full."
        case .notASong: "That file is not an MP3 or WAV file Orbit can play."
        case .noAnswer: "Your T-Embed did not answer. Try again."
        case .closed: "iPod Mode was closed before the song was finished."
        case .some: "The song could not be saved. Try again."
        case nil: outbox.saved == 0 ? result : outbox.saved == 1 ? "The song is on your T-Embed." : "\(outbox.saved) songs are on your T-Embed."
        }
        if r != result { result = r }
    }
    #if DEBUG
    func demo(_ s: See) { see = s; if s == .songs { sending = Sending(name: "Lantern Walk.mp3", more: 2, part: 0.4) } }
    #endif
}
