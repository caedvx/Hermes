// SPDX-License-Identifier: AGPL-3.0-or-later
package com.caedvx.hermes;

import android.content.ClipData;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;

/** Any number of files the user picks at once, copied into a folder of the app. */
public class PickedFiles {
    /** At most three bytes a character, within the 255 a file name may have. */
    private static final int LONGEST_NAME = 80;

    public static Intent picker() {
        return new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
            .putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true)
            .putExtra(DocumentsContract.EXTRA_INITIAL_URI, DocumentsContract.buildDocumentUri(
                "com.android.externalstorage.documents", "primary:Download"));
    }

    /** The paths of the copies, one on each line; a file that cannot be read is left out. */
    public static String copy(Context context, Intent picked, String folder) {
        List<Uri> from = new ArrayList<>();
        ClipData many = picked.getClipData();
        if (many != null) {
            for (int i = 0; i < many.getItemCount(); ++i)
                if (many.getItemAt(i).getUri() != null) from.add(many.getItemAt(i).getUri());
        } else if (picked.getData() != null) {
            from.add(picked.getData());
        }
        new File(folder).mkdirs();
        ContentResolver files = context.getContentResolver();
        List<String> copies = new ArrayList<>();
        for (Uri each : from) {
            File to = null;
            try {
                to = unused(folder, safe(name(files, each)));
                try (InputStream in = files.openInputStream(each); OutputStream out = new FileOutputStream(to)) {
                    if (in == null) throw new IOException("nothing to read");
                    BackupFile.pour(in, out);
                }
                copies.add(to.getPath());
            } catch (IOException | RuntimeException refused) {
                if (to != null) to.delete();
            }
        }
        return String.join("\n", copies);
    }

    private static String name(ContentResolver files, Uri file) {
        try (Cursor found = files.query(file, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (found != null && found.moveToFirst() && found.getString(0) != null) return found.getString(0);
        } catch (RuntimeException refused) {
            // Some providers give the file but not its name.
        }
        return file.getLastPathSegment() == null ? "" : file.getLastPathSegment();
    }

    private static String safe(String name) {
        String safe = name.replaceAll("[\\\\/:*?\"<>|\\p{Cntrl}]", "_");
        // The end says what kind of file it is.
        if (safe.length() > LONGEST_NAME) safe = safe.substring(safe.length() - LONGEST_NAME);
        if (!safe.isEmpty() && Character.isLowSurrogate(safe.charAt(0))) safe = safe.substring(1);
        safe = safe.replaceAll("^[.\\s]+", "");
        return safe.isEmpty() ? "file" : safe;
    }

    private static File unused(String folder, String name) throws IOException {
        File file = new File(folder, name);
        for (int copy = 2; !file.createNewFile(); ++copy) file = new File(folder, copy + "-" + name);
        return file;
    }
}
