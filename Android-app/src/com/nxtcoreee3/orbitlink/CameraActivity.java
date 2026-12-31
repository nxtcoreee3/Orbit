package com.nxtcoreee3.orbitlink;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.ContentValues;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.ImageFormat;
import android.graphics.Matrix;
import android.graphics.Rect;
import android.graphics.SurfaceTexture;
import android.graphics.drawable.GradientDrawable;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCaptureSession;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraDevice;
import android.hardware.camera2.CameraManager;
import android.hardware.camera2.CameraMetadata;
import android.hardware.camera2.CaptureRequest;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.Image;
import android.media.ImageReader;
import android.media.MediaRecorder;
import android.media.MediaScannerConnection;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.provider.MediaStore;
import android.util.Size;
import android.view.Gravity;
import android.view.OrientationEventListener;
import android.view.Surface;
import android.view.TextureView;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** The phone's camera for Orbit: small pictures go to the T-Embed, photos and videos stay here in full quality. The dial zooms, a press takes a photo, a hold records. */
@SuppressWarnings("deprecation")  // the older calls work on every Android from 8 on
public final class CameraActivity extends Activity implements TextureView.SurfaceTextureListener {
    private final Handler main = new Handler(Looper.getMainLooper());
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Jpeg jpeg = new Jpeg();
    private TextureView view;
    private TextView note;
    private Button record;
    private OrientationEventListener turning;
    private int turned;  // how the phone is held: 0, 90, 180 or 270
    private CameraDevice camera;
    private CameraCaptureSession session;
    private CameraCharacteristics about;
    private ImageReader stills;
    private Size video = new Size(1280, 720);
    private int sensor = 90, photos, session_;
    private float most = 1, zoom = 1;
    private boolean opening, busy, wantRecord, alive;
    private MediaRecorder recorder;
    private boolean rolling;
    private Shot film;
    private long rollingSince;
    private Surface shown;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        FrameLayout all = new FrameLayout(this); all.setBackgroundColor(0xFF000000);
        view = new TextureView(this); view.setSurfaceTextureListener(this); all.addView(view, new FrameLayout.LayoutParams(-1, -1, Gravity.CENTER));
        LinearLayout bar = new LinearLayout(this); bar.setOrientation(LinearLayout.VERTICAL); bar.setGravity(Gravity.CENTER_HORIZONTAL); bar.setPadding(dp(16), dp(12), dp(16), dp(24)); bar.setBackgroundColor(0x99080A14);
        note = new TextView(this); note.setTextColor(0xFFF2F5FF); note.setTextSize(15); note.setGravity(Gravity.CENTER); note.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE); bar.addView(note);
        LinearLayout row = new LinearLayout(this); row.setPadding(0, dp(12), 0, 0); bar.addView(row, new LinearLayout.LayoutParams(-1, -2));
        row.addView(button("Photo", v -> photo()), new LinearLayout.LayoutParams(0, -2, 1)); record = button("Record", v -> roll(!wantRecord)); LinearLayout.LayoutParams mid = new LinearLayout.LayoutParams(0, -2, 1); mid.setMargins(dp(12), 0, dp(12), 0); row.addView(record, mid); row.addView(button("Close", v -> finish()), new LinearLayout.LayoutParams(0, -2, 1));
        all.addView(bar, new FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM));
        all.setOnApplyWindowInsetsListener((v, in) -> { bar.setPadding(dp(16), dp(12), dp(16), dp(24) + in.getSystemWindowInsetBottom()); return in; });
        setContentView(all);
        turning = new OrientationEventListener(this) { @Override public void onOrientationChanged(int d) { if (d < 0) return; int off = Math.abs((d - turned + 540) % 360 - 180); if (off > 55) turned = (d + 45) / 90 * 90 % 360; } };
        List<String> ask = new ArrayList<>();
        for (String p : Build.VERSION.SDK_INT < 29 ? new String[]{Manifest.permission.CAMERA, Manifest.permission.RECORD_AUDIO, Manifest.permission.WRITE_EXTERNAL_STORAGE} : new String[]{Manifest.permission.CAMERA, Manifest.permission.RECORD_AUDIO}) if (!LinkService.has(this, p)) ask.add(p);
        if (!ask.isEmpty() && b == null) requestPermissions(ask.toArray(new String[0]), 1);
        say("Starting the camera");
    }
    @Override public void onRequestPermissionsResult(int code, String[] names, int[] results) { if (LinkService.has(this, Manifest.permission.CAMERA)) open(); else { LinkService.report(2, 1, 0, 0); finish(); } }
    @Override protected void onResume() { super.onResume(); alive = true; turning.enable(); LinkService.onAim = this::aim; open(); main.post(tick); }
    @Override protected void onPause() { super.onPause(); alive = false; turning.disable(); LinkService.onAim = null; main.removeCallbacks(tick); close(); if (LinkService.has(this, Manifest.permission.CAMERA)) LinkService.report(0, 1, photos, 0); }
    @Override protected void onDestroy() { super.onDestroy(); worker.shutdown(); }
    @Override public void onSurfaceTextureAvailable(SurfaceTexture s, int w, int h) { open(); }
    @Override public void onSurfaceTextureSizeChanged(SurfaceTexture s, int w, int h) { }
    @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture s) { close(); return true; }
    @Override public void onSurfaceTextureUpdated(SurfaceTexture s) { }

    // ---- the camera
    @SuppressLint("MissingPermission") private void open() {
        if (!alive || camera != null || opening || !view.isAvailable() || !LinkService.has(this, Manifest.permission.CAMERA)) return;
        try {
            CameraManager m = getSystemService(CameraManager.class); String use = null;
            for (String id : m.getCameraIdList()) { CameraCharacteristics c = m.getCameraCharacteristics(id); Integer f = c.get(CameraCharacteristics.LENS_FACING); if (use == null || (f != null && f == CameraMetadata.LENS_FACING_BACK)) { use = id; about = c; if (f != null && f == CameraMetadata.LENS_FACING_BACK) break; } }
            if (use == null) { fail(); return; }
            Integer o = about.get(CameraCharacteristics.SENSOR_ORIENTATION); sensor = o == null ? 90 : o; Float z = about.get(CameraCharacteristics.SCALER_AVAILABLE_MAX_DIGITAL_ZOOM); most = z == null ? 1 : Math.max(1, Math.min(8, z));
            StreamConfigurationMap sizes = about.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP); if (sizes == null) { fail(); return; }
            List<Size> films = Arrays.asList(sizes.getOutputSizes(MediaRecorder.class)); video = null;
            for (Size s : sizes.getOutputSizes(SurfaceTexture.class)) if (films.contains(s) && s.getWidth() <= 1920 && s.getWidth() * 9 == s.getHeight() * 16 && (video == null || s.getWidth() > video.getWidth())) video = s;
            if (video == null) for (Size s : films) if (s.getWidth() <= 1920 && (video == null || s.getWidth() > video.getWidth())) video = s;
            Size still = Collections.max(Arrays.asList(sizes.getOutputSizes(ImageFormat.JPEG)), (a, b) -> Long.compare((long) a.getWidth() * a.getHeight(), (long) b.getWidth() * b.getHeight()));
            stills = ImageReader.newInstance(still.getWidth(), still.getHeight(), ImageFormat.JPEG, 2); stills.setOnImageAvailableListener(this::developed, main);
            boolean tall = sensor % 180 == 90; int w = tall ? video.getHeight() : video.getWidth(), h = tall ? video.getWidth() : video.getHeight(); View p = (View) view.getParent(); float k = Math.min(p.getWidth() / (float) w, p.getHeight() / (float) h);
            view.setLayoutParams(new FrameLayout.LayoutParams(Math.round(w * k), Math.round(h * k), Gravity.CENTER));
            view.getSurfaceTexture().setDefaultBufferSize(video.getWidth(), video.getHeight()); shown = new Surface(view.getSurfaceTexture());
            opening = true; m.openCamera(use, new CameraDevice.StateCallback() {
                @Override public void onOpened(CameraDevice c) { opening = false; if (!alive) { c.close(); return; } camera = c; begin(); }
                @Override public void onDisconnected(CameraDevice c) { opening = false; c.close(); if (camera == c) close(); say("Another app is using the camera"); }
                @Override public void onError(CameraDevice c, int e) { opening = false; c.close(); if (camera == c) close(); fail(); }
            }, main);
        } catch (CameraAccessException | RuntimeException e) { opening = false; fail(); }
    }
    private void fail() { say("The camera did not start. Close other camera apps and try again."); LinkService.report(0, 1, photos, 0); }
    private void close() {
        stopFilm(); if (session != null) { session.close(); session = null; } if (camera != null) { camera.close(); camera = null; } if (stills != null) { stills.close(); stills = null; } if (shown != null) { shown.release(); shown = null; }
    }
    /** With the recorder there is no separate still picture: every phone can do these two combinations. */
    private void begin() {
        if (camera == null) return; int mine = ++session_; if (session != null) { session.close(); session = null; }
        Surface second = recorder != null ? recorder.getSurface() : stills.getSurface();
        try {
            camera.createCaptureSession(Arrays.asList(shown, second), new CameraCaptureSession.StateCallback() {
                @Override public void onConfigured(CameraCaptureSession s) {
                    if (mine != session_ || camera == null) return; session = s; show();
                    if (recorder != null && !rolling) try { recorder.start(); rolling = true; rollingSince = SystemClock.elapsedRealtime(); say("Recording"); } catch (RuntimeException e) { filmFailed(); }
                    else say("Your T-Embed shows this picture");
                }
                @Override public void onConfigureFailed(CameraCaptureSession s) { if (mine != session_) return; if (recorder != null) filmFailed(); else fail(); }
            }, main);
        } catch (CameraAccessException | RuntimeException e) { if (recorder != null) filmFailed(); else fail(); }
    }
    private void show() {
        if (session == null || camera == null) return;
        try {
            CaptureRequest.Builder r = camera.createCaptureRequest(recorder != null ? CameraDevice.TEMPLATE_RECORD : CameraDevice.TEMPLATE_PREVIEW); r.addTarget(shown); if (recorder != null) r.addTarget(recorder.getSurface());
            common(r, recorder != null); session.setRepeatingRequest(r.build(), null, main);
        } catch (CameraAccessException | RuntimeException ignored) { }  // the session is just being replaced
    }
    private void common(CaptureRequest.Builder r, boolean film) {
        int want = film ? CameraMetadata.CONTROL_AF_MODE_CONTINUOUS_VIDEO : CameraMetadata.CONTROL_AF_MODE_CONTINUOUS_PICTURE; int[] can = about.get(CameraCharacteristics.CONTROL_AF_AVAILABLE_MODES);
        if (can != null) for (int c : can) if (c == want) r.set(CaptureRequest.CONTROL_AF_MODE, want);
        Rect a = about.get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE); if (a == null) return; int w = Math.round(a.width() / zoom), h = Math.round(a.height() / zoom), x = (a.width() - w) / 2, y = (a.height() - h) / 2;
        r.set(CaptureRequest.SCALER_CROP_REGION, new Rect(x, y, x + w, y + h));
    }

    // ---- Orbit's dial
    private void aim(boolean shot) {
        if (LinkService.see != LinkService.CAMERA) { finish(); return; }
        float z = (float) Math.pow(most, LinkService.level / 100f); if (Math.abs(z - zoom) > .005f) { zoom = z; show(); }
        if (shot) photo(); boolean on = LinkService.on != 0; if (on != asked) { asked = on; roll(on); }
    }
    private boolean asked;

    // ---- the pictures for Orbit
    private final Runnable tick = new Runnable() {
        @Override public void run() {
            if (!alive) return; main.postDelayed(this, 40); if (LinkService.see != LinkService.CAMERA) { finish(); return; }
            int seconds = rolling ? (int) ((SystemClock.elapsedRealtime() - rollingSince) / 1000) + 1 : 0; if (session != null) LinkService.report(1, zoom, photos, seconds); String label = wantRecord ? "Stop" : "Record"; if (!label.contentEquals(record.getText())) record.setText(label);
            if (busy || session == null || !LinkService.pictureWanted()) return;
            boolean tall = view.getHeight() > view.getWidth(); Bitmap b = tall ? view.getBitmap(180, 320) : view.getBitmap(320, 180); if (b == null) return; int t = turned; busy = true;
            worker.execute(() -> { byte[] j = jpeg.of(small(b, t)); main.post(() -> { busy = false; if (alive) LinkService.picture(j); }); });
        }
    };
    /** Upright the way the phone is held, and cut to Orbit's shape. */
    static Bitmap small(Bitmap b, int turned) {
        Matrix m = new Matrix(); m.postRotate(turned); boolean side = turned % 180 != 0; int w = side ? b.getHeight() : b.getWidth(), h = side ? b.getWidth() : b.getHeight();
        if (w > h) { Bitmap r = Bitmap.createBitmap(b, 0, 0, b.getWidth(), b.getHeight(), m, true); return Bitmap.createBitmap(r, 0, (r.getHeight() - 170) / 2, r.getWidth(), 170); }
        float k = 170f / h; m.postScale(k, k); return Bitmap.createBitmap(b, 0, 0, b.getWidth(), b.getHeight(), m, true);
    }

    // ---- photos and videos
    private void photo() {
        if (session == null) return;
        if (recorder != null) {  // while recording: a frame of the video
            boolean tall = sensor % 180 == 90; Bitmap b = view.getBitmap(tall ? video.getHeight() : video.getWidth(), tall ? video.getWidth() : video.getHeight()); if (b == null) return; int t = turned;
            worker.execute(() -> { Matrix m = new Matrix(); m.postRotate(t); ByteArrayOutputStream o = new ByteArrayOutputStream(); Bitmap.createBitmap(b, 0, 0, b.getWidth(), b.getHeight(), m, true).compress(Bitmap.CompressFormat.JPEG, 92, o); keep(o.toByteArray()); }); return;
        }
        try {
            CaptureRequest.Builder r = camera.createCaptureRequest(CameraDevice.TEMPLATE_STILL_CAPTURE); r.addTarget(stills.getSurface()); common(r, false); r.set(CaptureRequest.JPEG_ORIENTATION, (sensor + turned) % 360); r.set(CaptureRequest.JPEG_QUALITY, (byte) 95);
            session.capture(r.build(), null, main);
        } catch (CameraAccessException | RuntimeException e) { say("The photo did not work"); }
    }
    private void developed(ImageReader r) {
        byte[] d; try (Image i = r.acquireNextImage()) { if (i == null) return; ByteBuffer b = i.getPlanes()[0].getBuffer(); d = new byte[b.remaining()]; b.get(d); }
        worker.execute(() -> keep(d));
    }
    private void keep(byte[] d) {
        boolean ok = false; Shot s = null; try { s = new Shot(this, false); try (OutputStream o = s.stream()) { o.write(d); } s.done(); ok = true; } catch (IOException | RuntimeException e) { if (s != null) s.drop(); }
        boolean saved = ok; main.post(() -> { if (saved) photos++; say(saved ? "Photo saved" : "The photo could not be saved"); });
    }
    private void roll(boolean on) {
        if (on == wantRecord || camera == null) return; wantRecord = on;
        if (!on) { stopFilm(); begin(); return; }
        try {
            film = new Shot(this, true); boolean sound = LinkService.has(this, Manifest.permission.RECORD_AUDIO);
            recorder = Build.VERSION.SDK_INT >= 31 ? new MediaRecorder(this) : new MediaRecorder(); if (sound) recorder.setAudioSource(MediaRecorder.AudioSource.CAMCORDER); recorder.setVideoSource(MediaRecorder.VideoSource.SURFACE);
            recorder.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4); recorder.setOutputFile(film.file.getFileDescriptor()); recorder.setVideoEncodingBitRate(video.getWidth() >= 1900 ? 14000000 : 8000000); recorder.setVideoFrameRate(30); recorder.setVideoSize(video.getWidth(), video.getHeight()); recorder.setVideoEncoder(MediaRecorder.VideoEncoder.H264);
            if (sound) { recorder.setAudioEncoder(MediaRecorder.AudioEncoder.AAC); recorder.setAudioEncodingBitRate(128000); recorder.setAudioSamplingRate(44100); }
            recorder.setOrientationHint((sensor + turned) % 360); recorder.setOnErrorListener((m, a, b) -> roll(false)); recorder.prepare(); begin();
        } catch (IOException | RuntimeException e) { filmFailed(); }
    }
    private void stopFilm() {
        if (recorder == null) return; boolean ok = rolling; if (session != null) try { session.stopRepeating(); } catch (CameraAccessException | RuntimeException ignored) { }
        if (rolling) try { recorder.stop(); } catch (RuntimeException e) { ok = false; }  // stopped before the first picture
        recorder.release(); recorder = null; rolling = false; wantRecord = false; Shot f = film; film = null; if (f != null) { if (ok) f.done(); else f.drop(); } say(ok ? "Video saved" : "No video was saved");
    }
    private void filmFailed() { rolling = false; if (recorder != null) { recorder.release(); recorder = null; } if (film != null) film.drop(); film = null; wantRecord = false; begin(); say("Recording did not start"); }

    /** A new file in the gallery, in the folder DCIM/Orbit. */
    private static final class Shot {
        final Context c; final Uri uri; final File path; ParcelFileDescriptor file;
        Shot(Context c, boolean film) throws IOException {
            this.c = c.getApplicationContext(); String name = new SimpleDateFormat("'Orbit_'yyyyMMdd_HHmmss_SSS", Locale.US).format(new Date()) + (film ? ".mp4" : ".jpg");
            if (Build.VERSION.SDK_INT >= 29) {
                ContentValues v = new ContentValues(); v.put(MediaStore.MediaColumns.DISPLAY_NAME, name); v.put(MediaStore.MediaColumns.MIME_TYPE, film ? "video/mp4" : "image/jpeg"); v.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DCIM + "/Orbit"); v.put(MediaStore.MediaColumns.IS_PENDING, 1);
                path = null; uri = c.getContentResolver().insert(film ? MediaStore.Video.Media.EXTERNAL_CONTENT_URI : MediaStore.Images.Media.EXTERNAL_CONTENT_URI, v); if (uri == null) throw new IOException("gallery"); file = c.getContentResolver().openFileDescriptor(uri, "rw");
            } else {
                File d = new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DCIM), "Orbit"); d.mkdirs(); uri = null; path = new File(d, name); file = ParcelFileDescriptor.open(path, ParcelFileDescriptor.MODE_CREATE | ParcelFileDescriptor.MODE_READ_WRITE);
            }
            if (file == null) throw new IOException("file");
        }
        OutputStream stream() { return new FileOutputStream(file.getFileDescriptor()); }
        void done() {
            shut(); if (uri != null) { ContentValues v = new ContentValues(); v.put(MediaStore.MediaColumns.IS_PENDING, 0); c.getContentResolver().update(uri, v, null, null); } else MediaScannerConnection.scanFile(c, new String[]{path.getPath()}, null, null);
        }
        void drop() { shut(); if (uri != null) c.getContentResolver().delete(uri, null, null); else path.delete(); }
        private void shut() { try { if (file != null) file.close(); } catch (IOException ignored) { } file = null; }
    }

    private void say(String s) { note.setText(s); }
    private Button button(String s, View.OnClickListener l) { Button b = new Button(this); b.setText(s); b.setAllCaps(false); b.setTextSize(16); b.setTextColor(0xFFF2F5FF); b.setMinHeight(dp(52)); b.setStateListAnimator(null); GradientDrawable d = new GradientDrawable(); d.setColor(0xFF26304A); d.setCornerRadius(dp(16)); b.setBackground(d); b.setOnClickListener(l); return b; }
    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }
}
