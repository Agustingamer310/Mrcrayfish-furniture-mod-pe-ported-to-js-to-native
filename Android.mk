LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := furniture081
LOCAL_SRC_FILES := furniture081.c
LOCAL_CFLAGS := -O2 -std=gnu99 -fvisibility=hidden -Wall
LOCAL_LDLIBS := -llog -ldl
include $(BUILD_SHARED_LIBRARY)
