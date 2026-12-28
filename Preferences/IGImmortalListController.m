#import <UIKit/UIKit.h>
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>
#import "../IGImmortalShared.h"

@interface NSObject (IGImmortalPreferences)
- (NSArray *)loadSpecifiersFromPlistName:(NSString *)name target:(id)target bundle:(NSBundle *)bundle;
- (id)propertyForKey:(NSString *)key;
- (void)reloadSpecifiers;
- (void)reloadSpecifierID:(NSString *)identifier animated:(BOOL)animated;
- (UIView *)view;
@end

static const char *const kIGPJBPrefsDir  = "/var/jb/var/mobile/Library/Preferences";
static const char *const kIGPJBPrefsPath = "/var/jb/var/mobile/Library/Preferences/com.turkbro.igimmortal.plist";
static const char *const kIGPMobPrefsPath = "/var/mobile/Library/Preferences/com.turkbro.igimmortal.plist";
static const char *const kIGPPrefsDomain = "com.turkbro.igimmortal";

static Ivar gSpecifiersIvar;
static NSMutableDictionary *gCachedPrefs = nil;
static NSTimeInterval gCachedPrefsAt = 0;

// Construct NSString dynamically from C strings so no NSConstantString/CFConstantString
// pointers are emitted under -fno-constant-cfstrings + -Wl,-no_fixup_chains on arm64e iOS 15.
static NSString *igp_str(const char *s) {
    return s ? [NSString stringWithUTF8String:s] : [NSString string];
}

static NSString *igp_readSysctlString(const char *key) {
    char buf[128] = {0};
    size_t len = sizeof(buf);
    if (sysctlbyname(key, buf, &len, NULL, 0) != 0 || len < 2 ||
        len > sizeof(buf) || buf[len - 1] != '\0') return nil;
    return [NSString stringWithUTF8String:buf];
}

static NSString *igp_activePrefsPath(void) {
    if (access(kIGPJBPrefsDir, F_OK) == 0) {
        return igp_str(kIGPJBPrefsPath);
    }
    return igp_str(kIGPMobPrefsPath);
}

static NSMutableDictionary *igp_loadPrefs(BOOL forceReload) {
    NSTimeInterval now = NSProcessInfo.processInfo.systemUptime;
    if (!forceReload && gCachedPrefs && (now - gCachedPrefsAt) < 0.5) {
        return gCachedPrefs;
    }
    NSDictionary *dict = [NSDictionary dictionaryWithContentsOfFile:igp_activePrefsPath()];
    if (![dict isKindOfClass:[NSDictionary class]]) {
        dict = [NSDictionary dictionaryWithContentsOfFile:igp_str(kIGPMobPrefsPath)];
    }
    if ([dict isKindOfClass:[NSDictionary class]]) {
        gCachedPrefs = [dict mutableCopy];
    } else {
        gCachedPrefs = [NSMutableDictionary dictionary];
    }
    gCachedPrefsAt = now;
    return gCachedPrefs;
}

static void igp_savePrefs(NSMutableDictionary *prefs, NSString *changedKey, id changedValue) {
    NSString *path = igp_activePrefsPath();
    NSString *dir = [path stringByDeletingLastPathComponent];
    [[NSFileManager defaultManager] createDirectoryAtPath:dir
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:nil];
    if ([prefs writeToFile:path atomically:YES]) {
        gCachedPrefsAt = NSProcessInfo.processInfo.systemUptime;
        chmod(path.fileSystemRepresentation, 0644);
    }
    if (changedKey.length > 0) {
        NSString *domainStr = igp_str(kIGPPrefsDomain);
        CFStringRef domain = (__bridge CFStringRef)domainStr;
        CFPreferencesSetAppValue((__bridge CFStringRef)changedKey,
                                 (__bridge CFPropertyListRef)changedValue,
                                 domain);
        CFPreferencesAppSynchronize(domain);
    }
}

static NSBundle *igp_preferencesBundle(id controller, SEL selector) {
    (void)controller;
    (void)selector;
    static NSBundle *cached;
    if (!cached) {
        Dl_info info;
        if (dladdr((const void *)&igp_preferencesBundle, &info) && info.dli_fname) {
            NSString *executable = igp_str(info.dli_fname);
            cached = [NSBundle bundleWithPath:executable.stringByDeletingLastPathComponent];
        }
    }
    return cached;
}

static NSArray *igp_loadSpecifiers(id controller, SEL selector) {
    (void)selector;
    NSArray *specifiers = object_getIvar(controller, gSpecifiersIvar);
    if (!specifiers) {
        igp_loadPrefs(YES);
        specifiers = [controller loadSpecifiersFromPlistName:igp_str("Root")
                                                      target:controller
                                                      bundle:igp_preferencesBundle(controller, NULL)];
        object_setIvar(controller, gSpecifiersIvar, specifiers);
    }
    return specifiers;
}

static id igp_readPreferenceValue(id controller, SEL selector, id specifier) {
    (void)controller;
    (void)selector;
    if (!specifier) return nil;
    NSString *key = [specifier propertyForKey:igp_str("key")];
    id defVal = [specifier propertyForKey:igp_str("default")];
    if (![key isKindOfClass:[NSString class]] || !key.length) return defVal;
    NSDictionary *prefs = igp_loadPrefs(NO);
    return prefs[key] != nil ? prefs[key] : defVal;
}

static void igp_setPreferenceValue(id controller, SEL selector, id value, id specifier) {
    (void)selector;
    if (!specifier) return;
    NSString *key = [specifier propertyForKey:igp_str("key")];
    if (![key isKindOfClass:[NSString class]] || !key.length) return;

    NSString *kCustomVer = igp_str("customSpoofVersion");
    NSString *kCustomBuild = igp_str("customSpoofBuild");
    id storeValue = value;
    if ([key isEqualToString:kCustomVer] || [key isEqualToString:kCustomBuild]) {
        if ([value isKindOfClass:[NSString class]]) {
            NSString *trimmed = [(NSString *)value stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
            storeValue = trimmed.length > 0 ? trimmed : nil;
        } else {
            storeValue = nil;
        }
    }

    NSMutableDictionary *prefs = igp_loadPrefs(YES);
    if (storeValue != nil) {
        prefs[key] = storeValue;
    } else {
        [prefs removeObjectForKey:key];
    }
    igp_savePrefs(prefs, key, storeValue);

    SEL reloadSel = sel_registerName("reloadSpecifierID:animated:");
    if ([controller respondsToSelector:reloadSel]) {
        [controller reloadSpecifierID:igp_str("ACTIVE_TARGET_ID") animated:NO];
    }
}

static NSString *igp_activeTargetSummary(id controller, SEL selector, id specifier) {
    (void)controller;
    (void)selector;
    (void)specifier;
    NSDictionary *prefs = igp_loadPrefs(YES);
    id enabledObj = prefs[igp_str("enabled")];
    if (enabledObj != nil && ![enabledObj boolValue]) {
        return igp_str("Disabled");
    }

    NSString *machine = igp_readSysctlString("hw.machine") ?: igp_str("");
    NSString *realVer = igp_readSysctlString("kern.osproductversion") ?: UIDevice.currentDevice.systemVersion;
    NSInteger realMajor = NSProcessInfo.processInfo.operatingSystemVersion.majorVersion;
    NSInteger profile = [prefs[igp_str("spoofProfile")] integerValue] == 1 ? 1 : 0;

    id rawCustomVer = prefs[igp_str("customSpoofVersion")];
    id rawCustomBuild = prefs[igp_str("customSpoofBuild")];
    NSCharacterSet *ws = [NSCharacterSet whitespaceAndNewlineCharacterSet];
    NSString *customVer = [rawCustomVer isKindOfClass:[NSString class]] ? [(NSString *)rawCustomVer stringByTrimmingCharactersInSet:ws] : igp_str("");
    NSString *customBuild = [rawCustomBuild isKindOfClass:[NSString class]] ? [(NSString *)rawCustomBuild stringByTrimmingCharactersInSet:ws] : igp_str("");

    if (customVer.length > 0 || customBuild.length > 0) {
        if (igimmortal_isUsableSpoofOverride(customVer, customBuild, realVer)) {
            return [NSString stringWithFormat:igp_str("%@ (%@) - Custom"), customVer, customBuild];
        }
        const char *fv = NULL, *fb = NULL;
        igimmortal_selectSpoofTargetC(machine.UTF8String, (long)realMajor, (long)profile, &fv, &fb);
        return [NSString stringWithFormat:igp_str("%s (%s) - Invalid"), fv ?: "?", fb ?: "?"];
    }

    const char *v = NULL, *b = NULL;
    igimmortal_selectSpoofTargetC(machine.UTF8String, (long)realMajor, (long)profile, &v, &b);
    return [NSString stringWithFormat:igp_str("%s (%s)"), v ?: "?", b ?: "?"];
}

static void igp_resetCustomOverride(id controller, SEL selector, id specifier) {
    (void)selector;
    (void)specifier;
    if ([controller respondsToSelector:sel_registerName("view")]) {
        [[controller view] endEditing:YES];
    }
    NSString *kVer = igp_str("customSpoofVersion");
    NSString *kBuild = igp_str("customSpoofBuild");
    NSMutableDictionary *prefs = igp_loadPrefs(YES);
    [prefs removeObjectForKey:kVer];
    [prefs removeObjectForKey:kBuild];
    igp_savePrefs(prefs, kVer, nil);
    igp_savePrefs(prefs, kBuild, nil);
    if ([controller respondsToSelector:sel_registerName("reloadSpecifiers")]) {
        [controller reloadSpecifiers];
    }
}

static void igp_returnKeyPressed(id controller, SEL selector, id arg) {
    (void)selector;
    (void)arg;
    if ([controller respondsToSelector:sel_registerName("view")]) {
        [[controller view] endEditing:YES];
    }
}

// Register at runtime to avoid static Preferences.framework class fixups in arm64e Settings on iOS 15.
__attribute__((constructor))
static void igp_registerPreferencesController(void) {
    if (objc_getClass("IGImmortalListController")) return;
    Class base = objc_getClass("PSListController");
    if (!base) return;
    gSpecifiersIvar = class_getInstanceVariable(base, "_specifiers");
    if (!gSpecifiersIvar) return;

    Class controller = objc_allocateClassPair(base, "IGImmortalListController", 0);
    if (!controller) return;

    class_addMethod(controller, sel_registerName("bundle"), (IMP)igp_preferencesBundle, "@@:");
    class_addMethod(controller, sel_registerName("specifiers"), (IMP)igp_loadSpecifiers, "@@:");
    class_addMethod(controller, sel_registerName("readPreferenceValue:"), (IMP)igp_readPreferenceValue, "@@:@");
    class_addMethod(controller, sel_registerName("setPreferenceValue:specifier:"), (IMP)igp_setPreferenceValue, "v@:@@");
    class_addMethod(controller, sel_registerName("activeTargetSummary:"), (IMP)igp_activeTargetSummary, "@@:@");
    class_addMethod(controller, sel_registerName("resetCustomOverride:"), (IMP)igp_resetCustomOverride, "v@:@");
    class_addMethod(controller, sel_registerName("_returnKeyPressed:"), (IMP)igp_returnKeyPressed, "v@:@");
    objc_registerClassPair(controller);
}
