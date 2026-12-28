ifeq ($(ROOTFUL),1)
TARGET := iphone:clang:latest:14.0
else
TARGET := iphone:clang:latest:15.0
THEOS_PACKAGE_SCHEME = rootless
endif
INSTALL_TARGET_PROCESSES = Instagram
ARCHS = arm64 arm64e

include $(THEOS)/makefiles/common.mk

TWEAK_NAME = IGImmortal

IGImmortal_FILES = Tweak.x JailedHook.m IGAlertHelpers.m
IGImmortal_CFLAGS = -fobjc-arc -Wall -fvisibility=hidden -Wno-deprecated-declarations -Wno-unused-function
IGImmortal_FRAMEWORKS = UIKit Foundation CoreFoundation

include $(THEOS_MAKE_PATH)/tweak.mk

SUBPROJECTS += Preferences
include $(THEOS_MAKE_PATH)/aggregate.mk

PKG_VERSION := $(shell awk -F': ' '/^Version:/{print $$2; exit}' control)

after-stage::
	plist="$(THEOS_STAGING_DIR)$(THEOS_PACKAGE_INSTALL_PREFIX)/Library/PreferenceBundles/IGImmortalPrefs.bundle/Info.plist"; \
	if [ -f "$$plist" ] && [ -n "$(PKG_VERSION)" ]; then \
		python3 -c 'import plistlib,sys; p=sys.argv[1]; v=sys.argv[2]; d=plistlib.load(open(p,"rb")); d["CFBundleShortVersionString"]=v; d["CFBundleVersion"]=v; plistlib.dump(d,open(p,"wb"))' "$$plist" "$(PKG_VERSION)"; \
	fi
	find "$(THEOS_STAGING_DIR)" -type d -exec chmod 755 {} +
	find "$(THEOS_STAGING_DIR)" -type f \( -name '*.plist' -o -name '*.png' \) -exec chmod 644 {} +
