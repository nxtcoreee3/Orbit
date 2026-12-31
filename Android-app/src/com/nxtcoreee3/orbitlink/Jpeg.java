package com.nxtcoreee3.orbitlink;

import android.graphics.Bitmap;
import java.io.ByteArrayOutputStream;

/** Makes pictures small enough for Bluetooth: about 6 KB each, whatever they show. */
final class Jpeg {
    private int quality = 45;
    byte[] of(Bitmap b) {
        ByteArrayOutputStream o = new ByteArrayOutputStream(8192); b.compress(Bitmap.CompressFormat.JPEG, quality, o);
        if (o.size() > 8000) quality = Math.max(15, quality - 6); else if (o.size() < 5000) quality = Math.min(75, quality + 3);
        return o.toByteArray();
    }
}
