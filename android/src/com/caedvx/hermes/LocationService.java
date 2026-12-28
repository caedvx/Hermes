// SPDX-License-Identifier: AGPL-3.0-or-later
package com.caedvx.hermes;

import android.Manifest;
import android.app.Activity;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.location.Location;
import android.location.LocationListener;
import android.location.LocationManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.provider.Settings;

/** Keeps the phone awake and listening for location while a run is recorded, also with the screen off. It only
 *  relays to C++ (services/src/hermes/android/android_source.cpp). */
public class LocationService extends Service implements LocationListener {
    static native void nativeFix(long timeMs, double lat, double lon, double accuracy, boolean hasAltitude,
                                 double altitude, boolean hasSpeed, double speed);
    static native void nativeProvider(boolean on);

    private static final String CHANNEL = "recording";
    private static final int NOTIFICATION = 1;
    private static final long INTERVAL_MS = 1000;

    private static LocationService live;
    private static boolean wanted;
    private static String text = "";

    private PowerManager.WakeLock wake;

    /** The app must be on screen and hold the location permission. */
    public static synchronized void start(Context context) {
        wanted = true;
        text = "Waiting for GPS";
        if (Build.VERSION.SDK_INT >= 33 && context instanceof Activity activity)
            activity.requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 0);
        context.startForegroundService(new Intent(context, LocationService.class));
    }

    /** A service stopped before it has shown its notification crashes the app, so an early stop waits for that. */
    public static synchronized void stop() {
        wanted = false;
        if (live != null) live.stopSelf();
    }

    public static synchronized void show(String progress) {
        text = progress;
        if (live != null) live.getSystemService(NotificationManager.class).notify(NOTIFICATION, live.notification());
    }

    public static void openSettings(Context context) {
        context.startActivity(new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
            Uri.fromParts("package", context.getPackageName(), null)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    }

    @Override public int onStartCommand(Intent intent, int flags, int id) {
        synchronized (LocationService.class) {
            NotificationChannel channel =
                new NotificationChannel(CHANNEL, "Recording", NotificationManager.IMPORTANCE_LOW);
            channel.setShowBadge(false);
            getSystemService(NotificationManager.class).createNotificationChannel(channel);
            if (Build.VERSION.SDK_INT >= 29)
                startForeground(NOTIFICATION, notification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION);
            else
                startForeground(NOTIFICATION, notification());
            if (!wanted) {
                stopSelf();
                return START_NOT_STICKY;
            }
            if (live != null) return START_NOT_STICKY;
            live = this;
        }
        wake = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "hermes:recording");
        wake.acquire();
        LocationManager location = getSystemService(LocationManager.class);
        nativeProvider(location.isProviderEnabled(LocationManager.GPS_PROVIDER));
        try {
            location.requestLocationUpdates(LocationManager.GPS_PROVIDER, INTERVAL_MS, 0, this, Looper.getMainLooper());
        } catch (SecurityException | IllegalArgumentException refused) {
            nativeProvider(false);
        }
        return START_NOT_STICKY;
    }

    @Override public void onDestroy() {
        getSystemService(LocationManager.class).removeUpdates(this);
        if (wake != null && wake.isHeld()) wake.release();
        synchronized (LocationService.class) {
            if (live == this) live = null;
        }
        super.onDestroy();
    }

    @Override public IBinder onBind(Intent intent) { return null; }

    @Override public void onLocationChanged(Location at) {
        nativeFix(at.getTime(), at.getLatitude(), at.getLongitude(), at.getAccuracy(), at.hasAltitude(),
            at.getAltitude(), at.hasSpeed(), at.getSpeed());
    }

    @Override public void onProviderEnabled(String provider) { nativeProvider(true); }
    @Override public void onProviderDisabled(String provider) { nativeProvider(false); }
    // Android 9 still calls it.
    @Override public void onStatusChanged(String provider, int status, Bundle extras) {}

    private Notification notification() {
        Intent open = getPackageManager().getLaunchIntentForPackage(getPackageName());
        return new Notification.Builder(this, CHANNEL)
            .setSmallIcon(getResources().getIdentifier("ic_notification", "drawable", getPackageName()))
            .setContentTitle("Recording")
            .setContentText(text)
            .setContentIntent(PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_IMMUTABLE))
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .build();
    }
}
