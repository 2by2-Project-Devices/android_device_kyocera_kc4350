/*
 * SPDX-FileCopyrightText: The 2by2 Project
 * SPDX-License-Identifier: Apache-2.0
 */

package jp.project2by2.kcparts.led;

import android.app.Notification;
import android.app.NotificationManager;
import android.service.notification.NotificationListenerService;
import android.service.notification.StatusBarNotification;

import java.util.HashMap;
import java.util.Map;
import java.util.Set;

public class LedNotificationListener extends NotificationListenerService {

    // Mail / SMS apps that do not tag their notifications as CATEGORY_EMAIL.
    private static final Set<String> MAIL_PACKAGES = Set.of(
            "com.android.email",
            "com.android.messaging",
            "com.google.android.apps.messaging",
            "com.google.android.gm",
            "com.kddi.android.cmail",
            "jp.co.nttdocomo.carriermail",
            "jp.softbank.mb.mail");

    // key -> post time of the notifications we have seen
    private final Map<String, Long> mPostTimes = new HashMap<>();

    @Override
    public void onListenerConnected() {
        LedController.get(this).start();
        mPostTimes.clear();
        StatusBarNotification[] active = getActiveNotifications();
        if (active != null) {
            for (StatusBarNotification sbn : active) {
                mPostTimes.put(sbn.getKey(), sbn.getPostTime());
            }
        }
        updateKeys();
    }

    @Override
    public void onNotificationPosted(StatusBarNotification sbn, RankingMap rankingMap) {
        Long prev = mPostTimes.put(sbn.getKey(), sbn.getPostTime());
        boolean update = prev != null;
        // Re-sends without a new post (auto-grouping, ranking changes) never alert.
        boolean reposted = update && prev == sbn.getPostTime();
        if (!reposted && shouldAlert(sbn, rankingMap, update)) {
            LedController.get(this).onNotification();
        }
        updateKeys();
    }

    @Override
    public void onNotificationRemoved(StatusBarNotification sbn) {
        mPostTimes.remove(sbn.getKey());
        updateKeys();
    }

    private boolean shouldAlert(StatusBarNotification sbn, RankingMap rankingMap,
            boolean update) {
        Notification n = sbn.getNotification();
        if (sbn.isOngoing() || getPackageName().equals(sbn.getPackageName())) return false;
        if ((n.flags & Notification.FLAG_GROUP_SUMMARY) != 0) return false;
        if (update && (n.flags & Notification.FLAG_ONLY_ALERT_ONCE) != 0) return false;
        // Missed calls are shown on the phone key instead.
        if (Notification.CATEGORY_MISSED_CALL.equals(n.category)) return false;

        Ranking ranking = new Ranking();
        if (rankingMap == null || !rankingMap.getRanking(sbn.getKey(), ranking)) return true;
        return ranking.getImportance() >= NotificationManager.IMPORTANCE_DEFAULT
                && !ranking.isSuspended();
    }

    private void updateKeys() {
        boolean missedCall = false, mail = false;
        StatusBarNotification[] active = getActiveNotifications();
        if (active != null) {
            for (StatusBarNotification sbn : active) {
                Notification n = sbn.getNotification();
                if (Notification.CATEGORY_MISSED_CALL.equals(n.category)) {
                    missedCall = true;
                } else if (!sbn.isOngoing()
                        && (Notification.CATEGORY_EMAIL.equals(n.category)
                                || MAIL_PACKAGES.contains(sbn.getPackageName()))) {
                    mail = true;
                }
            }
        }
        LedController.get(this).setKeys(missedCall, mail);
    }
}
