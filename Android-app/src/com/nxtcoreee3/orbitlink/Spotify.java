package com.nxtcoreee3.orbitlink;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.util.Base64;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.ScheduledFuture;
import java.util.concurrent.TimeUnit;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** A remote control for Spotify: asks what is playing, tells Orbit, and passes Orbit's orders on. You sign in on Spotify's own page. The music itself never comes here. */
final class Spotify {
    static String accounts = "https://accounts.spotify.com", api = "https://api.spotify.com/v1";
    static final String BACK = "orbitlink://spotify";
    static final int PLAY = 1, PAUSE = 2, NEXT = 3, PREVIOUS = 4, VOLUME = 5;
    private static final int SIGNED_OUT = 0, IDLE = 1, SONG = 2, REFUSED = 3, SILENT = 4;
    /** Called from the worker thread. */
    interface Host { void tell(byte[] message); void cover(byte[] file); void changed(); String get(String key); void put(String key, String value); }

    private final Host host;
    private final ScheduledExecutorService worker = Executors.newSingleThreadScheduledExecutor();
    private ScheduledFuture<?> turn;
    private volatile boolean on;
    private String token, shown;
    private long tokenEnds, quietUntil, refusedUntil;
    volatile String error = "";
    Spotify(Host h) { host = h; }
    boolean signedIn() { return host.get("spotifyRefresh") != null; }

    /** Returns the page to open. The secret for the second half stays here (PKCE), so no password or app secret is needed. */
    String signIn(String client) {
        String verifier = random(64), state = random(16); error = "";
        host.put("spotifyClient", client); host.put("spotifyVerifier", verifier); host.put("spotifyState", state);
        try {
            String challenge = Base64.getUrlEncoder().withoutPadding().encodeToString(MessageDigest.getInstance("SHA-256").digest(verifier.getBytes(StandardCharsets.US_ASCII)));
            return accounts + "/authorize?" + form("client_id", client, "response_type", "code", "redirect_uri", BACK, "state", state, "scope", "user-read-playback-state user-modify-playback-state", "code_challenge_method", "S256", "code_challenge", challenge);
        } catch (GeneralSecurityException e) { throw new IllegalStateException(e); }
    }
    /** Spotify sent the user back to the app. */
    void back(String code, String state, String why) {
        String expected = host.get("spotifyState"), verifier = host.get("spotifyVerifier"); if (expected == null || !expected.equals(state)) return;  // not an answer to our question
        host.put("spotifyState", null); host.put("spotifyVerifier", null);
        if (code == null) { error = "access_denied".equals(why) ? "" : "Spotify did not let you sign in. Check the Client ID and the redirect address."; host.changed(); return; }
        worker.execute(() -> {
            try { keep(token(form("grant_type", "authorization_code", "code", code, "redirect_uri", BACK, "client_id", host.get("spotifyClient"), "code_verifier", verifier))); error = ""; }
            catch (Refused e) { error = "Spotify did not accept the sign-in. Check the Client ID and try again."; } catch (IOException | JSONException e) { error = "Spotify could not be reached. Try again."; }
            host.changed(); shown = null; if (on) look();
        });
    }
    void signOut() { worker.execute(() -> { token = null; host.put("spotifyRefresh", null); if (on) news(SIGNED_OUT); host.changed(); }); }
    void start() { on = true; worker.execute(() -> { shown = null; look(); }); }
    void stop() { on = false; }

    void order(int what, int volume) {
        if (!signedIn()) return;
        worker.execute(() -> {
            try {
                switch (what) {
                    case PLAY: call("PUT", "/me/player/play"); break;
                    case PAUSE: call("PUT", "/me/player/pause"); break;
                    case NEXT: call("POST", "/me/player/next"); break;
                    case PREVIOUS: call("POST", "/me/player/previous"); break;
                    case VOLUME: call("PUT", "/me/player/volume?volume_percent=" + Math.max(0, Math.min(100, volume))); break;
                    default: return;
                }
            } catch (Refused e) { if (e.body.contains("PREMIUM_REQUIRED")) { refusedUntil = now() + 8000; news(REFUSED); } } catch (IOException | JSONException ignored) { }  // the next look shows what is true
            again(what == VOLUME ? 1500 : 500);
        });
    }

    private void again(long ms) { if (turn != null) turn.cancel(false); if (on) turn = worker.schedule(this::look, ms, TimeUnit.MILLISECONDS); }
    private void look() {
        if (!on) return; long wait = 5000;
        try {
            if (!signedIn()) news(SIGNED_OUT);
            else if (now() < refusedUntil) news(REFUSED);
            else if (now() < quietUntil) news(SILENT);
            else show(call("GET", "/me/player?additional_types=track,episode"));
        } catch (Refused e) { news(e.code == 401 || !signedIn() ? SIGNED_OUT : e.code == 403 ? REFUSED : SILENT); }
        catch (IOException | JSONException | RuntimeException e) { news(SILENT); }
        again(wait);
    }
    private void show(JSONObject p) throws JSONException, IOException {
        JSONObject item = p == null ? null : p.optJSONObject("item"); if (item == null) { news(IDLE); return; }
        StringBuilder who = new StringBuilder(); JSONArray artists = item.optJSONArray("artists"); JSONObject album = item.optJSONObject("album"), program = item.optJSONObject("show"), device = p.optJSONObject("device");
        for (int i = 0; artists != null && i < artists.length(); i++) who.append(i == 0 ? "" : ", ").append(artists.getJSONObject(i).optString("name"));
        if (artists == null && program != null) who.append(program.optString("name"));
        int volume = device == null || device.isNull("volume_percent") || !device.optBoolean("supports_volume", true) ? 255 : device.optInt("volume_percent", 255);
        host.tell(text(0, item.optString("name"))); host.tell(text(1, who.toString()));
        news(SONG, p.optBoolean("is_playing"), volume, p.optInt("progress_ms") / 1000, item.optInt("duration_ms") / 1000);
        String id = item.optString("uri", item.optString("name")); if (id.equals(shown)) return;
        JSONArray images = album != null ? album.optJSONArray("images") : item.optJSONArray("images"); JSONObject best = null;  // the smallest that is large enough
        for (int i = 0; images != null && i < images.length(); i++) { JSONObject m = images.getJSONObject(i); int w = m.optInt("width"), b = best == null ? 0 : best.optInt("width"); if (best == null || (w >= 104 && (w < b || b < 104)) || (b < 104 && w > b)) best = m; }
        if (best != null) try { host.cover(get(best.getString("url"))); } catch (IOException e) { return; }  // tried again with the next look
        shown = id;
    }
    private void news(int state) { news(state, false, 255, 0, 0); }
    private void news(int state, boolean playing, int volume, int at, int length) { at = Math.min(at, 65535); length = Math.min(length, 65535); host.tell(new byte[]{12, (byte) state, (byte) (playing ? 1 : 0), (byte) volume, (byte) at, (byte) (at >> 8), (byte) length, (byte) (length >> 8)}); }
    private static byte[] text(int which, String s) {
        byte[] b = s.getBytes(StandardCharsets.UTF_8); int n = Math.min(b.length, 150); while (n > 0 && n < b.length && (b[n] & 0xC0) == 0x80) n--;
        byte[] m = new byte[2 + n]; m[0] = 11; m[1] = (byte) which; System.arraycopy(b, 0, m, 2, n); return m;
    }

    // ---- talking to Spotify
    private static final class Refused extends IOException { final int code; final String body; Refused(int c, String b) { super("HTTP " + c); code = c; body = b; } }
    private JSONObject call(String how, String path) throws IOException, JSONException {
        for (int tries = 0; ; tries++) {
            if (token == null || now() > tokenEnds) refresh();
            HttpURLConnection c = open(how, api + path); c.setRequestProperty("Authorization", "Bearer " + token);
            if (!how.equals("GET")) { c.setDoOutput(true); c.setFixedLengthStreamingMode(0); c.getOutputStream().close(); }
            int code = c.getResponseCode();
            if (code == 401 && tries == 0) { token = null; c.disconnect(); continue; }
            String body = new String(all(code < 400 ? c.getInputStream() : c.getErrorStream()), StandardCharsets.UTF_8);
            if (code == 429) { int s = 30; try { s = Integer.parseInt(c.getHeaderField("Retry-After")); } catch (NumberFormatException ignored) { } quietUntil = now() + s * 1000L; }
            if (code >= 400) throw new Refused(code, body);
            return body.trim().startsWith("{") ? new JSONObject(body) : null;
        }
    }
    private void refresh() throws IOException, JSONException {
        String r = host.get("spotifyRefresh"); if (r == null) throw new Refused(401, "");
        try { keep(token(form("grant_type", "refresh_token", "refresh_token", r, "client_id", host.get("spotifyClient")))); }
        catch (Refused e) { if (e.code == 400 || e.code == 401) { host.put("spotifyRefresh", null); error = "Spotify ended the sign-in. Please connect again."; host.changed(); throw new Refused(401, ""); } throw e; }
    }
    private JSONObject token(String form) throws IOException, JSONException {
        HttpURLConnection c = open("POST", accounts + "/api/token"); c.setDoOutput(true); c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded");
        try (OutputStream o = c.getOutputStream()) { o.write(form.getBytes(StandardCharsets.US_ASCII)); }
        int code = c.getResponseCode(); String body = new String(all(code < 400 ? c.getInputStream() : c.getErrorStream()), StandardCharsets.UTF_8);
        if (code >= 400) throw new Refused(code, body); return new JSONObject(body);
    }
    private void keep(JSONObject t) throws JSONException { token = t.getString("access_token"); tokenEnds = now() + (t.optInt("expires_in", 3600) - 60) * 1000L; String r = t.optString("refresh_token", ""); if (!r.isEmpty()) host.put("spotifyRefresh", r); }
    private static HttpURLConnection open(String how, String url) throws IOException { HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection(); c.setRequestMethod(how); c.setConnectTimeout(8000); c.setReadTimeout(8000); return c; }
    private static byte[] get(String url) throws IOException { HttpURLConnection c = open("GET", url); if (c.getResponseCode() != 200) throw new IOException("no picture"); return all(c.getInputStream()); }
    private static byte[] all(InputStream in) throws IOException { if (in == null) return new byte[0]; try (InputStream i = in) { ByteArrayOutputStream o = new ByteArrayOutputStream(); byte[] b = new byte[8192]; for (int n; (n = i.read(b)) > 0 && o.size() < 2000000; ) o.write(b, 0, n); return o.toByteArray(); } }
    private static String form(String... kv) throws IllegalStateException {
        StringBuilder s = new StringBuilder(); try { for (int i = 0; i < kv.length; i += 2) s.append(i == 0 ? "" : "&").append(kv[i]).append('=').append(URLEncoder.encode(kv[i + 1] == null ? "" : kv[i + 1], "UTF-8")); } catch (java.io.UnsupportedEncodingException e) { throw new IllegalStateException(e); } return s.toString();
    }
    private static String random(int bytes) { byte[] b = new byte[bytes]; new SecureRandom().nextBytes(b); return Base64.getUrlEncoder().withoutPadding().encodeToString(b); }
    private static long now() { return System.nanoTime() / 1000000; }
}
