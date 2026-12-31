package com.nxtcoreee3.orbitlink;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.Random;

/** Cuts pictures and songs into messages for Orbit and sends lost pieces again. The messages are explained in Firmware/src/phone.cpp. No Android in here, so it can be tested on a computer. */
final class Outbox {
    /** What Orbit says about a song: 1 send it, 2 saved, and the reasons why not. */
    static final int NONE = 0, READY = 1, SAVED = 2, NO_CARD = 3, CARD_FULL = 4, NOT_A_SONG = 5, FAILED = 6, NO_ANSWER = 100, CLOSED = 101;
    interface Song { String name(); long size(); int read(long at, byte[] to, int where, int n) throws IOException; void close(); }
    private static final int AHEAD = 24 * 1024;
    /** The longest message the connection takes. */
    int room = 20;

    // ---- pictures: the next one only goes out when Orbit has the last one, so a slow link means fewer pictures and never late ones
    private byte[] picture;
    private int at, number = new Random().nextInt(255) + 1, last = -1;
    private long sentAt;
    boolean free(long now) { return picture == null && (sentAt == 0 || now - sentAt > 500); }
    void picture(byte[] jpeg) { if (jpeg.length == 0 || jpeg.length > 48 * 1024) return; picture = jpeg; at = 0; sentAt = 0; number = number % 255 + 1; }
    void forget() { picture = null; sentAt = 0; }
    boolean arrived() { return picture == null && sentAt == 0; }

    // ---- songs
    final ArrayDeque<Song> songs = new ArrayDeque<>();
    int saved, problem;
    private int id = new Random().nextInt(255) + 1, state;
    private long next, got, movedAt, offeredAt;
    void add(Song s) { songs.add(s); problem = 0; if (songs.size() == 1) begin(); }
    private void begin() { id = id % 255 + 1; state = NONE; next = got = 0; movedAt = offeredAt = 0; }
    float progress() { return songs.isEmpty() ? 0 : got / (float) Math.max(1, songs.peek().size()); }
    private void done(int why) { Song s = songs.poll(); if (s != null) s.close(); if (why == SAVED) saved++; else problem = why; if (why == NOT_A_SONG || why == SAVED) begin(); else while (!songs.isEmpty()) songs.poll().close(); }
    /** Ends everything. Returns the message that tells Orbit, or null. */
    byte[] cancel(int why) { if (songs.isEmpty()) return null; byte[] m = {9, (byte) id, 0, 0, 0, 0}; while (!songs.isEmpty()) songs.poll().close(); problem = why; return m; }
    /** The offer of a song, repeated until Orbit answers. It has to arrive, so it goes out with a receipt. */
    byte[] offer(long now) {
        Song s = songs.peek(); if (s == null) return null; if (movedAt == 0) movedAt = now;
        if (now - movedAt > 12000) { done(NO_ANSWER); return null; }
        if (state != NONE || (offeredAt != 0 && now - offeredAt < 1500)) return null;
        offeredAt = now; byte[] name = fit(s.name(), Math.min(71, room - 6)); int n = name.length; byte[] m = new byte[6 + n]; m[0] = 9; m[1] = (byte) id; put(m, s.size()); System.arraycopy(name, 0, m, 6, n); return m;
    }

    /** Long names lose their middle and keep their ending, which says what kind of file it is. */
    static byte[] fit(String name, int most) {
        byte[] b = name.getBytes(StandardCharsets.UTF_8); if (b.length <= most) return b;
        int dot = name.lastIndexOf('.'); String end = dot > 0 && name.length() - dot <= 5 ? name.substring(dot) : "", s = name.substring(0, name.length() - end.length());
        while (!s.isEmpty() && (s + end).getBytes(StandardCharsets.UTF_8).length > most) s = s.substring(0, s.offsetByCodePoints(s.length(), -1));
        return (s + end).getBytes(StandardCharsets.UTF_8);
    }

    /** The next piece, or null when there is nothing to send right now. Call sent() once it is on its way. */
    byte[] peek(long now) {
        if (picture != null) {
            int n = Math.min(room - 6, picture.length - at); byte[] m = new byte[6 + n];
            m[0] = 8; m[1] = (byte) number; m[2] = (byte) at; m[3] = (byte) (at >> 8); m[4] = (byte) picture.length; m[5] = (byte) (picture.length >> 8); System.arraycopy(picture, at, m, 6, n); return m;
        }
        Song s = songs.peek(); if (s == null || state != READY) return null;
        if (next > got && now - Math.max(movedAt, sentAt) > 700) { next = got; sentAt = now; }  // a piece got lost: go on from what has arrived
        if (next >= s.size() || next - got >= AHEAD) return null;
        int n = (int) Math.min(room - 6, s.size() - next); byte[] m = new byte[6 + n]; m[0] = 10; m[1] = (byte) id; put(m, next);
        try { for (int k = 0; k < n; ) { int r = s.read(next + k, m, 6 + k, n - k); if (r <= 0) throw new IOException("short"); k += r; } } catch (IOException e) { done(FAILED); return null; }
        return m;
    }
    void sent(byte[] m, long now) { if (m[0] == 8) { at += m.length - 6; if (picture != null && at >= picture.length) { picture = null; sentAt = last == number ? 0 : now; } } else if (m[0] == 10 && m[1] == (byte) id) next = Math.max(next, ((m[2] & 255L) | (m[3] & 255L) << 8 | (m[4] & 255L) << 16 | (m[5] & 255L) << 24) + m.length - 6); }
    private static void put(byte[] m, long v) { for (int i = 0; i < 4; i++) m[2 + i] = (byte) (v >> (8 * i)); }

    /** Orbit's status message. */
    void status(byte[] v, long now) {
        if (v.length < 15) return;
        last = v[8] & 255; if (picture == null && last == number) sentAt = 0;
        if (songs.isEmpty() || (v[10] & 255) != id) return;
        int s = v[9]; long g = (v[11] & 255L) | (v[12] & 255L) << 8 | (v[13] & 255L) << 16 | (v[14] & 255L) << 24;
        if (s == READY) { if (state != READY || g > got) { movedAt = now; got = g; next = Math.max(next, g); } state = READY; } else if (s != NONE) done(s);
    }
    void reset() { forget(); cancel(CLOSED); room = 20; }
}
