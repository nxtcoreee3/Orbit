package com.nxtcoreee3.orbitlink;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Messages for Orbit, 20 bytes at most, little-endian. The other half is Firmware/src/phonepkt.h. */
final class Packets {
    private static ByteBuffer buffer(int size, int type) { return ByteBuffer.allocate(size).order(ByteOrder.LITTLE_ENDIAN).put((byte) type); }
    private static long fit(double v, long lo, long hi) { return Double.isNaN(v) ? 0 : Math.max(lo, Math.min(hi, Math.round(v))); }
    private static short s16(double v) { return (short) fit(v, -32768, 32767); }
    /** Unsigned, with 0xFFFF for "not known". */
    private static short maybe(double v, double scale) { return (short) (Double.isNaN(v) || v < 0 ? 0xFFFF : Math.min(65534, Math.round(v * scale))); }

    static byte[] gps(double lat, double lon, double altitude, double accuracy, double speed, double course) {
        return buffer(18, 1).put((byte) 0).putInt((int) fit(lat * 1e7, -900000000, 900000000)).putInt((int) fit(lon * 1e7, -1800000000, 1800000000))
                .putShort(s16(altitude)).putShort(maybe(accuracy, 10)).putShort(maybe(speed, 100)).putShort(maybe(course, 100)).array();
    }

    /** accel in g pointing the way gravity pulls, gyro in degrees per second, q = w x y z turns phone directions into world directions. */
    static byte[] motion(double[] accel, double[] gyro, float[] q) {
        ByteBuffer b = buffer(20, 2).put((byte) 0);
        for (double v : accel) b.putShort(s16(v * 1000));
        for (double v : gyro) b.putShort(s16(v * 10));
        double sign = q[0] < 0 ? -1 : 1;
        for (int i = 1; i < 4; i++) b.putShort((short) fit(q[i] * sign * 32767, -32767, 32767));
        return b.array();
    }

    static byte[] info(int battery, double pressure, double climbed, double heading, long steps, int utcMinutes, long epoch) {
        return buffer(18, 3).put((byte) (battery < 0 ? 255 : Math.min(100, battery))).putShort((short) fit(pressure * 10, 0, 65535)).putShort(s16(climbed * 10))
                .putShort(maybe(heading, 10)).putInt((int) steps).putShort((short) utcMinutes).putInt((int) epoch).array();
    }

    /** Compass direction of the phone's top edge; held upright, of its back. */
    static double heading(float[] q) {
        double w = q[0], x = q[1], y = q[2], z = q[3], east = 2 * (x * y - w * z) - 2 * (x * z + w * y), north = 1 - 2 * (x * x + z * z) - 2 * (y * z - w * x);
        return (Math.toDegrees(Math.atan2(east, north)) + 360) % 360;
    }
}
