/*
 * SPDX-FileCopyrightText: The 2by2 Project
 * SPDX-License-Identifier: Apache-2.0
 */

/*
 * kcled: owner of the RGB lamp and the key LEDs.
 *
 * Kyocera Parts publishes what should be shown through kcparts.led.*
 * properties; this daemon sleeps on property changes and does the
 * millisecond timing (20 ms strobe synced to the vibrator, rainbow).
 *
 *   kcparts.led.color        RRGGBB or "rainbow" (ring/notification)
 *   kcparts.led.ring         1 while an incoming call rings
 *   kcparts.led.preview      colour being picked in the settings dialog
 *                            (shown like a ring until cleared)
 *   kcparts.led.notify       bumped once per alerting notification
 *   kcparts.led.battery      off | low | red | yellow | green
 *   kcparts.led.missed_call  1 = phone key LED on
 *   kcparts.led.mail         1 = mail key LED on
 */

#define LOG_TAG "kcled"

#include <fcntl.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>

#include <cstdint>
#include <cstdlib>
#include <string>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android-base/unique_fd.h>

using android::base::GetProperty;
using android::base::unique_fd;
using android::base::WriteStringToFile;

namespace {

constexpr char kLeds[] = "/sys/class/leds/";
constexpr char kVibrator[] = "/sys/class/timed_output/vibrator/enable";
constexpr char kWakeLock[] = "/sys/power/wake_lock";
constexpr char kWakeUnlock[] = "/sys/power/wake_unlock";
constexpr char kProp[] = "kcparts.led.";

struct Rgb {
    int r = 0, g = 0, b = 0;
};

constexpr int kStrobeMs = 20;        // strobe half period while vibrating
constexpr int kRainbowCycleMs = 3000;
constexpr int kRainbowTickMs = 2;
constexpr int kVibGraceMs = 300;     // wait this long for the real vibrator
constexpr int kRingOnMs = 1000;      // emulated ring pattern (no vibration)
constexpr int kRingOffMs = 1000;
constexpr int kNotifyGapMs = 500;    // vibration pause that ends a burst
constexpr int kNotifyMaxMs = 5000;
// emulated notification pattern: on, off, on (ms)
constexpr int kNotifyPattern[] = {350, 250, 350};

// Charging lamp: dimmed, yellow needs extra red (the green channel is brighter)
constexpr Rgb kBatteryRed = {32, 0, 0};
constexpr Rgb kBatteryYellow = {64, 32, 0};
constexpr Rgb kBatteryGreen = {0, 32, 0};

int64_t NowMs() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

void SleepMs(int ms) {
    timespec ts = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&ts, nullptr);
}

Rgb Hue(int64_t t) {
    int h = static_cast<int>((t % kRainbowCycleMs) * 1536 / kRainbowCycleMs);
    int x = h % 256;
    switch (h / 256) {
        case 0: return {255, x, 0};
        case 1: return {255 - x, 255, 0};
        case 2: return {0, 255, x};
        case 3: return {0, 255 - x, 255};
        case 4: return {x, 0, 255};
        default: return {255, 0, 255 - x};
    }
}

struct State {
    bool rainbow = false;
    Rgb color = {255, 255, 255};
    bool ring = false;
    std::string preview;  // raw value, empty = none
    bool preview_rainbow = false;
    Rgb preview_color;
    std::string notify;
    std::string battery = "off";
    bool missed_call = false;
    bool mail = false;
};

// "rainbow" or RRGGBB
void ParseColor(const std::string& value, bool* rainbow, Rgb* color) {
    *rainbow = value == "rainbow";
    if (*rainbow) return;
    unsigned long v = strtoul(value.c_str(), nullptr, 16);
    *color = {static_cast<int>((v >> 16) & 0xff), static_cast<int>((v >> 8) & 0xff),
              static_cast<int>(v & 0xff)};
}

State ReadState() {
    State s;
    ParseColor(GetProperty(std::string(kProp) + "color", "ffffff"), &s.rainbow, &s.color);
    s.ring = GetProperty(std::string(kProp) + "ring", "0") == "1";
    s.preview = GetProperty(std::string(kProp) + "preview", "");
    if (!s.preview.empty()) ParseColor(s.preview, &s.preview_rainbow, &s.preview_color);
    s.notify = GetProperty(std::string(kProp) + "notify", "");
    s.battery = GetProperty(std::string(kProp) + "battery", "off");
    s.missed_call = GetProperty(std::string(kProp) + "missed_call", "0") == "1";
    s.mail = GetProperty(std::string(kProp) + "mail", "0") == "1";
    return s;
}

class Leds {
  public:
    Leds() {
        static const char* kColors[] = {"red", "green", "blue"};
        for (int i = 0; i < 3; i++) {
            std::string base = std::string(kLeds) + kColors[i] + "/";
            WriteStringToFile("none", base + "trigger");
            brightness_[i].reset(open((base + "brightness").c_str(), O_WRONLY | O_CLOEXEC));
            if (brightness_[i] < 0) PLOG(ERROR) << "open " << base << "brightness";
            Write(brightness_[i], 0);
        }
        red_breath_.reset(open((std::string(kLeds) + "red/breath").c_str(), O_WRONLY | O_CLOEXEC));
        Write(red_breath_, 0);
        // Key LEDs exist only on OHAGI06 (KY-51B): aled1 = phone, aled3 = mail
        phone_.reset(open((std::string(kLeds) + "aled1/brightness").c_str(), O_WRONLY | O_CLOEXEC));
        mail_.reset(open((std::string(kLeds) + "aled3/brightness").c_str(), O_WRONLY | O_CLOEXEC));
    }

    void SetRgb(const Rgb& c) {
        if (breathing_) {
            Write(red_breath_, 0);
            breathing_ = false;
            rgb_ = {-1, -1, -1};
        }
        const int v[3] = {c.r, c.g, c.b};
        int* cur[3] = {&rgb_.r, &rgb_.g, &rgb_.b};
        for (int i = 0; i < 3; i++) {
            if (*cur[i] == v[i]) continue;
            Write(brightness_[i], v[i]);
            *cur[i] = v[i];
        }
    }

    void BreatheRed() {
        if (breathing_) return;
        SetRgb({});
        Write(red_breath_, 1);
        breathing_ = true;
    }

    void SetKeys(bool phone, bool mail) {
        if (phone != phone_on_) Write(phone_, phone_on_ = phone);
        if (mail != mail_on_) Write(mail_, mail_on_ = mail);
    }

  private:
    static void Write(const unique_fd& fd, int v) {
        if (fd < 0) return;
        std::string s = std::to_string(v);
        if (pwrite(fd, s.data(), s.size(), 0) < 0) PLOG(ERROR) << "write led";
    }

    unique_fd brightness_[3], red_breath_, phone_, mail_;
    Rgb rgb_ = {-1, -1, -1};
    bool breathing_ = false, phone_on_ = false, mail_on_ = false;
};

class Vibrator {
  public:
    Vibrator() : fd_(open(kVibrator, O_RDONLY | O_CLOEXEC)) {
        if (fd_ < 0) PLOG(ERROR) << "open " << kVibrator;
    }
    // timed_output reports the remaining ms of the current vibration
    bool On() const {
        char buf[16];
        if (fd_ < 0) return false;
        ssize_t n = pread(fd_, buf, sizeof(buf) - 1, 0);
        if (n <= 0) return false;
        buf[n] = '\0';
        return atoi(buf) > 0;
    }

  private:
    unique_fd fd_;
};

class Controller {
  public:
    void Run() {
        serial_ = __system_property_area_serial();
        state_ = ReadState();
        last_notify_ = state_.notify;
        ShowIdle();
        for (;;) {
            uint32_t new_serial;
            __system_property_wait(nullptr, serial_, &new_serial, nullptr);
            serial_ = new_serial;
            state_ = ReadState();
            leds_.SetKeys(state_.missed_call, state_.mail);
            while (state_.ring || !state_.preview.empty() || state_.notify != last_notify_) {
                Animate();
            }
            ShowIdle();
        }
    }

  private:
    // Re-read the properties if anything changed; cheap enough to call per tick.
    bool Poll() {
        uint32_t s = __system_property_area_serial();
        if (s == serial_) return false;
        serial_ = s;
        state_ = ReadState();
        leds_.SetKeys(state_.missed_call, state_.mail);
        return true;
    }

    void ShowIdle() {
        leds_.SetKeys(state_.missed_call, state_.mail);
        const std::string& b = state_.battery;
        if (b == "low") {
            leds_.BreatheRed();
        } else if (b == "red") {
            leds_.SetRgb(kBatteryRed);
        } else if (b == "yellow") {
            leds_.SetRgb(kBatteryYellow);
        } else if (b == "green") {
            leds_.SetRgb(kBatteryGreen);
        } else {
            leds_.SetRgb({});
        }
    }

    // One ring (until ring=0), one colour preview (until cleared or changed)
    // or one notification burst.
    void Animate() {
        const bool ring = state_.ring;
        const bool preview = !ring && !state_.preview.empty();
        const std::string previewed = state_.preview;
        // Ring and preview run until told otherwise; a notification is one burst.
        const bool continuous = ring || preview;
        if (!continuous) last_notify_ = state_.notify;
        WriteStringToFile(LOG_TAG, kWakeLock);

        const int64_t start = NowMs();
        int64_t last_vib = -1;
        bool vib_seen = false;
        int64_t next_tick = start;

        for (;;) {
            if (Poll()) {
                if (ring && !state_.ring) break;                    // answered / ended
                if (!ring && state_.ring) break;                    // a call preempts
                if (preview && state_.preview != previewed) break;  // changed / closed
                if (!continuous && (!state_.preview.empty() || state_.notify != last_notify_))
                    break;                                          // preview / restart burst
            }
            const int64_t t = NowMs() - start;
            // The preview is not tied to any vibration.
            const bool vib = !preview && vibrator_.On();
            const int grace = preview ? 0 : kVibGraceMs;
            const bool rainbow = preview ? state_.preview_rainbow : state_.rainbow;
            const Rgb color = preview ? state_.preview_color : state_.color;
            if (vib) {
                vib_seen = true;
                last_vib = t;
            }

            bool done = false;
            Rgb c;
            if (rainbow) {
                // Keep cycling while ringing; one full cycle per notification.
                c = Hue(t);
                done = !continuous && t >= kRainbowCycleMs;
            } else {
                bool on;
                if (vib_seen) {
                    on = vib;
                    done = !continuous && !vib && t - last_vib > kNotifyGapMs;
                } else if (t < grace) {
                    on = false;
                } else if (continuous) {
                    on = (t - grace) % (kRingOnMs + kRingOffMs) < kRingOnMs;
                } else {
                    int64_t p = t - grace;
                    on = p < kNotifyPattern[0] ||
                         (p >= kNotifyPattern[0] + kNotifyPattern[1] &&
                          p < kNotifyPattern[0] + kNotifyPattern[1] + kNotifyPattern[2]);
                    done = p >= kNotifyPattern[0] + kNotifyPattern[1] + kNotifyPattern[2];
                }
                if (!continuous && t >= kNotifyMaxMs) done = true;
                c = on && (t / kStrobeMs) % 2 == 0 ? color : Rgb{};
            }
            if (done) break;
            leds_.SetRgb(c);

            next_tick += rainbow ? kRainbowTickMs : 1;
            int64_t wait = next_tick - NowMs();
            if (wait > 0) SleepMs(static_cast<int>(wait));
        }

        // Notifications that arrived while ringing / previewing are not replayed.
        if (continuous) last_notify_ = state_.notify;
        leds_.SetRgb({});
        WriteStringToFile(LOG_TAG, kWakeUnlock);
    }

    Leds leds_;
    Vibrator vibrator_;
    State state_;
    std::string last_notify_;
    uint32_t serial_ = 0;
};

}  // namespace

int main() {
    android::base::InitLogging(nullptr, android::base::LogdLogger(android::base::SYSTEM));
    LOG(INFO) << "kcled started";
    Controller().Run();
    return 0;
}
