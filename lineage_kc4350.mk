#
# Copyright (C) 2026 The LineageOS Project
#
# SPDX-License-Identifier: Apache-2.0
#

# Inherit from those products. Most specific first.
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base_telephony.mk)

# Inherit from kc4350 device
$(call inherit-product, device/kyocera/kc4350/device.mk)

# Inherit some common Lineage stuff.
$(call inherit-product, vendor/lineage/config/common_full_phone.mk)

# WitAqua stuff
PROCESSOR_INFO := Qualcomm Snapdragon 480
WITAQUA_MAINTAINER := kailua

PRODUCT_NAME := lineage_kc4350
PRODUCT_DEVICE := kc4350
PRODUCT_MANUFACTURER := kyocera
PRODUCT_BRAND := KYOCERA
PRODUCT_MODEL := S9-KC

PRODUCT_GMS_CLIENTID_BASE := android-kyocera

PRODUCT_BUILD_PROP_OVERRIDES += \
    BuildDesc="S9-KC-user 14 UKQ1.240624.001 5.241RE.0272.a release-keys" \
    BuildFingerprint="KYOCERA/S9-KC/S9-KC_sprout:14/UKQ1.240624.001/5.241RE.0272.a:user/release-keys"
