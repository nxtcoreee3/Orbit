package com.nxtcoreee3.orbitlink;

import android.Manifest;
import android.app.Activity;
import android.bluetooth.BluetoothAdapter;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.ColorStateList;
import android.graphics.Insets;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.location.Location;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/** The one screen: connect, see what is being shared, choose what to share. */
public final class MainActivity extends Activity {
    private static final int TEXT = 0xFFF2F5FF, DIM = 0xFFA3ADC8, CARD = 0xFF141A2B, BLUE = 0xFF7DA2FF, INK = 0xFF0A1024, GOLD = 0xFFFFC145;
    private static final int WRAP = ViewGroup.LayoutParams.WRAP_CONTENT, FULL = ViewGroup.LayoutParams.MATCH_PARENT;
    private final Handler main = new Handler(Looper.getMainLooper());
    private SharedPreferences store;
    private TextView title, detail, hint;
    private Button go;
    private LinearLayout readings;
    private final TextView[] values = new TextView[6];
    private boolean refused, watch;
    private LinearLayout feed;
    private TextView feedNote;
    private ScreenView picture;
    private Button feedButton;

    static String title(LinkService.State s) {
        switch (s) {
            case BLUETOOTH_OFF: return "Bluetooth is off";
            case SEARCHING: return "Looking for Orbit";
            case CONNECTING: return "Connecting";
            case PAIRING: return "Pair your phone";
            case CONNECTED: return "Connected";
            case NEEDS_FORGET: return "Pair again";
            default: return "Connect to Orbit";
        }
    }
    static String detail(LinkService.State s) {
        switch (s) {
            case BLUETOOTH_OFF: return "Turn on Bluetooth and Orbit connects by itself.";
            case SEARCHING: return "Keep your T-Embed nearby, with Phone Link open in Orbit.";
            case CONNECTING: return "This takes a few seconds.";
            case PAIRING: return "Tap Pair when your phone asks. It asks only once.";
            case CONNECTED: return "You can lock your phone or use other apps. The link stays on.";
            case NEEDS_FORGET: return "Orbit does not know this phone any more. Open your Bluetooth settings, forget \"Orbit\", then tap Connect here.";
            default: return "On your T-Embed, open Orbit and choose Phone Link. Then tap Connect.";
        }
    }

    private static String note(LinkService.Feed f) {
        switch (f) {
            case WAITING: return "Waiting for the first picture.";
            case LIVE: return "Turn the dial on your T-Embed and watch it here.";
            case PRIVATE: return "Your T-Embed does not share its screen. Turn on Live screen in its Settings.";
            case OLD: return "Your T-Embed needs a newer Orbit for this.";
            default: return "See what your T-Embed shows, in real time.";
        }
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        store = LinkService.store(this);
        LinearLayout page = column();
        page.setPadding(dp(20), dp(8), dp(20), dp(32));
        page.addView(new PlanetView(this), new LinearLayout.LayoutParams(FULL, dp(216)));
        title = text("", 28, TEXT, true); title.setGravity(Gravity.CENTER); title.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        if (Build.VERSION.SDK_INT >= 28) title.setAccessibilityHeading(true);
        page.addView(title);
        detail = text("", 17, DIM, false); detail.setGravity(Gravity.CENTER); page.addView(detail, gap(8));
        go = new Button(this); go.setAllCaps(false); go.setTextSize(17); go.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL)); go.setMinHeight(dp(56)); go.setStateListAnimator(null);
        go.setOnClickListener(v -> tapped()); page.addView(go, gap(24));
        hint = text("", 15, GOLD, false); hint.setGravity(Gravity.CENTER); hint.setPadding(0, dp(8), 0, dp(8)); hint.setOnClickListener(v -> settings()); page.addView(hint, gap(8));

        feed = column(); feed.setBackground(round(CARD)); feed.setPadding(dp(16), dp(14), dp(16), dp(16));
        feed.addView(text("Live screen", 17, TEXT, true)); feedNote = text("", 14, DIM, false); feed.addView(feedNote, gap(2));
        picture = new ScreenView(this); feed.addView(picture, gap(12));
        feedButton = new Button(this); feedButton.setAllCaps(false); feedButton.setTextSize(16); feedButton.setTextColor(TEXT); feedButton.setMinHeight(dp(48)); feedButton.setStateListAnimator(null); feedButton.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), round(0xFF26304A), null));
        feedButton.setOnClickListener(v -> { watch = LinkService.feed == LinkService.Feed.OFF; LinkService.watch(watch); }); feed.addView(feedButton, gap(12));
        page.addView(feed, gap(16));

        readings = column();
        String[] names = {"Speed", "GPS accuracy", "Compass", "Climbed", "Steps", "Orbit battery"};
        for (int i = 0; i < 6; i += 2) { LinearLayout row = new LinearLayout(this); row.addView(tile(names[i], i), half(0)); row.addView(tile(names[i + 1], i + 1), half(12)); readings.addView(row, gap(12)); }
        page.addView(readings, gap(12));

        LinearLayout choices = column(); choices.setBackground(round(CARD));
        choices.addView(choice("Position and compass", "For Speedometer and GPS Explorer", "location"));
        View line = new View(this); line.setBackgroundColor(0xFF26304A); LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(FULL, Math.max(1, dp(1) / 2)); lp.setMarginStart(dp(16)); choices.addView(line, lp);
        choices.addView(choice("Motion, height and steps", "For Motion Lab", "motion"));
        page.addView(choices, gap(24));
        TextView note = text("Your data goes straight to your T-Embed over Bluetooth. It is not stored or sent anywhere else.", 14, DIM, false); note.setGravity(Gravity.CENTER); page.addView(note, gap(20));

        ScrollView scroll = new ScrollView(this); scroll.setClipToPadding(false); scroll.setVerticalScrollBarEnabled(false); scroll.addView(page);
        scroll.setOnApplyWindowInsetsListener((v, in) -> {
            if (Build.VERSION.SDK_INT >= 30) { Insets s = in.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout()); v.setPadding(s.left, s.top, s.right, s.bottom); }
            else v.setPadding(in.getSystemWindowInsetLeft(), in.getSystemWindowInsetTop(), in.getSystemWindowInsetRight(), in.getSystemWindowInsetBottom());
            return in;
        });
        setContentView(scroll); draw();
    }
    @Override protected void onStart() { super.onStart(); LinkService.onChange = this::draw; LinkService.onPicture = () -> picture.show(LinkService.screen.pixels); LinkService.watch(watch); beat.run(); }
    @Override protected void onStop() { super.onStop(); LinkService.onChange = LinkService.onPicture = null; LinkService.watch(false); main.removeCallbacks(beat); }
    private final Runnable beat = new Runnable() { @Override public void run() { draw(); main.postDelayed(this, 500); } };

    // ---- connecting
    private void tapped() {
        LinkService.State s = LinkService.state;
        if (s == LinkService.State.BLUETOOTH_OFF) { startActivity(new Intent(LinkService.allowed(this) ? BluetoothAdapter.ACTION_REQUEST_ENABLE : Settings.ACTION_BLUETOOTH_SETTINGS)); return; }
        if (s != LinkService.State.OFF && s != LinkService.State.NEEDS_FORGET) { startService(new Intent(this, LinkService.class).setAction(LinkService.STOP)); return; }
        List<String> ask = missing();
        if (ask.isEmpty()) begin(); else requestPermissions(ask.toArray(new String[0]), 1);
    }
    List<String> missing() {
        List<String> all = new ArrayList<>(), ask = new ArrayList<>();
        if (Build.VERSION.SDK_INT >= 31) { all.add(Manifest.permission.BLUETOOTH_SCAN); all.add(Manifest.permission.BLUETOOTH_CONNECT); }
        if (Build.VERSION.SDK_INT < 31 || store.getBoolean("location", true)) { all.add(Manifest.permission.ACCESS_FINE_LOCATION); all.add(Manifest.permission.ACCESS_COARSE_LOCATION); }
        if (Build.VERSION.SDK_INT >= 29 && store.getBoolean("motion", true)) all.add(Manifest.permission.ACTIVITY_RECOGNITION);
        if (Build.VERSION.SDK_INT >= 33) all.add(Manifest.permission.POST_NOTIFICATIONS);
        for (String p : all) if (!LinkService.has(this, p)) ask.add(p);
        return ask;
    }
    @Override public void onRequestPermissionsResult(int code, String[] names, int[] results) {
        refused = !LinkService.allowed(this);
        if (code == 1 && !refused) begin();
        else if (code == 2) tell();
        draw();
    }
    private void begin() { refused = false; startForegroundService(new Intent(this, LinkService.class)); }
    private void tell() { if (LinkService.state != LinkService.State.OFF && LinkService.state != LinkService.State.NEEDS_FORGET) startForegroundService(new Intent(this, LinkService.class).setAction(LinkService.CHANGED)); }
    private void settings() { startActivity(new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", getPackageName(), null))); }

    // ---- drawing
    private void draw() {
        LinkService.State s = LinkService.state; boolean idle = s == LinkService.State.OFF || s == LinkService.State.NEEDS_FORGET, on = s == LinkService.State.CONNECTED;
        put(title, title(s)); put(detail, detail(s));
        put(go, idle ? "Connect" : on ? "Disconnect" : s == LinkService.State.BLUETOOTH_OFF ? "Turn on Bluetooth" : "Cancel");
        boolean strong = idle || s == LinkService.State.BLUETOOTH_OFF;
        if (go.getTag() == null || (boolean) go.getTag() != strong) { go.setTag(strong); go.setTextColor(strong ? INK : TEXT); go.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), round(strong ? BLUE : CARD), null)); }
        String h = refused ? (Build.VERSION.SDK_INT >= 31 ? "Orbit Link needs Nearby devices to find your T-Embed. Tap here to allow it." : "Orbit Link needs Location to find your T-Embed. Tap here to allow it.")
                : on && store.getBoolean("location", true) && !LinkService.mayLocate(this) ? "Location is not allowed, so Speedometer cannot use this phone. Tap here to allow it." : "";
        put(hint, h); hint.setVisibility(h.isEmpty() ? View.GONE : View.VISIBLE);
        readings.setVisibility(on ? View.VISIBLE : View.GONE);
        LinkService.Feed f = LinkService.feed; boolean live = on && f == LinkService.Feed.LIVE;
        feed.setVisibility(on ? View.VISIBLE : View.GONE); picture.setVisibility(live ? View.VISIBLE : View.GONE); picture.setKeepScreenOn(live);
        put(feedNote, note(f)); put(feedButton, f == LinkService.Feed.OFF ? "Show live screen" : "Stop"); feedButton.setVisibility(f == LinkService.Feed.OLD ? View.GONE : View.VISIBLE);
        Sensors r = LinkService.readings; if (!on || r == null) return;
        Location l = r.location; boolean mph = "US GB LR MM".contains(Locale.getDefault().getCountry()) && !Locale.getDefault().getCountry().isEmpty();
        put(values[0], l == null ? "Searching" : Math.round(l.getSpeed() * (mph ? 2.23694 : 3.6)) + (mph ? " mph" : " km/h"));
        put(values[1], l == null ? "Searching" : Math.round(l.getAccuracy()) + " m");
        put(values[2], r.heading < 0 ? "No data" : Math.round(r.heading) % 360 + "°");
        put(values[3], r.pressure == 0 ? "No sensor" : String.format(Locale.getDefault(), "%.1f m", r.climbed));
        put(values[4], String.format(Locale.getDefault(), "%,d", r.steps));
        put(values[5], LinkService.orbitBattery < 0 ? "No data" : LinkService.orbitBattery + "%");
    }
    private static void put(TextView v, String s) { if (!s.contentEquals(v.getText())) v.setText(s); }

    private View tile(String name, int i) {
        LinearLayout t = column(); t.setBackground(round(CARD)); t.setPadding(dp(16), dp(13), dp(16), dp(13));
        t.addView(text(name, 14, DIM, false)); values[i] = text("", 20, TEXT, true); values[i].setFontFeatureSettings("tnum"); t.addView(values[i], gap(2)); return t;
    }
    private View choice(String name, String use, String key) {
        LinearLayout row = new LinearLayout(this), words = column(); row.setGravity(Gravity.CENTER_VERTICAL); row.setPadding(dp(16), dp(12), dp(16), dp(12)); row.setMinimumHeight(dp(64));
        words.addView(text(name, 17, TEXT, false)); words.addView(text(use, 14, DIM, false)); row.addView(words, new LinearLayout.LayoutParams(0, WRAP, 1));
        Switch s = new Switch(this); s.setChecked(store.getBoolean(key, true)); s.setContentDescription(name); s.setMinHeight(dp(48));
        s.setOnCheckedChangeListener((v, on) -> {
            store.edit().putBoolean(key, on).apply();
            List<String> ask = missing();
            if (on && LinkService.state != LinkService.State.OFF && !ask.isEmpty()) requestPermissions(ask.toArray(new String[0]), 2); else tell();
        });
        row.addView(s); row.setOnClickListener(v -> s.toggle()); return row;
    }
    private LinearLayout column() { LinearLayout l = new LinearLayout(this); l.setOrientation(LinearLayout.VERTICAL); return l; }
    private TextView text(String s, int size, int color, boolean strong) { TextView t = new TextView(this); t.setText(s); t.setTextSize(size); t.setTextColor(color); if (strong) t.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL)); return t; }
    private GradientDrawable round(int color) { GradientDrawable d = new GradientDrawable(); d.setColor(color); d.setCornerRadius(dp(16)); return d; }
    private LinearLayout.LayoutParams gap(int top) { LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(FULL, WRAP); p.topMargin = dp(top); return p; }
    private LinearLayout.LayoutParams half(int start) { LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(0, FULL, 1); p.setMarginStart(dp(start)); return p; }
    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }
}
