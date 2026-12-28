// SPDX-License-Identifier: AGPL-3.0-or-later
package com.caedvx.hermes;

import android.Manifest;
import android.app.Activity;
import android.app.AlarmManager;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.media.AudioAttributes;
import android.net.Uri;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.PowerManager;
import android.os.VibrationAttributes;
import android.os.VibrationEffect;
import android.os.Vibrator;

/** Buzzes, rings and lights the screen up when the rest between two sets is over, also while the app sleeps. */
public class RestAlarm extends BroadcastReceiver {
    private static final String CHANNEL = "rest_over";
    /** A channel keeps its sound for good, so the silent one from before is replaced. */
    private static final String OLD_CHANNEL = "rest";
    private static final int NOTIFICATION = 2;
    private static final long[] BUZZ = {0, 700, 150, 700, 150, 1200};
    private static final int[] STRENGTH = {0, 255, 0, 255, 0, 255};
    private static final long AWAKE_MS = 6000;
    private static final long BUZZ_MS = 3200;

    public static void set(Context context, long endMs) {
        AlarmManager alarms = context.getSystemService(AlarmManager.class);
        PendingIntent over = PendingIntent.getBroadcast(context, 0, new Intent(context, RestAlarm.class),
            PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        alarms.cancel(over);
        context.getSystemService(NotificationManager.class).cancel(NOTIFICATION);
        context.getSystemService(Vibrator.class).cancel();
        if (endMs <= 0) return;
        if (Build.VERSION.SDK_INT >= 33 && context instanceof Activity activity)
            activity.requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 0);
        if (Build.VERSION.SDK_INT < 31 || alarms.canScheduleExactAlarms())
            alarms.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, endMs, over);
        else
            alarms.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, endMs, over);
    }

    @Override public void onReceive(Context context, Intent intent) {
        PendingResult running = goAsync();
        // Bright, and switched on: a silent phone on the floor has to be seen.
        context.getSystemService(PowerManager.class)
            .newWakeLock(PowerManager.SCREEN_BRIGHT_WAKE_LOCK | PowerManager.ACQUIRE_CAUSES_WAKEUP, "hermes:rest")
            .acquire(AWAKE_MS);
        NotificationManager manager = context.getSystemService(NotificationManager.class);
        NotificationChannel channel =
            new NotificationChannel(CHANNEL, "Rest over", NotificationManager.IMPORTANCE_HIGH);
        // An alarm by kind, so it follows the alarm volume and Do Not Disturb lets it through.
        AudioAttributes alarm = new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM)
            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build();
        channel.setSound(Uri.parse("android.resource://" + context.getPackageName() + "/raw/rest_over"), alarm);
        // The channel's own buzz has no strength to set, so the phone is buzzed below.
        channel.enableVibration(false);
        manager.deleteNotificationChannel(OLD_CHANNEL);
        manager.createNotificationChannel(channel);
        Intent open = context.getPackageManager().getLaunchIntentForPackage(context.getPackageName());
        manager.notify(NOTIFICATION, new Notification.Builder(context, CHANNEL)
            .setSmallIcon(context.getResources().getIdentifier("ic_notification", "drawable", context.getPackageName()))
            .setContentTitle("Rest over")
            .setContentText("Next set")
            .setCategory(Notification.CATEGORY_ALARM)
            .setContentIntent(PendingIntent.getActivity(context, 0, open, PendingIntent.FLAG_IMMUTABLE))
            .setAutoCancel(true)
            .setTimeoutAfter(60_000)
            .build());
        Vibrator vibrator = context.getSystemService(Vibrator.class);
        VibrationEffect buzz = VibrationEffect.createWaveform(BUZZ, STRENGTH, -1);
        if (Build.VERSION.SDK_INT >= 33)
            vibrator.vibrate(buzz, VibrationAttributes.createForUsage(VibrationAttributes.USAGE_ALARM));
        else
            vibrator.vibrate(buzz, alarm);
        // The buzz ends with the process, which may go once this returns.
        new Handler(Looper.getMainLooper()).postDelayed(running::finish, BUZZ_MS);
    }
}
