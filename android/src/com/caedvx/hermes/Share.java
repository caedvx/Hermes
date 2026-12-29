// SPDX-License-Identifier: AGPL-3.0-or-later
package com.caedvx.hermes;

import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;

import androidx.core.content.FileProvider;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/** The phone's sheet for sending something to another app. */
public class Share {
    private static final long KEEP_MS = 24 * 60 * 60 * 1000L;

    public static void text(Context context, String text) {
        send(context, new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, text));
    }

    /** Only a copy in a folder of its own can be handed out, never the app's data beside the original. */
    public static void file(Context context, String path, String mimeType) {
        File shared = new File(context.getCacheDir(), "shared");
        long now = System.currentTimeMillis();
        clean(shared, now - KEEP_MS);
        File from = new File(path);
        File to = new File(new File(shared, Long.toString(now)), from.getName());
        to.getParentFile().mkdirs();
        try (InputStream in = new FileInputStream(from); OutputStream out = new FileOutputStream(to)) {
            BackupFile.pour(in, out);
        } catch (IOException refused) {
            return;
        }
        Uri uri = FileProvider.getUriForFile(context, context.getPackageName() + ".shared", to);
        Intent intent = new Intent(Intent.ACTION_SEND).setType(mimeType).putExtra(Intent.EXTRA_STREAM, uri)
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        intent.setClipData(ClipData.newRawUri(from.getName(), uri));
        send(context, intent);
    }

    private static void send(Context context, Intent intent) {
        try {
            context.startActivity(Intent.createChooser(intent, null).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        } catch (RuntimeException refused) {
            // Too long a text for the system to pass on.
        }
    }

    /** The other app may still be reading a file sent a moment ago. */
    private static void clean(File shared, long before) {
        File[] folders = shared.listFiles();
        if (folders == null) return;
        for (File folder : folders) {
            if (folder.lastModified() >= before) continue;
            File[] files = folder.listFiles();
            if (files != null) for (File file : files) file.delete();
            folder.delete();
        }
    }
}
