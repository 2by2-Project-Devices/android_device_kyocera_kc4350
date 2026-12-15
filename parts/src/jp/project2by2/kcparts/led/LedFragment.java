/*
 * SPDX-FileCopyrightText: The 2by2 Project
 * SPDX-License-Identifier: Apache-2.0
 */

package jp.project2by2.kcparts.led;

import android.os.Bundle;

import androidx.preference.Preference;
import androidx.preference.PreferenceFragmentCompat;

import jp.project2by2.kcparts.R;

public class LedFragment extends PreferenceFragmentCompat
        implements Preference.OnPreferenceChangeListener {

    @Override
    public void onCreatePreferences(Bundle savedInstanceState, String rootKey) {
        setPreferencesFromResource(R.xml.led_settings, rootKey);
        findPreference(LedController.KEY_ENABLED).setOnPreferenceChangeListener(this);
        findPreference(LedController.KEY_COLOR).setOnPreferenceChangeListener(this);
    }

    @Override
    @SuppressWarnings("deprecation")
    public void onDisplayPreferenceDialog(Preference preference) {
        if (preference instanceof LedColorPreference) {
            LedColorDialogFragment f = LedColorDialogFragment.newInstance(preference.getKey());
            f.setTargetFragment(this, 0);
            f.show(getParentFragmentManager(), LedColorDialogFragment.TAG);
            return;
        }
        super.onDisplayPreferenceDialog(preference);
    }

    @Override
    public boolean onPreferenceChange(Preference preference, Object newValue) {
        // Apply after the new value has been persisted.
        getListView().post(() -> LedController.get(requireContext()).applySettings());
        return true;
    }
}
