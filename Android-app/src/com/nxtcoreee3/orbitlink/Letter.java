package com.nxtcoreee3.orbitlink;

/** Puts a screenshot together from the pieces Orbit sends. The messages are explained in Firmware/src/phone.cpp. */
final class Letter {
    static final int SEND = 0, SAVED = 1, CANNOT = 2;
    interface Done { int save(byte[] png); }
    private final Done done;
    private byte number; private byte[] data; private int have, told; private long askedAt = -1000;
    Letter(Done done) { this.done = done; }

    static boolean isPiece(byte[] v) { return v != null && v.length >= 5 && ((v[0] & 255) == 0xA9 || (v[0] & 255) == 0xAA); }
    /** What to answer, or null. `done` is called once, when the last piece is there. */
    byte[] take(byte[] v, long now) {
        int n = (v[2] & 255) | (v[3] & 255) << 8 | (v[4] & 255) << 16;
        if ((v[0] & 255) == 0xA9) {
            if (n == 0 || n >= 400000) { number = v[1]; data = null; have = 0; return answer(CANNOT); }
            if (data == null || v[1] != number || n != data.length) { number = v[1]; data = new byte[n]; have = 0; told = SEND; }
            return answer(told);
        }
        int size = v.length - 5; if (data == null || v[1] != number || have == data.length || size < 1) return null;
        if (n != have || n + size > data.length) {  // a piece got lost: once more from there
            if (n < have || now - askedAt < 300) return null; askedAt = now; return answer(SEND);
        }
        System.arraycopy(v, 5, data, n, size); have += size; if (have < data.length) return null;
        told = done.save(data); return answer(told);
    }
    private byte[] answer(int a) { return new byte[]{16, number, (byte) a, (byte) have, (byte) (have >> 8), (byte) (have >> 16)}; }
}
