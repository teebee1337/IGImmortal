ifeq ($(ROOTFUL),1)
TARGET := iphone:clang:latest:14.0
else
TARGET := iphone:clang:latest:15.0
THEOS_PACKAGE_SCHEME = rootless
endif
ARCHS = arm64 arm64e

include $(THEOS)/makefiles/common.mk

BUNDLE_NAME = IGImmortalPrefs
IGImmortalPrefs_FILES = IGImmortalListController.m
IGImmortalPrefs_FRAMEWORKS = UIKit Foundation CoreFoundation
IGImmortalPrefs_CFLAGS = -fobjc-arc -fno-constant-cfstrings -Wall -Wextra -Wno-unused-function -I..
IGImmortalPrefs_LDFLAGS = -Wl,-no_fixup_chains
IGImmortalPrefs_CODESIGN_FLAGS = -S -Cadhoc -Icom.turkbro.igimmortal.prefs
IGImmortalPrefs_INSTALL_PATH = /Library/PreferenceBundles

include $(THEOS_MAKE_PATH)/bundle.mk
