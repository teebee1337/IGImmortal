#pragma once
#import <UIKit/UIKit.h>
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <os/lock.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>
#if __has_feature(ptrauth_calls)
#include <ptrauth.h>
#endif

static NSInteger gRealMajor, gRealMinor, gRealPatch, gSpoofProfile;
static BOOL gShouldSpoofNetwork;
static NSString *gRealVersionStr, *gRealBuildStr, *gNetworkOSVersion, *gNetworkOSBuild, *gDeviceMachine, *gSpoofSource;
static char gNetworkOSBuildCStr[32];
static int gBuildVersionMIB[CTL_MAXNAME];
static size_t gBuildVersionMIBLen;
static int (*_orig_sysctlbyname)(const char *, void *, size_t *, void *, size_t);
static int (*_orig_sysctl)(int *, u_int, void *, size_t *, void *, size_t);

static NSString *igimmortal_readSystemString(const char *key) {
    char buf[128] = {0};
    size_t len = sizeof(buf);
    if (sysctlbyname(key, buf, &len, NULL, 0) != 0 || len < 2 ||
        len > sizeof(buf) || buf[len - 1] != '\0') return nil;
    return [NSString stringWithUTF8String:buf];
}

static void igimmortal_initSpoofConfig(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSOperatingSystemVersion real = NSProcessInfo.processInfo.operatingSystemVersion;
        gRealMajor = real.majorVersion;
        gRealMinor = real.minorVersion;
        gRealPatch = real.patchVersion;
        gRealVersionStr = igimmortal_readSystemString("kern.osproductversion") ?: UIDevice.currentDevice.systemVersion;
        gDeviceMachine = igimmortal_readSystemString("hw.machine");
        gRealBuildStr = igimmortal_readSystemString("kern.osversion");
        gNetworkOSVersion = gRealVersionStr;
        gNetworkOSBuild = gRealBuildStr;
        if (!gDeviceMachine.length || !gRealBuildStr.length || !gRealVersionStr.length ||
            gRealMajor <= 0 || gRealMajor > 99) return;
        NSString *version = nil, *build = nil;
        NSString *customVer = nil, *customBuild = nil;
        NSDictionary *prefs = igimmortal_readSettingsPrefs();
        gSpoofProfile = ([prefs[@"spoofProfile"] integerValue] == 1) ? 1 : 0;
        gSpoofSource = @"profile";

        if (igimmortal_readFileSpoofOverride(&customVer, &customBuild) &&
            igimmortal_isUsableSpoofOverride(customVer, customBuild, gRealVersionStr) &&
            [customBuild lengthOfBytesUsingEncoding:NSUTF8StringEncoding] < sizeof(gNetworkOSBuildCStr)) {
            version = customVer;
            build = customBuild;
            gSpoofSource = @"file";
        } else if ([prefs[@"customSpoofVersion"] isKindOfClass:[NSString class]] &&
                   [prefs[@"customSpoofBuild"] isKindOfClass:[NSString class]] &&
                   igimmortal_isUsableSpoofOverride(prefs[@"customSpoofVersion"], prefs[@"customSpoofBuild"], gRealVersionStr)) {
            NSCharacterSet *ws = [NSCharacterSet whitespaceAndNewlineCharacterSet];
            NSString *pv = [(NSString *)prefs[@"customSpoofVersion"] stringByTrimmingCharactersInSet:ws];
            NSString *pb = [(NSString *)prefs[@"customSpoofBuild"] stringByTrimmingCharactersInSet:ws];
            if ([pb lengthOfBytesUsingEncoding:NSUTF8StringEncoding] < sizeof(gNetworkOSBuildCStr)) {
                version = pv;
                build = pb;
                gSpoofSource = @"prefs_custom";
            }
        }
        if (!version.length || !build.length) {
            igimmortal_selectSpoofTarget(gDeviceMachine, gRealMajor, gSpoofProfile, &version, &build);
        }
        if (!version.length || !build.length || [version compare:gRealVersionStr options:NSNumericSearch] == NSOrderedAscending ||
            [build lengthOfBytesUsingEncoding:NSUTF8StringEncoding] >= sizeof(gNetworkOSBuildCStr)) return;
        gNetworkOSVersion = version;
        gNetworkOSBuild = build;
        snprintf(gNetworkOSBuildCStr, sizeof(gNetworkOSBuildCStr), "%s", build.UTF8String);
        size_t count = CTL_MAXNAME;
        if (sysctlnametomib("kern.osversion", gBuildVersionMIB, &count) == 0 && count <= CTL_MAXNAME)
            gBuildVersionMIBLen = count;
        gShouldSpoofNetwork = YES;
    });
}

static BOOL igimmortal_disabledAtLaunch(void) {
    NSString *marker = [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/IGImmortal.disabled"];
    if (access(marker.fileSystemRepresentation, F_OK) == 0) return YES;
    NSDictionary *prefs = igimmortal_readSettingsPrefs();
    id enabledObj = prefs[@"enabled"];
    if (enabledObj != nil && ![enabledObj boolValue]) return YES;
    return NO;
}

// Rewrites Instagram ("iOS 15_1_1;"), Facebook/Tigon ("FBSV/15.1.1;") and WKWebView ("OS 15_1_1 like Mac OS X") UA tokens.
static NSString *igimmortal_rewriteUserAgentString(NSString *ua) {
    igimmortal_initSpoofConfig();
    if (![ua isKindOfClass:[NSString class]] || !ua.length || !gShouldSpoofNetwork || !gNetworkOSVersion.length) {
        return ua;
    }
    NSString *majorMinor = [NSString stringWithFormat:@"%ld.%ld", (long)gRealMajor, (long)gRealMinor];
    NSString *threePart = [NSString stringWithFormat:@"%ld.%ld.%ld", (long)gRealMajor, (long)gRealMinor, (long)gRealPatch];
    NSMutableArray<NSString *> *realDots = [NSMutableArray arrayWithCapacity:3];
    if (gRealVersionStr.length > 0) [realDots addObject:gRealVersionStr];
    if (![realDots containsObject:threePart]) [realDots addObject:threePart];
    if (![realDots containsObject:majorMinor]) [realDots addObject:majorMinor];

    NSString *spoofUnder = [gNetworkOSVersion stringByReplacingOccurrencesOfString:@"." withString:@"_"];
    NSString *out = ua;

    for (NSString *ver in realDots) {
        if (!ver.length || [ver isEqualToString:gNetworkOSVersion]) continue;
        NSString *verUnder = [ver stringByReplacingOccurrencesOfString:@"." withString:@"_"];

        NSString *igUnder = [NSString stringWithFormat:@"iOS %@;", verUnder];
        if ([out containsString:igUnder]) {
            out = [out stringByReplacingOccurrencesOfString:igUnder
                                                 withString:[NSString stringWithFormat:@"iOS %@;", spoofUnder]];
        }
        NSString *igUnderParen = [NSString stringWithFormat:@"iOS %@)", verUnder];
        if ([out containsString:igUnderParen]) {
            out = [out stringByReplacingOccurrencesOfString:igUnderParen
                                                 withString:[NSString stringWithFormat:@"iOS %@)", spoofUnder]];
        }
        NSString *igDot = [NSString stringWithFormat:@"iOS %@;", ver];
        if ([out containsString:igDot]) {
            out = [out stringByReplacingOccurrencesOfString:igDot
                                                 withString:[NSString stringWithFormat:@"iOS %@;", gNetworkOSVersion]];
        }
        NSString *igDotParen = [NSString stringWithFormat:@"iOS %@)", ver];
        if ([out containsString:igDotParen]) {
            out = [out stringByReplacingOccurrencesOfString:igDotParen
                                                 withString:[NSString stringWithFormat:@"iOS %@)", gNetworkOSVersion]];
        }
        NSString *wkUnder = [NSString stringWithFormat:@"OS %@ like Mac OS X", verUnder];
        if ([out containsString:wkUnder]) {
            out = [out stringByReplacingOccurrencesOfString:wkUnder
                                                 withString:[NSString stringWithFormat:@"OS %@ like Mac OS X", spoofUnder]];
        }
        NSString *fbSemi = [NSString stringWithFormat:@"FBSV/%@;", ver];
        if ([out containsString:fbSemi]) {
            out = [out stringByReplacingOccurrencesOfString:fbSemi
                                                 withString:[NSString stringWithFormat:@"FBSV/%@;", gNetworkOSVersion]];
        }
        NSString *fbBracket = [NSString stringWithFormat:@"FBSV/%@]", ver];
        if ([out containsString:fbBracket]) {
            out = [out stringByReplacingOccurrencesOfString:fbBracket
                                                 withString:[NSString stringWithFormat:@"FBSV/%@]", gNetworkOSVersion]];
        }
    }
    return out;
}

static NSDictionary *igimmortal_rewriteHeaderDictionary(NSDictionary *headers) {
    if (![headers isKindOfClass:[NSDictionary class]] || !headers.count) return headers;
    igimmortal_initSpoofConfig();
    if (!gShouldSpoofNetwork) return headers;
    NSMutableDictionary *mut = nil;
    for (id key in headers) {
        if (![key isKindOfClass:[NSString class]]) continue;
        NSString *k = (NSString *)key;
        if (k.length == 10 && [k caseInsensitiveCompare:@"User-Agent"] == NSOrderedSame) {
            id val = headers[key];
            if ([val isKindOfClass:[NSString class]]) {
                NSString *rewritten = igimmortal_rewriteUserAgentString((NSString *)val);
                if (rewritten && ![rewritten isEqualToString:(NSString *)val]) {
                    if (!mut) mut = [headers mutableCopy];
                    mut[key] = rewritten;
                }
            }
        }
    }
    return mut ? ([headers isKindOfClass:[NSMutableDictionary class]] ? mut : [mut copy]) : headers;
}

typedef void (*IGHookFnPtr)(void *, void *, void **);

static BOOL igimmortal_isShortARM64Stub(const uint32_t *insnPtr, int *outIdx, uint32_t *outInsn) {
    for (int i = 0; i < 3; i++) {
        uint32_t insn = 0;
        memcpy(&insn, insnPtr + i, sizeof(insn));
        if ((insn & 0xFC000000) == 0x14000000 ||
            (insn & 0xFFFFFC1F) == 0xD61F0000 ||
            (insn & 0xFEFFF800) == 0xD61F0800 ||
            insn == 0xD65F03C0 || insn == 0xD65F0BFF || insn == 0xD65F0FFF) {
            if (outIdx) *outIdx = i;
            if (outInsn) *outInsn = insn;
            return YES;
        }
    }
    return NO;
}

static void igimmortal_safelyHookSymbol(const char *name, void *replacement, void **orig, IGHookFnPtr hookFn, const char *logTag) {
    if (!hookFn) return;
    void *sym = dlsym(RTLD_DEFAULT, name);
    if (!sym && name[0] != '_') {
        char prefixed[128];
        snprintf(prefixed, sizeof(prefixed), "_%s", name);
        sym = dlsym(RTLD_DEFAULT, prefixed);
    }
    if (!sym) {
        NSLog(@"[%s] Symbol unavailable: %s", logTag, name);
        return;
    }
#if __has_feature(ptrauth_calls)
    const uint32_t *insnPtr = (const uint32_t *)ptrauth_strip(sym, ptrauth_key_asia);
#else
    const uint32_t *insnPtr = (const uint32_t *)sym;
#endif
    if ((uintptr_t)insnPtr % sizeof(uint32_t)) return;

    int stubIdx = 0;
    uint32_t stubInsn = 0;
    if (igimmortal_isShortARM64Stub(insnPtr, &stubIdx, &stubInsn)) {
        NSLog(@"[%s] Skipping short ARM64 stub at %s (insn[%d]=0x%08x)", logTag, name, stubIdx, stubInsn);
        return;
    }

    static os_unfair_lock gIGIHookedTargetsLock = OS_UNFAIR_LOCK_INIT;
    static uintptr_t hookedTargets[64];
    static size_t hookedCount = 0;
    uintptr_t targetAddr = (uintptr_t)insnPtr;
    os_unfair_lock_lock(&gIGIHookedTargetsLock);
    for (size_t i = 0; i < hookedCount; i++) {
        if (hookedTargets[i] == targetAddr) {
            os_unfair_lock_unlock(&gIGIHookedTargetsLock);
            NSLog(@"[%s] Skipping already-hooked alias %s", logTag, name);
            return;
        }
    }
    if (hookedCount < sizeof(hookedTargets) / sizeof(hookedTargets[0])) {
        hookedTargets[hookedCount++] = targetAddr;
    }
    os_unfair_lock_unlock(&gIGIHookedTargetsLock);

    hookFn(sym, replacement, orig);
    NSLog(@"[%s] Successfully hooked symbol %s", logTag, name);
}

static Method igimmortal_resolveInstanceMethod(Class cls, SEL sel) {
    if (!cls || !sel) return NULL;
    Method m = class_getInstanceMethod(cls, sel);
    if (!m) {
        Class meta = object_getClass((id)cls);
        if (meta && class_respondsToSelector(meta, @selector(resolveInstanceMethod:))) {
            @try {
                if ([cls resolveInstanceMethod:sel]) m = class_getInstanceMethod(cls, sel);
            } @catch (NSException *e) {}
        }
    }
    return m;
}

static BOOL igimmortal_isBoolEncoding(char c) {
    return c == 'B' || c == 'c';
}

static void igimmortal_hookZeroArgBoolWhenSpoofing(Class cls, SEL sel) {
    Method m = igimmortal_resolveInstanceMethod(cls, sel);
    if (!m || method_getNumberOfArguments(m) != 2) return;
    char ret[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    if (!igimmortal_isBoolEncoding(ret[0])) return;
    IMP orig = method_getImplementation(m);
    IMP hook = imp_implementationWithBlock(^BOOL(id receiver) {
        igimmortal_initSpoofConfig();
        if (gShouldSpoofNetwork) return NO;
        return ((BOOL (*)(id, SEL))orig)(receiver, sel);
    });
    class_replaceMethod(cls, sel, hook, method_getTypeEncoding(m));
}

// -------------------------------------------------------------
// SystemVersion.plist snapshot & C/CF file interception
// -------------------------------------------------------------
static NSData *gSystemVersionSnapshotData;
static char gSystemVersionSnapshotCStr[PATH_MAX] = {0};

static FILE *(*_orig_fopen)(const char *, const char *) = NULL;
static FILE *(*_orig_fopen_darwin_extsn)(const char *, const char *) = NULL;
static CFReadStreamRef (*_orig_CFReadStreamCreateWithFile)(CFAllocatorRef, CFURLRef) = NULL;

static BOOL igimmortal_isSystemVersionPath(id pathOrURL) {
    NSString *p = nil;
    if ([pathOrURL isKindOfClass:[NSURL class]]) {
        NSURL *u = (NSURL *)pathOrURL;
        if (!u.isFileURL) return NO;
        p = u.path;
    } else if ([pathOrURL isKindOfClass:[NSString class]]) {
        p = (NSString *)pathOrURL;
    }
    if (!p.length || [p rangeOfString:@"SystemVersion.plist" options:(NSCaseInsensitiveSearch | NSLiteralSearch)].location == NSNotFound) return NO;
    return [[p stringByStandardizingPath] isEqualToString:@"/System/Library/CoreServices/SystemVersion.plist"];
}

static NSDictionary *igimmortal_rewriteSystemVersionDict(NSDictionary *dict) {
    if (![dict isKindOfClass:[NSDictionary class]]) return dict;
    igimmortal_initSpoofConfig();
    if (!gShouldSpoofNetwork) return dict;
    NSMutableDictionary *mut = [dict mutableCopy];
    mut[@"ProductBuildVersion"] = gNetworkOSBuild;
    return [dict isKindOfClass:[NSMutableDictionary class]] ? mut : [mut copy];
}

static NSData *igimmortal_rewriteSystemVersionData(NSData *data, id pathOrURL) {
    if (!data || !igimmortal_isSystemVersionPath(pathOrURL)) return data;
    igimmortal_initSpoofConfig();
    if (!gShouldSpoofNetwork) return data;
    if (gSystemVersionSnapshotData) {
        return [data isKindOfClass:[NSMutableData class]] ? [gSystemVersionSnapshotData mutableCopy] : gSystemVersionSnapshotData;
    }
    NSPropertyListFormat fmt = NSPropertyListXMLFormat_v1_0;
    id parsed = [NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:&fmt error:nil];
    NSDictionary *rewritten = [parsed isKindOfClass:[NSDictionary class]] ? igimmortal_rewriteSystemVersionDict(parsed) : nil;
    NSData *outData = (rewritten && rewritten != parsed) ? [NSPropertyListSerialization dataWithPropertyList:rewritten format:fmt options:0 error:nil] : nil;
    if (!outData) return data;
    return [data isKindOfClass:[NSMutableData class]] ? [outData mutableCopy] : outData;
}

static void igimmortal_prepareSystemVersionSnapshot(void) {
    if (!gShouldSpoofNetwork) return;
    NSData *data = [NSData dataWithContentsOfFile:@"/System/Library/CoreServices/SystemVersion.plist"];
    if (!data) return;
    NSPropertyListFormat fmt = NSPropertyListXMLFormat_v1_0;
    id parsed = [NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:&fmt error:nil];
    NSDictionary *rewritten = [parsed isKindOfClass:[NSDictionary class]] ? igimmortal_rewriteSystemVersionDict(parsed) : nil;
    if (!rewritten || rewritten == parsed) return;
    NSData *outData = [NSPropertyListSerialization dataWithPropertyList:rewritten format:fmt options:0 error:nil];
    if (!outData) return;
    gSystemVersionSnapshotData = outData;
    NSString *appSupport = [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES) firstObject];
    if (!appSupport.length) return;
    NSString *dir = [appSupport stringByAppendingPathComponent:@"IGImmortal"];
    NSString *path = [dir stringByAppendingPathComponent:@"SystemVersion.plist"];
    if ([[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil] &&
        [outData writeToFile:path options:(NSDataWritingAtomic | NSDataWritingFileProtectionNone) error:nil]) {
        chmod(path.fileSystemRepresentation, 0644);
        NSURL *snapshotURL = [NSURL fileURLWithPath:path];
        [snapshotURL setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
        snprintf(gSystemVersionSnapshotCStr, sizeof(gSystemVersionSnapshotCStr), "%s", path.fileSystemRepresentation);
    }
}

static BOOL igimmortal_isSystemVersionCPath(const char *path) {
    if (!path) return NO;
    static const char kTarget[] = "/System/Library/CoreServices/SystemVersion.plist";
    const char *p = path;
    const char *t = kTarget;
    while (*p && *t) {
        if (*p == '/') {
            if (*t != '/') return NO;
            while (*p == '/' || (p[0] == '.' && p[1] == '/')) {
                p += (*p == '/') ? 1 : 2;
            }
            t++;
            continue;
        }
        if (*p != *t) return NO;
        p++;
        t++;
    }
    return *p == '\0' && *t == '\0';
}

static FILE *igimmortal_redirectFopen(const char *path, const char *mode, FILE *(*origFn)(const char *, const char *)) {
    FILE *(*fn)(const char *, const char *) = origFn ?: fopen;
    if (gSystemVersionSnapshotCStr[0] != '\0' && path && mode && mode[0] == 'r' && !strchr(mode, '+')) {
        if (igimmortal_isSystemVersionCPath(path)) {
            FILE *file = fn(gSystemVersionSnapshotCStr, mode);
            if (file) return file;
        }
    }
    return fn(path, mode);
}

static FILE *_new_fopen(const char *path, const char *mode) {
    return igimmortal_redirectFopen(path, mode, _orig_fopen);
}

static FILE *_new_fopen_darwin_extsn(const char *path, const char *mode) {
    return igimmortal_redirectFopen(path, mode, _orig_fopen_darwin_extsn ?: _orig_fopen);
}

static CFReadStreamRef _new_CFReadStreamCreateWithFile(CFAllocatorRef alloc, CFURLRef url) {
    if (gSystemVersionSnapshotData && url && igimmortal_isSystemVersionPath((__bridge NSURL *)url)) {
        CFReadStreamRef stream = CFReadStreamCreateWithBytesNoCopy(alloc, gSystemVersionSnapshotData.bytes,
            (CFIndex)gSystemVersionSnapshotData.length, kCFAllocatorNull);
        if (stream) return stream;
    }
    return (_orig_CFReadStreamCreateWithFile ?: CFReadStreamCreateWithFile)(alloc, url);
}

// -------------------------------------------------------------
// Meta FBSharedFramework C hooks
// -------------------------------------------------------------
static NSString * (*_orig_METAOSGetVersionString)(void) = NULL;
static NSString * (*_orig_METAOSBuildGetVersionString)(void) = NULL;
static NSString * (*_orig_METAGetWKWebViewUserAgent)(NSUInteger) = NULL;
static NSString * (*_orig_METAWKWebViewDefaultUserAgentForCurrentApp)(void) = NULL;

static NSString *_new_METAOSGetVersionString(void) {
    igimmortal_initSpoofConfig();
    if (gShouldSpoofNetwork && gNetworkOSVersion.length > 0) {
        return gNetworkOSVersion;
    }
    return _orig_METAOSGetVersionString ? _orig_METAOSGetVersionString() : gRealVersionStr;
}

static NSString *_new_METAOSBuildGetVersionString(void) {
    igimmortal_initSpoofConfig();
    if (gShouldSpoofNetwork && gNetworkOSBuild.length > 0) {
        return gNetworkOSBuild;
    }
    return _orig_METAOSBuildGetVersionString ? _orig_METAOSBuildGetVersionString() : gRealBuildStr;
}

static NSString *_new_METAGetWKWebViewUserAgent(NSUInteger options) {
    NSString *res = _orig_METAGetWKWebViewUserAgent ? _orig_METAGetWKWebViewUserAgent(options) : nil;
    return igimmortal_rewriteUserAgentString(res);
}

static NSString *_new_METAWKWebViewDefaultUserAgentForCurrentApp(void) {
    NSString *res = _orig_METAWKWebViewDefaultUserAgentForCurrentApp ? _orig_METAWKWebViewDefaultUserAgentForCurrentApp() : nil;
    return igimmortal_rewriteUserAgentString(res);
}

static BOOL (*_orig_METADeviceAppearsJailbroken)(void) = NULL;
static BOOL (*_orig_METADeviceIsJailbroken)(void) = NULL;
static BOOL (*_orig_METAOSBuildIsBeta)(void) = NULL;

static BOOL _new_ReturnNO(void) {
    return NO;
}

static int _new_sysctl(int *name, u_int namelen, void *oldp, size_t *oldlenp, void *newp, size_t newlen);
static int _new_sysctlbyname(const char *name, void *oldp, size_t *oldlenp, void *newp, size_t newlen);

static void igimmortal_hookStringArgSetter(Class cls, SEL sel) {
    Method m = igimmortal_resolveInstanceMethod(cls, sel);
    if (!m || method_getNumberOfArguments(m) != 3) return;
    char ret[16] = {0}, a2[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    method_getArgumentType(m, 2, a2, sizeof(a2));
    if (ret[0] != 'v' || a2[0] != '@') return;
    IMP orig = method_getImplementation(m);
    IMP hook = imp_implementationWithBlock(^(id receiver, id val) {
        id rep = [val isKindOfClass:[NSString class]] ? igimmortal_rewriteUserAgentString((NSString *)val) : val;
        ((void (*)(id, SEL, id))orig)(receiver, sel, rep);
    });
    class_replaceMethod(cls, sel, hook, method_getTypeEncoding(m));
}

static void igimmortal_hookStringGetterRewriteUA(Class cls, SEL sel) {
    Method m = igimmortal_resolveInstanceMethod(cls, sel);
    if (!m || method_getNumberOfArguments(m) != 2) return;
    char ret[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    if (ret[0] != '@') return;
    IMP orig = method_getImplementation(m);
    IMP hook = imp_implementationWithBlock(^id(id receiver) {
        id val = ((id (*)(id, SEL))orig)(receiver, sel);
        return [val isKindOfClass:[NSString class]] ? igimmortal_rewriteUserAgentString((NSString *)val) : val;
    });
    class_replaceMethod(cls, sel, hook, method_getTypeEncoding(m));
}

static void igimmortal_hookHeaderDictSetter(Class cls, SEL sel) {
    Method m = igimmortal_resolveInstanceMethod(cls, sel);
    if (!m || method_getNumberOfArguments(m) != 3) return;
    char ret[16] = {0}, a2[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    method_getArgumentType(m, 2, a2, sizeof(a2));
    if (ret[0] != 'v' || a2[0] != '@') return;
    IMP orig = method_getImplementation(m);
    IMP hook = imp_implementationWithBlock(^(id receiver, id val) {
        id rep = [val isKindOfClass:[NSDictionary class]] ? igimmortal_rewriteHeaderDictionary((NSDictionary *)val) : val;
        ((void (*)(id, SEL, id))orig)(receiver, sel, rep);
    });
    class_replaceMethod(cls, sel, hook, method_getTypeEncoding(m));
}

static void igimmortal_hookZeroArgBoolAlwaysNO(Class cls, SEL sel) {
    Method m = igimmortal_resolveInstanceMethod(cls, sel);
    if (!m || method_getNumberOfArguments(m) != 2) return;
    char ret[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    if (!igimmortal_isBoolEncoding(ret[0])) return;
    IMP hook = imp_implementationWithBlock(^BOOL(id receiver) {
        return NO;
    });
    class_replaceMethod(cls, sel, hook, method_getTypeEncoding(m));
}

static NSError *igimmortal_appAttestUnsupportedError(void) {
    // DCErrorDomain / DCErrorFeatureUnsupported (1)
    return [NSError errorWithDomain:@"com.apple.devicecheck.error" code:1 userInfo:nil];
}

static void igimmortal_installIntegrityAndTelemetryHooks(const char *logTag) {
    igimmortal_initSpoofConfig();

    // Rewrite WKWebView and Meta in-app browser User-Agent setters so OS version matches the spoofed version.
    Class wkCls = NSClassFromString(@"WKWebView");
    if (wkCls) {
        igimmortal_hookStringArgSetter(wkCls, NSSelectorFromString(@"setCustomUserAgent:"));
    }
    Class wkCfgCls = NSClassFromString(@"WKWebViewConfiguration");
    if (wkCfgCls) {
        igimmortal_hookStringArgSetter(wkCfgCls, NSSelectorFromString(@"setApplicationNameForUserAgent:"));
    }
    Class fbWKCls = NSClassFromString(@"FBWKWebView");
    if (fbWKCls) {
        igimmortal_hookStringArgSetter(fbWKCls, NSSelectorFromString(@"setCustomUserAgent:"));
    }
    Class fbWVProvCls = NSClassFromString(@"FBWebViewProvider");
    if (fbWVProvCls) {
        igimmortal_hookStringArgSetter(fbWVProvCls, NSSelectorFromString(@"setDefaultUserAgent:"));
    }
    Class fbWKAdaptorCls = NSClassFromString(@"FBWKWebViewDelegateAdaptor");
    if (fbWKAdaptorCls) {
        igimmortal_hookStringArgSetter(fbWKAdaptorCls, NSSelectorFromString(@"setUserAgent:"));
    }
    Class fbGraphConnCls = NSClassFromString(@"FBSDKGraphRequestConnection");
    if (fbGraphConnCls) {
        igimmortal_hookStringGetterRewriteUA(fbGraphConnCls, NSSelectorFromString(@"userAgent"));
    }

    // Rewrite session-level HTTPAdditionalHeaders (handles NSURLSessionConfiguration class cluster).
    Class nscfSessionCfgCls = NSClassFromString(@"__NSCFURLSessionConfiguration");
    if (nscfSessionCfgCls) {
        igimmortal_hookHeaderDictSetter(nscfSessionCfgCls, NSSelectorFromString(@"setHTTPAdditionalHeaders:"));
    }
    Class urlSessionCfgCls = NSClassFromString(@"NSURLSessionConfiguration");
    if (urlSessionCfgCls && urlSessionCfgCls != nscfSessionCfgCls) {
        igimmortal_hookHeaderDictSetter(urlSessionCfgCls, NSSelectorFromString(@"setHTTPAdditionalHeaders:"));
    }

    // Spoof FBSDKAppEventsDeviceInfo OS version (otherwise reads real UIDevice.systemVersion into App Events extinfo).
    Class appEventsDevCls = NSClassFromString(@"FBSDKAppEventsDeviceInfo");
    if (appEventsDevCls) {
        SEL getSysVerSel = NSSelectorFromString(@"sysVersion");
        Method gm = igimmortal_resolveInstanceMethod(appEventsDevCls, getSysVerSel);
        if (gm && method_getNumberOfArguments(gm) == 2) {
            char ret[16] = {0};
            method_getReturnType(gm, ret, sizeof(ret));
            if (ret[0] == '@') {
                IMP orig = method_getImplementation(gm);
                IMP hook = imp_implementationWithBlock(^id(id receiver) {
                    id val = ((id (*)(id, SEL))orig)(receiver, getSysVerSel);
                    igimmortal_initSpoofConfig();
                    if (gShouldSpoofNetwork && gNetworkOSVersion.length > 0 && val != nil) {
                        return gNetworkOSVersion;
                    }
                    return val;
                });
                class_replaceMethod(appEventsDevCls, getSysVerSel, hook, method_getTypeEncoding(gm));
            }
        }
        SEL setSysVerSel = NSSelectorFromString(@"setSysVersion:");
        Method sm = igimmortal_resolveInstanceMethod(appEventsDevCls, setSysVerSel);
        if (sm && method_getNumberOfArguments(sm) == 3) {
            char ret[16] = {0}, a2[16] = {0};
            method_getReturnType(sm, ret, sizeof(ret));
            method_getArgumentType(sm, 2, a2, sizeof(a2));
            if (ret[0] == 'v' && a2[0] == '@') {
                IMP orig = method_getImplementation(sm);
                IMP hook = imp_implementationWithBlock(^(id receiver, id sysVer) {
                    igimmortal_initSpoofConfig();
                    id rep = (gShouldSpoofNetwork && gNetworkOSVersion.length > 0 && sysVer != nil) ? gNetworkOSVersion : sysVer;
                    ((void (*)(id, SEL, id))orig)(receiver, setSysVerSel, rep);
                });
                class_replaceMethod(appEventsDevCls, setSysVerSel, hook, method_getTypeEncoding(sm));
            }
        }
    }

    // Suppress direct opendir("/bin") jailbreak check in FBFamilyDeviceIDReportInternal.
    Class famDevCls = NSClassFromString(@"FBFamilyDeviceIDReportInternal");
    if (famDevCls) {
        igimmortal_hookZeroArgBoolAlwaysNO(famDevCls, NSSelectorFromString(@"FBFamilyIDDeviceIsJailbroken"));
    }

    // Suppress Apple DCAppAttestService (including cached-key paths) so real SEP iOS version is never leaked via X.509 attestation.
    Class dcCls = NSClassFromString(@"DCAppAttestService");
    if (dcCls) {
        igimmortal_hookZeroArgBoolWhenSpoofing(dcCls, NSSelectorFromString(@"isSupported"));

        SEL genKeySel = NSSelectorFromString(@"generateKeyWithCompletionHandler:");
        Method gkm = igimmortal_resolveInstanceMethod(dcCls, genKeySel);
        if (gkm && method_getNumberOfArguments(gkm) == 3) {
            char ret[16] = {0}, a2[16] = {0};
            method_getReturnType(gkm, ret, sizeof(ret));
            method_getArgumentType(gkm, 2, a2, sizeof(a2));
            if (ret[0] == 'v' && a2[0] == '@') {
                IMP orig = method_getImplementation(gkm);
                IMP hook = imp_implementationWithBlock(^(id receiver, void (^completion)(NSString *, NSError *)) {
                    igimmortal_initSpoofConfig();
                    if (gShouldSpoofNetwork) {
                        if (completion) completion(nil, igimmortal_appAttestUnsupportedError());
                        return;
                    }
                    ((void (*)(id, SEL, id))orig)(receiver, genKeySel, completion);
                });
                class_replaceMethod(dcCls, genKeySel, hook, method_getTypeEncoding(gkm));
            }
        }

        NSArray<NSString *> *attestSels = @[
            @"attestKey:clientDataHash:completionHandler:",
            @"generateAssertion:clientDataHash:completionHandler:"
        ];
        for (NSString *selStr in attestSels) {
            SEL aSel = NSSelectorFromString(selStr);
            Method am = igimmortal_resolveInstanceMethod(dcCls, aSel);
            if (am && method_getNumberOfArguments(am) == 5) {
                char ret[16] = {0}, a2[16] = {0}, a3[16] = {0}, a4[16] = {0};
                method_getReturnType(am, ret, sizeof(ret));
                method_getArgumentType(am, 2, a2, sizeof(a2));
                method_getArgumentType(am, 3, a3, sizeof(a3));
                method_getArgumentType(am, 4, a4, sizeof(a4));
                if (ret[0] == 'v' && a2[0] == '@' && a3[0] == '@' && a4[0] == '@') {
                    IMP orig = method_getImplementation(am);
                    IMP hook = imp_implementationWithBlock(^(id receiver, id keyId, id clientHash, void (^completion)(NSData *, NSError *)) {
                        igimmortal_initSpoofConfig();
                        if (gShouldSpoofNetwork) {
                            if (completion) completion(nil, igimmortal_appAttestUnsupportedError());
                            return;
                        }
                        ((void (*)(id, SEL, id, id, id))orig)(receiver, aSel, keyId, clientHash, completion);
                    });
                    class_replaceMethod(dcCls, aSel, hook, method_getTypeEncoding(am));
                }
            }
        }
    }

    // Spoof METATerminationReporterTerminationReportMetricData OS version telemetry if dynamic accessors exist.
    Class termCls = NSClassFromString(@"METATerminationReporterTerminationReportMetricData");
    if (termCls) {
        NSArray<NSString *> *verGetters = @[@"osVersion", @"nextOSVersion"];
        for (NSString *g in verGetters) {
            SEL gSel = NSSelectorFromString(g);
            Method gm = igimmortal_resolveInstanceMethod(termCls, gSel);
            if (gm && method_getNumberOfArguments(gm) == 2) {
                char ret[16] = {0};
                method_getReturnType(gm, ret, sizeof(ret));
                if (ret[0] == '@') {
                    IMP orig = method_getImplementation(gm);
                    IMP hook = imp_implementationWithBlock(^id(id receiver) {
                        id val = ((id (*)(id, SEL))orig)(receiver, gSel);
                        igimmortal_initSpoofConfig();
                        if (gShouldSpoofNetwork && gNetworkOSVersion.length > 0 && (![g isEqualToString:@"nextOSVersion"] || val != nil)) {
                            return gNetworkOSVersion;
                        }
                        return val;
                    });
                    class_replaceMethod(termCls, gSel, hook, method_getTypeEncoding(gm));
                }
            }
        }
        SEL setNextSel = NSSelectorFromString(@"setNextOSVersion:");
        Method snm = igimmortal_resolveInstanceMethod(termCls, setNextSel);
        if (snm && method_getNumberOfArguments(snm) == 3) {
            char ret[16] = {0}, a2[16] = {0};
            method_getReturnType(snm, ret, sizeof(ret));
            method_getArgumentType(snm, 2, a2, sizeof(a2));
            if (ret[0] == 'v' && a2[0] == '@') {
                IMP orig = method_getImplementation(snm);
                IMP hook = imp_implementationWithBlock(^(id receiver, id nextVer) {
                    igimmortal_initSpoofConfig();
                    id rep = (gShouldSpoofNetwork && gNetworkOSVersion.length > 0 && nextVer != nil) ? gNetworkOSVersion : nextVer;
                    ((void (*)(id, SEL, id))orig)(receiver, setNextSel, rep);
                });
                class_replaceMethod(termCls, setNextSel, hook, method_getTypeEncoding(snm));
            }
        }
    }

    NSLog(@"[%s] Installed App Attest, WebView UA and telemetry hooks", logTag);
}

static void igimmortal_prepareCoreRuntime(const char *logTag) {
    igimmortal_initSpoofConfig();
    igimmortal_prepareSystemVersionSnapshot();

    NSString *bundlePath = [[NSBundle mainBundle] bundlePath];
    NSString *fbSharedPath = [bundlePath stringByAppendingPathComponent:@"Frameworks/FBSharedFramework.framework/FBSharedFramework"];
    if (!dlopen([fbSharedPath UTF8String], RTLD_LAZY)) {
        NSLog(@"[%s] FBSharedFramework could not be loaded: %s", logTag, dlerror());
    }
}

static void igimmortal_writeVerificationReportIfRequested(void) {
    NSString *marker = [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/IGImmortal.verify"];
    if (access(marker.fileSystemRepresentation, F_OK) != 0) return;

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(2 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        NSMutableString *rep = [NSMutableString string];
        [rep appendFormat:@"IGImmortal v%s verification\n", IGIMMORTAL_VERSION];
        [rep appendFormat:@"real_os=%@ (%@) machine=%@\n", gRealVersionStr, gRealBuildStr, gDeviceMachine];
        [rep appendFormat:@"spoof_active=%d target_os=%@ (%@) profile=%ld source=%@\n",
         gShouldSpoofNetwork ? 1 : 0, gNetworkOSVersion, gNetworkOSBuild, (long)gSpoofProfile, gSpoofSource ?: @"none"];

        NSOperatingSystemVersion osVer = NSProcessInfo.processInfo.operatingSystemVersion;
        [rep appendFormat:@"runtime_processinfo=%ld.%ld.%ld\n", (long)osVer.majorVersion, (long)osVer.minorVersion, (long)osVer.patchVersion];
        [rep appendFormat:@"runtime_uidevice=%@\n", UIDevice.currentDevice.systemVersion];

        char buf[128] = {0};
        size_t len = sizeof(buf);
        if (sysctlbyname("kern.osversion", buf, &len, NULL, 0) == 0) {
            [rep appendFormat:@"sysctl_kern_osversion=%s\n", buf];
        }
        memset(buf, 0, sizeof(buf));
        len = sizeof(buf);
        if (sysctlbyname("kern.osproductversion", buf, &len, NULL, 0) == 0) {
            [rep appendFormat:@"sysctl_kern_osproductversion=%s\n", buf];
        }

        NSDictionary *sv = [NSDictionary dictionaryWithContentsOfFile:@"/System/Library/CoreServices/SystemVersion.plist"];
        [rep appendFormat:@"plist_ProductVersion=%@ plist_ProductBuildVersion=%@\n", sv[@"ProductVersion"], sv[@"ProductBuildVersion"]];

        NSString *(*fnOSVer)(void) = (NSString *(*)(void))dlsym(RTLD_DEFAULT, "METAOSGetVersionString");
        NSString *(*fnOSBuild)(void) = (NSString *(*)(void))dlsym(RTLD_DEFAULT, "METAOSBuildGetVersionString");
        NSString *(*fnWKDefaultUA)(void) = (NSString *(*)(void))dlsym(RTLD_DEFAULT, "METAWKWebViewDefaultUserAgentForCurrentApp");
        NSString *(*fnWKGetUA)(NSUInteger) = (NSString *(*)(NSUInteger))dlsym(RTLD_DEFAULT, "METAGetWKWebViewUserAgent");
        BOOL (*fnAppearsJB)(void) = (BOOL (*)(void))dlsym(RTLD_DEFAULT, "METADeviceAppearsJailbroken");
        BOOL (*fnIsJB)(void) = (BOOL (*)(void))dlsym(RTLD_DEFAULT, "METADeviceIsJailbroken");
        BOOL (*fnIsBeta)(void) = (BOOL (*)(void))dlsym(RTLD_DEFAULT, "METAOSBuildIsBeta");
        NSString *(*fnStaticUA)(Class) = (NSString *(*)(Class))dlsym(RTLD_DEFAULT, "+<IGUserAgent staticAPIRequestString>");
        id (*fnSharedUA)(Class) = (id (*)(Class))dlsym(RTLD_DEFAULT, "+<IGUserAgent sharedUserAgent>");
        NSString *(*fnWebViewUA)(id) = (NSString *(*)(id))dlsym(RTLD_DEFAULT, "-<IGUserAgent webViewString>");
        NSString *(*fnMqttUA)(id) = (NSString *(*)(id))dlsym(RTLD_DEFAULT, "-<IGUserAgent MQTTString>");

        [rep appendFormat:@"METAOSGetVersionString=%@\n", fnOSVer ? fnOSVer() : @"(missing)"];
        [rep appendFormat:@"METAOSBuildGetVersionString=%@\n", fnOSBuild ? fnOSBuild() : @"(missing)"];
        [rep appendFormat:@"METADeviceAppearsJailbroken=%d\n", fnAppearsJB ? (fnAppearsJB() ? 1 : 0) : -1];
        [rep appendFormat:@"METADeviceIsJailbroken=%d\n", fnIsJB ? (fnIsJB() ? 1 : 0) : -1];
        [rep appendFormat:@"METAOSBuildIsBeta=%d\n", fnIsBeta ? (fnIsBeta() ? 1 : 0) : -1];
        [rep appendFormat:@"METAWKWebViewDefaultUserAgentForCurrentApp=%@\n", fnWKDefaultUA ? fnWKDefaultUA() : @"(missing)"];
        [rep appendFormat:@"METAGetWKWebViewUserAgent=%@\n", fnWKGetUA ? fnWKGetUA(9) : @"(missing)"];

        Class uaCls = NSClassFromString(@"IGUserAgent");
        if (uaCls && fnStaticUA) {
            [rep appendFormat:@"IGUserAgent_staticAPIRequestString=%@\n", fnStaticUA(uaCls)];
        } else {
            [rep appendString:@"IGUserAgent_staticAPIRequestString=(missing)\n"];
        }
        if (uaCls && fnSharedUA) {
            id sharedUA = fnSharedUA(uaCls);
            [rep appendFormat:@"IGUserAgent_shared_webViewString=%@\n", (sharedUA && fnWebViewUA) ? fnWebViewUA(sharedUA) : @"(missing)"];
            [rep appendFormat:@"IGUserAgent_shared_MQTTString=%@\n", (sharedUA && fnMqttUA) ? fnMqttUA(sharedUA) : @"(missing)"];
        }

        Class appEventsDevCls = NSClassFromString(@"FBSDKAppEventsDeviceInfo");
        if (appEventsDevCls && [appEventsDevCls respondsToSelector:NSSelectorFromString(@"shared")]) {
            id devInfo = ((id (*)(id, SEL))objc_msgSend)(appEventsDevCls, NSSelectorFromString(@"shared"));
            SEL sysVerSel = NSSelectorFromString(@"sysVersion");
            id sysVer = (devInfo && [devInfo respondsToSelector:sysVerSel]) ? ((id (*)(id, SEL))objc_msgSend)(devInfo, sysVerSel) : @"(missing)";
            [rep appendFormat:@"FBSDKAppEventsDeviceInfo_sysVersion=%@\n", sysVer ?: @"(nil)"];
        }

        Class famDevCls = NSClassFromString(@"FBFamilyDeviceIDReportInternal");
        if (famDevCls) {
            SEL famJbSel = NSSelectorFromString(@"FBFamilyIDDeviceIsJailbroken");
            Method fm = class_getInstanceMethod(famDevCls, famJbSel);
            if (fm) {
                BOOL jb = ((BOOL (*)(id, SEL))method_getImplementation(fm))(nil, famJbSel);
                [rep appendFormat:@"FBFamilyIDDeviceIsJailbroken=%d\n", jb ? 1 : 0];
            }
        }

        Class dcCls = NSClassFromString(@"DCAppAttestService");
        if (dcCls && [dcCls respondsToSelector:@selector(sharedService)]) {
            id svc = ((id (*)(id, SEL))objc_msgSend)(dcCls, @selector(sharedService));
            BOOL sup = svc && [svc respondsToSelector:@selector(isSupported)] ? ((BOOL (*)(id, SEL))objc_msgSend)(svc, @selector(isSupported)) : NO;
            [rep appendFormat:@"DCAppAttestService_isSupported=%d\n", sup ? 1 : 0];
        }

        NSMutableURLRequest *sampleReq = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:@"https://i.instagram.com/"]];
        NSString *sampleHeaderUA = [NSString stringWithFormat:@"Instagram 385.0.0 (iPhone14,2; iOS %@; en_US)",
                                    [gRealVersionStr stringByReplacingOccurrencesOfString:@"." withString:@"_"]];
        [sampleReq setAllHTTPHeaderFields:@{@"User-Agent": sampleHeaderUA}];
        [rep appendFormat:@"HTTPHeader_batch_rewritten=%@\n", [sampleReq valueForHTTPHeaderField:@"User-Agent"] ?: @"(nil)"];

        NSString *outPath = [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/IGImmortal_verify.txt"];
        [rep writeToFile:outPath atomically:YES encoding:NSUTF8StringEncoding error:nil];
    });
}

static void igimmortal_installCoreRuntimeHooks(const char *logTag) {
    igimmortal_installIntegrityAndTelemetryHooks(logTag);

    _orig_sysctlbyname = (int (*)(const char *, void *, size_t *, void *, size_t))dlsym(RTLD_NEXT, "sysctlbyname");
    _orig_sysctl = (int (*)(int *, u_int, void *, size_t *, void *, size_t))dlsym(RTLD_NEXT, "sysctl");
    _orig_fopen = (FILE *(*)(const char *, const char *))dlsym(RTLD_NEXT, "fopen");
    _orig_fopen_darwin_extsn = (FILE *(*)(const char *, const char *))dlsym(RTLD_NEXT, "fopen$DARWIN_EXTSN") ?: _orig_fopen;
    _orig_CFReadStreamCreateWithFile = (CFReadStreamRef (*)(CFAllocatorRef, CFURLRef))dlsym(RTLD_NEXT, "CFReadStreamCreateWithFile");
    _orig_METAOSGetVersionString = (NSString *(*)(void))dlsym(RTLD_DEFAULT, "METAOSGetVersionString");
    _orig_METAOSBuildGetVersionString = (NSString *(*)(void))dlsym(RTLD_DEFAULT, "METAOSBuildGetVersionString");
    _orig_METAGetWKWebViewUserAgent = (NSString *(*)(NSUInteger))dlsym(RTLD_DEFAULT, "METAGetWKWebViewUserAgent");
    _orig_METAWKWebViewDefaultUserAgentForCurrentApp = (NSString *(*)(void))dlsym(RTLD_DEFAULT, "METAWKWebViewDefaultUserAgentForCurrentApp");

    IGHookFnPtr inlineHook = NULL;
#ifdef IGIMMORTAL_JAILED
    inlineHook = (IGHookFnPtr)dlsym(RTLD_DEFAULT, "MSHookFunction");
#else
    inlineHook = (IGHookFnPtr)&MSHookFunction;
#endif

    if (inlineHook) {
        igimmortal_safelyHookSymbol("sysctlbyname", (void *)&_new_sysctlbyname, (void **)&_orig_sysctlbyname, inlineHook, logTag);
        igimmortal_safelyHookSymbol("sysctl", (void *)&_new_sysctl, (void **)&_orig_sysctl, inlineHook, logTag);
        void *fopenSym = dlsym(RTLD_DEFAULT, "fopen");
        void *fopenExtsnSym = dlsym(RTLD_DEFAULT, "fopen$DARWIN_EXTSN");
        igimmortal_safelyHookSymbol("fopen", (void *)&_new_fopen, (void **)&_orig_fopen, inlineHook, logTag);
        if (fopenExtsnSym && fopenExtsnSym != fopenSym) {
            igimmortal_safelyHookSymbol("fopen$DARWIN_EXTSN", (void *)&_new_fopen_darwin_extsn, (void **)&_orig_fopen_darwin_extsn, inlineHook, logTag);
        } else {
            _orig_fopen_darwin_extsn = _orig_fopen;
        }
        igimmortal_safelyHookSymbol("CFReadStreamCreateWithFile", (void *)&_new_CFReadStreamCreateWithFile, (void **)&_orig_CFReadStreamCreateWithFile, inlineHook, logTag);
        igimmortal_safelyHookSymbol("METAOSGetVersionString", (void *)&_new_METAOSGetVersionString, (void **)&_orig_METAOSGetVersionString, inlineHook, logTag);
        igimmortal_safelyHookSymbol("FBDeviceSystemVersion", (void *)&_new_METAOSGetVersionString, (void **)&_orig_METAOSGetVersionString, inlineHook, logTag);
        igimmortal_safelyHookSymbol("METAOSBuildGetVersionString", (void *)&_new_METAOSBuildGetVersionString, (void **)&_orig_METAOSBuildGetVersionString, inlineHook, logTag);
        igimmortal_safelyHookSymbol("METAGetWKWebViewUserAgent", (void *)&_new_METAGetWKWebViewUserAgent, (void **)&_orig_METAGetWKWebViewUserAgent, inlineHook, logTag);
        igimmortal_safelyHookSymbol("METAWKWebViewDefaultUserAgentForCurrentApp", (void *)&_new_METAWKWebViewDefaultUserAgentForCurrentApp, (void **)&_orig_METAWKWebViewDefaultUserAgentForCurrentApp, inlineHook, logTag);
        igimmortal_safelyHookSymbol("METADeviceAppearsJailbroken", (void *)&_new_ReturnNO, (void **)&_orig_METADeviceAppearsJailbroken, inlineHook, logTag);
        igimmortal_safelyHookSymbol("METADeviceIsJailbroken", (void *)&_new_ReturnNO, (void **)&_orig_METADeviceIsJailbroken, inlineHook, logTag);
        igimmortal_safelyHookSymbol("METAOSBuildIsBeta", (void *)&_new_ReturnNO, (void **)&_orig_METAOSBuildIsBeta, inlineHook, logTag);
    } else {
        NSLog(@"[%s] MSHookFunction unavailable; relying on GOT rebinding only", logTag);
    }

    struct igimmortal_rebinding rebindings[] = {
        {"sysctlbyname", (void *)&_new_sysctlbyname, (void **)&_orig_sysctlbyname},
        {"sysctl", (void *)&_new_sysctl, (void **)&_orig_sysctl},
        {"fopen", (void *)&_new_fopen, (void **)&_orig_fopen},
        {"fopen$DARWIN_EXTSN", (void *)&_new_fopen_darwin_extsn, (void **)&_orig_fopen_darwin_extsn},
        {"CFReadStreamCreateWithFile", (void *)&_new_CFReadStreamCreateWithFile, (void **)&_orig_CFReadStreamCreateWithFile},
        {"METAOSGetVersionString", (void *)&_new_METAOSGetVersionString, (void **)&_orig_METAOSGetVersionString},
        {"FBDeviceSystemVersion", (void *)&_new_METAOSGetVersionString, (void **)&_orig_METAOSGetVersionString},
        {"METAOSBuildGetVersionString", (void *)&_new_METAOSBuildGetVersionString, (void **)&_orig_METAOSBuildGetVersionString},
        {"METAGetWKWebViewUserAgent", (void *)&_new_METAGetWKWebViewUserAgent, (void **)&_orig_METAGetWKWebViewUserAgent},
        {"METAWKWebViewDefaultUserAgentForCurrentApp", (void *)&_new_METAWKWebViewDefaultUserAgentForCurrentApp, (void **)&_orig_METAWKWebViewDefaultUserAgentForCurrentApp},
        {"METADeviceAppearsJailbroken", (void *)&_new_ReturnNO, (void **)&_orig_METADeviceAppearsJailbroken},
        {"METADeviceIsJailbroken", (void *)&_new_ReturnNO, (void **)&_orig_METADeviceIsJailbroken},
        {"METAOSBuildIsBeta", (void *)&_new_ReturnNO, (void **)&_orig_METAOSBuildIsBeta}
    };
    atomic_thread_fence(memory_order_release);
    igimmortal_rebind_symbols(rebindings, sizeof(rebindings) / sizeof(rebindings[0]));

    NSLog(@"[%s] Active spoof: network=%@ (%@), runtime=%@ (%@)", logTag, gNetworkOSVersion, gNetworkOSBuild, gRealVersionStr, gDeviceMachine);
    igimmortal_writeVerificationReportIfRequested();
}

// Pure-C sysctl wrappers.
static int igimmortal_writeSysctlString(const char *str, void *oldp, size_t *oldlenp) {
    if (!oldlenp) {
        errno = EFAULT;
        return -1;
    }
    size_t len = strlen(str) + 1;
    if (!oldp) {
        *oldlenp = len;
        return 0;
    }
    size_t copied = (*oldlenp < len) ? *oldlenp : len;
    memcpy(oldp, str, copied);
    *oldlenp = copied;
    if (copied < len) {
        errno = ENOMEM;
        return -1;
    }
    return 0;
}

static int _new_sysctl(int *name, u_int namelen, void *oldp, size_t *oldlenp, void *newp, size_t newlen) {
    if (gShouldSpoofNetwork && !newp && newlen == 0 && name && gBuildVersionMIBLen &&
        namelen == gBuildVersionMIBLen && !memcmp(name, gBuildVersionMIB, namelen * sizeof(int)))
        return igimmortal_writeSysctlString(gNetworkOSBuildCStr, oldp, oldlenp);
    return (_orig_sysctl ?: sysctl)(name, namelen, oldp, oldlenp, newp, newlen);
}

static int _new_sysctlbyname(const char *name, void *oldp, size_t *oldlenp, void *newp, size_t newlen) {
    if (gShouldSpoofNetwork && !newp && newlen == 0 && name && !strcmp(name, "kern.osversion"))
        return igimmortal_writeSysctlString(gNetworkOSBuildCStr, oldp, oldlenp);
    return (_orig_sysctlbyname ?: sysctlbyname)(name, oldp, oldlenp, newp, newlen);
}
