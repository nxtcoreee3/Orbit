import Foundation

/// Cuts pictures and songs into messages for Orbit and sends lost pieces again. The messages are explained in Firmware/src/phone.cpp.
final class Outbox {
    /// What Orbit says about a song, and two reasons of our own.
    enum Answer: UInt8 { case none = 0, ready, saved, noCard, cardFull, notASong, failed, noAnswer = 100, closed }
    struct Song { let name: String, size: Int, read: (_ at: Int, _ count: Int) -> Data?, close: () -> Void }
    private static let ahead = 24 * 1024
    /// The longest message the connection takes.
    var room = 20

    // Pictures: the next one only goes out when Orbit has the last one, so a slow link means fewer pictures and never late ones.
    private var picture: [UInt8]?, at = 0, number = UInt8.random(in: 1...255), last: UInt8 = 0, sentAt = 0
    func free(_ now: Int) -> Bool { picture == nil && (sentAt == 0 || now - sentAt > 500) }
    var arrived: Bool { picture == nil && sentAt == 0 }
    func send(picture jpeg: Data) { guard !jpeg.isEmpty, jpeg.count <= 48 * 1024 else { return }; picture = [UInt8](jpeg); at = 0; sentAt = 0; number = number % 255 + 1 }
    func forget() { picture = nil; sentAt = 0 }

    // Songs
    private(set) var songs: [Song] = [], saved = 0, problem: Answer?
    private var id = UInt8.random(in: 1...255), state = Answer.none, next = 0, got = 0, movedAt = 0, offeredAt = 0
    var progress: Double { songs.first.map { Double(got) / Double(max(1, $0.size)) } ?? 0 }
    func clearResult() { saved = 0; problem = nil }
    func add(_ s: Song) { songs.append(s); problem = nil; if songs.count == 1 { begin() } }
    private func begin() { id = id % 255 + 1; state = .none; next = 0; got = 0; movedAt = 0; offeredAt = 0 }
    private func done(_ why: Answer) {
        songs.removeFirst().close(); if why == .saved { saved += 1 } else { problem = why }
        if why == .saved || why == .notASong { begin() } else { songs.forEach { $0.close() }; songs = [] }
    }
    /// Ends everything. Returns the message that tells Orbit.
    func cancel(_ why: Answer?) -> Data? { guard !songs.isEmpty else { return nil }; songs.forEach { $0.close() }; songs = []; problem = why; return Data([9, id, 0, 0, 0, 0]) }
    /// The offer of a song, repeated until Orbit answers. It has to arrive, so it goes out with a receipt.
    func offer(_ now: Int) -> Data? {
        guard let s = songs.first else { return nil }; if movedAt == 0 { movedAt = now }
        if now - movedAt > 12000 { done(.noAnswer); return nil }
        guard state == .none, offeredAt == 0 || now - offeredAt >= 1500 else { return nil }
        offeredAt = now; return Data([9, id] + Self.four(s.size) + Self.fit(s.name, min(71, room - 6)))
    }
    /// Long names lose their end but keep the ending that says what kind of file it is.
    static func fit(_ name: String, _ most: Int) -> [UInt8] {
        if name.utf8.count <= most { return [UInt8](name.utf8) }
        let dot = name.lastIndex(of: "."), end = dot.map { String(name[$0...]) }.flatMap { $0.count <= 5 ? $0 : nil } ?? ""; var s = name.dropLast(end.count)
        while !s.isEmpty, s.utf8.count + end.utf8.count > most { s = s.dropLast() }
        return [UInt8](s.utf8) + [UInt8](end.utf8)
    }
    private static func four(_ v: Int) -> [UInt8] { (0..<4).map { UInt8(truncatingIfNeeded: v >> (8 * $0)) } }

    /// The next piece, or nothing right now. Call sent() once it is on its way.
    func peek(_ now: Int) -> Data? {
        if let p = picture { let n = min(room - 6, p.count - at); return Data([8, number, UInt8(at & 255), UInt8(at >> 8), UInt8(p.count & 255), UInt8(p.count >> 8)] + p[at..<at + n]) }
        guard let s = songs.first, state == .ready else { return nil }
        if next > got, now - max(movedAt, sentAt) > 700 { next = got; sentAt = now }  // a piece got lost: go on from what has arrived
        guard next < s.size, next - got < Self.ahead else { return nil }
        let n = min(room - 6, s.size - next); guard let d = s.read(next, n), d.count == n else { done(.failed); return nil }
        return Data([10, id] + Self.four(next)) + d
    }
    func sent(_ m: Data, _ now: Int) {
        let b = [UInt8](m.prefix(6))
        if b[0] == 8 { at += m.count - 6; if let p = picture, at >= p.count { picture = nil; sentAt = last == number ? 0 : now } }
        else if b[0] == 10, b[1] == id { next = max(next, (Int(b[2]) | Int(b[3]) << 8 | Int(b[4]) << 16 | Int(b[5]) << 24) + m.count - 6) }
    }
    /// Orbit's status message.
    func status(_ v: [UInt8], _ now: Int) {
        guard v.count >= 15 else { return }
        last = v[8]; if picture == nil, songs.isEmpty, last == number { sentAt = 0 }
        guard !songs.isEmpty, v[10] == id, let s = Answer(rawValue: v[9]) else { return }
        let g = Int(v[11]) | Int(v[12]) << 8 | Int(v[13]) << 16 | Int(v[14]) << 24
        if s == .ready { if state != .ready || g > got { movedAt = now; got = g; next = max(next, g) }; state = .ready } else if s != .none { done(s) }
    }
}
