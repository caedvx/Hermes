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
import android.os.Build;

/** Buzzes when the rest between two sets is over, also while the app sleeps. */
public class RestAlarm extends BroadcastReceiver {
    private static final String CHANNEL = "rest";
    private static final int NOTIFICATION = 2;
    private static final long[] BUZZ = {0, 400, 200, 400};

    public static void set(Context context, long endMs) {
        AlarmManager alarms = context.getSystemService(AlarmManager.class);
        PendingIntent over = PendingIntent.getBroadcast(context, 0, new Intent(context, RestAlarm.class),
            PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        alarms.cancel(over);
        context.getSystemService(NotificationManager.class).cancel(NOTIFICATION);
        if (endMs <= 0) return;
        if (Build.VERSION.SDK_INT >= 33 && context instanceof Activity activity)
            activity.requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 0);
        if (Build.VERSION.SDK_INT < 31 || alarms.canScheduleExactAlarms())
            alarms.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, endMs, over);
        else
            alarms.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, endMs, over);
    }

    @Override public void onReceive(Context context, Intent intent) {
        NotificationManager manager = context.getSystemService(NotificationManager.class);
        NotificationChannel channel =
            new NotificationChannel(CHANNEL, "Rest over", NotificationManager.IMPORTANCE_HIGH);
        // Silent, and an alarm by kind, so Do Not Disturb lets the buzz through.
        channel.setSound(null, new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM).build());
        channel.setVibrationPattern(BUZZ);
        channel.enableVibration(true);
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
    }
}
