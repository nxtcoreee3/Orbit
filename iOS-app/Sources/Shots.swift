import Photos
import SwiftUI

/// Puts a screenshot together from the pieces Orbit sends. The messages are explained in Firmware/src/phone.cpp.
struct Letter {
    enum Answer: UInt8 { case send = 0, saved, cannot, kept }
    private var number: UInt8 = 0, size = 0, told = Answer.send, askedAt = Date.distantPast
    private(set) var data = Data()
    var whole: Bool { size > 0 && data.count == size }

    /// What to answer, or nil. `done` is called once, when the last piece is there; its result is the answer then.
    mutating func take(_ v: [UInt8], done: (Data) -> Answer) -> Data? {
        func number24(_ i: Int) -> Int { Int(v[i]) | Int(v[i + 1]) << 8 | Int(v[i + 2]) << 16 }
        if v.count >= 5, v[0] == 0xA9 {
            let n = number24(2); guard n > 0, n < 400_000 else { return answer(.cannot) }
            if v[1] != number || n != size { number = v[1]; size = n; data = Data(); told = .send }
            return answer(told)
        }
        guard v.count > 5, v[0] == 0xAA, v[1] == number, size > 0, !whole else { return nil }
        let at = number24(2)
        if at != data.count || at + v.count - 5 > size {  // a piece got lost: once more from there
            guard at > data.count, askedAt.timeIntervalSinceNow < -0.3 else { return nil }
            askedAt = .now; return answer(.send)
        }
        data.append(contentsOf: v[5...]); guard whole else { return nil }
        told = done(data); return answer(told)
    }
    /// For a result that is only known later. Nil when the next one has already begun.
    mutating func settle(_ n: UInt8, _ a: Answer) -> Data? { guard n == number, whole else { return nil }; told = a; return answer(a) }
    private func answer(_ a: Answer) -> Data { let n = data.count; return Data([16, number, a.rawValue, UInt8(n & 255), UInt8(n >> 8 & 255), UInt8(n >> 16 & 255)]) }
}

/// Screenshots of Orbit go to Photos. Until iOS allows that they wait in a folder, because the question only appears while the app is open.
final class Shots: ObservableObject {
    @Published private(set) var note: String?
    private var letter = Letter(), hide: DispatchWorkItem?, moving = Set<URL>()
    private let folder = URL.applicationSupportDirectory.appending(path: "Screenshots")
    private var status: PHAuthorizationStatus { PHPhotoLibrary.authorizationStatus(for: .addOnly) }

    /// True when it was a piece of a screenshot.
    func take(_ v: [UInt8], isOpen: Bool, send: @escaping (Data) -> Void) -> Bool {
        guard let kind = v.first, kind == 0xA9 || kind == 0xAA else { return false }
        if let a = letter.take(v, done: { arrived($0, number: v[1], isOpen: isOpen, send: send) }) { send(a) }
        return true
    }
    /// Runs while `letter` is being changed, so it must not touch it. The answer that comes later may.
    private func arrived(_ d: Data, number: UInt8, isOpen: Bool, send: @escaping (Data) -> Void) -> Letter.Answer {
        guard UIImage(data: d) != nil else { return .cannot }
        switch status {
        case .authorized, .limited, .notDetermined:
            try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            let name = Date().formatted(.verbatim("\(year: .defaultDigits)\(month: .twoDigits)\(day: .twoDigits)_\(hour: .twoDigits(clock: .twentyFourHour, hourCycle: .zeroBased))\(minute: .twoDigits)\(second: .twoDigits)", timeZone: .current, calendar: .init(identifier: .gregorian)))
            guard (try? d.write(to: folder.appending(path: "Orbit_\(name).png"))) != nil else { return .cannot }
            if status == .notDetermined, !isOpen { return .kept }
            store { [weak self] ok in if let a = self?.letter.settle(number, ok ? .saved : .cannot) { send(a) } }
            return status == .notDetermined ? .kept : .send  // `send` with everything there means: wait a moment
        default: say("Allow Orbit Link to add photos in the iPhone's Settings to get screenshots."); return .cannot
        }
    }
    /// Moves everything that waits into Photos. Also called whenever the app opens.
    func store(_ then: @escaping (Bool) -> Void = { _ in }) {
        let files = ((try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: nil)) ?? []).filter { $0.pathExtension == "png" && !moving.contains($0) }; guard !files.isEmpty else { return }; moving.formUnion(files)
        PHPhotoLibrary.requestAuthorization(for: .addOnly) { s in
            guard s == .authorized || s == .limited else { return DispatchQueue.main.async { self.moving.subtract(files); files.forEach { try? FileManager.default.removeItem(at: $0) }; self.say("Allow Orbit Link to add photos in the iPhone's Settings to get screenshots."); then(false) } }
            PHPhotoLibrary.shared().performChanges({ for f in files { PHAssetCreationRequest.forAsset().addResource(with: .photo, fileURL: f, options: nil) } }) { ok, _ in
                DispatchQueue.main.async { self.moving.subtract(files); if ok { files.forEach { try? FileManager.default.removeItem(at: $0) } }; self.say(ok ? "Screenshot saved in Photos" : "The screenshot could not be saved"); then(ok) }
            }
        }
    }
    private func say(_ s: String) {
        note = s; hide?.cancel(); let h = DispatchWorkItem { [weak self] in self?.note = nil }; hide = h
        DispatchQueue.main.asyncAfter(deadline: .now() + 5, execute: h)
    }
}

/// Tells for a few seconds that a screenshot has arrived.
struct ShotNote: View {
    @ObservedObject var shots: Shots
    var body: some View {
        ZStack {
            if let note = shots.note {
                Label(note, systemImage: "camera.viewfinder").font(.callout.weight(.semibold)).foregroundStyle(.white).padding(.horizontal, 18).padding(.vertical, 14)
                    .background(Color(red: 0.15, green: 0.19, blue: 0.29), in: RoundedRectangle(cornerRadius: 16)).padding(.horizontal, 20).padding(.bottom, 12).transition(.move(edge: .bottom).combined(with: .opacity))
            }
        }
        .animation(.easeOut(duration: 0.25), value: shots.note)
    }
}
