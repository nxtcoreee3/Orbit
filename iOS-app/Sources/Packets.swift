import Foundation

// Messages for Orbit, 20 bytes at most, little-endian. The other half is Firmware/src/phonepkt.h.
enum Packet {
    private static func put<T: FixedWidthInteger>(_ d: inout Data, _ v: T) { withUnsafeBytes(of: v.littleEndian) { d.append(contentsOf: $0) } }
    private static func fit<T: FixedWidthInteger>(_ v: Double, _ t: T.Type = T.self) -> T { v.isFinite ? T(max(Double(T.min), min(Double(T.max), v.rounded()))) : 0 }
    // Unsigned with 0xFFFF for "not known"
    private static func maybe(_ v: Double, _ scale: Double) -> UInt16 { v < 0 || !v.isFinite ? 0xFFFF : UInt16(min(65534, (v * scale).rounded())) }

    static func gps(lat: Double, lon: Double, altitude: Double, accuracy: Double, speed: Double, course: Double) -> Data {
        var d = Data([1, 0])
        put(&d, fit(lat * 1e7, Int32.self)); put(&d, fit(lon * 1e7, Int32.self)); put(&d, fit(altitude, Int16.self))
        put(&d, maybe(accuracy, 10)); put(&d, maybe(speed, 100)); put(&d, maybe(course, 100))
        return d
    }

    // accel in g with gravity, gyro in degrees per second, quaternion turns phone directions into world directions
    static func motion(accel a: [Double], gyro g: [Double], quaternion q: [Double]) -> Data {
        var d = Data([2, 0])
        a.forEach { put(&d, fit($0 * 1000, Int16.self)) }
        g.forEach { put(&d, fit($0 * 10, Int16.self)) }
        let sign: Double = q[0] < 0 ? -1 : 1
        q[1...3].forEach { put(&d, fit($0 * sign * 32767, Int16.self)) }
        return d
    }

    static func info(battery: Int, pressure: Double, climbed: Double, heading: Double, steps: Int, utcMinutes: Int, now: Date) -> Data {
        var d = Data([3, battery < 0 ? 255 : UInt8(min(100, battery))])
        put(&d, fit(pressure * 10, UInt16.self)); put(&d, fit(climbed * 10, Int16.self)); put(&d, maybe(heading, 10))
        put(&d, UInt32(clamping: steps)); put(&d, Int16(clamping: utcMinutes)); put(&d, UInt32(clamping: Int(now.timeIntervalSince1970)))
        return d
    }

    // m turns world directions into phone directions (that is what Core Motion gives), rows first.
    static func quaternion(worldToPhone m: [[Double]]) -> [Double] {
        let r = (0..<3).map { i in (0..<3).map { m[$0][i] } }  // the other way round: phone to world
        let t = r[0][0] + r[1][1] + r[2][2]
        var q: [Double]
        if t > 0 {
            let s = sqrt(t + 1) * 2
            q = [s / 4, (r[2][1] - r[1][2]) / s, (r[0][2] - r[2][0]) / s, (r[1][0] - r[0][1]) / s]
        } else {
            let i = r[0][0] > r[1][1] ? (r[0][0] > r[2][2] ? 0 : 2) : (r[1][1] > r[2][2] ? 1 : 2), j = (i + 1) % 3, k = (i + 2) % 3
            let s = sqrt(max(1e-9, 1 + r[i][i] - r[j][j] - r[k][k])) * 2
            q = [(r[k][j] - r[j][k]) / s, 0, 0, 0]
            q[i + 1] = s / 4; q[j + 1] = (r[j][i] + r[i][j]) / s; q[k + 1] = (r[k][i] + r[i][k]) / s
        }
        return q
    }
}
