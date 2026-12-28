// SPDX-License-Identifier: AGPL-3.0-or-later
package com.caedvx.hermes;

import android.content.ContentResolver;
import android.content.ContentUris;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.provider.DocumentsContract;
import android.provider.MediaStore;

import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/** Copies the gym log out to the Download folder and back in from a file the user picks. */
public class BackupFile {
    private static final String FOLDER = "Download/Hermes/";

    public static boolean save(Context context, String path, String name) {
        if (Build.VERSION.SDK_INT < 29) return false;
        ContentResolver files = context.getContentResolver();
        Uri folder = MediaStore.Downloads.EXTERNAL_CONTENT_URI;
        try {
            Uri target = null;
            // Only files this installation made are listed, so another one's backup is never overwritten.
            try (Cursor found = files.query(folder, new String[] {MediaStore.Downloads._ID},
                    MediaStore.Downloads.RELATIVE_PATH + "=? AND " + MediaStore.Downloads.OWNER_PACKAGE_NAME + "=?",
                    new String[] {FOLDER, context.getPackageName()}, null)) {
                if (found != null && found.moveToFirst()) target = ContentUris.withAppendedId(folder, found.getLong(0));
            }
            if (target == null) {
                ContentValues entry = new ContentValues();
                entry.put(MediaStore.Downloads.DISPLAY_NAME, name);
                entry.put(MediaStore.Downloads.MIME_TYPE, "application/octet-stream");
                entry.put(MediaStore.Downloads.RELATIVE_PATH, FOLDER);
                target = files.insert(folder, entry);
            }
            if (target == null) return false;
            try (InputStream in = new FileInputStream(path); OutputStream out = files.openOutputStream(target, "wt")) {
                pour(in, out);
            }
            return true;
        } catch (IOException | RuntimeException refused) {
            return false;
        }
    }

    public static Intent picker() {
        return new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
            .putExtra(DocumentsContract.EXTRA_INITIAL_URI, DocumentsContract.buildDocumentUri(
                "com.android.externalstorage.documents", "primary:Download/Hermes"));
    }

    public static boolean copy(Context context, Intent picked, String path) {
        try (InputStream in = context.getContentResolver().openInputStream(picked.getData());
             OutputStream out = new FileOutputStream(path)) {
            pour(in, out);
            return true;
        } catch (IOException | RuntimeException refused) {
            return false;
        }
    }

    private static void pour(InputStream in, OutputStream out) throws IOException {
        byte[] part = new byte[65536];
        for (int size = in.read(part); size > 0; size = in.read(part)) out.write(part, 0, size);
    }
}
