import CoreLocation
import SwiftUI

@main
struct OrbitLinkApp: App {
    @StateObject private var sensors: Sensors
    @StateObject private var link: Link
    init() {
        let s = Sensors(), l = Link(sensors: s)
        #if DEBUG
        if CommandLine.arguments.contains("-demo") {
            l.demo(); s.heading = 118; s.climbed = 3.4; s.steps = 6421
            s.location = CLLocation(coordinate: .init(latitude: 51.5007, longitude: -0.1246), altitude: 21, horizontalAccuracy: 6, verticalAccuracy: 4, course: 71, speed: 13, timestamp: .now)
        }
        #endif
        _sensors = StateObject(wrappedValue: s); _link = StateObject(wrappedValue: l)
    }
    var body: some Scene { WindowGroup { ContentView(link: link, sensors: sensors) } }
}
