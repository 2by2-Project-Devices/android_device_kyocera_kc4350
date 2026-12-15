/*
 * SPDX-FileCopyrightText: The 2by2 Project
 * SPDX-License-Identifier: Apache-2.0
 */

package jp.project2by2.kcparts.led;

import android.content.Context;
import android.util.AttributeSet;

import androidx.preference.ListPreference;

/** Colour list whose dialog previews the selection on the LED (see LedColorDialogFragment). */
public class LedColorPreference extends ListPreference {
    public LedColorPreference(Context context, AttributeSet attrs) {
        super(context, attrs);
    }
}
