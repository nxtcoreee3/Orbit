import ActivityKit
import AppIntents
import SwiftUI
import WidgetKit

private let night = Color(red: 0.03, green: 0.04, blue: 0.08), blue = Color(red: 0.36, green: 0.55, blue: 1), gold = Color(red: 1, green: 0.76, blue: 0.27), green = Color(red: 0.29, green: 0.87, blue: 0.5), red = Color(red: 1, green: 0.36, blue: 0.36)
private typealias Now = OrbitActivity.ContentState

@main
struct OrbitLive: Widget {
    var body: some WidgetConfiguration {
        ActivityConfiguration(for: OrbitActivity.self) { c in
            LockScreen(now: fresh(c)).padding(16).activityBackgroundTint(night).activitySystemActionForegroundColor(.white)
        } dynamicIsland: { c in
            let now = fresh(c)
            return DynamicIsland {
                DynamicIslandExpandedRegion(.leading) { HStack(spacing: 8) { Planet(on: now.linked).frame(width: 30, height: 30); Text("Orbit").font(.headline) }.padding(.leading, 4) }
                DynamicIslandExpandedRegion(.trailing) { Charge(now: now).font(.headline).padding(.trailing, 4).frame(maxHeight: .infinity) }
                DynamicIslandExpandedRegion(.bottom) { VStack(spacing: 10) { Doing(now: now); Buttons(now: now) }.padding(.top, 4) }
            } compactLeading: {
                Planet(on: now.linked).frame(width: 22, height: 22)
            } compactTrailing: {
                if let end = now.timer, end > .now { Countdown(end: end).frame(maxWidth: 52) } else { Charge(now: now, short: true).font(.caption.weight(.semibold)) }
            } minimal: {
                Gauge(now: now)
            }
            .keylineTint(blue)
        }
    }
}

/// Old news counts as no connection.
private func fresh(_ c: ActivityViewContext<OrbitActivity>) -> Now { var now = c.state; if c.isStale { now.linked = false; now.timer = nil }; return now }

private struct LockScreen: View {
    let now: Now
    var body: some View {
        VStack(spacing: 12) {
            HStack(spacing: 12) {
                Planet(on: now.linked).frame(width: 40, height: 40)
                VStack(alignment: .leading, spacing: 2) { Text("Orbit").font(.headline); Doing(now: now) }
                Spacer(minLength: 8)
                Charge(now: now).font(.title3.weight(.semibold))
            }
            Buttons(now: now)
        }
        .foregroundStyle(.white)
    }
}
private struct Doing: View {
    let now: Now
    var body: some View {
        HStack(spacing: 6) {
            Text(!now.linked ? "Out of reach" : now.program.isEmpty ? "Connected" : now.program).lineLimit(1)
            if let end = now.timer, end > .now { Image(systemName: "timer").foregroundStyle(gold).accessibilityLabel("Timer"); Countdown(end: end, side: .leading).frame(width: end.timeIntervalSinceNow < 3600 ? 42 : 60) }
        }
        .font(.subheadline).foregroundStyle(.white.opacity(0.75))
    }
}
private struct Countdown: View {
    let end: Date
    var side = TextAlignment.trailing
    var body: some View { Text(timerInterval: Date.now...max(end, .now), countsDown: true).monospacedDigit().foregroundStyle(gold).multilineTextAlignment(side) }
}
private struct Charge: View {
    let now: Now
    var short = false
    var body: some View {
        if now.linked, let b = now.battery {
            HStack(spacing: 4) {
                if now.charging { Image(systemName: "bolt.fill").imageScale(.small).accessibilityLabel("Charging") } else if !short { Image(systemName: b < 13 ? "battery.0percent" : b < 38 ? "battery.25percent" : b < 63 ? "battery.50percent" : b < 88 ? "battery.75percent" : "battery.100percent").accessibilityHidden(true) }
                Text("\(b)%").monospacedDigit()
            }
            .foregroundStyle(shade(now)).accessibilityElement(children: .combine).accessibilityLabel("Orbit battery \(b) percent\(now.charging ? ", charging" : "")")
        } else { Text("--").foregroundStyle(.secondary).accessibilityLabel(now.linked ? "Battery unknown" : "Out of reach") }
    }
}
private func shade(_ now: Now) -> Color { now.charging ? green : (now.battery ?? 100) < 15 ? red : .white }
/// The smallest form, when another app uses the Dynamic Island too: a ring that empties with the battery.
private struct Gauge: View {
    let now: Now
    var body: some View {
        ZStack {
            Circle().stroke(.white.opacity(0.25), lineWidth: 3)
            if now.linked, let b = now.battery { Circle().trim(from: 0, to: Double(b) / 100).stroke(shade(now) == .white ? blue : shade(now), style: .init(lineWidth: 3, lineCap: .round)).rotationEffect(.degrees(-90)); Text("\(b)").font(.system(size: 9, weight: .bold)) }
        }
        .padding(2).accessibilityElement(children: .ignore).accessibilityLabel(now.battery.map { "Orbit battery \($0) percent" } ?? "Orbit")
    }
}
private struct Buttons: View {
    let now: Now
    var body: some View {
        HStack(spacing: 10) {
            Button(intent: LightsIntent()) { Label(now.lights ? "Lights off" : "Lights on", systemImage: now.lights ? "lightbulb.slash.fill" : "lightbulb.fill").frame(maxWidth: .infinity, minHeight: 28) }.tint(gold)
            Button(intent: FindIntent()) { Label("Find Orbit", systemImage: "speaker.wave.2.fill").frame(maxWidth: .infinity, minHeight: 28) }.tint(blue)
        }
        .font(.subheadline.weight(.semibold)).buttonStyle(.bordered).disabled(!now.linked).opacity(now.linked ? 1 : 0.5)
    }
}
/// Orbit's planet with its ring. The moon is green while the T-Embed is connected.
private struct Planet: View {
    let on: Bool
    var body: some View {
        Canvas { g, size in
            let s = size.width / 30; g.translateBy(x: size.width / 2, y: size.height / 2); g.scaleBy(x: s, y: s); g.rotate(by: .degrees(-16))
            let ring = Path(ellipseIn: CGRect(x: -13, y: -4, width: 26, height: 8))
            func half(_ front: Bool) { var h = g; h.clip(to: Path(CGRect(x: -20, y: front ? 0 : -20, width: 40, height: 20))); h.stroke(ring, with: .color(gold), lineWidth: 2.2) }
            half(false); g.fill(Path(ellipseIn: CGRect(x: -8, y: -8, width: 16, height: 16)), with: .color(blue)); half(true)
            g.fill(Path(ellipseIn: CGRect(x: 7.5, y: -1, width: 7, height: 7)), with: .color(on ? green : Color(white: 0.6)))
        }
        .accessibilityHidden(true)
    }
}
