package com.nxtcoreee3.orbitlink;

import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.media.MediaScannerConnection;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.MediaStore;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/** Saves the screenshots of Orbit in the gallery, in the folder Pictures/Orbit. */
final class Gallery {
    static boolean save(Context c, byte[] png) {
        String name = new SimpleDateFormat("'Orbit_'yyyyMMdd_HHmmss_SSS", Locale.US).format(new Date()) + ".png"; Uri uri = null; ContentResolver r = c.getContentResolver();
        try {
            if (Build.VERSION.SDK_INT < 29) {
                File d = new File(Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_PICTURES), "Orbit"); d.mkdirs(); File f = new File(d, name);
                try (OutputStream o = new FileOutputStream(f)) { o.write(png); }
                MediaScannerConnection.scanFile(c, new String[]{f.getPath()}, null, null); return true;
            }
            ContentValues v = new ContentValues(); v.put(MediaStore.MediaColumns.DISPLAY_NAME, name); v.put(MediaStore.MediaColumns.MIME_TYPE, "image/png"); v.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_PICTURES + "/Orbit"); v.put(MediaStore.MediaColumns.IS_PENDING, 1);
            uri = r.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, v); if (uri == null) return false;
            try (OutputStream o = r.openOutputStream(uri)) { if (o == null) throw new IOException("gallery"); o.write(png); }
            v = new ContentValues(); v.put(MediaStore.MediaColumns.IS_PENDING, 0); r.update(uri, v, null, null); return true;
        } catch (IOException | RuntimeException e) { if (uri != null) try { r.delete(uri, null, null); } catch (RuntimeException ignored) { } return false; }
    }
    private Gallery() { }
}
