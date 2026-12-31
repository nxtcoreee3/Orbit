import SwiftUI

private let night = Color(red: 0.03, green: 0.04, blue: 0.08), card = Color(red: 0.08, green: 0.10, blue: 0.17)
private let blue = Color(red: 0.36, green: 0.55, blue: 1), gold = Color(red: 1, green: 0.76, blue: 0.27), green = Color(red: 0.29, green: 0.87, blue: 0.5)

struct ContentView: View {
    @ObservedObject var link: Link
    @ObservedObject var sensors: Sensors
    @AppStorage("shareLocation") private var shareLocation = true
    @AppStorage("shareMotion") private var shareMotion = true
    @Environment(\.openURL) private var openURL
    @Environment(\.scenePhase) private var phase
    @State private var watch = false
    private var on: Bool { link.state == .connected }

    var body: some View {
        ScrollView {
            VStack(spacing: 24) {
                Planet(state: link.state).frame(height: 210)
                VStack(spacing: 8) {
                    Text(title).font(.title.bold())
                    Text(detail).foregroundStyle(.secondary).multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
                }
                mainButton
                if on { LiveCard(screen: link.screen) { watch = $0; link.watch($0) }; readings }
                sharing
                Text("Your data goes straight to your T-Embed over Bluetooth. It is not stored or sent anywhere else.")
                    .font(.footnote).foregroundStyle(.secondary).multilineTextAlignment(.center)
            }
            .padding(.horizontal, 20).padding(.vertical, 16).frame(maxWidth: 520).frame(maxWidth: .infinity)
        }
        .background(night.ignoresSafeArea()).tint(blue)
        .onAppear { sensors.shareLocation = shareLocation; sensors.shareMotion = shareMotion }
        .onChange(of: phase) { if phase == .background { link.watch(false) } else if phase == .active, watch { link.watch(true) } }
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
    @ObservedObject var screen: LiveScreen
    let watch: (Bool) -> Void
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Row("Live screen", note)
            if screen.state == .live, let image = screen.image {
                Image(image, scale: 1, label: Text("The screen of your T-Embed")).resizable().aspectRatio(contentMode: .fit).clipShape(RoundedRectangle(cornerRadius: 10))
            }
            if screen.state != .old { Button(screen.state == .off ? "Show live screen" : "Stop") { watch(screen.state == .off) }.buttonStyle(Big(color: Color(red: 0.15, green: 0.19, blue: 0.29), text: .white)) }
        }
        .frame(maxWidth: .infinity, alignment: .leading).padding(16).background(card, in: RoundedRectangle(cornerRadius: 16))
        .onChange(of: screen.state) { UIApplication.shared.isIdleTimerDisabled = screen.state == .live }
        .onDisappear { UIApplication.shared.isIdleTimerDisabled = false }
    }
    private var note: String {
        switch screen.state {
        case .off: "See what your T-Embed shows, in real time."
        case .waiting: "Waiting for the first picture."
        case .live: "Turn the dial on your T-Embed and watch it here."
        case .notShared: "Your T-Embed does not share its screen. Turn on Live screen in its Settings."
        case .old: "Your T-Embed needs a newer Orbit for this. If you just updated it, forget Orbit in your iPhone's Bluetooth settings and connect again."
        }
    }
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
