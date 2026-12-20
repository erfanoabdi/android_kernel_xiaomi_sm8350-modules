# android_kernel_xiaomi_sm8350-modules

Xiaomi-only out-of-tree kernel modules for the Mi 11i / haydn (SM8350, lahaina),
laid out like LineageOS `android_kernel_xiaomi_sm8450-modules`: one directory per
module under `xiaomi/`, each with `Kbuild`, `Makefile` and `Android.mk`.

Supported base: android12-5.10 GKI 5.10.272 (KMI gen 9), CLO tag
LA.UM.9.14.r1-26700-LAHAINA.QSSI16.0.

| module dir | output .ko | notes |
|---|---|---|
| mi_disp_notifier | mi_disp_notifier.ko | display event notifier chain, build before the qcom/ techpacks |
| thermal | mi_thermal_interface.ko | thermal_message sysfs node |
| nfc | nfc_i2c.ko | replaces in-tree CONFIG_NFC_QTI_I2C (set it to n) |
| charger | qti_battery_charger_main.ko | replaces in-tree CONFIG_QTI_BATTERY_CHARGER (set to n) |
| xiaomi_touch | xiaomi_touch.ko | |
| focaltech_touch | focaltech_touch.ko | needs xiaomi_touch Module.symvers |
| fingerprint | fpc1020_tee.ko | |
| haptics | qcom-hv-haptics.ko | replaces in-tree CONFIG_INPUT_QCOM_HV_HAPTICS (set to n) |

The charger driver also relies on the haydn power_supply property additions in
the kernel's `include/linux/power_supply.h`.

hwid.ko and mmhardware_others.ko come from the kernel (drivers/misc,
CONFIG_MI_HARDWARE_ID=m and CONFIG_MMHARDWARE_OTHER_DETECTION=m) because the
in-kernel cnss2 and fsa4480 drivers use them. camera-kernel and the charger
include "hwid.h" through -I$(srctree)/drivers/misc/hwid/, like sm8450.

Kernel Kconfig symbols that only these modules used are not in the haydn GKI
config; each module sets what it needs itself: the charger defines
CONFIG_BQ2597X in its Kbuild, audio-kernel sets CONFIG_MIUS_PROXIMITY in
config/lahainaauto.conf, and qcacld-3.0 gets CONFIG_QCA_CLD_WLAN=m from its
Makefile.

## Build

    make -C <kernel build tree> M=$PWD/xiaomi/<module> modules

Build `xiaomi_touch` first and pass its `Module.symvers` via `KBUILD_EXTRA_SYMBOLS`
when building `focaltech_touch`. In an AOSP tree, `Android.mk` files are pulled in
through the root `Android.mk` and use `device/qcom/common/dlkm`.
