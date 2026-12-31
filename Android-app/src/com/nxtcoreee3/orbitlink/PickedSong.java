package com.nxtcoreee3.orbitlink;

import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;

/** A song the user picked. It is copied first, because files from a cloud cannot be read from the middle. */
final class PickedSong implements Outbox.Song {
    private final String name; private final File file; private final RandomAccessFile data; private final long size;
    private PickedSong(String n, File f) throws IOException { name = n; file = f; data = new RandomAccessFile(f, "r"); size = data.length(); }
    static PickedSong open(Context c, Uri u) {
        String n = null; File f = null;
        try (Cursor q = c.getContentResolver().query(u, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) { if (q != null && q.moveToFirst()) n = q.getString(0); } catch (RuntimeException ignored) { }
        try {
            f = File.createTempFile("song", null, c.getCacheDir());
            try (InputStream i = c.getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(f)) { if (i == null) throw new IOException(); byte[] b = new byte[65536]; for (int k; (k = i.read(b)) > 0; ) o.write(b, 0, k); }
            if (f.length() == 0) throw new IOException(); return new PickedSong(n == null ? "Song.mp3" : n, f);
        } catch (IOException | RuntimeException e) { if (f != null) f.delete(); return null; }
    }
    @Override public String name() { return name; }
    @Override public long size() { return size; }
    @Override public int read(long at, byte[] to, int where, int n) throws IOException { data.seek(at); return data.read(to, where, n); }
    @Override public void close() { try { data.close(); } catch (IOException ignored) { } file.delete(); }
}
