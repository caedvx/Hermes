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
import java.util.ArrayList;
import java.util.List;
import java.util.regex.Pattern;

/** Copies the gym log out to the Download folder and back in from a file the user picks. */
public class BackupFile {
    private static final String FOLDER = "Download/Hermes/";

    public static boolean save(Context context, String path, String name) {
        if (Build.VERSION.SDK_INT < 29) return false;
        ContentResolver files = context.getContentResolver();
        Uri folder = MediaStore.Downloads.EXTERNAL_CONTENT_URI;
        Uri fresh = null;
        try {
            ContentValues entry = new ContentValues();
            entry.put(MediaStore.Downloads.DISPLAY_NAME, name);
            entry.put(MediaStore.Downloads.MIME_TYPE, "application/octet-stream");
            entry.put(MediaStore.Downloads.RELATIVE_PATH, FOLDER);
            entry.put(MediaStore.Downloads.IS_PENDING, 1);
            fresh = files.insert(folder, entry);
            if (fresh == null) return false;
            try (InputStream in = new FileInputStream(path); OutputStream out = files.openOutputStream(fresh, "w")) {
                pour(in, out);
            }
            ContentValues whole = new ContentValues();
            whole.put(MediaStore.Downloads.IS_PENDING, 0);
            if (files.update(fresh, whole, null, null) != 1) throw new IOException("not kept");
        } catch (IOException | RuntimeException refused) {
            drop(files, fresh);
            return false;
        }
        // The one before goes only now that the new one is whole.
        try {
            List<Uri> old = earlier(context, name);
            if (!old.contains(fresh)) return true;
            for (Uri each : old) if (!each.equals(fresh)) drop(files, each);
            if (old.size() > 1) {
                ContentValues named = new ContentValues();
                named.put(MediaStore.Downloads.DISPLAY_NAME, name);
                files.update(fresh, named, null, null);
            }
        } catch (RuntimeException kept) {
            // It is saved, under a name with a number.
        }
        return true;
    }

    /**
     * Files of that name this installation made, also those Android gave a number: "hermes-gym (1).db". Another
     * installation's are not listed, so its backup is never touched.
     */
    private static List<Uri> earlier(Context context, String name) {
        int dot = name.lastIndexOf('.');
        Pattern same = Pattern.compile(Pattern.quote(name.substring(0, dot)) + "( \\(\\d+\\))?" + Pattern.quote(name.substring(dot)));
        List<Uri> all = new ArrayList<>();
        Uri folder = MediaStore.Downloads.EXTERNAL_CONTENT_URI;
        try (Cursor found = context.getContentResolver().query(folder,
                new String[] {MediaStore.Downloads._ID, MediaStore.Downloads.DISPLAY_NAME},
                MediaStore.Downloads.RELATIVE_PATH + "=? AND " + MediaStore.Downloads.OWNER_PACKAGE_NAME + "=?",
                new String[] {FOLDER, context.getPackageName()}, null)) {
            while (found != null && found.moveToNext())
                if (same.matcher(found.getString(1)).matches()) all.add(ContentUris.withAppendedId(folder, found.getLong(0)));
        }
        return all;
    }

    private static void drop(ContentResolver files, Uri file) {
        if (file == null) return;
        try {
            files.delete(file, null, null);
        } catch (RuntimeException refused) {
            // One too many is better than none.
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

    static void pour(InputStream in, OutputStream out) throws IOException {
        byte[] part = new byte[65536];
        for (int size = in.read(part); size > 0; size = in.read(part)) out.write(part, 0, size);
    }
}
