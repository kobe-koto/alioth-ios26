TARGET = iphone:clang:27.3:26.6
ARCHS = arm64e
TWEAK_NAME = sdk27chain
sdk27chain_FILES = Tweak.xm Probe.mm
sdk27chain_FRAMEWORKS = Foundation UIKit
sdk27chain_USE_MODULES = 0
sdk27chain_CFLAGS = -F$(THEOS_SDKS_PATH)/iPhoneOS27.3.sdk/System/Library/SubFrameworks
sdk27chain_LDFLAGS = -F$(THEOS_SDKS_PATH)/iPhoneOS27.3.sdk/System/Library/SubFrameworks
include $(THEOS)/makefiles/common.mk
include $(THEOS_MAKE_PATH)/tweak.mk
