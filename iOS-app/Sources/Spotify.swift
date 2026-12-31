import AuthenticationServices
import CryptoKit
import UIKit

/// A remote control for Spotify: asks what is playing, tells Orbit, and passes Orbit's orders on. You sign in on Spotify's own page (PKCE), so the app never sees a password. The music itself never comes here.
final class Spotify: NSObject, ObservableObject, ASWebAuthenticationPresentationContextProviding {
    static var accounts = "https://accounts.spotify.com", api = "https://api.spotify.com/v1"
    static let back = "orbitlink://spotify"
    private enum News: UInt8 { case signedOut, idle, song, refused, silent }
    private struct Refused: Error { let code: Int, body: String }

    @Published private(set) var signedIn = false
    @Published private(set) var error: String?
    var tell: (Data) -> Void = { _ in }, cover: (Data) -> Void = { _ in }
    var client: String { UserDefaults.standard.string(forKey: "spotifyClient") ?? "" }
    private var on = false, token: String?, ends = Date.distantPast, quiet = Date.distantPast, refused = Date.distantPast, shown: String?, turn: Task<Void, Never>?, work: Task<Void, Never>?, page: ASWebAuthenticationSession?
    override init() { super.init(); signedIn = Self.key != nil }

    func presentationAnchor(for s: ASWebAuthenticationSession) -> ASPresentationAnchor { UIApplication.shared.connectedScenes.compactMap { ($0 as? UIWindowScene)?.keyWindow }.first ?? ASPresentationAnchor() }
    static func signInPage(client: String, verifier: String, state: String) -> URL {
        var u = URLComponents(string: accounts + "/authorize")!
        u.queryItems = ["client_id": client, "response_type": "code", "redirect_uri": back, "state": state, "scope": "user-read-playback-state user-modify-playback-state", "code_challenge_method": "S256", "code_challenge": web64(Data(SHA256.hash(data: Data(verifier.utf8))))].map { URLQueryItem(name: $0.key, value: $0.value) }
        return u.url!
    }
    func signIn(_ client: String) {
        guard client.range(of: "^[0-9a-zA-Z]{20,64}$", options: .regularExpression) != nil else { error = "Paste the Client ID first."; return }
        UserDefaults.standard.set(client, forKey: "spotifyClient"); error = nil; let verifier = Self.random(64), state = Self.random(16)
        let s = ASWebAuthenticationSession(url: Self.signInPage(client: client, verifier: verifier, state: state), callbackURLScheme: "orbitlink") { [weak self] url, _ in
            guard let self, let url else { return }  // closed by the user
            Task { @MainActor in await self.answer(url, verifier: verifier, state: state) }
        }
        s.presentationContextProvider = self; page = s; if !s.start() { error = "The sign-in page did not open. Try again." }
    }
    @MainActor func answer(_ url: URL, verifier: String, state: String) async {
        let q = URLComponents(url: url, resolvingAgainstBaseURL: false)?.queryItems ?? []; func get(_ n: String) -> String? { q.first { $0.name == n }?.value }
        guard get("state") == state else { return }  // not an answer to our question
        guard let code = get("code") else { error = get("error") == "access_denied" ? nil : "Spotify did not let you sign in. Check the Client ID and the redirect address."; return }
        do { accept(try await ask(["grant_type": "authorization_code", "code": code, "redirect_uri": Self.back, "client_id": client, "code_verifier": verifier])); error = nil; shown = nil; if on { again(0) } }
        catch is Refused { error = "Spotify did not accept the sign-in. Check the Client ID and try again." } catch { self.error = "Spotify could not be reached. Try again." }
    }
    func signOut() { token = nil; Self.key = nil; signedIn = false; error = nil; if on { news(.signedOut) } }
    func start() { on = true; shown = nil; again(0) }
    func stop() { on = false; turn?.cancel() }

    func order(_ what: Int, volume: Int) {
        let all = [1: ("PUT", "/me/player/play"), 2: ("PUT", "/me/player/pause"), 3: ("POST", "/me/player/next"), 4: ("POST", "/me/player/previous"), 5: ("PUT", "/me/player/volume?volume_percent=\(max(0, min(100, volume)))")]
        guard signedIn, let o = all[what] else { return }; let before = work
        work = Task { @MainActor in  // one after the other
            await before?.value; do { _ = try await call(o.0, o.1) } catch let e as Refused where e.body.contains("PREMIUM_REQUIRED") { refused = Date() + 8; news(.refused) } catch { }  // the next look shows what is true
            again(what == 5 ? 1.5 : 0.5)
        }
    }
    private func again(_ s: Double) { turn?.cancel(); guard on else { return }; turn = Task { @MainActor in if s > 0 { try? await Task.sleep(for: .seconds(s)) }; if !Task.isCancelled { await look() } } }
    @MainActor private func look() async {
        guard on else { return }
        do { if !signedIn { news(.signedOut) } else if Date() < refused { news(.refused) } else if Date() < quiet { news(.silent) } else { try await show(try await call("GET", "/me/player?additional_types=track,episode")) } }
        catch let e as Refused { news(e.code == 401 || !signedIn ? .signedOut : e.code == 403 ? .refused : .silent) } catch { if Task.isCancelled { return }; news(.silent) }
        again(5)
    }
    @MainActor private func show(_ p: [String: Any]?) async throws {
        guard let p, let item = p["item"] as? [String: Any] else { news(.idle); return }
        let device = p["device"] as? [String: Any], volume = device?["supports_volume"] as? Bool == false ? 255 : device?["volume_percent"] as? Int ?? 255, name = item["name"] as? String ?? ""
        say(0, name); say(1, (item["artists"] as? [[String: Any]])?.compactMap { $0["name"] as? String }.joined(separator: ", ") ?? (item["show"] as? [String: Any])?["name"] as? String ?? "")
        news(.song, playing: p["is_playing"] as? Bool ?? false, volume: volume, at: (p["progress_ms"] as? Int ?? 0) / 1000, length: (item["duration_ms"] as? Int ?? 0) / 1000)
        let id = item["uri"] as? String ?? name; guard id != shown else { return }
        let images = (((item["album"] as? [String: Any])?["images"] ?? item["images"]) as? [[String: Any]] ?? []).sorted { $0["width"] as? Int ?? 0 < $1["width"] as? Int ?? 0 }
        if let u = ((images.first { $0["width"] as? Int ?? 0 >= 104 } ?? images.last)?["url"] as? String).flatMap(URL.init) { guard let (d, _) = try? await URLSession.shared.data(from: u) else { return }; if let j = Self.small(d) { cover(j) } }  // tried again with the next look
        shown = id
    }
    static func small(_ d: Data) -> Data? {
        guard let i = UIImage(data: d), i.size.width > 8, i.size.height > 8 else { return nil }; let k = 104 / min(i.size.width, i.size.height), w = i.size.width * k, h = i.size.height * k, f = UIGraphicsImageRendererFormat(); f.scale = 1; f.opaque = true
        return UIGraphicsImageRenderer(size: CGSize(width: 104, height: 104), format: f).image { _ in i.draw(in: CGRect(x: (104 - w) / 2, y: (104 - h) / 2, width: w, height: h)) }.jpegData(compressionQuality: 0.7)
    }
    private func news(_ s: News, playing: Bool = false, volume: Int = 255, at: Int = 0, length: Int = 0) { let a = min(at, 65535), l = min(length, 65535); tell(Data([12, s.rawValue, playing ? 1 : 0, UInt8(clamping: volume), UInt8(a & 255), UInt8(a >> 8), UInt8(l & 255), UInt8(l >> 8)])) }
    private func say(_ which: UInt8, _ s: String) { var t = s; while t.utf8.count > 150 { t.removeLast() }; tell(Data([11, which]) + Data(t.utf8)) }

    // Talking to Spotify
    @MainActor private func call(_ how: String, _ path: String) async throws -> [String: Any]? {
        for tries in 0... {
            if token == nil || Date() > ends { try await refresh() }
            var r = URLRequest(url: URL(string: Self.api + path)!, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 8); r.httpMethod = how; r.setValue("Bearer " + (token ?? ""), forHTTPHeaderField: "Authorization"); if how != "GET" { r.httpBody = Data(); r.setValue("0", forHTTPHeaderField: "Content-Length") }
            let (d, a) = try await URLSession.shared.data(for: r), h = a as? HTTPURLResponse, code = h?.statusCode ?? 0
            if code == 401, tries == 0 { token = nil; continue }
            if code == 429 { quiet = Date() + (h?.value(forHTTPHeaderField: "Retry-After").flatMap(Double.init) ?? 30) }
            if code >= 400 { throw Refused(code: code, body: String(decoding: d, as: UTF8.self)) }
            return try? JSONSerialization.jsonObject(with: d) as? [String: Any]
        }
        return nil
    }
    @MainActor private func refresh() async throws {
        guard let k = Self.key else { throw Refused(code: 401, body: "") }
        do { accept(try await ask(["grant_type": "refresh_token", "refresh_token": k, "client_id": client])) }
        catch let e as Refused where e.code == 400 || e.code == 401 { Self.key = nil; signedIn = false; error = "Spotify ended the sign-in. Please connect again."; throw Refused(code: 401, body: "") }
    }
    @MainActor private func ask(_ form: [String: String]) async throws -> [String: Any] {
        var r = URLRequest(url: URL(string: Self.accounts + "/api/token")!, timeoutInterval: 8); r.httpMethod = "POST"; r.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        let safe = CharacterSet(charactersIn: "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~"); r.httpBody = Data(form.map { $0.key + "=" + ($0.value.addingPercentEncoding(withAllowedCharacters: safe) ?? "") }.joined(separator: "&").utf8)
        let (d, a) = try await URLSession.shared.data(for: r), code = (a as? HTTPURLResponse)?.statusCode ?? 0; if code >= 400 { throw Refused(code: code, body: "") }
        guard let o = try JSONSerialization.jsonObject(with: d) as? [String: Any], o["access_token"] is String else { throw Refused(code: 500, body: "") }; return o
    }
    @MainActor private func accept(_ t: [String: Any]) { token = t["access_token"] as? String; ends = Date() + Double((t["expires_in"] as? Int ?? 3600) - 60); if let r = t["refresh_token"] as? String { Self.key = r }; signedIn = Self.key != nil }
    private static func web64(_ d: Data) -> String { d.base64EncodedString().replacingOccurrences(of: "+", with: "-").replacingOccurrences(of: "/", with: "_").replacingOccurrences(of: "=", with: "") }
    private static func random(_ n: Int) -> String { web64(Data((0..<n).map { _ in UInt8.random(in: 0...255) })) }

    /// The sign-in is kept in the Keychain, on this iPhone only.
    private static var key: String? {
        get { var o: AnyObject?; return SecItemCopyMatching(item.merging([kSecReturnData: true]) { $1 } as CFDictionary, &o) == errSecSuccess ? (o as? Data).map { String(decoding: $0, as: UTF8.self) } : nil }
        set { SecItemDelete(item as CFDictionary); if let v = newValue { SecItemAdd(item.merging([kSecValueData: Data(v.utf8), kSecAttrAccessible: kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly]) { $1 } as CFDictionary, nil) } }
    }
    private static let item: [CFString: Any] = [kSecClass: kSecClassGenericPassword, kSecAttrService: "orbit-spotify"]
}
