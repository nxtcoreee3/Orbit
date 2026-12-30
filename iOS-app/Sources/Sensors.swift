import CoreLocation
import CoreMotion
import UIKit

/// Reads the phone's sensors and hands out ready-made messages for Orbit.
final class Sensors: NSObject, ObservableObject, CLLocationManagerDelegate {
    @Published var location: CLLocation?
    @Published var heading = -1.0
    @Published var climbed = 0.0
    @Published var pressure = 0.0
    @Published var steps = 0
    @Published var locationDenied = false
    @Published var motionDenied = false

    var send: ((Data) -> Void)?
    var shareLocation = true { didSet { if running { shareLocation ? startLocation() : stopLocation() } } }
    var shareMotion = true { didSet { if running { shareMotion ? startExtras() : stopExtras(); updateMotion() } } }
    /// Orbit asks for precise position and fast motion only while a program needs them.
    var wants: UInt8 = 0 { didSet { if wants != oldValue { updateAccuracy(); updateMotion() } } }

    private let gps = CLLocationManager(), motion = CMMotionManager(), altimeter = CMAltimeter(), pedometer = CMPedometer()
    private var beat: Timer?
    private(set) var running = false

    override init() {
        super.init()
        gps.delegate = self
        gps.activityType = .otherNavigation
        gps.pausesLocationUpdatesAutomatically = false
        UIDevice.current.isBatteryMonitoringEnabled = true
    }

    func start() {
        guard !running else { return }
        running = true
        if shareLocation { startLocation() }
        if shareMotion { startExtras() }
        updateMotion()
        let t = Timer(timeInterval: 1, repeats: true) { [weak self] _ in self?.tick() }
        RunLoop.main.add(t, forMode: .common); beat = t
        tick()
    }

    func stop() {
        running = false; wants = 0
        beat?.invalidate(); beat = nil
        stopLocation(); stopExtras(); motion.stopDeviceMotionUpdates()
    }

    private func startLocation() {
        switch gps.authorizationStatus {
        case .notDetermined: gps.requestWhenInUseAuthorization()
        case .denied, .restricted: locationDenied = true
        default:
            locationDenied = false
            updateAccuracy()
            gps.allowsBackgroundLocationUpdates = true
            gps.showsBackgroundLocationIndicator = true
            gps.startUpdatingLocation(); gps.startUpdatingHeading()
        }
    }
    private func stopLocation() { gps.stopUpdatingLocation(); gps.stopUpdatingHeading(); location = nil; heading = -1 }
    private func updateAccuracy() { gps.desiredAccuracy = wants & 1 != 0 ? kCLLocationAccuracyBestForNavigation : kCLLocationAccuracyHundredMeters }

    private func startExtras() {
        motionDenied = CMMotionActivityManager.authorizationStatus() == .denied
        if CMAltimeter.isRelativeAltitudeAvailable() {
            altimeter.startRelativeAltitudeUpdates(to: .main) { [weak self] d, _ in
                guard let self, let d else { return }
                climbed = d.relativeAltitude.doubleValue; pressure = d.pressure.doubleValue * 10
            }
        }
        if CMPedometer.isStepCountingAvailable() {
            pedometer.startUpdates(from: Calendar.current.startOfDay(for: Date())) { [weak self] d, _ in
                guard let d else { return }
                DispatchQueue.main.async { self?.steps = d.numberOfSteps.intValue }
            }
        }
    }
    private func stopExtras() { altimeter.stopRelativeAltitudeUpdates(); pedometer.stopUpdates(); climbed = 0; pressure = 0; steps = 0 }

    private func updateMotion() {
        guard running, shareMotion, wants & 2 != 0, motion.isDeviceMotionAvailable else { motion.stopDeviceMotionUpdates(); return }
        guard !motion.isDeviceMotionActive else { return }
        motion.deviceMotionUpdateInterval = 1.0 / 30
        motion.startDeviceMotionUpdates(using: .xArbitraryZVertical, to: .main) { [weak self] m, _ in
            guard let self, let m else { return }
            let r = m.attitude.rotationMatrix, a = m.userAcceleration, g = m.gravity, w = m.rotationRate, deg = 180 / Double.pi
            let q = Packet.quaternion(worldToPhone: [[r.m11, r.m12, r.m13], [r.m21, r.m22, r.m23], [r.m31, r.m32, r.m33]])
            send?(Packet.motion(accel: [a.x + g.x, a.y + g.y, a.z + g.z], gyro: [w.x * deg, w.y * deg, w.z * deg], quaternion: q))
        }
    }

    private func tick() {
        let level = UIDevice.current.batteryLevel
        send?(Packet.info(battery: level < 0 ? -1 : Int(level * 100), pressure: pressure, climbed: climbed, heading: heading, steps: steps,
                          utcMinutes: TimeZone.current.secondsFromGMT() / 60, now: Date()))
        if let l = location, -l.timestamp.timeIntervalSinceNow < 30 { sendLocation(l) }  // iOS goes quiet while you stand still
    }
    private func sendLocation(_ l: CLLocation) {
        send?(Packet.gps(lat: l.coordinate.latitude, lon: l.coordinate.longitude, altitude: l.altitude, accuracy: l.horizontalAccuracy,
                         speed: l.speed, course: l.course))
    }

    func locationManagerDidChangeAuthorization(_ m: CLLocationManager) {
        locationDenied = m.authorizationStatus == .denied || m.authorizationStatus == .restricted
        if running, shareLocation, m.authorizationStatus != .notDetermined { startLocation() }
    }
    func locationManager(_ m: CLLocationManager, didUpdateLocations l: [CLLocation]) { if let x = l.last, x.horizontalAccuracy >= 0 { location = x } }
    func locationManager(_ m: CLLocationManager, didUpdateHeading h: CLHeading) { heading = h.trueHeading >= 0 ? h.trueHeading : h.magneticHeading }
    func locationManager(_ m: CLLocationManager, didFailWithError e: Error) {}
}
