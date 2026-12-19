# android_kernel_xiaomi_sm8350-modules

Xiaomi-only out-of-tree kernel modules for the Mi 11i / haydn (SM8350, lahaina),
laid out like LineageOS `android_kernel_xiaomi_sm8450-modules`: one directory per
module under `xiaomi/`, each with `Kbuild`, `Makefile` and `Android.mk`.

Supported base: android12-5.10 GKI 5.10.272 (KMI gen 9), CLO tag
LA.UM.9.14.r1-26700-LAHAINA.QSSI16.0.

| module dir | output .ko | notes |
|---|---|---|
| hwid | hwid.ko | |
| mmhardware | mmhardware_others.ko | |
| nfc | nfc_i2c.ko | replaces in-tree CONFIG_NFC_QTI_I2C (set it to n) |
| charger | qti_battery_charger_main.ko | replaces in-tree CONFIG_QTI_BATTERY_CHARGER (set to n) |
| xiaomi_touch | xiaomi_touch.ko | |
| focaltech_touch | focaltech_touch.ko | needs xiaomi_touch Module.symvers |
| fingerprint | fpc1020_tee.ko | |
| haptics | qcom-hv-haptics.ko | replaces in-tree CONFIG_INPUT_QCOM_HV_HAPTICS (set to n) |

The charger driver also relies on the haydn power_supply property additions in
the kernel's `include/linux/power_supply.h`; thermal_message (mi_thermal_interface)
is not here because it needs thermal_core internals and stays in the kernel tree.

## Build

    make -C <kernel build tree> M=$PWD/xiaomi/<module> modules

Build `xiaomi_touch` first and pass its `Module.symvers` via `KBUILD_EXTRA_SYMBOLS`
when building `focaltech_touch`. In an AOSP tree, `Android.mk` files are pulled in
through the root `Android.mk` and use `device/qcom/common/dlkm`.
