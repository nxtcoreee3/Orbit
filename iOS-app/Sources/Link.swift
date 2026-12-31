import CoreBluetooth
import Foundation

/// Finds the T-Embed, pairs once, and reconnects by itself from then on, also in the background.
final class Link: NSObject, ObservableObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    enum State: Equatable { case off, bluetoothOff, notAllowed, searching, connecting, pairing, connected, needsForget }
    static let service = CBUUID(string: "7A0E0001-6C1B-4B8E-9C55-0B17C0DE0001")
    static let input = CBUUID(string: "7A0E0002-6C1B-4B8E-9C55-0B17C0DE0001")
    static let output = CBUUID(string: "7A0E0003-6C1B-4B8E-9C55-0B17C0DE0001")

    static let picture = CBUUID(string: "7A0E0004-6C1B-4B8E-9C55-0B17C0DE0001")

    @Published private(set) var state: State = .off { didSet { if state != .connected { screenPipe = nil; if screen.state != .off { screen.stop() } } } }
    @Published private(set) var orbitBattery: Int?
    let sensors: Sensors, screen = LiveScreen()
    private var central: CBCentralManager?, orbit: CBPeripheral?, pipe: CBCharacteristic?, screenPipe: CBCharacteristic?, watching = false, retry: Timer?
    private let store = UserDefaults.standard
    private var wanted: Bool { get { store.bool(forKey: "wanted") } set { store.set(newValue, forKey: "wanted") } }

    init(sensors: Sensors) {
        self.sensors = sensors
        super.init()
        sensors.send = { [weak self] in self?.write($0) }
        if wanted { wake() }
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
        if on { screen.start(); if screenPipe.isNotifying { ask(true) } else { orbit.setNotifyValue(true, for: screenPipe) } } else { ask(false); screen.stop() }
        if on { retry = .scheduledTimer(withTimeInterval: 4, repeats: true) { [weak self] t in if self?.screen.state == .waiting { self?.ask(true) } else { t.invalidate() } } }
    }
    private func ask(_ on: Bool) { if let orbit, let pipe { orbit.writeValue(Data([4, on ? 1 : 0]), for: pipe, type: .withResponse) } }
    private func arrived(_ d: Data) {
        guard watching else { return }
        switch screen.decoder.take(d) {
        case .picture: screen.image = screen.decoder.image(); if screen.state != .live { screen.state = .live }
        case .off: screen.state = .notShared
        case .lost: ask(true)
        case .nothing: break
        }
    }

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
        if error != nil { if state == .pairing { disconnect() }; return }
        if let v = c.value, v.count >= 2 { orbitBattery = v[0] <= 100 ? Int(v[0]) : nil; sensors.wants = v[1] }
        if state != .connected { state = .connected; p.setNotifyValue(true, for: c); let w = sensors.wants; sensors.start(); sensors.wants = w; if screenPipe == nil { screen.state = .old } else if watching { watch(true) } }
    }
    func peripheral(_ p: CBPeripheral, didUpdateNotificationStateFor c: CBCharacteristic, error: Error?) {
        if c.uuid == Self.picture, c.isNotifying, watching { ask(true) }
    }
    func peripheral(_ p: CBPeripheral, didModifyServices s: [CBService]) { p.discoverServices([Self.service]) }

    #if DEBUG
    func demo() { state = .connected; orbitBattery = 76 }
    #endif
}
