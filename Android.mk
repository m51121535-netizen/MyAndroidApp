LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_CPP_EXTENSION := .cpp .cc
# Output: libs/<abi>/libMOJFX.so
LOCAL_MODULE    := MOJFX
LOCAL_SRC_FILES := main.cpp \
                   src/settings.cpp \
                   src/postfx.cpp \
                   src/ui.cpp \
                   src/gamedata.cpp \
                   src/mojlog.cpp \
                   mod/logger.cpp \
                   mod/config.cpp \
                   mod/thirdparty/imgui/imgui.cpp \
                   mod/thirdparty/imgui/imgui_draw.cpp \
                   mod/thirdparty/imgui/imgui_tables.cpp \
                   mod/thirdparty/imgui/imgui_widgets.cpp \
                   plugin-sdk/renderware/imgui/imgui_impl_renderware.cpp \
                   plugin-sdk/renderware/imgui/imgui_shared.cpp
LOCAL_CFLAGS += -O2 -DNDEBUG -std=c++17
LOCAL_CPPFLAGS += -Wall -Wextra -Wno-unused-parameter -fvisibility=hidden -fvisibility-inlines-hidden
ifeq ($(TARGET_ARCH_ABI),armeabi-v7a)
    LOCAL_CFLAGS += -mfloat-abi=softfp
endif
LOCAL_C_INCLUDES += $(LOCAL_PATH) $(LOCAL_PATH)/plugin-sdk $(LOCAL_PATH)/mod/thirdparty
LOCAL_LDLIBS += -llog -lEGL -lGLESv2
LOCAL_LDFLAGS += -Wl,--exclude-libs,ALL
include $(BUILD_SHARED_LIBRARY)
