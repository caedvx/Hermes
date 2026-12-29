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
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;

/** Reminders of planned workouts. They are kept on disk too, since a restart of the phone drops every alarm. */
public class PlanAlarm extends BroadcastReceiver {
    private static final String CHANNEL = "plans";
    private static final String TAG = "plan";
    private static final String NUMBER = "number";
    private static final String AT = "at:";
    private static final String TITLE = "title:";
    private static final String TEXT = "text:";
    /** How late a reminder still helps when the phone was off at its time. */
    private static final long LATE_MS = 60 * 60 * 1000L;
    /** Only an alarm clock comes on time on OxygenOS, but it shows on the lock screen, so it is set this late. The
     *  alarm before it can be up to an hour late. */
    private static final long CLOCK_MS = 90 * 60 * 1000L;

    public static void set(Context context, int number, long atMs, String title, String text) {
        context.getSystemService(AlarmManager.class).cancel(due(context, number));
        context.getSystemService(NotificationManager.class).cancel(TAG, number);
        if (atMs <= System.currentTimeMillis()) {
            forget(context, number);
            return;
        }
        stored(context).edit().putLong(AT + number, atMs).putString(TITLE + number, title)
            .putString(TEXT + number, text).apply();
        if (Build.VERSION.SDK_INT >= 33 && context instanceof Activity activity
            && activity.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
            activity.requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 0);
        schedule(context, number, atMs);
    }

    @Override public void onReceive(Context context, Intent intent) {
        if (intent.getAction() != null) {
            restore(context);
            return;
        }
        int number = intent.getIntExtra(NUMBER, 0);
        SharedPreferences plans = stored(context);
        if (!plans.contains(AT + number)) return;
        long atMs = plans.getLong(AT + number, 0);
        if (atMs > System.currentTimeMillis()) {
            schedule(context, number, atMs);
            return;
        }
        NotificationManager manager = context.getSystemService(NotificationManager.class);
        manager.createNotificationChannel(
            new NotificationChannel(CHANNEL, "Plans", NotificationManager.IMPORTANCE_DEFAULT));
        String text = plans.getString(TEXT + number, "");
        manager.notify(TAG, number, new Notification.Builder(context, CHANNEL)
            .setSmallIcon(context.getResources().getIdentifier("ic_notification", "drawable", context.getPackageName()))
            .setContentTitle(plans.getString(TITLE + number, ""))
            .setContentText(text)
            .setStyle(new Notification.BigTextStyle().bigText(text))
            .setCategory(Notification.CATEGORY_REMINDER)
            .setContentIntent(opened(context))
            .setAutoCancel(true)
            .build());
        forget(context, number);
    }

    private static void restore(Context context) {
        long now = System.currentTimeMillis();
        for (String key : stored(context).getAll().keySet()) {
            if (!key.startsWith(AT)) continue;
            int number = Integer.parseInt(key.substring(AT.length()));
            long atMs = stored(context).getLong(key, 0);
            if (atMs < now - LATE_MS) forget(context, number);
            else schedule(context, number, atMs);
        }
    }

    private static void schedule(Context context, int number, long atMs) {
        AlarmManager alarms = context.getSystemService(AlarmManager.class);
        long clockMs = atMs - CLOCK_MS;
        if (Build.VERSION.SDK_INT >= 31 && !alarms.canScheduleExactAlarms())
            alarms.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, atMs, due(context, number));
        else if (clockMs > System.currentTimeMillis())
            alarms.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, clockMs, due(context, number));
        else
            alarms.setAlarmClock(new AlarmManager.AlarmClockInfo(atMs, opened(context)), due(context, number));
    }

    private static PendingIntent opened(Context context) {
        return PendingIntent.getActivity(context, 0,
            context.getPackageManager().getLaunchIntentForPackage(context.getPackageName()), PendingIntent.FLAG_IMMUTABLE);
    }

    private static PendingIntent due(Context context, int number) {
        return PendingIntent.getBroadcast(context, number, new Intent(context, PlanAlarm.class).putExtra(NUMBER, number),
            PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
    }

    private static SharedPreferences stored(Context context) {
        return context.getSharedPreferences("plans", Context.MODE_PRIVATE);
    }

    private static void forget(Context context, int number) {
        stored(context).edit().remove(AT + number).remove(TITLE + number).remove(TEXT + number).apply();
    }
}
