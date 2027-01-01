import ActivityKit
import AppIntents
import SwiftUI

/// What the Dynamic Island and the Lock Screen know about Orbit. The app fills it in, the widget in Live/ draws it.
struct OrbitActivity: ActivityAttributes {
    struct ContentState: Codable, Hashable {
        var linked = true, battery: Int?, charging = false, lights = true, program = ""
        /// When the timer on Orbit rings.
        var timer: Date?
    }
}

/// The two buttons there. They run inside the app, which iOS wakes up for it.
enum OrbitAsk: UInt8 {
    case lights = 1, find
    static var run: ((OrbitAsk) -> Void)?
}
struct LightsIntent: LiveActivityIntent {
    static let title: LocalizedStringResource = "Switch Orbit's light ring", isDiscoverable = false
    @MainActor func perform() async throws -> some IntentResult { OrbitAsk.run?(.lights); try? await Task.sleep(for: .seconds(1)); return .result() }
}
struct FindIntent: LiveActivityIntent {
    static let title: LocalizedStringResource = "Make Orbit beep", isDiscoverable = false
    @MainActor func perform() async throws -> some IntentResult { OrbitAsk.run?(.find); try? await Task.sleep(for: .seconds(1)); return .result() }
}
