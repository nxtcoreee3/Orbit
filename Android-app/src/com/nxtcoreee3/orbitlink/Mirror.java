package com.nxtcoreee3.orbitlink;

import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.hardware.display.DisplayManager;
import android.hardware.display.VirtualDisplay;
import android.media.Image;
import android.media.ImageReader;
import android.media.projection.MediaProjection;
import android.media.projection.MediaProjectionManager;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.DisplayMetrics;
import android.view.Display;
import java.nio.ByteBuffer;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/** Shares this phone's screen with Orbit, as small pictures. Android asks first and shows that it is on. */
final class Mirror {
    private static final int W = 320, H = 170;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Display screen;
    private final Runnable ended;
    private MediaProjection projection;
    private VirtualDisplay display;
    private ImageReader reader;
    private Bitmap last;
    private int width, height, shownLevel = -1, shownFill = -1;
    private final Jpeg jpeg = new Jpeg();
    private boolean busy, stopped;
    private long sentAt;

    /** Throws when Android does not allow it after all. */
    Mirror(Context c, int result, Intent data, Runnable ended) {
        this.ended = ended; screen = c.getSystemService(DisplayManager.class).getDisplay(Display.DEFAULT_DISPLAY);
        projection = c.getSystemService(MediaProjectionManager.class).getMediaProjection(result, data);
        if (projection == null) throw new IllegalStateException("no projection");
        projection.registerCallback(new MediaProjection.Callback() { @Override public void onStop() { stop(); } }, main);
        size(); display = projection.createVirtualDisplay("Orbit", width, height, 160, DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR, reader.getSurface(), null, main);
        main.post(tick);
    }
    /** Large enough to fill Orbit's screen, in the shape of this one. */
    @SuppressWarnings("deprecation") private boolean size() {
        DisplayMetrics m = new DisplayMetrics(); screen.getRealMetrics(m);
        float k = Math.max(W / (float) m.widthPixels, H / (float) m.heightPixels); int w = Math.max(W, Math.round(m.widthPixels * k)), h = Math.max(H, Math.round(m.heightPixels * k));
        if (w == width && h == height) return false; width = w; height = h; reader = ImageReader.newInstance(w, h, PixelFormat.RGBA_8888, 2); return true;
    }
    /** The phone was turned. */
    void turned() { if (stopped || display == null) return; ImageReader old = reader; if (size()) { display.setSurface(null); display.resize(width, height, 160); display.setSurface(reader.getSurface()); old.close(); } }

    private final Runnable tick = new Runnable() {
        @Override public void run() {
            if (stopped) return; main.postDelayed(this, 40); if (busy || !LinkService.pictureWanted()) return;
            boolean fresh = false;
            try (Image i = reader.acquireLatestImage()) {
                if (i != null) {
                    Image.Plane p = i.getPlanes()[0]; int wide = p.getRowStride() / p.getPixelStride(); ByteBuffer b = p.getBuffer();
                    if (last == null || last.getWidth() != wide || last.getHeight() != i.getHeight()) last = Bitmap.createBitmap(wide, i.getHeight(), Bitmap.Config.ARGB_8888);
                    b.rewind(); if (b.remaining() >= wide * i.getHeight() * 4 - (wide - i.getWidth()) * 4) { if (b.remaining() < last.getByteCount()) { ByteBuffer full = ByteBuffer.allocate(last.getByteCount()); full.put(b); full.rewind(); b = full; } last.copyPixelsFromBuffer(b); fresh = true; }
                }
            } catch (RuntimeException e) { return; }
            int level = LinkService.level, fill = LinkService.on; long now = SystemClock.elapsedRealtime();
            if (last == null || (!fresh && level == shownLevel && fill == shownFill && now - sentAt < 1000)) return;
            shownLevel = level; shownFill = fill; sentAt = now; busy = true;
            float k = fill != 0 ? Math.max(W / (float) width, H / (float) height) : Math.min(W / (float) width, H / (float) height); int w = Math.min(W, Math.round(width * k)), h = Math.min(H, Math.round(height * k));
            Bitmap out = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888); Matrix m = new Matrix(); m.setScale(k, k); m.postTranslate(-(width * k - w) * level / 100f, -(height * k - h) * level / 100f);
            new Canvas(out).drawBitmap(last, m, new Paint(Paint.FILTER_BITMAP_FLAG));
            worker.execute(() -> { byte[] j = jpeg.of(out); main.post(() -> { busy = false; if (!stopped) LinkService.picture(j); }); });
        }
    };
    void stop() {
        if (stopped) return; stopped = true; main.removeCallbacks(tick); worker.shutdown();
        if (display != null) display.release(); if (projection != null) projection.stop(); if (reader != null) reader.close(); ended.run();
    }
}
