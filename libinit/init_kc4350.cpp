/*
 * SPDX-FileCopyrightText: The CyanogenMod Project
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android-base/strings.h>
#include <sys/sysinfo.h>

#include <string>
#include <vector>

#define _REALLY_INCLUDE_SYS__SYSTEM_PROPERTIES_H_
#include <sys/_system_properties.h>

#include "vendor_init.h"

using android::base::EqualsIgnoreCase;
using android::base::GetProperty;
using android::base::ReadFileToString;
using android::base::Split;
using android::base::Trim;

constexpr const char* RO_PROP_SOURCES[] = {
        nullptr,   "bootimage.",   "odm.",        "odm_dlkm.", "product.",
        "system.", "system_dlkm.", "system_ext.", "vendor.",   "vendor_dlkm.",
};

/*
 * SetProperty does not allow updating read only properties and as a result
 * does not work for our use case. Write "OverrideProperty" to do practically
 * the same thing as "SetProperty" without this restriction.
 */
void OverrideProperty(const char* name, const char* value) {
    size_t valuelen = strlen(value);

    prop_info* pi = (prop_info*)__system_property_find(name);
    if (pi != nullptr) {
        __system_property_update(pi, value, valuelen);
    } else {
        __system_property_add(name, strlen(name), value, valuelen);
    }
}

void OverrideMemoryProperties() {
    struct sysinfo sys;
    std::string heapstartsize;
    std::string heapgrowthlimit;
    std::string heapsize;
    std::string heaptargetutilization;
    std::string heapminfree;
    std::string heapmaxfree;

    sysinfo(&sys);

    if (sys.totalram > 5072ull * 1024 * 1024) {
        // from - phone-xhdpi-6144-dalvik-heap.mk
        heapstartsize = "16m";
        heapgrowthlimit = "256m";
        heapsize = "512m";
        heaptargetutilization = "0.5";
        heapminfree = "8m";
        heapmaxfree = "32m";
    } else if (sys.totalram > 3072ull * 1024 * 1024) {
        // from - phone-xxhdpi-4096-dalvik-heap.mk
        heapstartsize = "8m";
        heapgrowthlimit = "256m";
        heapsize = "512m";
        heaptargetutilization = "0.6";
        heapminfree = "8m";
        heapmaxfree = "16m";
    } else {
        // from - phone-xhdpi-2048-dalvik-heap.mk
        heapstartsize = "8m";
        heapgrowthlimit = "192m";
        heapsize = "512m";
        heaptargetutilization = "0.75";
        heapminfree = "512k";
        heapmaxfree = "8m";
    }

    OverrideProperty("dalvik.vm.heapstartsize", heapstartsize.c_str());
    OverrideProperty("dalvik.vm.heapgrowthlimit", heapgrowthlimit.c_str());
    OverrideProperty("dalvik.vm.heapsize", heapsize.c_str());
    OverrideProperty("dalvik.vm.heaptargetutilization", heaptargetutilization.c_str());
    OverrideProperty("dalvik.vm.heapminfree", heapminfree.c_str());
    OverrideProperty("dalvik.vm.heapmaxfree", heapmaxfree.c_str());
}

/*
 * Bootloader passes no SKU, and the boot/vendor_boot/dtbo images are shared by
 * every model. The only per-model value is the CDT platform subtype, which the
 * Kyocera socinfo driver exposes by name ("OHAGINN").
 */
constexpr const char* PLATFORM_SUBTYPE_PATH = "/sys/devices/soc0/platform_subtype";

struct Variant {
    const char* board;  // lowercase platform subtype; also ro.boot.(product.)hardware.sku
    const char* model;  // ro.product.*.model
    const char* fingerprint;
};

constexpr Variant VARIANTS[] = {
        // Android One S9
        {
            "OHAGI04",
            "S9-KC",
            "KYOCERA/S9-KC/S9-KC_sprout:14/UKQ1.240624.001/5.241RE.0272.a:user/release-keys",
        },
        // DIGNO BX2
        {
            "OHAGI05",
            "A101KC",
            "KYOCERA/A101KC/KY21L-ST100:13/TKQ1.221220.001/5.300DE.0320.a:user/release-keys",
        },
        // あんしんスマホ KY-51B
        {
            "OHAGI06",
            "KY-51B",
            "KYOCERA/KY-51B/KY-51B:13/TKQ1.221220.001/5.160DC.0352.a:user/release-keys",
        },
};

const Variant* FindVariant() {
    static const Variant* variant = [] () -> const Variant* {
        std::string subtype;
        if (!ReadFileToString(PLATFORM_SUBTYPE_PATH, &subtype)) {
            PLOG(ERROR) << "Failed to read " << PLATFORM_SUBTYPE_PATH;
            return nullptr;
        }
        subtype = Trim(subtype);

        for (const auto& v : VARIANTS) {
            if (EqualsIgnoreCase(subtype, v.board)) return &v;
        }

        LOG(WARNING) << "Unknown board, platform subtype: " << subtype;
        return nullptr;
    }();
    return variant;
}

void vendor_process_bootenv() {
    const Variant* variant = FindVariant();
    if (variant == nullptr) return;

    for (const char* prop : {"ro.boot.hardware.sku", "ro.boot.product.hardware.sku"}) {
        if (GetProperty(prop, "").empty()) {
            OverrideProperty(prop, variant->board);
        }
    }
}

/*
 * brand/name/model:incremental:type/tags -> name-type release id incremental tags
 * e.g. KYOCERA/S9-KC/S9-KC_sprout:14/UKQ1.240624.001/5.241RE.0272.a:user/release-keys
 *   -> S9-KC-user 14 UKQ1.240624.001 5.241RE.0272.a release-keys
 */
std::string FingerprintToDescription(const std::string& fingerprint) {
    std::vector<std::string> parts = Split(fingerprint, "/");
    if (parts.size() != 6) return "";

    std::vector<std::string> device_release = Split(parts[2], ":");
    std::vector<std::string> incremental_type = Split(parts[4], ":");
    if (device_release.size() != 2 || incremental_type.size() != 2) return "";

    return parts[1] + "-" + incremental_type[1] + " " + device_release[1] + " " + parts[3] + " " +
           incremental_type[0] + " " + parts[5];
}

void SetRoBuildProp(const char* prop, const char* value, bool product) {
    for (const auto& source : RO_PROP_SOURCES) {
        std::string prop_name = "ro.";
        if (product) prop_name += "product.";
        if (source != nullptr) prop_name += source;
        if (!product) prop_name += "build.";
        prop_name += prop;
        OverrideProperty(prop_name.c_str(), value);
    }
}

void OverrideVariantProperties() {
    const Variant* variant = FindVariant();
    if (variant == nullptr) return;

    SetRoBuildProp("model", variant->model, true);
    SetRoBuildProp("fingerprint", variant->fingerprint, false);

    std::string description = FingerprintToDescription(variant->fingerprint);
    if (!description.empty()) {
        OverrideProperty("ro.build.description", description.c_str());
    }
}

void vendor_load_properties() {
    OverrideMemoryProperties();
    OverrideVariantProperties();
}
