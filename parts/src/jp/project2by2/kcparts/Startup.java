/*
 * SPDX-FileCopyrightText: The 2by2 Project
 * SPDX-License-Identifier: Apache-2.0
 */

package jp.project2by2.kcparts;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

import jp.project2by2.kcparts.led.LedController;

public class Startup extends BroadcastReceiver {

    @Override
    public void onReceive(Context context, Intent intent) {
        // LED lamp
        LedController.get(context).start();
    }
}
