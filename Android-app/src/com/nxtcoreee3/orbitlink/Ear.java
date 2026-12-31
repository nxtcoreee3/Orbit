package com.nxtcoreee3.orbitlink;

import android.media.AudioAttributes;
import android.media.AudioDeviceInfo;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.SystemClock;
import java.util.concurrent.ArrayBlockingQueue;

/**
 * Plays the voices Orbit hears on its radio, on this phone or whatever earphones it uses.
 * A message is {0xA5, number, value low, value high, index, 240 samples of IMA ADPCM}, 30 ms at 8 kHz. See sound() in Firmware/src/phone.cpp.
 */
final class Ear {
    private static final int RATE = 8000;
    private final ArrayBlockingQueue<short[]> queue = new ArrayBlockingQueue<>(20);
    private volatile Thread player;
    private volatile long at;
    private volatile AudioTrack track;

    static boolean isVoice(byte[] v) { return v != null && v.length == 125 && v[0] == (byte) 0xA5; }
    boolean isOpen() { return player != null; }

    /** False when this phone cannot play now, so Orbit keeps using its own speaker. */
    boolean open() {
        if (player != null) return true;
        try {
            int room = Math.max(AudioTrack.getMinBufferSize(RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT), 960);
            AudioTrack t = new AudioTrack.Builder().setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build())
                    .setAudioFormat(new AudioFormat.Builder().setSampleRate(RATE).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).setEncoding(AudioFormat.ENCODING_PCM_16BIT).build()).setBufferSizeInBytes(room).setTransferMode(AudioTrack.MODE_STREAM).build();
            if (t.getState() != AudioTrack.STATE_INITIALIZED) { t.release(); return false; }
            t.play(); queue.clear(); track = t; player = new Thread(() -> play(t), "ear"); player.start(); return true;
        } catch (RuntimeException e) { return false; }
    }
    void close() { player = null; track = null; }
    /** For example "AirPods Pro". */
    String place() {
        AudioTrack t = track; AudioDeviceInfo d = null; try { if (t != null) d = t.getRoutedDevice(); } catch (RuntimeException ignored) { }
        return d == null || d.getType() == AudioDeviceInfo.TYPE_BUILTIN_SPEAKER ? "this phone" : d.getProductName().toString();
    }
    void take(byte[] v) { if (player != null) { at = SystemClock.elapsedRealtime(); queue.offer(decode(v)); } }

    private void play(AudioTrack t) {
        short[] none = new short[RATE / 50]; boolean flowing = false; Thread me = Thread.currentThread();
        while (player == me) {
            // a little in hand, because Bluetooth is not even
            if (!flowing) flowing = queue.size() >= 4 || !queue.isEmpty() && SystemClock.elapsedRealtime() - at > 200;
            short[] s = flowing ? queue.poll() : null; if (s == null) { flowing = false; s = none; }
            if (t.write(s, 0, s.length) < 0) break;  // waits until there is room
        }
        try { t.stop(); } catch (IllegalStateException ignored) { } t.release();
        if (player == me) player = null;
    }
    static short[] decode(byte[] b) {
        int value = (short) (b[2] & 255 | b[3] << 8), index = Math.min(88, b[4] & 255); short[] out = new short[(b.length - 5) * 2];
        for (int i = 0; i < out.length; i++) {
            int n = b[5 + i / 2] >> (i % 2 * 4) & 15, s = STEPS[index], d = s >> 3; if ((n & 4) != 0) d += s; if ((n & 2) != 0) d += s >> 1; if ((n & 1) != 0) d += s >> 2;
            value = Math.max(-32768, Math.min(32767, value + ((n & 8) != 0 ? -d : d))); index = Math.max(0, Math.min(88, index + ((n & 7) < 4 ? -1 : ((n & 7) - 3) * 2))); out[i] = (short) value;
        }
        return out;
    }
    private static final int[] STEPS = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
}
