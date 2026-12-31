package com.nxtcoreee3.orbitlink;

import java.util.Arrays;

/** The live screen from the T-Embed. The other half, with the message format, is Firmware/src/screenpkt.h. */
final class Screen {
    static final int WIDTH = 320, HEIGHT = 170, TOTAL = WIDTH * HEIGHT;
    static final int NOTHING = 0, PICTURE = 1, LOST = 2, OFF = 3;  // a full picture has to be asked for; Orbit does not share its screen
    private static final int KEY = 1, LAST = 2, PRIVATE = 8;
    final int[] pixels = new int[TOTAL];  // ARGB
    private int next = -1;  // the number the next message must have, -1 while waiting for a full picture

    void reset() { next = -1; Arrays.fill(pixels, 0xFF000000); }

    int take(byte[] d) {
        if (d == null || d.length < 4) return NOTHING;
        int seq = d[0] & 255, flags = d[1], p = u16(d, 2), i = 4;
        if ((flags & PRIVATE) != 0) { next = -1; return OFF; }
        if ((flags & KEY) != 0) next = seq;
        if (next < 0) return NOTHING;
        if (seq != next) { next = -1; return LOST; }
        next = (seq + 1) & 255;
        while (i < d.length) {
            int c = d[i++] & 255, op = c >> 6, n = (c & 63) + 1;
            if (n == 63) { if (i + 1 > d.length) break; n = (d[i++] & 255) + 63; } else if (n == 64) { if (i + 2 > d.length) break; n = u16(d, i); i += 2; }
            if (p + n > TOTAL || op == 1 && p < 1 || op == 2 && p < WIDTH || op == 3 && i + n * 2 > d.length) { next = -1; return LOST; }
            if (op == 1) Arrays.fill(pixels, p, p + n, pixels[p - 1]);
            else if (op == 2) for (int k = p; k < p + n; k++) pixels[k] = pixels[k - WIDTH];
            else if (op == 3) for (int k = p; k < p + n; k++, i += 2) pixels[k] = color((d[i] & 255) << 8 | d[i + 1] & 255);
            p += n;
        }
        return (flags & LAST) != 0 ? PICTURE : NOTHING;
    }
    private static int u16(byte[] d, int i) { return d[i] & 255 | (d[i + 1] & 255) << 8; }
    private static int color(int v) { int r = v >> 11, g = v >> 5 & 63, b = v & 31; return 0xFF000000 | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | b << 3 | b >> 2; }
}
