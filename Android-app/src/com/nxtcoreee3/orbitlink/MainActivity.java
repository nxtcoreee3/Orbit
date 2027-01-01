package com.nxtcoreee3.orbitlink;

import android.Manifest;
import android.app.Activity;
import android.app.Dialog;
import android.bluetooth.BluetoothAdapter;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.ColorStateList;
import android.graphics.Insets;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.location.Location;
import android.media.projection.MediaProjectionManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.ImageButton;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;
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
    private LinearLayout controls, typing;
    private ControlView dial;
    private TextView typeTitle;
    private EditText typeField;
    private Button typeDone;
    private int typeShown;
    private LinearLayout beta, ear;
    private TextView earNote, betaTitle, betaNote, spotNote, spotHelp;
    private EditText client;
    private Dialog settings;
    private ProgressBar songBar;
    private Button betaGo, spotGo, spotMore;
    private boolean copying;
    private static final int PICK = 1, SHARE = 2;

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
            case LIVE: return "Drag around the ring to turn the dial. Hold Press to talk in Orbit Network.";
            case PRIVATE: return "Your T-Embed does not share its screen. Turn on Live screen in its Settings.";
            case OLD: return "Your T-Embed needs a newer Orbit for this.";
            default: return "See your T-Embed here and use it from your phone.";
        }
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        store = LinkService.store(this);
        LinearLayout page = column();
        page.setPadding(dp(20), dp(8), dp(20), dp(32));
        page.addView(typing(), gap(8));  // on top, so the keyboard does not cover it
        page.addView(ear(), gap(8)); page.addView(beta(), gap(8));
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
        controls = column(); controls.setGravity(Gravity.CENTER_HORIZONTAL);
        dial = new ControlView(this, new ControlView.Dial() { @Override public void turn(int s) { LinkService.turn(s); } @Override public void press(boolean d) { LinkService.press(1, d); } });
        controls.addView(dial, new LinearLayout.LayoutParams(WRAP, WRAP));
        Button top = quiet("Back"); top.setContentDescription("Top button: back");
        top.setOnTouchListener((v, e) -> {
            int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) { LinkService.press(2, true); v.setPressed(true); v.getParent().requestDisallowInterceptTouchEvent(true); }
            else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) { LinkService.press(2, false); v.setPressed(false); }
            return true;
        });
        top.setOnClickListener(v -> { LinkService.press(2, true); LinkService.press(2, false); });  // for screen readers
        controls.addView(top, gap(12)); feed.addView(controls, gap(16));
        feedButton = quiet("");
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
        TextView note = text("Your data goes straight to your T-Embed over Bluetooth. It is not stored or sent anywhere else. Only Spotify Remote uses the internet, to talk to Spotify.", 14, DIM, false); note.setGravity(Gravity.CENTER); page.addView(note, gap(20));

        ScrollView scroll = scroll(page); FrameLayout all = new FrameLayout(this); all.addView(scroll);
        ImageButton gear = new ImageButton(this); gear.setImageResource(R.drawable.gear); gear.setContentDescription("Settings"); GradientDrawable disc = new GradientDrawable(); disc.setShape(GradientDrawable.OVAL); disc.setColor(CARD); gear.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), disc, null)); gear.setOnClickListener(v -> openSettings());
        FrameLayout.LayoutParams corner = new FrameLayout.LayoutParams(dp(48), dp(48), Gravity.TOP | Gravity.END); corner.setMargins(0, dp(8), dp(16), 0); corner.setMarginEnd(dp(16)); all.addView(gear, corner); inset(all);
        setContentView(all); draw(); if (b == null) returned(getIntent());
    }
    private ScrollView scroll(View page) { ScrollView s = new ScrollView(this); s.setClipToPadding(false); s.setVerticalScrollBarEnabled(false); s.addView(page); return s; }
    /** Keeps clear of the system bars and the keyboard. */
    private static void inset(View all) {
        all.setOnApplyWindowInsetsListener((v, in) -> {
            if (Build.VERSION.SDK_INT >= 30) { Insets s = in.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime()); v.setPadding(s.left, s.top, s.right, s.bottom); }
            else v.setPadding(in.getSystemWindowInsetLeft(), in.getSystemWindowInsetTop(), in.getSystemWindowInsetRight(), in.getSystemWindowInsetBottom());
            return in;
        });
    }
    /** Behind the gear: Spotify, and who made this. */
    private void openSettings() {
        LinearLayout page = column(); page.setPadding(dp(20), dp(16), dp(20), dp(32)); TextView head = text("Settings", 28, TEXT, true); if (Build.VERSION.SDK_INT >= 28) head.setAccessibilityHeading(true); page.addView(head);
        if (LinkService.barAllowed(this) != null) {
            LinearLayout bar = card(page); bar.setPadding(0, 0, 0, 0); bar.addView(choice("Now Bar and lock screen", "Shows Orbit's battery and the open program while it is connected", "bar"));
            if (!LinkService.barAllowed(this)) { Button allow = quiet("Allow live notifications"); allow.setOnClickListener(v -> { try { startActivity(new Intent(Settings.ACTION_APP_NOTIFICATION_PROMOTION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE, getPackageName())); } catch (android.content.ActivityNotFoundException e) { settings(); } }); LinearLayout.LayoutParams lp = gap(0); lp.setMargins(dp(16), 0, dp(16), dp(16)); bar.addView(allow, lp); }
            if ("samsung".equalsIgnoreCase(Build.MANUFACTURER)) {  // One UI shows only apps on Samsung's own list, unless this is on
                boolean dev = Settings.Global.getInt(getContentResolver(), Settings.Global.DEVELOPMENT_SETTINGS_ENABLED, 0) != 0;
                LinearLayout help = column(); help.setPadding(dp(16), 0, dp(16), dp(16)); bar.addView(help);
                help.addView(text("Only a notification, and nothing in the Now Bar?\n1. Open About phone, then Software information, and tap Build number seven times.\n2. Open Developer options and turn on Live notifications for all apps.\n3. Disconnect Orbit here and connect again.", 14, DIM, false));
                Button go = quiet(dev ? "Open Developer options" : "Open About phone"); go.setOnClickListener(v -> { try { startActivity(new Intent(dev ? Settings.ACTION_APPLICATION_DEVELOPMENT_SETTINGS : Settings.ACTION_DEVICE_INFO_SETTINGS)); } catch (ActivityNotFoundException e) { startActivity(new Intent(Settings.ACTION_SETTINGS)); } }); help.addView(go, gap(12));
            }
        }
        LinearLayout box = card(page); box.addView(text("Spotify Remote", 17, TEXT, true)); spotNote = text("", 14, DIM, false); box.addView(spotNote, gap(2));
        spotHelp = text("1. Open Spotify's developer page, sign in and create an app. Choose Web API.\n2. As redirect address, enter " + Spotify.BACK + "\n3. Copy the Client ID of your app and paste it here.", 14, DIM, false); spotHelp.setTextIsSelectable(true); box.addView(spotHelp, gap(10));
        client = new EditText(this); client.setTextColor(TEXT); client.setHintTextColor(DIM); client.setHint("Client ID"); client.setTextSize(16); client.setSingleLine(true); client.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD); client.setBackground(round(0xFF26304A)); client.setPadding(dp(14), dp(12), dp(14), dp(12)); client.setMinHeight(dp(48)); client.setText(store.getString("spotifyClient", "")); box.addView(client, gap(10));
        spotGo = quiet(""); spotGo.setOnClickListener(v -> spotifyTapped()); box.addView(spotGo, gap(12)); spotMore = quiet("Open Spotify's developer page"); spotMore.setOnClickListener(v -> browse("https://developer.spotify.com/dashboard")); box.addView(spotMore, gap(10));
        LinearLayout who = card(page); who.addView(text("Credits", 17, TEXT, true));
        for (String[] r : new String[][]{{"nxtcoreee3", "Creator"}, {"Claude", "AI developer"}, {"Orbit Link " + version(), "Open source under the MIT licence"}}) { who.addView(text(r[0], 17, TEXT, false), gap(12)); who.addView(text(r[1], 14, DIM, false)); }
        Button code = quiet("See Orbit on GitHub"); code.setOnClickListener(v -> browse("https://github.com/nxtcoreee3/Orbit")); who.addView(code, gap(14));
        Dialog d = new Dialog(this, R.style.App); Button done = quiet("Done"); done.setOnClickListener(v -> d.dismiss()); page.addView(done, gap(24)); ScrollView all = scroll(page); inset(all); d.setContentView(all); d.setOnDismissListener(v -> settings = null); settings = d; drawSettings(); d.show();
    }
    private LinearLayout card(LinearLayout page) { LinearLayout l = column(); l.setBackground(round(CARD)); l.setPadding(dp(16), dp(14), dp(16), dp(16)); page.addView(l, gap(20)); return l; }
    private String version() { try { return getPackageManager().getPackageInfo(getPackageName(), 0).versionName; } catch (PackageManager.NameNotFoundException e) { return ""; } }
    private void drawSettings() {
        if (settings == null) return; Spotify s = LinkService.spotify(this); boolean in = s.signedIn(); int ask = in ? View.GONE : View.VISIBLE; spotHelp.setVisibility(ask); client.setVisibility(ask); spotMore.setVisibility(ask); put(spotGo, in ? "Disconnect Spotify" : "Connect Spotify");
        put(spotNote, !s.error.isEmpty() ? s.error : in ? "Connected. Open Spotify Remote in Beta Projects on your T-Embed. The sound stays where Spotify plays." : "Shows on your T-Embed what is playing and controls it. Spotify wants everybody to use a key of their own. It needs Spotify Premium and takes a few minutes, once.");
    }
    private void spotifyTapped() {
        Spotify s = LinkService.spotify(this); if (s.signedIn()) { s.signOut(); return; }
        String id = client.getText().toString().trim(); if (!id.matches("[0-9a-zA-Z]{20,64}")) { client.setError("Paste the Client ID first"); return; } browse(s.signIn(id));
    }
    @Override protected void onNewIntent(Intent i) { super.onNewIntent(i); returned(i); }
    /** Back from Spotify's sign-in page. */
    private void returned(Intent i) { Uri u = i == null ? null : i.getData(); if (u != null && "orbitlink".equals(u.getScheme())) LinkService.spotify(this).back(u.getQueryParameter("code"), u.getQueryParameter("state"), u.getQueryParameter("error")); }
    @Override protected void onStart() { super.onStart(); LinkService.onChange = this::draw; LinkService.onPicture = () -> picture.show(LinkService.screen.pixels); LinkService.watch(watch); beat.run(); }
    @Override protected void onStop() { super.onStop(); LinkService.onChange = LinkService.onPicture = null; dial.letGo(); LinkService.watch(false); main.removeCallbacks(beat); }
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
        controls.setVisibility(live ? View.VISIBLE : View.GONE); if (!live) dial.letGo(); dial.lights(live ? LinkService.ring : null); showTyping(on ? LinkService.typeKind : 0);
        drawBeta(on ? LinkService.see : 0); put(feedNote, note(f)); put(feedButton, f == LinkService.Feed.OFF ? "Show live screen" : "Stop"); feedButton.setVisibility(f == LinkService.Feed.OLD ? View.GONE : View.VISIBLE);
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

    private Button quiet(String s) { Button b = new Button(this); b.setText(s); b.setAllCaps(false); b.setTextSize(16); b.setTextColor(TEXT); b.setMinHeight(dp(48)); b.setStateListAnimator(null); b.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), round(0xFF26304A), null)); return b; }

    // ---- typing. Shown while Orbit has its keyboard open; every change goes there at once.
    private View typing() {
        typing = column(); typing.setBackground(round(CARD)); typing.setPadding(dp(16), dp(14), dp(16), dp(16)); typing.setVisibility(View.GONE);
        typeTitle = text("", 17, TEXT, true); typing.addView(typeTitle);
        typeField = new EditText(this); typeField.setTextColor(TEXT); typeField.setHintTextColor(DIM); typeField.setTextSize(17); typeField.setSaveEnabled(false); typeField.setBackground(round(0xFF26304A)); typeField.setPadding(dp(14), dp(12), dp(14), dp(12)); typeField.setMinHeight(dp(48));
        typeField.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) { }
            @Override public void onTextChanged(CharSequence s, int a, int b, int c) { }
            @Override public void afterTextChanged(Editable s) { if (typeShown != 0) LinkService.type(s.toString(), false); }
        });
        typeField.setOnEditorActionListener((v, a, e) -> { if (a == EditorInfo.IME_ACTION_DONE || a == EditorInfo.IME_ACTION_SEND) { finishTyping(); return true; } return false; });
        typing.addView(typeField, gap(10));
        typeDone = quiet(""); typeDone.setTextColor(INK); typeDone.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), round(BLUE), null)); typeDone.setOnClickListener(v -> finishTyping()); typing.addView(typeDone, gap(10));
        return typing;
    }
    private void finishTyping() { String s = typeField.getText().toString(); if (!LinkService.plain(s).trim().isEmpty()) LinkService.type(s, true); }
    private void showTyping(int kind) {
        if (kind == typeShown) return;
        typeShown = 0; typeField.setText(""); InputMethodManager keys = getSystemService(InputMethodManager.class);
        if (kind == 0) { typing.setVisibility(View.GONE); keys.hideSoftInputFromWindow(typeField.getWindowToken(), 0); return; }
        String[] titles = {"Write a message", "WiFi password", "Your town", "Choose a name"};
        typeTitle.setText(titles[Math.min(kind, 4) - 1]); typeField.setHint(kind == 2 ? "Goes only to your T-Embed" : "Type here"); typeDone.setText(kind == 1 ? "Send" : "Done");
        typeField.setInputType(InputType.TYPE_CLASS_TEXT | (kind == 1 ? InputType.TYPE_TEXT_FLAG_CAP_SENTENCES | InputType.TYPE_TEXT_FLAG_AUTO_CORRECT : kind == 2 ? InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS : InputType.TYPE_TEXT_FLAG_CAP_WORDS));
        typeField.setImeOptions((kind == 1 ? EditorInfo.IME_ACTION_SEND : EditorInfo.IME_ACTION_DONE) | EditorInfo.IME_FLAG_NO_EXTRACT_UI | (kind == 2 ? EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING : 0));
        typeField.setFilters(new InputFilter[]{new InputFilter.LengthFilter(Math.max(1, LinkService.typeMax))}); typing.setVisibility(View.VISIBLE); typeShown = kind;
        typeField.requestFocus(); typeField.post(() -> keys.showSoftInput(typeField, InputMethodManager.SHOW_IMPLICIT));
    }

    // ---- Beta Projects. The card is there while the program is open on Orbit.
    private View ear() {  // there while Orbit sends its radio voices to this phone
        ear = column(); ear.setBackground(round(CARD)); ear.setPadding(dp(16), dp(14), dp(16), dp(16)); ear.setVisibility(View.GONE);
        ear.addView(text("Radio voices", 17, TEXT, true)); earNote = text("", 14, DIM, false); ear.addView(earNote, gap(2)); return ear;
    }
    private View beta() {
        beta = column(); beta.setBackground(round(CARD)); beta.setPadding(dp(16), dp(14), dp(16), dp(16)); beta.setVisibility(View.GONE);
        betaTitle = text("", 17, TEXT, true); beta.addView(betaTitle); betaNote = text("", 14, DIM, false); beta.addView(betaNote, gap(2));
        songBar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal); songBar.setMax(1000); beta.addView(songBar, gap(10));
        betaGo = quiet(""); betaGo.setTextColor(INK); betaGo.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33FFFFFF), round(BLUE), null)); betaGo.setOnClickListener(v -> betaTapped()); beta.addView(betaGo, gap(12)); return beta;
    }
    private void drawBeta(int see) {
        drawSettings(); String heard = LinkService.heardOn(); ear.setVisibility(heard == null ? View.GONE : View.VISIBLE);
        if (heard != null) put(earNote, "You hear what your T-Embed hears on " + heard + ". To use your AirPods, connect them to this phone as always.");
        beta.setVisibility(see == LinkService.NOTHING ? View.GONE : View.VISIBLE); if (see == LinkService.NOTHING) return;
        Outbox box = LinkService.songs(); boolean in = see == LinkService.SPOTIFY && LinkService.spotify(this).signedIn(), sending = box != null && !box.songs.isEmpty();
        songBar.setVisibility(see == LinkService.SONGS && sending ? View.VISIBLE : View.GONE); betaGo.setVisibility(in ? View.GONE : View.VISIBLE);
        switch (see) {
            case LinkService.CAMERA: put(betaTitle, "Phone Camera"); put(betaNote, "Your T-Embed shows what your camera sees. Photos and videos are saved in your gallery, in the album Orbit."); put(betaGo, "Start camera"); break;
            case LinkService.SCREEN_SHARE: put(betaTitle, "Screen Mirror"); put(betaNote, "Your T-Embed shows everything on this phone's screen, also messages that pop up."); put(betaGo, LinkService.sharing() ? "Stop sharing" : "Share screen"); break;
            case LinkService.SONGS:
                put(betaTitle, "Add music"); songBar.setProgress(box == null ? 0 : Math.round(box.progress() * 1000)); int more = box == null ? 0 : box.songs.size() - 1;
                put(betaNote, copying ? "Opening the files." : sending ? "Sending " + box.songs.peek().name() + (more > 0 ? ". " + more + " more to go." : ".") : box != null && box.problem != 0 ? problem(box.problem) : box != null && box.saved > 0 ? (box.saved == 1 ? "The song is" : box.saved + " songs are") + " on your T-Embed." : "MP3 and WAV files go to the SD card in your T-Embed. A song takes a minute or two over Bluetooth.");
                put(betaGo, sending ? "Cancel" : "Choose songs"); break;
            default: put(betaTitle, "Spotify Remote"); put(betaNote, in ? "Connected. Your T-Embed shows what is playing and controls it." : "Connect Spotify once in Settings, the gear at the top."); put(betaGo, "Connect in Settings");
        }
    }
    private static String problem(int p) {
        switch (p) {
            case Outbox.NO_CARD: return "There is no SD card in your T-Embed."; case Outbox.CARD_FULL: return "The SD card in your T-Embed is full."; case Outbox.NOT_A_SONG: return "That file is not an MP3 or WAV file Orbit can play.";
            case Outbox.NO_ANSWER: return "Your T-Embed did not answer. Try again."; case Outbox.CLOSED: return "iPod Mode was closed before the song was finished."; default: return "The song could not be saved. Try again.";
        }
    }
    private void betaTapped() {
        try {
            switch (LinkService.see) {
                case LinkService.CAMERA: startActivity(new Intent(this, CameraActivity.class)); break;
                case LinkService.SCREEN_SHARE: if (LinkService.sharing()) LinkService.stopSharing(); else startActivityForResult(getSystemService(MediaProjectionManager.class).createScreenCaptureIntent(), SHARE); break;
                case LinkService.SONGS: if (LinkService.songs() != null && !LinkService.songs().songs.isEmpty()) LinkService.cancelSongs(); else startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("audio/*").putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true), PICK); break;
                case LinkService.SPOTIFY: openSettings(); break;
                default:
            }
        } catch (ActivityNotFoundException e) { put(betaNote, "This phone has no app for that."); }
        draw();
    }
    private void browse(String url) { try { startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url))); } catch (ActivityNotFoundException e) { Toast.makeText(this, "This phone has no browser.", Toast.LENGTH_LONG).show(); } }
    @Override protected void onActivityResult(int code, int result, Intent data) {
        super.onActivityResult(code, result, data);
        if (code == SHARE) { if (result == RESULT_OK && data != null) startForegroundService(new Intent(this, LinkService.class).setAction(LinkService.MIRROR).putExtra("result", result).putExtra("data", data)); else LinkService.report(2, 1, 0, 0); return; }
        if (code != PICK || result != RESULT_OK || data == null) return;
        List<Uri> files = new ArrayList<>(); if (data.getClipData() != null) for (int i = 0; i < data.getClipData().getItemCount(); i++) files.add(data.getClipData().getItemAt(i).getUri()); else if (data.getData() != null) files.add(data.getData());
        copying = true; new Thread(() -> { for (Uri u : files) { Outbox.Song s = PickedSong.open(this, u); if (s != null) main.post(() -> LinkService.addSong(s)); } main.post(() -> { copying = false; draw(); }); }).start();
    }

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
