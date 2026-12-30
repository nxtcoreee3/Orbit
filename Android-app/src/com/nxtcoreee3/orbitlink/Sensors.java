package com.nxtcoreee3.orbitlink;

import android.content.Context;
import android.content.SharedPreferences;
import android.hardware.GeomagneticField;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.os.BatteryManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import java.time.LocalDate;
import java.util.TimeZone;

/** Reads the phone's sensors and hands ready-made messages to the link. Everything runs on the main thread. */
final class Sensors implements SensorEventListener, LocationListener {
    interface Out { void send(int kind, byte[] message); }

    Location location;
    double heading = -1, climbed, pressure;
    long steps;
    private final Context context;
    private final Out out;
    private final SensorManager sensors;
    private final LocationManager places;
    private final SharedPreferences store;
    private final Handler clock = new Handler(Looper.getMainLooper());
    private final double[] gyro = new double[3];
    private final float[] turn = {1, 0, 0, 0}, north = new float[4];
    private boolean running, shareLocation, shareMotion;
    private int wants;
    private float firstPressure;
    private long lastMotion;

    Sensors(Context context, SharedPreferences store, Out out) {
        this.context = context; this.store = store; this.out = out;
        sensors = context.getSystemService(SensorManager.class);
        places = context.getSystemService(LocationManager.class);
    }

    void start(boolean shareLocation, boolean shareMotion, int wants) {
        stop();
        running = true; this.shareLocation = shareLocation; this.shareMotion = shareMotion; this.wants = wants;
        if (shareLocation) { listen(Sensor.TYPE_ROTATION_VECTOR, 100000); locate(); }
        if (shareMotion) { listen(Sensor.TYPE_PRESSURE, 200000); listen(Sensor.TYPE_STEP_COUNTER, 1000000); }
        fast();
        tick.run();
    }

    void stop() {
        running = false; clock.removeCallbacks(tick);
        sensors.unregisterListener(this); places.removeUpdates(this);
        location = null; heading = -1; climbed = pressure = 0; steps = 0; firstPressure = 0;
    }

    /** Orbit asks for a precise position (1) and fast motion (2) only while a program needs them. */
    void want(int now) {
        int changed = wants ^ now; wants = now;
        if (!running) return;
        if ((changed & 1) != 0 && shareLocation) locate();
        if ((changed & 2) != 0) fast();
    }

    private boolean listen(int type, int micros) {
        Sensor s = sensors.getDefaultSensor(type);
        try { return s != null && sensors.registerListener(this, s, micros); } catch (SecurityException e) { return false; }
    }
    private void drop(int type) { Sensor s = sensors.getDefaultSensor(type); if (s != null) sensors.unregisterListener(this, s); }

    private void fast() {
        drop(Sensor.TYPE_ACCELEROMETER); drop(Sensor.TYPE_GYROSCOPE); drop(Sensor.TYPE_GAME_ROTATION_VECTOR);
        if (!shareMotion || (wants & 2) == 0) return;
        listen(Sensor.TYPE_GYROSCOPE, 30000); listen(Sensor.TYPE_GAME_ROTATION_VECTOR, 30000); listen(Sensor.TYPE_ACCELEROMETER, 30000);
    }

    private void locate() {
        places.removeUpdates(this);
        boolean precise = (wants & 1) != 0;
        String[] order = precise ? new String[]{LocationManager.GPS_PROVIDER, "fused", LocationManager.NETWORK_PROVIDER}
                : new String[]{"fused", LocationManager.NETWORK_PROVIDER, LocationManager.GPS_PROVIDER};
        for (String p : order) {
            if (!places.getAllProviders().contains(p)) continue;
            try { places.requestLocationUpdates(p, precise ? 1000 : 5000, 0, this, Looper.getMainLooper()); return; } catch (SecurityException | IllegalArgumentException ignored) { }
        }
    }

    private final Runnable tick = new Runnable() {
        @Override public void run() {
            int level = context.getSystemService(BatteryManager.class).getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY);
            long now = System.currentTimeMillis();
            out.send(3, Packets.info(level < 0 || level > 100 ? -1 : level, pressure, climbed, heading, steps, TimeZone.getDefault().getOffset(now) / 60000, now / 1000));
            if (location != null && SystemClock.elapsedRealtimeNanos() - location.getElapsedRealtimeNanos() < 30_000_000_000L) sendLocation();
            clock.postDelayed(this, 1000);
        }
    };
    private void sendLocation() {
        Location l = location;
        double height = Build.VERSION.SDK_INT >= 34 && l.hasMslAltitude() ? l.getMslAltitudeMeters() : l.getAltitude();
        out.send(1, Packets.gps(l.getLatitude(), l.getLongitude(), height, l.hasAccuracy() ? l.getAccuracy() : -1, l.hasSpeed() ? l.getSpeed() : -1, l.hasBearing() ? l.getBearing() : -1));
    }

    @Override public void onLocationChanged(Location l) { location = l; sendLocation(); }
    @Override public void onProviderEnabled(String p) { if (running && shareLocation) locate(); }
    @Override public void onProviderDisabled(String p) { }
    @Override public void onStatusChanged(String p, int status, Bundle extras) { }  // Android 9 and older call this
    @Override public void onAccuracyChanged(Sensor s, int accuracy) { }

    @Override public void onSensorChanged(SensorEvent e) {
        switch (e.sensor.getType()) {
            case Sensor.TYPE_ROTATION_VECTOR:
                SensorManager.getQuaternionFromVector(north, e.values);
                double h = Packets.heading(north);
                if (location != null) h += new GeomagneticField((float) location.getLatitude(), (float) location.getLongitude(), (float) location.getAltitude(), System.currentTimeMillis()).getDeclination();
                heading = (h + 360) % 360;
                break;
            case Sensor.TYPE_GAME_ROTATION_VECTOR: SensorManager.getQuaternionFromVector(turn, e.values); break;
            case Sensor.TYPE_GYROSCOPE: for (int i = 0; i < 3; i++) gyro[i] = Math.toDegrees(e.values[i]); break;
            case Sensor.TYPE_ACCELEROMETER:
                long now = SystemClock.elapsedRealtime();
                if (now - lastMotion < 28) return;
                lastMotion = now;
                double[] a = new double[3];
                for (int i = 0; i < 3; i++) a[i] = -e.values[i] / SensorManager.GRAVITY_EARTH;  // Android reports the push back, Orbit wants the pull
                out.send(2, Packets.motion(a, gyro, turn));
                break;
            case Sensor.TYPE_PRESSURE:
                if (firstPressure == 0) { firstPressure = e.values[0]; pressure = firstPressure; }
                pressure += (e.values[0] - pressure) * .2;
                climbed = SensorManager.getAltitude(firstPressure, (float) pressure);
                break;
            case Sensor.TYPE_STEP_COUNTER: steps = today((long) e.values[0]); break;
            default:
        }
    }

    /** The phone counts since it was switched on. This keeps the part that belongs to today, starting from today's first connection. */
    long today(long counter) {
        long day = LocalDate.now().toEpochDay(), base = store.getLong("stepBase", 0), last = store.getLong("stepLast", 0);
        if (store.getLong("stepDay", -1) != day) base = counter;
        else if (counter < last) base -= last;  // the phone was restarted and counts from 0 again
        store.edit().putLong("stepDay", day).putLong("stepBase", base).putLong("stepLast", counter).apply();
        return counter - base;
    }
}
