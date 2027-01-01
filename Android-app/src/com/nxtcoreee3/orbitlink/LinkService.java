package com.nxtcoreee3.orbitlink;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanFilter;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.pm.ServiceInfo;
import android.content.res.Configuration;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.ParcelUuid;
import android.os.PowerManager;
import android.os.SystemClock;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.widget.Toast;
import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.text.Normalizer;
import java.util.ArrayDeque;
import java.util.Arrays;
import java.util.Collections;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.UUID;

/** Finds the T-Embed, pairs once and keeps the link up, also with the screen off. Everything runs on the main thread. */
@SuppressLint("MissingPermission")  // allowed() is checked before Bluetooth is touched
public final class LinkService extends Service {
    /** The live screen. PRIVATE: Orbit does not share its screen. OLD: this Orbit has no live screen yet. */
    enum Feed { OFF, WAITING, LIVE, PRIVATE, OLD }
    enum State { OFF, BLUETOOTH_OFF, SEARCHING, CONNECTING, PAIRING, CONNECTED, NEEDS_FORGET }
    static final UUID SERVICE = UUID.fromString("7a0e0001-6c1b-4b8e-9c55-0b17c0de0001"), INPUT = UUID.fromString("7a0e0002-6c1b-4b8e-9c55-0b17c0de0001"),
            OUTPUT = UUID.fromString("7a0e0003-6c1b-4b8e-9c55-0b17c0de0001"), SCREEN = UUID.fromString("7a0e0004-6c1b-4b8e-9c55-0b17c0de0001"), NOTIFY = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb");
    static final String STOP = "stop", CHANGED = "changed", MIRROR = "mirror", LIGHTS = "lights", FIND = "find", HIDE = "hide";

    // What the screen shows
    static State state = State.OFF;
    static int orbitBattery = -1;
    /** The eight lights around the dial, as they shine right now, or null. */
    static int[] ring;
    /** Told by Orbit for the notification: what is open there, and when its timer rings on the clock of System.currentTimeMillis(). 0 is no timer. */
    private static String program = "";
    private static boolean charging, lights = true;
    private static long timerEnd;
    static Sensors readings;
    static Runnable onChange, onPicture;
    static Feed feed = Feed.OFF;
    static final Screen screen = new Screen();
    /** What Orbit wants typed: 0 nothing, 1 a message, 2 a WiFi password, 3 a town, 4 a name. And how long it may be. */
    static int typeKind, typeMax;
    /** Which Beta Project is open on Orbit, and what its dial asks for: see aim() in Firmware/src/phone.h. */
    static final int NOTHING = 0, CAMERA = 1, SCREEN_SHARE = 2, SONGS = 3, SPOTIFY = 4;
    static int see, level, on;
    interface Aim { void changed(boolean pressed); }
    static Aim onAim;
    private static LinkService running;
    private static boolean watching;

    private final Handler main = new Handler(Looper.getMainLooper());
    private boolean hidden;  // swiped away: stays away until the next connection
    private Object shown;  // what the notification says, so it only changes when something did
    private final Map<Integer, byte[]> queue = new LinkedHashMap<>();
    private final ArrayDeque<byte[]> orders = new ArrayDeque<>();  // buttons and text: every one counts, in this order
    private int buttons;
    private SharedPreferences store;
    private Sensors sensors;
    private BluetoothAdapter adapter;
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic pipe, status, picture;
    private BluetoothLeScanner scanner;
    private PowerManager.WakeLock awake;
    private boolean wanted, writing, refreshed;
    private int wants, refused;
    private long wroteAt, wait = 1000;
    private final Outbox outbox = new Outbox();
    private final Ear ear = new Ear();
    private static final int HEAR = 16;
    private int presses, askedRoom;
    private long reportedAt;
    private byte[] report = {7, 0, 10, 0, 0, 0}, cover;
    private int coverTries;
    private Mirror mirror;

    static SharedPreferences store(Context c) { return c.getSharedPreferences("link", MODE_PRIVATE); }
    static boolean has(Context c, String permission) { return c.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED; }
    /** Bluetooth may be used. Before Android 12, searching for devices counted as location. */
    static boolean allowed(Context c) {
        return Build.VERSION.SDK_INT >= 31 ? has(c, Manifest.permission.BLUETOOTH_SCAN) && has(c, Manifest.permission.BLUETOOTH_CONNECT) : has(c, Manifest.permission.ACCESS_FINE_LOCATION);
    }
    static boolean mayLocate(Context c) { return has(c, Manifest.permission.ACCESS_FINE_LOCATION) || has(c, Manifest.permission.ACCESS_COARSE_LOCATION); }

    @Override public IBinder onBind(Intent i) { return null; }

    @Override public void onCreate() {
        running = this;
        store = store(this);
        sensors = readings = new Sensors(this, store, this::send);
        BluetoothManager m = getSystemService(BluetoothManager.class);
        adapter = m == null ? null : m.getAdapter();
        awake = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "orbitlink:link");
        getSystemService(NotificationManager.class).createNotificationChannel(new NotificationChannel("link", "Link to Orbit", NotificationManager.IMPORTANCE_LOW));
        IntentFilter f = new IntentFilter(BluetoothAdapter.ACTION_STATE_CHANGED);
        f.addAction(BluetoothDevice.ACTION_BOND_STATE_CHANGED);
        registerReceiver(events, f);
    }

    @Override public int onStartCommand(Intent i, int flags, int id) {
        String action = i == null ? null : i.getAction();
        if (HIDE.equals(action) && wanted) { hidden = true; return START_STICKY; }
        boolean share = MIRROR.equals(action), on = foreground(share || mirror != null);
        if (STOP.equals(action) || (!on && !share) || !allowed(this) || adapter == null) { quit(); return START_NOT_STICKY; }
        if (share) { if (on) startMirror(i); else report(2, 1, 0, 0); return START_STICKY; }
        if (LIGHTS.equals(action) || FIND.equals(action)) { if (!wanted) { quit(); return START_NOT_STICKY; } order(new byte[]{15, (byte) (FIND.equals(action) ? 2 : 1)}); return START_STICKY; }
        if (CHANGED.equals(action) && wanted) { tellNotification(true); if (state == State.CONNECTED) startSensors(); return START_STICKY; }
        if (!wanted) { wanted = true; refused = 0; wait = 1000; look(); }
        return START_STICKY;
    }

    @Override public void onDestroy() {
        running = null; wanted = false; main.removeCallbacksAndMessages(null); unregisterReceiver(events);
        close(); if (state != State.NEEDS_FORGET) set(State.OFF);
    }
    private void quit() { wanted = false; close(); set(State.OFF); stopForeground(STOP_FOREGROUND_REMOVE); stopSelf(); }

    // ---- the notification that keeps the link alive in the background
    private boolean foreground(boolean sharing) {
        Notification n = notification();
        try {
            if (Build.VERSION.SDK_INT < 29) { startForeground(1, n); return true; }
            int type = ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE | (sharing ? ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION : 0);
            if (mayLocate(this)) try { startForeground(1, n, type | ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION); return true; } catch (RuntimeException ignored) { }  // restarted by Android in the background
            startForeground(1, n, type);
            return true;
        } catch (RuntimeException e) { return false; }
    }
    private Notification notification() {
        PendingIntent open = PendingIntent.getActivity(this, 0, new Intent(this, MainActivity.class), PendingIntent.FLAG_IMMUTABLE);
        PendingIntent stop = PendingIntent.getService(this, 1, new Intent(this, LinkService.class).setAction(STOP), PendingIntent.FLAG_IMMUTABLE);
        boolean on = state == State.CONNECTED; long now = System.currentTimeMillis(); boolean timer = on && timerEnd > now;
        Notification.Builder b = new Notification.Builder(this, "link").setSmallIcon(R.drawable.note).setColor(0xFF7DA2FF).setContentIntent(open).setOngoing(true).setOnlyAlertOnce(true).setShowWhen(timer);
        if (timer) b.setWhen(timerEnd).setUsesChronometer(true).setChronometerCountDown(true);
        if (!on) b.setContentTitle(MainActivity.title(state)).setContentText(MainActivity.detail(state));
        else {
            b.setContentTitle(orbitBattery < 0 ? "Orbit is connected" : "Orbit " + orbitBattery + "%" + (charging ? ", charging" : ""));
            b.setContentText(program.isEmpty() ? "Sharing your phone's sensors with Orbit" : program + (timer ? " is open. The timer is running." : " is open"));
            b.addAction(button(2, LIGHTS, lights ? "Lights off" : "Lights on")).addAction(button(3, FIND, "Find Orbit"));
        }
        b.setDeleteIntent(PendingIntent.getService(this, 4, new Intent(this, LinkService.class).setAction(HIDE), PendingIntent.FLAG_IMMUTABLE));
        b.addAction(new Notification.Action.Builder(null, "Disconnect", stop).build());
        // Android 16 shows it in the status bar and on the lock screen. On a Galaxy with One UI 8 or newer that is the Now Bar.
        if (on && Build.VERSION.SDK_INT >= 36 && store.getBoolean("bar", true)) {
            Bundle ask = new Bundle(); ask.putBoolean("android.requestPromotedOngoing", true); b.addExtras(ask);
            if (!timer && orbitBattery >= 0) b.setShortCriticalText(orbitBattery + "%");
            if (orbitBattery >= 0) b.setStyle(new Notification.ProgressStyle().setStyledByProgress(false).setProgress(orbitBattery).addProgressSegment(new Notification.ProgressStyle.Segment(100).setColor(orbitBattery < 15 ? 0xFFFF5C5C : charging ? 0xFF4ADE80 : 0xFF7DA2FF)));
        }
        return b.build();
    }
    private Notification.Action button(int id, String action, String name) {
        return new Notification.Action.Builder(null, name, PendingIntent.getService(this, id, new Intent(this, LinkService.class).setAction(action), PendingIntent.FLAG_IMMUTABLE)).build();
    }
    private void tellNotification(boolean anyway) {
        Object now = Arrays.asList(state, orbitBattery, charging, lights, program, timerEnd); if (!wanted || !anyway && (hidden || now.equals(shown))) return;
        shown = now; getSystemService(NotificationManager.class).notify(1, notification());
    }
    /** What the phone does with it: null when this Android has no such thing, otherwise whether it is allowed. */
    static Boolean barAllowed(Context c) { return Build.VERSION.SDK_INT < 36 ? null : (Boolean) c.getSystemService(NotificationManager.class).canPostPromotedNotifications(); }
    private void set(State s) {
        boolean changed = state != s; state = s;
        if (changed) tellNotification(false);
        if (onChange != null) onChange.run();
    }

    // ---- finding Orbit
    private void look() {
        main.removeCallbacks(again);
        if (!wanted) return;
        if (!adapter.isEnabled()) { set(State.BLUETOOTH_OFF); return; }
        set(State.SEARCHING);
        String known = store.getString("orbit", null);
        if (known != null && gatt == null) open(adapter.getRemoteDevice(known), true);  // waits as long as it takes and costs almost no battery
        scan(ScanSettings.SCAN_MODE_LOW_LATENCY);
        main.postDelayed(calmer, 30000);
    }
    private final Runnable again = this::look, calmer = () -> { if (state != State.SEARCHING) return; stopScan(); if (store.getString("orbit", null) == null) scan(ScanSettings.SCAN_MODE_LOW_POWER); };

    private void scan(int mode) {
        stopScan();
        scanner = adapter.getBluetoothLeScanner();
        if (scanner != null) scanner.startScan(Collections.singletonList(new ScanFilter.Builder().setServiceUuid(new ParcelUuid(SERVICE)).build()), new ScanSettings.Builder().setScanMode(mode).build(), found);
    }
    private void stopScan() { main.removeCallbacks(calmer); if (scanner != null && adapter.isEnabled()) scanner.stopScan(found); scanner = null; }
    private final ScanCallback found = new ScanCallback() {
        @Override public void onScanResult(int type, ScanResult r) { main.post(() -> { if (state == State.SEARCHING && scanner != null) { stopScan(); open(r.getDevice(), false); set(State.CONNECTING); } }); }
    };

    private void open(BluetoothDevice d, boolean patient) {
        closeGatt();
        gatt = d.connectGatt(this, patient, callbacks, BluetoothDevice.TRANSPORT_LE, BluetoothDevice.PHY_LE_1M_MASK, main);
    }
    private void closeGatt() { BluetoothGatt g = gatt; gatt = null; pipe = status = picture = null; feed = Feed.OFF; screen.reset(); project(NOTHING); ear.close(); outbox.reset(); askedRoom = 0; if (g != null) { g.disconnect(); g.close(); } }
    private void close() {
        stopScan(); main.removeCallbacks(again); closeGatt(); sensors.stop(); queue.clear(); orders.clear(); buttons = 0; typeKind = 0; writing = false; orbitBattery = -1; program = ""; timerEnd = 0; charging = false; ring = null; wants = 0; main.removeCallbacks(holding);
        if (awake.isHeld()) awake.release();
    }
    private void lost() {
        boolean bonded = gatt != null && gatt.getDevice().getBondState() == BluetoothDevice.BOND_BONDED;
        if (state == State.PAIRING && bonded && ++refused >= 3) { forget(); return; }
        close(); if (!wanted) return;
        set(adapter.isEnabled() ? State.SEARCHING : State.BLUETOOTH_OFF);
        main.postDelayed(again, wait); wait = Math.min(wait * 2, 15000);
    }
    /** Orbit no longer knows this phone, for example after it was reset. */
    private void forget() { close(); store.edit().remove("orbit").apply(); set(State.NEEDS_FORGET); wanted = false; stopForeground(STOP_FOREGROUND_REMOVE); stopSelf(); }

    private final BroadcastReceiver events = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent i) {
            if (BluetoothAdapter.ACTION_STATE_CHANGED.equals(i.getAction())) {
                int s = i.getIntExtra(BluetoothAdapter.EXTRA_STATE, 0);
                if (s == BluetoothAdapter.STATE_ON) { wait = 1000; look(); } else if (s == BluetoothAdapter.STATE_OFF && wanted) { close(); set(State.BLUETOOTH_OFF); }
                return;
            }
            @SuppressWarnings("deprecation") BluetoothDevice d = i.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE);
            if (gatt == null || state != State.PAIRING || !gatt.getDevice().equals(d)) return;
            int s = i.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, 0);
            if (s == BluetoothDevice.BOND_BONDED) ask();
            else if (s == BluetoothDevice.BOND_NONE) quit();  // the question was declined
        }
    };

    // ---- talking to Orbit
    private void ask() { if (gatt != null && status != null && !gatt.readCharacteristic(status)) main.postDelayed(() -> { if (state == State.PAIRING && gatt != null && status != null && !gatt.readCharacteristic(status)) lost(); }, 500); }

    private final BluetoothGattCallback callbacks = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(BluetoothGatt g, int result, int now) {
            if (g != gatt) return;
            if (now == BluetoothProfile.STATE_CONNECTED) { stopScan(); set(State.CONNECTING); if (!g.discoverServices()) lost(); } else if (now == BluetoothProfile.STATE_DISCONNECTED) lost();
        }
        @Override public void onServicesDiscovered(BluetoothGatt g, int result) {
            if (g != gatt) return;
            BluetoothGattService s = g.getService(SERVICE);
            pipe = s == null ? null : s.getCharacteristic(INPUT); status = s == null ? null : s.getCharacteristic(OUTPUT);
            if (pipe == null || status == null) { lost(); return; }
            picture = s.getCharacteristic(SCREEN);
            if (picture == null && !refreshed && forgetServices(g)) { refreshed = true; main.postDelayed(() -> { if (g == gatt && !g.discoverServices()) lost(); }, 300); return; }  // Android remembers what an older Orbit could do
            pipe.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE);
            set(State.PAIRING);
            if (g.getDevice().getBondState() == BluetoothDevice.BOND_BONDED) ask(); else if (!g.getDevice().createBond()) ask();
        }
        @Override public void onMtuChanged(BluetoothGatt g, int mtu, int result) { if (g == gatt && result == BluetoothGatt.GATT_SUCCESS) { outbox.room = Math.max(20, Math.min(244, mtu - 3)); drainIfIdle(); } }
        @Override public void onServiceChanged(BluetoothGatt g) { if (g == gatt) g.discoverServices(); }
        @Override public void onCharacteristicRead(BluetoothGatt g, BluetoothGattCharacteristic c, byte[] v, int result) { read(g, v, result); }
        @SuppressWarnings("deprecation") @Override public void onCharacteristicRead(BluetoothGatt g, BluetoothGattCharacteristic c, int result) { if (Build.VERSION.SDK_INT < 33) read(g, c.getValue(), result); }
        private void read(BluetoothGatt g, byte[] v, int result) {
            if (g != gatt) return;
            if (result != BluetoothGatt.GATT_SUCCESS) { if (g.getDevice().getBondState() == BluetoothDevice.BOND_BONDED) lost(); return; }
            if (!extra(v)) news(v);
            if (state != State.PAIRING) return;
            g.setCharacteristicNotification(status, true);
            BluetoothGattDescriptor d = status.getDescriptor(NOTIFY);
            if (d == null || !notifyOn(g, d)) ready();
        }
        @Override public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor d, int result) {
            if (g != gatt) return;
            if (state == State.PAIRING) ready(); else if (watching && d.getCharacteristic().getUuid().equals(SCREEN)) ask(true);
        }
        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c, byte[] v) { if (g == gatt) arrived(c, v); }
        @SuppressWarnings("deprecation") @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) { if (Build.VERSION.SDK_INT < 33 && g == gatt) arrived(c, c.getValue()); }
        @Override public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic c, int result) { if (g == gatt) { writing = false; drain(); } }
    };
    @SuppressWarnings("deprecation") private static boolean notifyOn(BluetoothGatt g, BluetoothGattDescriptor d) {
        if (Build.VERSION.SDK_INT >= 33) return g.writeDescriptor(d, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE) == 0;
        d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE); return g.writeDescriptor(d);
    }

    private void ready() {
        refused = 0; wait = 1000;
        store.edit().putString("orbit", gatt.getDevice().getAddress()).apply();
        if (!awake.isHeld()) awake.acquire();
        hidden = false; set(State.CONNECTED); startSensors(); wish();
        feed = picture == null ? Feed.OLD : Feed.OFF; if (watching) startFeed();
    }

    // ---- the live screen. Orbit only sends it while it is asked for.
    /** Called by the screen of the app: starts and stops with it, so nothing is sent while nobody looks. */
    static void watch(boolean on) {
        watching = on; LinkService s = running; if (s == null || state != State.CONNECTED || s.picture == null) return;
        s.wish(); if (on) s.startFeed(); else { ring = null; s.ask(false); feed = Feed.OFF; s.pace(); }
        if (onChange != null) onChange.run();
    }
    private void startFeed() {
        if (picture == null) return;
        feed = Feed.WAITING; screen.reset(); pace(); gatt.requestMtu(247); main.removeCallbacks(subscribe); main.postDelayed(subscribe, 400);
    }
    // Android does one thing at a time, so this tries again until the first picture has arrived.
    private final Runnable subscribe = new Runnable() {
        @Override public void run() {
            if (!watching || gatt == null || picture == null || feed != Feed.WAITING) return;
            gatt.setCharacteristicNotification(picture, true); BluetoothGattDescriptor d = picture.getDescriptor(NOTIFY);
            main.postDelayed(this, d != null && notifyOn(gatt, d) ? 4000 : 300);
        }
    };
    /** 1: the colours of the light ring, only while somebody looks. 2: battery, timer and the open program. 4: screenshots. */
    private void wish() { if (state == State.CONNECTED) order(new byte[]{14, (byte) (watching ? 7 : 6)}); }
    /** A screenshot of Orbit goes straight to the gallery. */
    private final Letter letter = new Letter(png -> {
        boolean ok = Gallery.save(this, png); pace();
        Toast.makeText(this, ok ? "Screenshot of Orbit saved in your gallery" : Build.VERSION.SDK_INT < 29 && checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE) != PackageManager.PERMISSION_GRANTED ? "Allow storage for Orbit Link in Android's settings to get screenshots" : "The screenshot could not be saved", Toast.LENGTH_LONG).show();
        return ok ? Letter.SAVED : Letter.CANNOT;
    });
    private void piece(byte[] v) {
        boolean offer = (v[0] & 255) == 0xA9; byte[] a = letter.take(v, SystemClock.elapsedRealtime()); if (a == null) return;
        if (offer && a[2] == Letter.SEND && gatt != null) {
            gatt.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH);
            if (outbox.room < 200 && !writing) { gatt.requestMtu(247); main.postDelayed(() -> order(a), 400); return; }  // long messages are ten times faster
        }
        order(a);
    }
    /** The messages for the ring and the notification are explained in Firmware/src/phone.cpp. */
    private boolean extra(byte[] v) {
        if (v == null || v.length < 1) return false;
        switch (v[0] & 255) {
            case 0xA6: if (v.length < 17) return true; if (!watching) return true; int[] c = new int[8]; for (int i = 0; i < 8; i++) c[i] = shine((v[1 + i * 2] & 255) | (v[2 + i * 2] & 255) << 8); ring = c; if (onChange != null) onChange.run(); return true;
            case 0xA7: if (v.length < 6) return true; orbitBattery = (v[1] & 255) <= 100 ? v[1] : -1; charging = (v[2] & 1) != 0; lights = (v[2] & 2) != 0;
                timerEnd = (v[2] & 4) == 0 ? 0 : System.currentTimeMillis() + ((v[3] & 255) | (v[4] & 255) << 8 | (v[5] & 255) << 16) * 1000L; break;
            case 0xA8: program = new String(v, 1, v.length - 1, StandardCharsets.US_ASCII); if (program.equals("Menu")) program = ""; break;
            default: return false;
        }
        tellNotification(false); if (onChange != null) onChange.run(); return true;
    }
    /** The lights look much brighter than their numbers, so dark colours are lifted and keep their hue. */
    static int shine(int v) {
        float r = (v >> 11) / 31f, g = (v >> 5 & 63) / 63f, b = (v & 31) / 31f, most = Math.max(r, Math.max(g, b)); if (most == 0) return 0;
        return Math.round((float) Math.pow(most, .45) * 255) << 24 | Math.round(r / most * 255) << 16 | Math.round(g / most * 255) << 8 | Math.round(b / most * 255);
    }
    private void ask(boolean on) { send(4, new byte[]{4, (byte) (on ? 1 : 0)}); }
    private void pace() { if (gatt != null) gatt.requestConnectionPriority(watching || see != NOTHING || (wants & (2 | HEAR)) != 0 ? BluetoothGatt.CONNECTION_PRIORITY_HIGH : BluetoothGatt.CONNECTION_PRIORITY_BALANCED); }
    private void arrived(BluetoothGattCharacteristic c, byte[] v) {
        if (!SCREEN.equals(c.getUuid())) { if (Ear.isVoice(v)) ear.take(v); else if (Letter.isPiece(v)) piece(v); else if (!extra(v)) news(v); return; }
        if (!watching) return;
        int got = screen.take(v);
        if (got == Screen.LOST) ask(true);
        Feed now = got == Screen.PICTURE ? Feed.LIVE : got == Screen.OFF ? Feed.PRIVATE : feed;
        if (now != feed) { feed = now; if (onChange != null) onChange.run(); }
        if (got == Screen.PICTURE && onPicture != null) onPicture.run();
    }
    /** Not in the official documentation, but the only way to make Android look again at a device it has paired with. */
    private static boolean forgetServices(BluetoothGatt g) { try { return (Boolean) BluetoothGatt.class.getMethod("refresh").invoke(g); } catch (ReflectiveOperationException | RuntimeException e) { return false; } }
    private void startSensors() { sensors.start(store.getBoolean("location", true) && mayLocate(this), store.getBoolean("motion", true), wants); if (onChange != null) onChange.run(); }
    private void news(byte[] v) {
        if (v == null || v.length < 2) return;
        orbitBattery = (v[0] & 255) <= 100 ? v[0] : -1;
        typeKind = v.length >= 4 ? v[2] : 0; typeMax = v.length >= 4 ? v[3] & 255 : 0;
        if (v[1] != wants) { wants = v[1]; sensors.want(wants); pace(); main.removeCallbacks(hear); main.post(hear); }
        int what = v.length >= 15 ? v[4] : NOTHING, shots = v.length >= 15 ? v[6] & 255 : 0;
        if (v.length >= 15) { level = v[5] & 255; on = v[7] & 255; outbox.status(v, SystemClock.elapsedRealtime()); }
        boolean pressed = what == see && shots != presses; presses = shots;
        if (what != see) project(what);
        if (pressed && see == SPOTIFY && spotify != null) spotify.order(on, level);
        if (see != NOTHING && onAim != null) onAim.changed(pressed);
        tellNotification(false); if (onChange != null) onChange.run();
    }

    /** Orbit wants its radio voices to be heard here. It uses its own speaker until this phone says that it plays. Said again now and then, as a message can get lost. */
    private final Runnable hear = new Runnable() {
        @Override public void run() {
            boolean on = (wants & HEAR) != 0; if (!on) { if (ear.isOpen()) { ear.close(); send(13, new byte[]{13, 0}); if (onChange != null) onChange.run(); } return; }
            if (gatt == null) return; main.postDelayed(this, 2000); if (state != State.CONNECTED) return;
            if (outbox.room < 125) { gatt.requestMtu(247); main.removeCallbacks(this); main.postDelayed(this, 500); return; }  // a piece of sound needs a long message
            if (ear.open()) send(13, new byte[]{13, 1}); if (onChange != null) onChange.run();
        }
    };
    /** Where the radio voices play, or null. */
    static String heardOn() { return running != null && running.ear.isOpen() ? running.ear.place() : null; }

    // ---- Beta Projects: pictures, songs and Spotify
    private void project(int what) {
        if (what == see) return; if (see == SPOTIFY && spotify != null) spotify.stop(); if (mirror != null) mirror.stop();
        if (see == SONGS) outbox.cancel(Outbox.CLOSED); see = what; report = new byte[]{7, 0, 10, 0, 0, 0}; cover = null; reportedAt = 0; outbox.forget(); outbox.problem = 0; outbox.saved = 0; pace(); main.removeCallbacks(pump); if (what == NOTHING) return;
        main.post(pump); if (what == SPOTIFY) spotify(this).start();
    }
    private final Runnable pump = new Runnable() {
        @Override public void run() {
            if (see == NOTHING || gatt == null) return; long now = SystemClock.elapsedRealtime(); main.postDelayed(this, 40);
            if (outbox.room == 20 && askedRoom < 200 && askedRoom++ % 25 == 0 && !writing) gatt.requestMtu(247);  // long messages are ten times faster
            if ((see == CAMERA || see == SCREEN_SHARE) && now - reportedAt > 1000) { reportedAt = now; send(7, report); }
            if (cover != null && outbox.free(now)) { if (coverTries > 0 && outbox.arrived() || coverTries >= 5) cover = null; else { coverTries++; outbox.picture(cover); } }
            drainIfIdle();
        }
    };
    private void drainIfIdle() { if (!writing || SystemClock.elapsedRealtime() - wroteAt > 2000) drain(); }
    /** 0 waits for a tap in the app, 1 live, 2 not allowed, 3 not possible here. */
    static void report(int state, float zoom, int photos, int seconds) {
        LinkService s = running; if (s == null || see == NOTHING) return; byte[] m = {7, (byte) state, (byte) Math.min(255, Math.round(zoom * 10)), (byte) photos, (byte) seconds, (byte) (seconds >> 8)};
        if (Arrays.equals(m, s.report)) return; s.report = m; s.reportedAt = SystemClock.elapsedRealtime(); s.send(7, m);
    }
    static boolean pictureWanted() { return running != null && see != NOTHING && running.outbox.free(SystemClock.elapsedRealtime()); }
    static void picture(byte[] jpeg) { LinkService s = running; if (s != null && (see == CAMERA || see == SCREEN_SHARE)) { s.outbox.picture(jpeg); s.drainIfIdle(); } }

    static boolean sharing() { return running != null && running.mirror != null; }
    static void stopSharing() { if (sharing()) running.mirror.stop(); }
    private void startMirror(Intent i) {
        @SuppressWarnings("deprecation") Intent data = i.getParcelableExtra("data"); if (mirror != null) mirror.stop();
        try { mirror = new Mirror(this, i.getIntExtra("result", 0), data, () -> { mirror = null; report(0, 1, 0, 0); if (wanted) foreground(false); if (onChange != null) onChange.run(); }); report(1, 1, 0, 0); } catch (RuntimeException e) { mirror = null; report(2, 1, 0, 0); foreground(false); }
        if (onChange != null) onChange.run();
    }
    @Override public void onConfigurationChanged(Configuration c) { super.onConfigurationChanged(c); if (mirror != null) mirror.turned(); }

    static void addSong(Outbox.Song s) { if (running == null || see != SONGS) { s.close(); return; } running.outbox.add(s); running.drainIfIdle(); }
    static void cancelSongs() { LinkService s = running; if (s == null) return; byte[] m = s.outbox.cancel(0); if (m != null) s.order(m); }
    static Outbox songs() { return running == null ? null : running.outbox; }

    private static Spotify spotify;
    static Spotify spotify(Context c) {
        if (spotify == null) { SharedPreferences store = store(c.getApplicationContext()); Handler main = new Handler(Looper.getMainLooper()); spotify = new Spotify(new Spotify.Host() {
            @Override public void tell(byte[] m) { main.post(() -> { LinkService s = running; if (s != null && see == SPOTIFY) s.send(m[0] * 256 + (m[0] == 11 ? m[1] : 0), m.length > s.outbox.room ? Arrays.copyOf(m, s.outbox.room) : m); }); }
            @Override public void cover(byte[] file) {
                Bitmap b = BitmapFactory.decodeByteArray(file, 0, file.length); if (b == null) return; int side = Math.min(b.getWidth(), b.getHeight()); if (side < 8) return;
                ByteArrayOutputStream o = new ByteArrayOutputStream(); Bitmap.createScaledBitmap(Bitmap.createBitmap(b, (b.getWidth() - side) / 2, (b.getHeight() - side) / 2, side, side), 104, 104, true).compress(Bitmap.CompressFormat.JPEG, 80, o);
                main.post(() -> { LinkService s = running; if (s != null) { s.cover = o.toByteArray(); s.coverTries = 0; } });
            }
            @Override public void changed() { main.post(() -> { if (onChange != null) onChange.run(); }); }
            @Override public String get(String k) { return store.getString(k, null); }
            @Override public void put(String k, String v) { if (v == null) store.edit().remove(k).apply(); else store.edit().putString(k, v).apply(); }
        }); }
        return spotify;
    }

    // ---- using Orbit from the phone. The messages are explained in Firmware/src/phone.cpp.
    static void turn(int steps) { LinkService s = running; if (s != null) s.order(new byte[]{5, (byte) Math.max(-20, Math.min(20, steps)), (byte) s.buttons}); }
    /** 1 is the dial, 2 the top button. Orbit lets go by itself when the phone stops repeating it. */
    static void press(int button, boolean down) {
        LinkService s = running; if (s == null) return;
        s.buttons = down ? s.buttons | button : s.buttons & ~button; s.order(new byte[]{5, 0, (byte) s.buttons});
        s.main.removeCallbacks(s.holding); if (s.buttons != 0) s.main.postDelayed(s.holding, 500);
    }
    private final Runnable holding = new Runnable() { @Override public void run() { if (buttons == 0) return; order(new byte[]{5, 0, (byte) buttons}); main.postDelayed(this, 500); } };
    /** The whole text every time. Older versions of it that have not gone out yet are dropped. */
    static void type(String text, boolean done) {
        LinkService s = running; if (s == null || typeKind == 0) return;
        byte[] b = plain(text).getBytes(StandardCharsets.US_ASCII); int n = Math.min(b.length, typeMax);
        s.orders.removeIf(m -> m[0] == 6); s.orders.add(new byte[]{6, 0});
        for (int i = 0; i < n; i += 18) { int k = Math.min(18, n - i); byte[] m = new byte[2 + k]; m[0] = 6; m[1] = 1; System.arraycopy(b, i, m, 2, k); s.orders.add(m); }
        s.order(new byte[]{6, (byte) (done ? 3 : 2)});
    }
    /** The T-Embed can only show plain letters: accents go, everything else it does not know becomes nothing. */
    static String plain(String s) { return Normalizer.normalize(s.replace('\u2019', '\'').replace('\u2018', '\'').replace('\u201c', '"').replace('\u201d', '"').replace('\u2013', '-').replace('\u2014', '-').replace("\u2026", "...").replace("\u00df", "ss").replace('\u0142', 'l').replace('\u00f8', 'o'), Normalizer.Form.NFKD).replaceAll("[^ -~]", ""); }
    private void order(byte[] m) {
        if (state != State.CONNECTED) return;
        byte[] last = orders.peekLast();  // a quick turn becomes one message
        if (m[0] == 5 && last != null && last[0] == 5 && last[2] == m[2] && Math.abs(last[1] + m[1]) <= 20) last[1] += m[1]; else orders.add(m);
        if (!writing || SystemClock.elapsedRealtime() - wroteAt > 2000) drain();
    }

    /** Only the newest message of each kind waits, so a slow moment never builds up old data. */
    private void send(int kind, byte[] message) { if (state != State.CONNECTED) return; queue.put(kind, message); if (!writing || SystemClock.elapsedRealtime() - wroteAt > 2000) drain(); }
    @SuppressWarnings("deprecation") private void drain() {
        if (gatt == null || pipe == null) return; long now = SystemClock.elapsedRealtime();
        if (orders.isEmpty()) { byte[] offer = outbox.offer(now); if (offer != null) orders.add(offer); }
        if (!orders.isEmpty()) {
            writing = true; wroteAt = SystemClock.elapsedRealtime();
            if (put(orders.peek(), BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT)) orders.poll(); else { writing = false; main.removeCallbacks(retry); main.postDelayed(retry, 30); }
            return;
        }
        if (queue.isEmpty()) {
            byte[] piece = outbox.peek(now); if (piece == null) return; writing = true; wroteAt = now;
            if (put(piece, BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE)) outbox.sent(piece, now); else writing = false;  // busy: pump() tries again
            return;
        }
        Iterator<Map.Entry<Integer, byte[]>> first = queue.entrySet().iterator(); Map.Entry<Integer, byte[]> next = first.next();
        int kind = next.getKey(); byte[] m = next.getValue(); boolean ok;
        first.remove(); writing = true; wroteAt = SystemClock.elapsedRealtime();
        ok = put(m, BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE);
        if (!ok) { writing = false; queue.putIfAbsent(kind, m); }  // busy: goes out with the next message
    }
    private final Runnable retry = () -> { if (!writing) drain(); };
    @SuppressWarnings("deprecation") private boolean put(byte[] m, int how) {
        if (Build.VERSION.SDK_INT >= 33) return gatt.writeCharacteristic(pipe, m, how) == 0;
        pipe.setWriteType(how); pipe.setValue(m); return gatt.writeCharacteristic(pipe);
    }
}
