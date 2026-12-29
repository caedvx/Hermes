// SPDX-License-Identifier: AGPL-3.0-or-later
package com.caedvx.hermes;

import android.app.Activity;
import android.content.Context;
import android.view.HapticFeedbackConstants;

public class Haptics {
    /** Through the view, so the phone's own setting for touch feedback counts. */
    public static void tick(Context context) {
        if (context instanceof Activity activity)
            activity.runOnUiThread(() -> activity.getWindow().getDecorView()
                .performHapticFeedback(HapticFeedbackConstants.CONTEXT_CLICK));
    }
}
