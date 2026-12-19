DLKM_DIR := device/qcom/common/dlkm

LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
# For incremental compilation
LOCAL_SRC_FILES           := $(wildcard $(LOCAL_PATH)/**/*) $(wildcard $(LOCAL_PATH)/*)
LOCAL_MODULE              := focaltech_touch.ko
LOCAL_MODULE_KBUILD_NAME  := focaltech_touch.ko
LOCAL_MODULE_TAGS         := optional
LOCAL_MODULE_PATH         := $(KERNEL_MODULES_OUT)
KBUILD_OPTIONS += KBUILD_EXTRA_SYMBOLS=$(abspath .)/$(call intermediates-dir-for,DLKM,xiaomi_touch.ko)/Module.symvers
include $(DLKM_DIR)/Build_external_kernelmodule.mk
