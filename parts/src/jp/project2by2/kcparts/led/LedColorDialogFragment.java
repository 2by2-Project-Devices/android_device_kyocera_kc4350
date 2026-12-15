/*
 * SPDX-FileCopyrightText: The 2by2 Project
 * SPDX-License-Identifier: Apache-2.0
 */

package jp.project2by2.kcparts.led;

import android.os.Bundle;

import androidx.appcompat.app.AlertDialog;
import androidx.preference.ListPreference;
import androidx.preference.PreferenceDialogFragmentCompat;

/**
 * Like the ringtone picker: tapping a colour previews it on the LED,
 * OK keeps it, Cancel goes back to the previous one.
 */
public class LedColorDialogFragment extends PreferenceDialogFragmentCompat {
    public static final String TAG = "LedColorDialog";
    private static final String STATE_INDEX = "index";
    private static final String STATE_PREVIEWING = "previewing";

    private CharSequence[] mEntries;
    private CharSequence[] mValues;
    private int mIndex;
    private boolean mPreviewing;

    public static LedColorDialogFragment newInstance(String key) {
        LedColorDialogFragment f = new LedColorDialogFragment();
        Bundle args = new Bundle(1);
        args.putString(ARG_KEY, key);
        f.setArguments(args);
        return f;
    }

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        ListPreference pref = (ListPreference) getPreference();
        mEntries = pref.getEntries();
        mValues = pref.getEntryValues();
        if (savedInstanceState != null) {
            mIndex = savedInstanceState.getInt(STATE_INDEX);
            mPreviewing = savedInstanceState.getBoolean(STATE_PREVIEWING);
        } else {
            mIndex = pref.findIndexOfValue(pref.getValue());
        }
    }

    @Override
    public void onSaveInstanceState(Bundle outState) {
        super.onSaveInstanceState(outState);
        outState.putInt(STATE_INDEX, mIndex);
        outState.putBoolean(STATE_PREVIEWING, mPreviewing);
    }

    @Override
    protected void onPrepareDialogBuilder(AlertDialog.Builder builder) {
        super.onPrepareDialogBuilder(builder);
        builder.setSingleChoiceItems(mEntries, mIndex, (dialog, which) -> {
            mIndex = which;
            mPreviewing = true;
            showPreview();
        });
    }

    @Override
    public void onResume() {
        super.onResume();
        if (mPreviewing) showPreview();
    }

    @Override
    public void onPause() {
        // Do not keep the LED going while the dialog is not visible.
        LedController.get(requireContext()).preview(null);
        super.onPause();
    }

    private void showPreview() {
        if (mIndex >= 0) {
            LedController.get(requireContext()).preview(mValues[mIndex].toString());
        }
    }

    @Override
    public void onDialogClosed(boolean positiveResult) {
        LedController.get(requireContext()).preview(null);
        if (positiveResult && mIndex >= 0) {
            ListPreference pref = (ListPreference) getPreference();
            String value = mValues[mIndex].toString();
            if (pref.callChangeListener(value)) {
                pref.setValue(value);
            }
        }
    }
}
