import CoreBluetooth
import CoreGraphics
import Foundation

/// Finds the T-Embed, pairs once, and reconnects by itself from then on, also in the background.
final class Link: NSObject, ObservableObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    enum State: Equatable { case off, bluetoothOff, notAllowed, searching, connecting, pairing, connected, needsForget }
    static let service = CBUUID(string: "7A0E0001-6C1B-4B8E-9C55-0B17C0DE0001")
    static let input = CBUUID(string: "7A0E0002-6C1B-4B8E-9C55-0B17C0DE0001")
    static let output = CBUUID(string: "7A0E0003-6C1B-4B8E-9C55-0B17C0DE0001")

    static let picture = CBUUID(string: "7A0E0004-6C1B-4B8E-9C55-0B17C0DE0001")

    @Published private(set) var state: State = .off { didSet { if state != .connected { screenPipe = nil; orders = []; sending = false; let go = holding; holding = nil; go?.invalidate(); buttons = 0; if typing != nil { typing = nil }; beta.closed(); ear.close(); if screen.state != .off { screen.stop() }; ring.colors = [] }; if state != oldValue { linkChanged() } } }
    @Published private(set) var orbitBattery: Int?
    /// What Orbit wants typed right now, while its keyboard is open.
    struct Typing: Equatable { enum Kind: UInt8 { case message = 1, password, town, name }; let kind: Kind, max: Int }
    @Published private(set) var typing: Typing?
    let sensors: Sensors, screen = LiveScreen(), beta = Beta(), ear = Ear(), ring = Ring()
    /// What Orbit told last, for the Dynamic Island. `heard` is false for an Orbit that is too old to tell.
    private var now = OrbitActivity.ContentState(), heard = false, asked: (what: OrbitAsk, at: Date)?
    private lazy var island = Island()
    let shots = Shots()
    var appIsOpen = true { didSet { if appIsOpen { showIsland(); shots.store() } } }
    private var central: CBCentralManager?, orbit: CBPeripheral?, pipe: CBCharacteristic?, screenPipe: CBCharacteristic?, watching = false, retry: Timer?
    private var orders: [Data] = [], sending = false, buttons: UInt8 = 0, holding: Timer?
    private let store = UserDefaults.standard
    private var wanted: Bool { get { store.bool(forKey: "wanted") } set { store.set(newValue, forKey: "wanted") } }

    init(sensors: Sensors) {
        self.sensors = sensors
        super.init()
        sensors.send = { [weak self] in self?.write($0) }
        beta.order = { [weak self] in self?.order($0) }
        beta.room = { [weak self] in self?.orbit?.maximumWriteValueLength(for: .withoutResponse) ?? 20 }
        beta.quick = { [weak self] m in guard let self, let orbit = self.orbit, let pipe = self.pipe, orbit.canSendWriteWithoutResponse else { return false }; orbit.writeValue(m, for: pipe, type: .withoutResponse); return true }
        OrbitAsk.run = { [weak self] in self?.ask($0) }
        if wanted { wake() } else { island.end() }
    }

    func connect() { wanted = true; state = .searching; central == nil ? wake() : look() }
    func disconnect() {
        wanted = false; sensors.stop(); central?.stopScan()
        if let orbit { central?.cancelPeripheralConnection(orbit) }
        pipe = nil; orbitBattery = nil; state = .off
    }

    // The Bluetooth question appears here, so only after the first tap on Connect.
    private func wake() { central = CBCentralManager(delegate: self, queue: .main, options: [CBCentralManagerOptionRestoreIdentifierKey: "orbit-link"]) }

    private func look() {
        guard let central, central.state == .poweredOn, wanted else { return }
        if let known = central.retrieveConnectedPeripherals(withServices: [Self.service]).first { return join(known) }
        if let id = store.string(forKey: "orbit").flatMap(UUID.init), let known = central.retrievePeripherals(withIdentifiers: [id]).first { join(known, quiet: true) }
        central.scanForPeripherals(withServices: [Self.service])
    }
    private func join(_ p: CBPeripheral, quiet: Bool = false) {
        orbit = p; p.delegate = self
        state = quiet ? .searching : .connecting
        central?.connect(p)  // waits as long as it takes
    }
    private func write(_ d: Data) {
        guard state == .connected, let orbit, let pipe, orbit.canSendWriteWithoutResponse else { return }
        orbit.writeValue(d, for: pipe, type: .withoutResponse)
    }

    // The live screen. Orbit only sends it while it is asked for, so nothing is sent while nobody looks.
    func watch(_ on: Bool) {
        watching = on; retry?.invalidate(); retry = nil
        guard state == .connected, let orbit, let screenPipe else { return }
        wish(); if on { screen.start(); if screenPipe.isNotifying { ask(true) } else { orbit.setNotifyValue(true, for: screenPipe) } } else { ask(false); screen.stop() }
        if on { retry = .scheduledTimer(withTimeInterval: 4, repeats: true) { [weak self] t in if self?.screen.state == .waiting { self?.ask(true) } else { t.invalidate() } } }
    }
    private func ask(_ on: Bool) { order(Data([4, on ? 1 : 0])) }
    /// 1: the colours of the light ring, only while somebody looks. 2: battery, timer and the open program. 4: screenshots.
    private func wish() { order(Data([14, watching ? 7 : 6])) }

    // The Dynamic Island and the Lock Screen
    /// A button there can wake the app, which then has to find Orbit first.
    func ask(_ what: OrbitAsk) { if state == .connected { order(Data([15, what.rawValue])) } else { asked = (what, .now) } }
    private func linkChanged() {
        if state == .off || state == .needsForget || state == .notAllowed { now = .init(); heard = false; asked = nil; island.end(); return }
        if state == .connected { island.fresh(); wish(); if let a = asked, a.at.timeIntervalSinceNow > -8 { ask(a.what) }; asked = nil }
        showIsland()
    }
    func showIsland() { if state == .connected || heard || island.isUp { now.linked = state == .connected; if now.battery == nil { now.battery = orbitBattery }; island.show(now, appIsOpen: appIsOpen) } }
    /// True when it was one of the messages for the ring or the Dynamic Island. They are explained in Firmware/src/phone.cpp.
    private func news(_ v: [UInt8]) -> Bool {
        switch v.first {
        case 0xA6 where v.count >= 17: ring.colors = (0..<8).map { Ring.color(UInt16(v[1 + $0 * 2]) | UInt16(v[2 + $0 * 2]) << 8) }; return true
        case 0xA7 where v.count >= 6:
            now.battery = v[1] <= 100 ? Int(v[1]) : nil; orbitBattery = now.battery; now.charging = v[2] & 1 != 0; now.lights = v[2] & 2 != 0
            let left = Int(v[3]) | Int(v[4]) << 8 | Int(v[5]) << 16; now.timer = v[2] & 4 != 0 ? .now.addingTimeInterval(Double(left)) : nil; heard = true; showIsland(); return true
        case 0xA8: now.program = String(decoding: v.dropFirst(), as: UTF8.self); if now.program == "Menu" { now.program = "" }; if heard { showIsland() }; return true
        default: return false
        }
    }
    private func arrived(_ d: Data) {
        guard watching else { return }
        switch screen.decoder.take(d) {
        case .picture: screen.image = screen.decoder.image(); if screen.state != .live { screen.state = .live }
        case .off: screen.state = .notShared
        case .lost: ask(true)
        case .nothing: break
        }
    }

    // Using Orbit from the phone. The messages are explained in Firmware/src/phone.cpp. Every one counts, so they go out one after the other.
    enum Button: UInt8 { case dial = 1, top = 2 }
    func turn(_ steps: Int) { order(Data([5, UInt8(bitPattern: Int8(max(-20, min(20, steps)))), buttons])) }
    /// Orbit lets go by itself when the phone stops repeating that a button is down.
    func press(_ b: Button, _ down: Bool) {
        buttons = down ? buttons | b.rawValue : buttons & ~b.rawValue; order(Data([5, 0, buttons]))
        holding?.invalidate(); holding = nil
        if buttons != 0 { holding = .scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in if let self { self.order(Data([5, 0, self.buttons])) } } }
    }
    /// The whole text every time. Older versions of it that have not gone out yet are dropped.
    func type(_ text: String, done: Bool) {
        guard let typing else { return }
        let letters = Array(Self.plain(text).utf8.prefix(typing.max)); orders.removeAll { $0.first == 6 }; orders.append(Data([6, 0]))
        for i in stride(from: 0, to: letters.count, by: 18) { orders.append(Data([6, 1] + letters[i..<min(i + 18, letters.count)])) }
        order(Data([6, done ? 3 : 2]))
    }
    /// The T-Embed can only show plain letters: accents go, everything else it does not know is left out.
    static func plain(_ s: String) -> String {
        var t = s; for (a, b) in ["\u{2019}": "'", "\u{2018}": "'", "\u{201C}": "\"", "\u{201D}": "\"", "\u{2013}": "-", "\u{2014}": "-", "\u{2026}": "...", "ß": "ss", "ł": "l", "Ł": "L", "ø": "o", "Ø": "O"] { t = t.replacingOccurrences(of: a, with: b) }
        return String(String.UnicodeScalarView(t.decomposedStringWithCompatibilityMapping.unicodeScalars.filter { $0.value >= 32 && $0.value < 127 }))
    }
    private func order(_ d: Data) {
        guard state == .connected else { return }
        if d[0] == 5, let last = orders.last, last[0] == 5, last[2] == d[2] {  // a quick turn becomes one message
            let sum = Int(Int8(bitPattern: last[1])) + Int(Int8(bitPattern: d[1]))
            if abs(sum) <= 20 { orders[orders.count - 1][1] = UInt8(bitPattern: Int8(sum)); return next() }
        }
        if [7, 11, 12].contains(d[0]) { orders.removeAll { $0[0] == d[0] && (d[0] != 11 || $0[1] == d[1]) } }  // only the newest of these counts
        orders.append(d); next()
    }
    private func next() {
        #if DEBUG
        if orbit == nil { for o in orders { print("order", o.map { String($0) }.joined(separator: " ")) }; orders = []; return }
        #endif
        guard !sending, !orders.isEmpty, let orbit, let pipe else { return }
        sending = true; orbit.writeValue(orders.removeFirst(), for: pipe, type: .withResponse)
    }
    func peripheral(_ p: CBPeripheral, didWriteValueFor c: CBCharacteristic, error: Error?) { if c.uuid == Self.input { sending = false; next() } }
    func peripheralIsReady(toSendWriteWithoutResponse p: CBPeripheral) { beta.go() }

    func centralManagerDidUpdateState(_ c: CBCentralManager) {
        switch c.state {
        case .poweredOn:
            if let orbit, orbit.state == .connected { orbit.discoverServices([Self.service]) } else { if wanted { state = .searching }; look() }
        case .unauthorized: state = .notAllowed
        case .poweredOff: sensors.stop(); pipe = nil; state = .bluetoothOff
        default: break
        }
    }
    func centralManager(_ c: CBCentralManager, willRestoreState d: [String: Any]) {
        if let p = (d[CBCentralManagerRestoredStatePeripheralsKey] as? [CBPeripheral])?.first { orbit = p; p.delegate = self }
    }
    func centralManager(_ c: CBCentralManager, didDiscover p: CBPeripheral, advertisementData: [String: Any], rssi: NSNumber) {
        c.stopScan()
        if let old = orbit, old != p { c.cancelPeripheralConnection(old) }
        join(p)
    }
    func centralManager(_ c: CBCentralManager, didConnect p: CBPeripheral) {
        c.stopScan(); store.set(p.identifier.uuidString, forKey: "orbit")
        state = .connecting; p.discoverServices([Self.service])
    }
    func centralManager(_ c: CBCentralManager, didFailToConnect p: CBPeripheral, error: Error?) { lost(p, error) }
    func centralManager(_ c: CBCentralManager, didDisconnectPeripheral p: CBPeripheral, error: Error?) { lost(p, error) }
    private func lost(_ p: CBPeripheral, _ error: Error?) {
        guard p == orbit else { return }
        sensors.stop(); pipe = nil; orbitBattery = nil
        guard wanted else { state = .off; return }
        if (error as? CBError)?.code == .peerRemovedPairingInformation { state = .needsForget; return }
        state = .searching; look()
    }

    func peripheral(_ p: CBPeripheral, didDiscoverServices error: Error?) {
        guard let s = p.services?.first(where: { $0.uuid == Self.service }) else { central?.cancelPeripheralConnection(p); return }
        p.discoverCharacteristics([Self.input, Self.output, Self.picture], for: s)
    }
    func peripheral(_ p: CBPeripheral, didDiscoverCharacteristicsFor s: CBService, error: Error?) {
        pipe = s.characteristics?.first { $0.uuid == Self.input }
        let found = s.characteristics?.first { $0.uuid == Self.picture }
        guard let out = s.characteristics?.first(where: { $0.uuid == Self.output }) else { return }
        state = .pairing; screenPipe = found
        p.readValue(for: out)  // protected, so iOS shows its Pair question the first time
    }
    func peripheral(_ p: CBPeripheral, didUpdateValueFor c: CBCharacteristic, error: Error?) {
        if c.uuid == Self.picture { if let v = c.value { arrived(v) }; return }
        guard c.uuid == Self.output else { return }
        if let v = c.value, Ear.isVoice(v) { ear.take(v); return }
        if error != nil { if state == .pairing { disconnect() }; return }
        if let v = c.value, news([UInt8](v)) || shots.take([UInt8](v), isOpen: appIsOpen, send: { [weak self] in self?.order($0) }) { return }
        if let v = c.value, v.count >= 2 { orbitBattery = v[0] <= 100 ? Int(v[0]) : nil; sensors.wants = v[1]; let t = v.count >= 4 ? Typing.Kind(rawValue: v[2]).map { Typing(kind: $0, max: Int(v[3])) } : nil; if t != typing { typing = t } }
        if state != .connected { state = .connected; p.setNotifyValue(true, for: c); let w = sensors.wants; sensors.start(); sensors.wants = w; if screenPipe == nil { screen.state = .old } else if watching { watch(true) } }
        showIsland(); if let v = c.value { beta.status([UInt8](v)); hear(v.count >= 2 && v[1] & 16 != 0) }
    }
    /// Orbit wants its radio voices to be heard here. It uses its own speaker until this phone says that it plays.
    private func hear(_ on: Bool) {
        if on == (ear.place != nil) { return }
        if on { if ear.open() { order(Data([13, 1])) } } else { ear.close(); order(Data([13, 0])) }
    }
    func peripheral(_ p: CBPeripheral, didUpdateNotificationStateFor c: CBCharacteristic, error: Error?) {
        if c.uuid == Self.picture, c.isNotifying, watching { ask(true) }
    }
    func peripheral(_ p: CBPeripheral, didModifyServices s: [CBService]) { p.discoverServices([Self.service]) }

    #if DEBUG
    func demo() {
        state = .connected; orbitBattery = 76; let a = CommandLine.arguments
        if let i = a.firstIndex(of: "-picture"), let p = CGDataProvider(filename: a[i + 1]) { screen.image = CGImage(pngDataProviderSource: p, decode: nil, shouldInterpolate: false, intent: .defaultIntent); screen.state = .live }
        if let i = a.firstIndex(of: "-beta"), let k = UInt8(a[i + 1]).flatMap(Beta.See.init) { beta.demo(k) }
        if a.contains("-ear") { hear(true) }
        if let i = a.firstIndex(of: "-shot"), let d = FileManager.default.contents(atPath: a[i + 1]) {  // as if Orbit sent this file
            func low(_ n: Int) -> [UInt8] { [UInt8(n & 255), UInt8(n >> 8 & 255), UInt8(n >> 16)] }
            _ = shots.take([0xA9, 7] + low(d.count), isOpen: true) { print("answer", [UInt8]($0)) }
            for at in stride(from: 0, to: d.count, by: 177) { _ = shots.take([0xAA, 7] + low(at) + d[at..<min(at + 177, d.count)], isOpen: true) { print("answer", [UInt8]($0)) } }
        }
        if let i = a.firstIndex(of: "-news") { for m in a[i + 1].split(separator: "/") { _ = news(m.split(separator: ",").compactMap { UInt8($0) }) } }
        if let i = a.firstIndex(of: "-type"), let k = UInt8(a[i + 1]).flatMap(Typing.Kind.init) { typing = Typing(kind: k, max: 56) }
    }
    #endif
}
