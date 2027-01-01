import ActivityKit
import SwiftUI
import UniformTypeIdentifiers

private let night = Color(red: 0.03, green: 0.04, blue: 0.08), card = Color(red: 0.08, green: 0.10, blue: 0.17)
private let blue = Color(red: 0.36, green: 0.55, blue: 1), gold = Color(red: 1, green: 0.76, blue: 0.27), green = Color(red: 0.29, green: 0.87, blue: 0.5)

struct ContentView: View {
    @ObservedObject var link: Link
    @ObservedObject var sensors: Sensors
    @AppStorage("shareLocation") private var shareLocation = true
    @AppStorage("shareMotion") private var shareMotion = true
    @AppStorage("island") private var island = true
    @Environment(\.openURL) private var openURL
    @Environment(\.scenePhase) private var phase
    @State private var watch = false
    @State private var settings = false
    private var on: Bool { link.state == .connected }

    var body: some View {
        ScrollView {
            VStack(spacing: 24) {
                if on, let typing = link.typing { TypeCard(link: link, typing: typing).id(typing.kind) }
                Planet(state: link.state).frame(height: 210)
                VStack(spacing: 8) {
                    Text(title).font(.title.bold())
                    Text(detail).foregroundStyle(.secondary).multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
                }
                mainButton
                if on { EarCard(ear: link.ear) }
                if on { BetaCard(beta: link.beta, spotify: link.beta.spotify) { settings = true } }
                if on { LiveCard(link: link, screen: link.screen) { watch = $0; link.watch($0) }; readings }
                sharing
                Text("Your data goes straight to your T-Embed over Bluetooth. It is not stored or sent anywhere else. Only Spotify Remote uses the internet, to talk to Spotify.")
                    .font(.footnote).foregroundStyle(.secondary).multilineTextAlignment(.center)
            }
            .padding(.horizontal, 20).padding(.vertical, 16).frame(maxWidth: 520).frame(maxWidth: .infinity)
        }
        .overlay(alignment: .topTrailing) {
            Button { settings = true } label: { Image(systemName: "gearshape.fill").font(.title3).foregroundStyle(.white).frame(width: 48, height: 48).background(card, in: Circle()) }.accessibilityLabel("Settings").padding(.trailing, 16).padding(.top, 4)
        }
        .overlay(alignment: .bottom) { ShotNote(shots: link.shots) }
        .sheet(isPresented: $settings) { SettingsSheet(spotify: link.beta.spotify) }
        .background(night.ignoresSafeArea()).tint(blue)
        .onAppear { sensors.shareLocation = shareLocation; sensors.shareMotion = shareMotion }
        .onChange(of: phase) { if phase == .background { link.watch(false) } else if phase == .active, watch { link.watch(true) }; link.appIsOpen = phase == .active }
        .onChange(of: island) { link.showIsland() }
        .onChange(of: shareLocation) { sensors.shareLocation = shareLocation }
        .onChange(of: shareMotion) { sensors.shareMotion = shareMotion }
    }

    private var title: String {
        switch link.state {
        case .off: "Connect to Orbit"
        case .bluetoothOff: "Bluetooth is off"
        case .notAllowed: "Bluetooth is not allowed"
        case .searching: "Looking for Orbit"
        case .connecting: "Connecting"
        case .pairing: "Tap Pair"
        case .connected: "Connected"
        case .needsForget: "Pair again"
        }
    }
    private var detail: String {
        switch link.state {
        case .off: "On your T-Embed, open Orbit and choose Phone Link. Then tap Connect."
        case .bluetoothOff: "Turn on Bluetooth in Control Center. Orbit Link connects by itself after that."
        case .notAllowed: "Allow Bluetooth for Orbit Link in Settings."
        case .searching: "Keep your T-Embed nearby, with Phone Link open in Orbit."
        case .connecting: "This takes a few seconds."
        case .pairing: "Your iPhone asks once if it may pair with Orbit."
        case .connected: "You can lock your phone or use other apps. Don't swipe Orbit Link away in the app switcher, because that ends the link."
        case .needsForget: "In Settings, open Bluetooth, tap the i next to Orbit and choose Forget This Device. Then tap Connect."
        }
    }
    @ViewBuilder private var mainButton: some View {
        switch link.state {
        case .off, .needsForget: Button("Connect") { link.connect() }.buttonStyle(Big(color: blue, text: .white))
        case .notAllowed: Button("Open Settings") { openSettings() }.buttonStyle(Big(color: blue, text: .white))
        case .connected: Button("Disconnect") { link.disconnect() }.buttonStyle(Big(color: card, text: .white))
        default: Button("Cancel") { link.disconnect() }.buttonStyle(Big(color: card, text: .white))
        }
    }
    private var readings: some View {
        LazyVGrid(columns: [GridItem(.flexible(), spacing: 12), GridItem(.flexible())], spacing: 12) {
            Reading("Speed", sensors.location.map { speed($0.speed) } ?? "Searching", "speedometer")
            Reading("GPS accuracy", sensors.location.map { "\(Int($0.horizontalAccuracy)) m" } ?? "Searching", "location.fill")
            Reading("Compass", sensors.heading < 0 ? "Not available" : "\(Int(sensors.heading))°", "safari.fill")
            Reading("Climbed", String(format: "%.1f m", sensors.climbed), "mountain.2.fill")
            Reading("Steps today", sensors.steps.formatted(), "figure.walk")
            Reading("Orbit battery", link.orbitBattery.map { "\($0)%" } ?? "Not available", "battery.75percent")
        }
    }
    private var sharing: some View {
        VStack(spacing: 0) {
            Toggle(isOn: $shareLocation) { Row("Position and compass", sensors.locationDenied ? "Not allowed in Settings" : shareLocation ? "For Speedometer and GPS Explorer" : "While off, the link pauses when you leave the app") }.padding(16)
            Divider().padding(.leading, 16)
            Toggle(isOn: $shareMotion) { Row("Motion, height and steps", sensors.motionDenied ? "Not allowed in Settings" : "For Motion Lab") }.padding(16)
            if sensors.locationDenied || sensors.motionDenied {
                Divider().padding(.leading, 16)
                Button("Open Settings") { openSettings() }.frame(maxWidth: .infinity, minHeight: 50)
            }
        }
        .background(card, in: RoundedRectangle(cornerRadius: 16))
    }
    private func speed(_ v: Double) -> String { Measurement(value: max(0, v), unit: UnitSpeed.metersPerSecond).formatted(.measurement(width: .abbreviated, usage: .general, numberFormatStyle: .number.precision(.fractionLength(0)))) }
    private func openSettings() { if let u = URL(string: UIApplication.openSettingsURLString) { openURL(u) } }
}

private struct Row: View {
    let title: String, detail: String
    init(_ t: String, _ d: String) { title = t; detail = d }
    var body: some View { VStack(alignment: .leading, spacing: 2) { Text(title); Text(detail).font(.footnote).foregroundStyle(.secondary) } }
}
private struct Reading: View {
    let name: String, value: String, icon: String
    init(_ n: String, _ v: String, _ i: String) { name = n; value = v; icon = i }
    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Label(name, systemImage: icon).font(.footnote).foregroundStyle(.secondary).lineLimit(1)
            Text(value).font(.title3.weight(.semibold)).monospacedDigit().lineLimit(1).minimumScaleFactor(0.7)
        }
        .frame(maxWidth: .infinity, alignment: .leading).padding(14).background(card, in: RoundedRectangle(cornerRadius: 16)).accessibilityElement(children: .combine)
    }
}
/// The T-Embed's screen, as it is right now.
private struct LiveCard: View {
    let link: Link
    @ObservedObject var screen: LiveScreen
    let watch: (Bool) -> Void
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Row("Live screen", note)
            if screen.state == .live, let image = screen.image {
                Image(image, scale: 1, label: Text("The screen of your T-Embed")).resizable().aspectRatio(contentMode: .fit).clipShape(RoundedRectangle(cornerRadius: 10))
                Dial(ring: link.ring, turn: link.turn) { link.press(.dial, $0) }.frame(maxWidth: 208).frame(maxWidth: .infinity)
                HoldButton(title: "Back", spoken: "Top button: back") { link.press(.top, $0) }
            }
            if screen.state != .old { Button(screen.state == .off ? "Show live screen" : "Stop") { watch(screen.state == .off) }.buttonStyle(Big(color: Color(red: 0.15, green: 0.19, blue: 0.29), text: .white)) }
        }
        .frame(maxWidth: .infinity, alignment: .leading).padding(16).background(card, in: RoundedRectangle(cornerRadius: 16))
        .onChange(of: screen.state) { UIApplication.shared.isIdleTimerDisabled = screen.state == .live }
        .onDisappear { UIApplication.shared.isIdleTimerDisabled = false }
    }
    private var note: String {
        switch screen.state {
        case .off: "See your T-Embed here and use it from your phone."
        case .waiting: "Waiting for the first picture."
        case .live: "Drag around the ring to turn the dial. Hold Press to talk in Orbit Network."
        case .notShared: "Your T-Embed does not share its screen. Turn on Live screen in its Settings."
        case .old: "Your T-Embed needs a newer Orbit for this. If you just updated it, forget Orbit in your iPhone's Bluetooth settings and connect again."
        }
    }
}
/// There while Orbit sends its radio voices to this phone.
private struct EarCard: View {
    @ObservedObject var ear: Ear
    var body: some View {
        if let place = ear.place {
            Row("Radio voices", "You hear what your T-Embed hears on \(place). To use your AirPods, connect them to this iPhone as always.")
                .frame(maxWidth: .infinity, alignment: .leading).padding(16).background(card, in: RoundedRectangle(cornerRadius: 16))
        }
    }
}
/// Beta Projects. The card is there while the program is open on Orbit.
private struct BetaCard: View {
    @ObservedObject var beta: Beta
    @ObservedObject var spotify: Spotify
    let settings: () -> Void
    @State private var picking = false
    @State private var filming = false
    private let quiet = Color(red: 0.15, green: 0.19, blue: 0.29)
    var body: some View {
        if beta.see != .nothing {
            VStack(alignment: .leading, spacing: 12) {
                Row(title, note)
                switch beta.see {
                case .camera: Button("Start camera") { filming = true }.buttonStyle(Big(color: blue, text: .white))
                case .songs:
                    if let s = beta.sending { ProgressView(value: s.part); Button("Cancel") { beta.cancelSongs() }.buttonStyle(Big(color: quiet, text: .white)) }
                    else { Button("Choose songs") { picking = true }.buttonStyle(Big(color: blue, text: .white)).disabled(beta.opening) }
                case .spotify:
                    if !spotify.signedIn { Button("Connect in Settings", action: settings).buttonStyle(Big(color: blue, text: .white)) }
                default: EmptyView()
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading).padding(16).background(card, in: RoundedRectangle(cornerRadius: 16))
            .fileImporter(isPresented: $picking, allowedContentTypes: [.mp3, .wav], allowsMultipleSelection: true) { if case .success(let files) = $0 { beta.add(files) } }
            .fullScreenCover(isPresented: $filming) { CameraScreen(beta: beta) { filming = false } }
        }
    }
    private var title: String { switch beta.see { case .camera: "Phone Camera"; case .screen: "Screen Mirror"; case .songs: "Add music"; default: "Spotify Remote" } }
    private var note: String {
        switch beta.see {
        case .camera: "Your T-Embed shows what your camera sees. Photos and videos are saved in Photos."
        case .screen: "This needs an Android phone or a computer. An iPhone does not let an app share the whole screen this simply."
        case .songs: beta.opening ? "Opening the files." : beta.sending.map { "Sending \($0.name)." + ($0.more > 0 ? " \($0.more) more to go." : "") } ?? beta.result ?? "MP3 and WAV files go to the SD card in your T-Embed. A song takes a minute or two over Bluetooth."
        default: spotify.signedIn ? "Connected. Your T-Embed shows what is playing and controls it." : "Connect Spotify once in Settings, the gear at the top."
        }
    }
}
/// Behind the gear: Spotify, and who made this.
private struct SettingsSheet: View {
    @ObservedObject var spotify: Spotify
    @State private var client = ""
    @AppStorage("island") private var island = true
    private let islandsOff = !ActivityAuthorizationInfo().areActivitiesEnabled
    @Environment(\.openURL) private var openURL
    @Environment(\.dismiss) private var dismiss
    private let quiet = Color(red: 0.15, green: 0.19, blue: 0.29)
    var body: some View {
        NavigationStack {
            ScrollView {
                VStack(spacing: 24) {
                    Toggle(isOn: $island) { Row("Dynamic Island and Lock Screen", islandsOff ? "Turn on Live Activities for Orbit Link in the Settings of your iPhone." : "Shows Orbit's battery and the open program while it is connected, with buttons for the lights and to find it.") }
                        .padding(16).background(card, in: RoundedRectangle(cornerRadius: 16))
                    VStack(alignment: .leading, spacing: 12) {
                        Row("Spotify Remote", spotify.error ?? (spotify.signedIn ? "Connected. Open Spotify Remote in Beta Projects on your T-Embed. The sound stays where Spotify plays." : "Shows on your T-Embed what is playing and controls it. Spotify wants everybody to use a key of their own. It needs Spotify Premium and takes a few minutes, once."))
                        if spotify.signedIn { Button("Disconnect Spotify") { spotify.signOut() }.buttonStyle(Big(color: quiet, text: .white)) } else { key }
                    }
                    .frame(maxWidth: .infinity, alignment: .leading).padding(16).background(card, in: RoundedRectangle(cornerRadius: 16))
                    VStack(alignment: .leading, spacing: 12) {
                        Text("Credits").font(.headline)
                        Row("nxtcoreee3", "Creator"); Row("Claude", "AI developer")
                        Row("Orbit Link \(Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "")", "Open source under the MIT licence")
                        Button("See Orbit on GitHub") { openURL(URL(string: "https://github.com/nxtcoreee3/Orbit")!) }.buttonStyle(Big(color: quiet, text: .white))
                    }
                    .frame(maxWidth: .infinity, alignment: .leading).padding(16).background(card, in: RoundedRectangle(cornerRadius: 16))
                }
                .padding(.horizontal, 20).padding(.vertical, 16)
            }
            .background(night.ignoresSafeArea()).navigationTitle("Settings").navigationBarTitleDisplayMode(.inline)
            .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done") { dismiss() } } }
        }
        .tint(blue)
    }
    @ViewBuilder private var key: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("1. Open Spotify's developer page, sign in and create an app. Choose Web API.")
            Text("2. As redirect address, enter **\(Spotify.back)**").textSelection(.enabled)
            Text("3. Copy the Client ID of your app and paste it here.")
        }
        .font(.footnote).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
        TextField("Client ID", text: $client).textInputAutocapitalization(.never).autocorrectionDisabled().keyboardType(.asciiCapable).padding(14).background(quiet, in: RoundedRectangle(cornerRadius: 12)).onAppear { if client.isEmpty { client = spotify.client } }
        Button("Connect Spotify") { spotify.signIn(client.trimmingCharacters(in: .whitespacesAndNewlines)) }.buttonStyle(Big(color: blue, text: .white))
        Button("Open Spotify's developer page") { openURL(URL(string: "https://developer.spotify.com/dashboard")!) }.buttonStyle(Big(color: quiet, text: .white))
    }
}
/// The T-Embed's dial: drag around the ring to turn it, press the middle to press it. A press lasts as long as the finger does.
private struct Dial: View {
    @ObservedObject var ring: Ring
    let turn: (Int) -> Void, press: (Bool) -> Void
    @GestureState private var touch: CGPoint?  // empties itself also when iOS takes the touch away
    @State private var pressing = false
    @State private var turning = false
    @State private var last = 0.0
    @State private var rest = 0.0
    @State private var shown = 0.0
    @State private var ticks = 0
    private let step = Double.pi / 10  // 20 steps for a full turn, like the real one
    var body: some View {
        GeometryReader { g in
            let r = g.size.width / 2
            ZStack {
                Circle().fill(Color(red: 0.15, green: 0.19, blue: 0.29))
                if ring.colors.count == 8 { lights(r) }
                ForEach(0..<20, id: \.self) { i in Circle().fill(turning ? blue : Color(white: 0.55)).frame(width: i == 0 ? 11 : 6).offset(x: cos(shown + Double(i) * step) * r * 0.7, y: sin(shown + Double(i) * step) * r * 0.7) }
                Circle().fill(pressing ? blue : night).frame(width: r * 1.04)
                Text("Press").font(.headline)
            }
            .contentShape(Circle())
            .gesture(DragGesture(minimumDistance: 0).updating($touch) { v, t, _ in t = v.location })
            .onChange(of: touch) { old, new in
                guard let new else { letGo(); return }
                let x = new.x - r, y = new.y - r, now = atan2(y, x)
                if old == nil { if hypot(x, y) < r * 0.52 { pressing = true; press(true); ticks += 1 } else { turning = true; last = now; rest = 0 }; return }
                guard turning else { return }
                var by = now - last; if by > .pi { by -= 2 * .pi }; if by < -.pi { by += 2 * .pi }
                last = now; rest += by; shown += by
                let steps = Int(rest / step); if steps != 0 { rest -= Double(steps) * step; turn(steps); ticks += 1 }
            }
        }
        .aspectRatio(1, contentMode: .fit)
        .sensoryFeedback(.selection, trigger: ticks)
        .onDisappear { letGo() }
        .accessibilityElement(children: .ignore).accessibilityLabel("Dial").accessibilityHint("Swipe up or down to turn it, double tap to press it").accessibilityAddTraits(.isButton)
        .accessibilityAdjustableAction { turn($0 == .increment ? 1 : -1) }
        .accessibilityAction { press(true); press(false) }
    }
    /// The T-Embed's light ring, soft between the lights like behind its frosted cover.
    private func lights(_ r: CGFloat) -> some View {
        let c = ring.colors.map { Color(red: $0.red, green: $0.green, blue: $0.blue).opacity($0.glow) }, g = AngularGradient(colors: c + [c[0]], center: .center)
        return ZStack {
            Circle().strokeBorder(Color.black.opacity(0.35), lineWidth: r * 0.13)
            Circle().strokeBorder(g, lineWidth: r * 0.13)
            Circle().strokeBorder(g, lineWidth: r * 0.13).blur(radius: r * 0.09).opacity(0.8)
        }
        .animation(.linear(duration: 0.08), value: ring.colors).accessibilityHidden(true)
    }
    private func letGo() { turning = false; if pressing { pressing = false; press(false) } }
}
private struct HoldButton: View {
    let title: String, spoken: String, press: (Bool) -> Void
    @GestureState private var down = false
    @State private var sent = false
    var body: some View {
        Text(title).font(.headline).frame(maxWidth: .infinity, minHeight: 54).background(Color(red: 0.15, green: 0.19, blue: 0.29), in: RoundedRectangle(cornerRadius: 16)).opacity(down ? 0.7 : 1).contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0).updating($down) { _, d, _ in d = true })
            .onChange(of: down) { set(down) }.onDisappear { set(false) }
            .sensoryFeedback(.selection, trigger: sent) { _, now in now }
            .accessibilityElement(children: .ignore).accessibilityLabel(spoken).accessibilityAddTraits(.isButton).accessibilityAction { press(true); press(false) }
    }
    private func set(_ d: Bool) { if sent != d { sent = d; press(d) } }
}
/// Shown while Orbit has its keyboard open. Every change goes there at once.
private struct TypeCard: View {
    let link: Link, typing: Link.Typing
    @State private var text = ""
    @FocusState private var focused: Bool
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text(title).font(.headline)
            TextField(typing.kind == .password ? "Goes only to your T-Embed" : "Type here", text: $text)
                .focused($focused).textInputAutocapitalization(typing.kind == .message ? .sentences : typing.kind == .password ? .never : .words).autocorrectionDisabled(typing.kind != .message)
                .keyboardType(typing.kind == .password ? .asciiCapable : .default).submitLabel(typing.kind == .message ? .send : .done).onSubmit(finish)
                .padding(14).background(Color(red: 0.15, green: 0.19, blue: 0.29), in: RoundedRectangle(cornerRadius: 12))
                .onChange(of: text) { if text.count > typing.max { text = String(text.prefix(typing.max)) } else { link.type(text, done: false) } }
            Button(typing.kind == .message ? "Send" : "Done", action: finish).buttonStyle(Big(color: blue, text: .white))
        }
        .padding(16).background(card, in: RoundedRectangle(cornerRadius: 16)).onAppear { focused = true }
    }
    private var title: String { switch typing.kind { case .message: "Write a message"; case .password: "WiFi password"; case .town: "Your town"; case .name: "Choose a name" } }
    private func finish() { if !Link.plain(text).trimmingCharacters(in: .whitespaces).isEmpty { link.type(text, done: true) } }
}
private struct Big: ButtonStyle {
    let color: Color, text: Color
    func makeBody(configuration c: Configuration) -> some View {
        c.label.font(.headline).foregroundStyle(text).frame(maxWidth: .infinity, minHeight: 54).background(color, in: RoundedRectangle(cornerRadius: 16)).opacity(c.isPressed ? 0.7 : 1)
    }
}

/// The planet from Orbit's start screen. Its moon circles while searching and turns green once linked.
private struct Planet: View {
    let state: Link.State
    @Environment(\.accessibilityReduceMotion) private var still
    var body: some View {
        let busy = [.searching, .connecting, .pairing].contains(state)
        TimelineView(.animation(paused: still)) { time in
            Canvas { g, size in
                let t = still ? 0.9 : time.date.timeIntervalSinceReferenceDate, c = CGPoint(x: size.width / 2, y: size.height / 2), r = 54.0, a = t * (busy ? 2.4 : 0.6)
                g.translateBy(x: c.x, y: c.y); g.rotate(by: .degrees(-16))
                let ring = CGRect(x: -r * 1.75, y: -r * 0.5, width: r * 3.5, height: r), moon = CGPoint(x: cos(a) * r * 1.75, y: sin(a) * r * 0.5)
                func half(_ front: Bool) {
                    var h = g; h.clip(to: Path(CGRect(x: -200, y: front ? 0 : -200, width: 400, height: 200)))
                    h.stroke(Path(ellipseIn: ring), with: .color(front ? gold : gold.opacity(0.45)), lineWidth: 7)
                }
                func drawMoon() { let s = 11 + sin(a) * 2.5; g.fill(Path(ellipseIn: CGRect(x: moon.x - s, y: moon.y - s, width: s * 2, height: s * 2)), with: .color(state == .connected ? green : .white)) }
                half(false); if sin(a) < 0 { drawMoon() }
                g.fill(Path(ellipseIn: CGRect(x: -r, y: -r, width: r * 2, height: r * 2)), with: .radialGradient(Gradient(colors: [Color(red: 0.55, green: 0.7, blue: 1), blue, Color(red: 0.13, green: 0.2, blue: 0.5)]), center: CGPoint(x: -r * 0.35, y: -r * 0.4), startRadius: 2, endRadius: r * 1.6))
                half(true); if sin(a) >= 0 { drawMoon() }
            }
        }
        .accessibilityHidden(true)
    }
}
