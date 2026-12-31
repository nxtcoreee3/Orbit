import AVFoundation
import CoreImage
import Photos
import SwiftUI

/// The iPhone's camera for Orbit: small pictures go to the T-Embed, photos and videos stay here in full quality. The dial zooms, a press takes a photo, a hold records.
final class Camera: NSObject, ObservableObject, AVCaptureVideoDataOutputSampleBufferDelegate, AVCapturePhotoCaptureDelegate, AVCaptureFileOutputRecordingDelegate {
    @Published private(set) var note = "Starting the camera"
    @Published private(set) var recording = false
    let session = AVCaptureSession()
    private let beta: Beta, queue = DispatchQueue(label: "camera"), frames = AVCaptureVideoDataOutput(), stills = AVCapturePhotoOutput(), film = AVCaptureMovieFileOutput(), drawing = CIContext()
    private var device: AVCaptureDevice?, turning: AVCaptureDevice.RotationCoordinator?, most = 1.0, zoom = 1.0, photos = 0, since: Date?, asked = false, beat: Timer?, quality = 0.45, open = false
    private let lock = NSLock(); private var wanted = false  // a picture is wanted: read on the camera's queue
    init(_ b: Beta) { beta = b }

    func start() {
        open = true; beta.aimed = { [weak self] in self?.aim($0) }
        AVCaptureDevice.requestAccess(for: .video) { ok in
            guard ok else { DispatchQueue.main.async { self.note = "Allow the camera for Orbit Link in Settings."; self.beta.report(2) }; return }
            AVCaptureDevice.requestAccess(for: .audio) { sound in self.queue.async { self.build(sound) } }
        }
    }
    private func build(_ sound: Bool) {
        guard let d = AVCaptureDevice.default(.builtInWideAngleCamera, for: .video, position: .back), let input = try? AVCaptureDeviceInput(device: d) else { return say("This device has no camera Orbit can use.") }
        session.beginConfiguration(); session.sessionPreset = .high
        if session.canAddInput(input) { session.addInput(input) }
        if sound, let m = AVCaptureDevice.default(for: .audio), let i = try? AVCaptureDeviceInput(device: m), session.canAddInput(i) { session.addInput(i) }
        frames.alwaysDiscardsLateVideoFrames = true; frames.videoSettings = [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA]; frames.setSampleBufferDelegate(self, queue: queue)
        for o in [frames, stills, film] as [AVCaptureOutput] where session.canAddOutput(o) { session.addOutput(o) }
        session.commitConfiguration(); device = d; turning = .init(device: d, previewLayer: nil); most = min(8, max(1, d.activeFormat.videoMaxZoomFactor)); session.startRunning()
        DispatchQueue.main.async {
            guard self.open else { self.queue.async { self.session.stopRunning() }; return }
            self.note = "Your T-Embed shows this picture"; self.aim(false); self.tell()
            let t = Timer(timeInterval: 0.04, repeats: true) { [weak self] _ in self?.tick() }; RunLoop.main.add(t, forMode: .common); self.beat = t
        }
    }
    func stop() {
        open = false; beta.aimed = nil; beat?.invalidate(); beat = nil; beta.report(0, photos: photos); if film.isRecording { film.stopRecording() }
        queue.asyncAfter(deadline: .now() + 0.3) { self.session.stopRunning() }
    }

    // Orbit's dial
    private func aim(_ pressed: Bool) {
        let z = pow(most, Double(beta.level) / 100); if abs(z - zoom) > 0.005, let d = device { zoom = z; queue.async { if (try? d.lockForConfiguration()) != nil { d.videoZoomFactor = z; d.unlockForConfiguration() } } }
        if pressed { photo() }; let on = beta.on != 0; if on != asked { asked = on; record(on) }
    }
    private func tick() { tell(); if beta.pictureWanted { lock.withLock { wanted = true } } }
    private func tell() { beta.report(1, zoom: zoom, photos: photos, seconds: since.map { Int(Date().timeIntervalSince($0)) + 1 } ?? 0) }
    private func turn(_ o: AVCaptureOutput) { if let c = o.connection(with: .video), let a = turning?.videoRotationAngleForHorizonLevelCapture, c.videoRotationAngle != a, c.isVideoRotationAngleSupported(a) { c.videoRotationAngle = a } }

    // The pictures for Orbit
    func captureOutput(_ o: AVCaptureOutput, didOutput b: CMSampleBuffer, from c: AVCaptureConnection) {
        guard lock.withLock({ let w = wanted; wanted = false; return w }), let p = CMSampleBufferGetImageBuffer(b) else { return }
        turn(frames); if let j = Self.small(CIImage(cvPixelBuffer: p), drawing, &quality) { DispatchQueue.main.async { self.beta.send(picture: j) } }
    }
    /// Upright and in Orbit's shape: a wide picture fills the screen, a tall one fits into it.
    static func small(_ i: CIImage, _ drawing: CIContext, _ quality: inout Double) -> Data? {
        let e = i.extent, wide = e.width > e.height, k = wide ? max(320 / e.width, 170 / e.height) : 170 / e.height, s = i.transformed(by: CGAffineTransform(scaleX: k, y: k)), r = s.extent, w = min(320, r.width.rounded(.down))
        let cut = s.cropped(to: CGRect(x: (r.midX - w / 2).rounded(), y: (r.midY - 85).rounded(), width: w, height: 170))
        guard let space = CGColorSpace(name: CGColorSpace.sRGB), let j = drawing.jpegRepresentation(of: cut, colorSpace: space, options: [kCGImageDestinationLossyCompressionQuality as CIImageRepresentationOption: quality]) else { return nil }
        if j.count > 8000 { quality = max(0.1, quality - 0.06) } else if j.count < 5000 { quality = min(0.75, quality + 0.03) }; return j
    }

    // Photos and videos
    func photo() { queue.async { guard self.session.isRunning, self.stills.connection(with: .video) != nil else { return }; self.turn(self.stills); self.stills.capturePhoto(with: AVCapturePhotoSettings(), delegate: self) } }
    func photoOutput(_ o: AVCapturePhotoOutput, didFinishProcessingPhoto p: AVCapturePhoto, error: Error?) {
        guard let d = p.fileDataRepresentation() else { return say("The photo did not work") }
        keep("Photo saved") { PHAssetCreationRequest.forAsset().addResource(with: .photo, data: d, options: nil) } then: { if $0 { self.photos += 1 } }
    }
    func record(_ on: Bool) {
        queue.async {
            if !on { if self.film.isRecording { self.film.stopRecording() }; return }
            guard self.session.isRunning, !self.film.isRecording, self.film.connection(with: .video) != nil else { return }
            self.turn(self.film); self.film.startRecording(to: FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString + ".mov"), recordingDelegate: self)
        }
    }
    func fileOutput(_ o: AVCaptureFileOutput, didStartRecordingTo u: URL, from c: [AVCaptureConnection]) { DispatchQueue.main.async { self.since = Date(); self.recording = true; self.note = "Recording" } }
    func fileOutput(_ o: AVCaptureFileOutput, didFinishRecordingTo u: URL, from c: [AVCaptureConnection], error: Error?) {
        DispatchQueue.main.async { self.since = nil; self.recording = false }
        let whole = error == nil || (error as NSError?)?.userInfo[AVErrorRecordingSuccessfullyFinishedKey] as? Bool == true; guard whole else { try? FileManager.default.removeItem(at: u); return say("No video was saved") }
        keep("Video saved") { let o = PHAssetResourceCreationOptions(); o.shouldMoveFile = true; PHAssetCreationRequest.forAsset().addResource(with: .video, fileURL: u, options: o) } then: { _ in try? FileManager.default.removeItem(at: u) }
    }
    private func keep(_ done: String, _ change: @escaping () -> Void, then: @escaping (Bool) -> Void) {
        PHPhotoLibrary.requestAuthorization(for: .addOnly) { s in
            guard s == .authorized || s == .limited else { self.say("Allow Orbit Link to add photos in Settings."); return DispatchQueue.main.async { then(false) } }
            PHPhotoLibrary.shared().performChanges(change) { ok, _ in self.say(ok ? done : "It could not be saved"); DispatchQueue.main.async { then(ok) } }
        }
    }
    private func say(_ s: String) { DispatchQueue.main.async { self.note = s } }
}

struct CameraScreen: View {
    @StateObject private var camera: Camera
    @ObservedObject var beta: Beta
    let close: () -> Void
    @Environment(\.scenePhase) private var phase
    init(beta: Beta, close: @escaping () -> Void) { _camera = StateObject(wrappedValue: Camera(beta)); self.beta = beta; self.close = close }
    var body: some View {
        VStack(spacing: 16) {
            Preview(session: camera.session).ignoresSafeArea(edges: .top)
            Text(camera.note).font(.subheadline).multilineTextAlignment(.center)
            HStack(spacing: 12) { button("Photo") { camera.photo() }; button(camera.recording ? "Stop" : "Record") { camera.record(!camera.recording) }; button("Close", close) }.padding(.horizontal, 16).padding(.bottom, 12)
        }
        .background(Color.black.ignoresSafeArea()).foregroundStyle(.white)
        .onAppear { UIApplication.shared.isIdleTimerDisabled = true; camera.start() }.onDisappear { UIApplication.shared.isIdleTimerDisabled = false; camera.stop() }
        .onChange(of: beta.see) { if beta.see != .camera { close() } }.onChange(of: phase) { if phase == .background { close() } }
    }
    private func button(_ s: String, _ act: @escaping () -> Void) -> some View { Button(action: act) { Text(s).font(.headline).frame(maxWidth: .infinity, minHeight: 54).background(Color(red: 0.15, green: 0.19, blue: 0.29), in: RoundedRectangle(cornerRadius: 16)) } }
}
private struct Preview: UIViewRepresentable {
    let session: AVCaptureSession
    final class Screen: UIView { override class var layerClass: AnyClass { AVCaptureVideoPreviewLayer.self } }
    func makeUIView(context: Context) -> Screen { let v = Screen(); (v.layer as? AVCaptureVideoPreviewLayer)?.session = session; return v }
    func updateUIView(_ v: Screen, context: Context) {}
}
