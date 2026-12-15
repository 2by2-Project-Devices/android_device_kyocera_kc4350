/*
 * SPDX-FileCopyrightText: The 2by2 Project
 * SPDX-License-Identifier: Apache-2.0
 */

package jp.project2by2.kcparts.led;

import android.app.NotificationManager;
import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.os.BatteryManager;
import android.os.SystemProperties;
import android.telephony.TelephonyManager;
import android.util.Log;

import androidx.preference.PreferenceManager;

/**
 * Decides what the LEDs should show and hands it to the vendor daemon (kcled)
 * through kcparts.led.* properties. The daemon does the timing.
 */
public final class LedController {
    private static final String TAG = "KcPartsLed";

    public static final String KEY_ENABLED = "led_enabled";
    public static final String KEY_COLOR = "led_color";
    private static final String DEFAULT_COLOR = "ffffff";

    private static final String PROP = "kcparts.led.";

    // Battery lamp thresholds (%)
    private static final int BATTERY_LOW = 20;
    private static final int BATTERY_MEDIUM = 50;
    private static final int BATTERY_HIGH = 80;

    private static LedController sInstance;

    private final Context mContext;
    private boolean mStarted;
    private boolean mRinging;
    private boolean mMissedCall;
    private boolean mMail;
    private int mNotifySeq;

    public static synchronized LedController get(Context context) {
        if (sInstance == null) {
            sInstance = new LedController(context.getApplicationContext());
        }
        return sInstance;
    }

    private LedController(Context context) {
        mContext = context;
    }

    public synchronized void start() {
        if (mStarted) return;
        mStarted = true;

        mContext.registerReceiver(mBatteryReceiver,
                new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
        mContext.registerReceiver(mPhoneStateReceiver,
                new IntentFilter(TelephonyManager.ACTION_PHONE_STATE_CHANGED));

        // The listener is ours; grant it without user interaction.
        try {
            mContext.getSystemService(NotificationManager.class)
                    .setNotificationListenerAccessGranted(
                            new ComponentName(mContext, LedNotificationListener.class), true);
        } catch (RuntimeException e) {
            Log.e(TAG, "Failed to grant notification listener access", e);
        }

        applySettings();
    }

    private SharedPreferences prefs() {
        return PreferenceManager.getDefaultSharedPreferences(mContext);
    }

    public boolean isEnabled() {
        return prefs().getBoolean(KEY_ENABLED, true);
    }

    public synchronized void applySettings() {
        setProp("color", prefs().getString(KEY_COLOR, DEFAULT_COLOR));
        setProp("ring", mRinging && isEnabled() ? "1" : "0");
        setKeys(mMissedCall, mMail);
    }

    /** Show a colour while it is being picked; null stops the preview. */
    public void preview(String color) {
        setProp("preview", color != null ? color : "");
    }

    /** An alerting notification was posted. */
    public synchronized void onNotification() {
        if (!isEnabled() || mRinging) return;
        setProp("notify", Integer.toString(++mNotifySeq));
    }

    /** Key LEDs: phone = missed call, mail = unread mail/message. */
    public synchronized void setKeys(boolean missedCall, boolean mail) {
        mMissedCall = missedCall;
        mMail = mail;
        boolean enabled = isEnabled();
        setProp("missed_call", enabled && missedCall ? "1" : "0");
        setProp("mail", enabled && mail ? "1" : "0");
    }

    private synchronized void setRinging(boolean ringing) {
        mRinging = ringing;
        setProp("ring", ringing && isEnabled() ? "1" : "0");
    }

    private void setProp(String key, String value) {
        try {
            SystemProperties.set(PROP + key, value);
        } catch (RuntimeException e) {
            Log.e(TAG, "Failed to set " + PROP + key, e);
        }
    }

    private final BroadcastReceiver mBatteryReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            int level = intent.getIntExtra(BatteryManager.EXTRA_LEVEL, -1);
            int scale = intent.getIntExtra(BatteryManager.EXTRA_SCALE, 100);
            if (level < 0 || scale <= 0) return;
            int percent = level * 100 / scale;
            boolean plugged = intent.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) != 0;

            String state;
            if (plugged) {
                state = percent < BATTERY_MEDIUM ? "red"
                        : percent < BATTERY_HIGH ? "yellow" : "green";
            } else {
                state = percent <= BATTERY_LOW ? "low" : "off";
            }
            setProp("battery", state);
        }
    };

    private final BroadcastReceiver mPhoneStateReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            String state = intent.getStringExtra(TelephonyManager.EXTRA_STATE);
            setRinging(TelephonyManager.EXTRA_STATE_RINGING.equals(state));
        }
    };
}
