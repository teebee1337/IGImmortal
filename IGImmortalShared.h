#pragma once
#ifdef __OBJC__
#import <Foundation/Foundation.h>
#else
#include <stdbool.h>
#ifndef BOOL
typedef bool BOOL;
#endif
#ifndef YES
#define YES true
#endif
#ifndef NO
#define NO false
#endif
#endif
#include <string.h>

#define IGIMMORTAL_VERSION "1.0.0"

static inline BOOL igimmortal_cstrHasPrefix(const char *s, const char *prefix) {
    return s && prefix && strncmp(s, prefix, strlen(prefix)) == 0;
}

static inline BOOL igimmortal_cstrEquals(const char *s, const char *target) {
    return s && target && strcmp(s, target) == 0;
}

static inline BOOL igimmortal_cstrMatchesAnyPrefix(const char *s, const char *const *prefixes, size_t count) {
    for (size_t i = 0; i < count; i++) {
        if (igimmortal_cstrHasPrefix(s, prefixes[i])) return YES;
    }
    return NO;
}

static inline BOOL igimmortal_cstrMatchesAnyExact(const char *s, const char *const *exact, size_t count) {
    for (size_t i = 0; i < count; i++) {
        if (igimmortal_cstrEquals(s, exact[i])) return YES;
    }
    return NO;
}

// Pure-C spoof selector (safe in arm64e PreferenceBundles built with -fno-constant-cfstrings).
// profile: 0 = Auto (device-matched latest patched OS), 1 = Safe (latest patched build on the real major branch)
static inline void igimmortal_selectSpoofTargetC(const char *machine, long realMajor, long profile,
                                                 const char **outVersion, const char **outBuild) {
    static const char *const kV15  = "15.8.8",  *const kB15  = "19H422";
    static const char *const kV16  = "16.7.16", *const kB16  = "20H392";
    static const char *const kV17p = "17.7.12", *const kB17p = "21H472";
    static const char *const kV17  = "17.7.2",  *const kB17  = "21H221";
    static const char *const kV18  = "18.7.13", *const kB18  = "22H401";
    static const char *const kV26p = "26.7.5",  *const kB26p = "23H250";
    static const char *const kV26  = "26.7.3",  *const kB26  = "23H131";
    static const char *const kV27  = "27.3.1",  *const kB27  = "24C101";

    static const char *const kIPad17Exact[] = {"iPad7,1", "iPad7,2", "iPad7,3", "iPad7,4", "iPad7,5", "iPad7,6"};
    static const char *const kIPad26Prefixes[] = {"iPad11,"};
    static const char *const kIPad26Exact[] = {"iPad8,1", "iPad8,2", "iPad8,3", "iPad8,4", "iPad8,5", "iPad8,6", "iPad8,7", "iPad8,8"};
    static const char *const kV15Prefixes[] = {"iPhone8,", "iPhone9,", "iPod9,", "iPad5,"};
    static const char *const kV16Prefixes[] = {"iPhone10,"};
    static const char *const kV16Exact[] = {"iPad6,3", "iPad6,4", "iPad6,7", "iPad6,8", "iPad6,11", "iPad6,12"};
    static const char *const kV18Prefixes[] = {"iPhone11,"};
    static const char *const kV18Exact[] = {"iPad7,11", "iPad7,12"};
    static const char *const kV27Prefixes[] = {
        "iPhone12,", "iPhone13,", "iPhone14,", "iPhone15,", "iPhone16,",
        "iPhone17,", "iPhone18,", "iPhone19,", "iPad8,", "iPad12,",
        "iPad13,", "iPad14,", "iPad15,", "iPad16,", "iPad17,"
    };

    const char *m = machine ? machine : "";
    BOOL iPadOS17Cap = igimmortal_cstrMatchesAnyExact(m, kIPad17Exact, sizeof(kIPad17Exact) / sizeof(kIPad17Exact[0]));
    BOOL iPadOS26Cap = igimmortal_cstrMatchesAnyPrefix(m, kIPad26Prefixes, sizeof(kIPad26Prefixes) / sizeof(kIPad26Prefixes[0])) ||
                       igimmortal_cstrMatchesAnyExact(m, kIPad26Exact, sizeof(kIPad26Exact) / sizeof(kIPad26Exact[0]));
    const char *version = kV27, *build = kB27;

    if (profile == 1) {
        if (realMajor <= 15)                     { version = kV15; build = kB15; }
        else if (realMajor == 16)                { version = kV16; build = kB16; }
        else if (realMajor == 17)                { version = iPadOS17Cap ? kV17p : kV17; build = iPadOS17Cap ? kB17p : kB17; }
        else if (realMajor == 18)                { version = kV18; build = kB18; }
        else if (realMajor == 26)                { version = iPadOS26Cap ? kV26p : kV26; build = iPadOS26Cap ? kB26p : kB26; }
        else if (iPadOS26Cap)                    { version = kV26p; build = kB26p; }
        else                                     { version = kV27; build = kB27; }
    } else if (igimmortal_cstrMatchesAnyPrefix(m, kV15Prefixes, sizeof(kV15Prefixes) / sizeof(kV15Prefixes[0]))) {
        version = kV15; build = kB15;
    } else if (igimmortal_cstrMatchesAnyPrefix(m, kV16Prefixes, sizeof(kV16Prefixes) / sizeof(kV16Prefixes[0])) ||
               igimmortal_cstrMatchesAnyExact(m, kV16Exact, sizeof(kV16Exact) / sizeof(kV16Exact[0]))) {
        version = kV16; build = kB16;
    } else if (iPadOS17Cap) {
        version = kV17p; build = kB17p;
    } else if (igimmortal_cstrMatchesAnyPrefix(m, kV18Prefixes, sizeof(kV18Prefixes) / sizeof(kV18Prefixes[0])) ||
               igimmortal_cstrMatchesAnyExact(m, kV18Exact, sizeof(kV18Exact) / sizeof(kV18Exact[0]))) {
        version = kV18; build = kB18;
    } else if (iPadOS26Cap) {
        version = kV26p; build = kB26p;
    } else if (igimmortal_cstrMatchesAnyPrefix(m, kV27Prefixes, sizeof(kV27Prefixes) / sizeof(kV27Prefixes[0]))) {
        version = kV27; build = kB27;
    } else if (realMajor >= 17) {
        version = kV27; build = kB27;
    } else if (realMajor == 16) {
        version = kV16; build = kB16;
    } else {
        version = kV15; build = kB15;
    }
    if (outVersion) *outVersion = version;
    if (outBuild) *outBuild = build;
}

#ifdef __OBJC__

static inline void igimmortal_selectSpoofTarget(NSString *machine, NSInteger realMajor, NSInteger profile,
                                                NSString * __autoreleasing *outVersion,
                                                NSString * __autoreleasing *outBuild) {
    const char *v = NULL, *b = NULL;
    igimmortal_selectSpoofTargetC(machine ? machine.UTF8String : "", (long)realMajor, (long)profile, &v, &b);
    if (outVersion) *outVersion = v ? [NSString stringWithUTF8String:v] : nil;
    if (outBuild) *outBuild = b ? [NSString stringWithUTF8String:b] : nil;
}

static inline BOOL igimmortal_isValidSpoofOverride(NSString *version, NSString *build) {
    if (![version isKindOfClass:[NSString class]] || ![build isKindOfClass:[NSString class]]) return NO;
    NSCharacterSet *ws = [NSCharacterSet whitespaceAndNewlineCharacterSet];
    NSString *v = [version stringByTrimmingCharactersInSet:ws];
    NSString *b = [build stringByTrimmingCharactersInSet:ws];
    if (v.length < 3 || v.length > 16 || b.length < 4 || b.length > 16) return NO;
    BOOL sawDot = NO;
    unichar prev = 0;
    for (NSUInteger i = 0; i < v.length; i++) {
        unichar c = [v characterAtIndex:i];
        BOOL isDigit = (c >= '0' && c <= '9');
        if (c == '.') {
            if (i == 0 || i == v.length - 1 || prev == '.') return NO;
            sawDot = YES;
        } else if (!isDigit) {
            return NO;
        }
        prev = c;
    }
    if (!sawDot) return NO;
    for (NSUInteger i = 0; i < b.length; i++) {
        unichar c = [b characterAtIndex:i];
        BOOL ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        if (!ok) return NO;
    }
    return YES;
}

static inline NSString *igimmortal_spoofOverrideFilePath(void) {
    return [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/IGImmortal.spoof"];
}

static inline BOOL igimmortal_isUsableSpoofOverride(NSString *version, NSString *build, NSString *realVersion) {
    if (!igimmortal_isValidSpoofOverride(version, build)) return NO;
    NSCharacterSet *ws = [NSCharacterSet whitespaceAndNewlineCharacterSet];
    NSString *v = [version stringByTrimmingCharactersInSet:ws];
    NSString *b = [build stringByTrimmingCharactersInSet:ws];
    if ([b lengthOfBytesUsingEncoding:NSUTF8StringEncoding] >= 32) return NO;
    BOOL realIsNumeric = (realVersion.length > 0 && [realVersion characterAtIndex:0] >= '0' && [realVersion characterAtIndex:0] <= '9');
    if (realIsNumeric && [v compare:realVersion options:NSNumericSearch] == NSOrderedAscending) return NO;
    return YES;
}

static inline BOOL igimmortal_readFileSpoofOverride(NSString * __autoreleasing *outVersion, NSString * __autoreleasing *outBuild) {
    NSString *overridePath = igimmortal_spoofOverrideFilePath();
    NSString *fileText = [NSString stringWithContentsOfFile:overridePath encoding:NSUTF8StringEncoding error:nil];
    if (!fileText.length) return NO;
    NSArray<NSString *> *parts = [fileText componentsSeparatedByCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    NSMutableArray<NSString *> *tokens = [NSMutableArray arrayWithCapacity:2];
    for (NSString *p in parts) {
        if (p.length > 0) {
            [tokens addObject:p];
            if (tokens.count == 2) break;
        }
    }
    if (tokens.count == 2 && igimmortal_isValidSpoofOverride(tokens[0], tokens[1])) {
        if (outVersion) *outVersion = tokens[0];
        if (outBuild) *outBuild = tokens[1];
        return YES;
    }
    return NO;
}

static inline NSDictionary *igimmortal_readSettingsPrefs(void) {
#ifdef IGIMMORTAL_JAILED
    return nil;
#else
    NSDictionary *dict = [NSDictionary dictionaryWithContentsOfFile:@"/var/jb/var/mobile/Library/Preferences/com.turkbro.igimmortal.plist"];
    if (![dict isKindOfClass:[NSDictionary class]]) {
        dict = [NSDictionary dictionaryWithContentsOfFile:@"/var/mobile/Library/Preferences/com.turkbro.igimmortal.plist"];
    }
    if ([dict isKindOfClass:[NSDictionary class]]) return dict;
    NSUserDefaults *suite = [[NSUserDefaults alloc] initWithSuiteName:@"com.turkbro.igimmortal"];
    if (suite && suite != [NSUserDefaults standardUserDefaults]) {
        NSMutableDictionary *out = [NSMutableDictionary dictionary];
        id enabledObj = [suite objectForKey:@"enabled"];
        if (enabledObj != nil) out[@"enabled"] = enabledObj;
        id profileObj = [suite objectForKey:@"spoofProfile"];
        if (profileObj != nil) out[@"spoofProfile"] = profileObj;
        NSString *v = [suite stringForKey:@"customSpoofVersion"];
        if (v.length > 0) out[@"customSpoofVersion"] = v;
        NSString *b = [suite stringForKey:@"customSpoofBuild"];
        if (b.length > 0) out[@"customSpoofBuild"] = b;
        return out.count > 0 ? out : nil;
    }
    return nil;
#endif
}

static inline BOOL igimmortal_isAppExtensionProcess(void) {
    NSBundle *main = [NSBundle mainBundle];
    if ([[main bundlePath] hasSuffix:@".appex"]) return YES;
    if ([main objectForInfoDictionaryKey:@"NSExtension"] != nil) return YES;
    return [[main bundleIdentifier] hasSuffix:@"Extension"];
}

// Rewrites Instagram ("iOS 15_1_1;"), Facebook/Tigon ("FBSV/15.1.1;") and WKWebView
// ("OS 15_1_1 like Mac OS X", "Version/15.1.1 ", "Mobile/19B81") UA tokens.
static inline NSString *igimmortal_rewriteUserAgentForValues(NSString *ua,
                                                             NSString *realVersionStr,
                                                             NSInteger realMajor,
                                                             NSInteger realMinor,
                                                             NSInteger realPatch,
                                                             NSString *realBuildStr,
                                                             NSString *spoofVersion,
                                                             NSString *spoofBuild) {
    if (![ua isKindOfClass:[NSString class]] || !ua.length || !spoofVersion.length) {
        return ua;
    }
    NSString *majorMinor = [NSString stringWithFormat:@"%ld.%ld", (long)realMajor, (long)realMinor];
    NSString *threePart = [NSString stringWithFormat:@"%ld.%ld.%ld", (long)realMajor, (long)realMinor, (long)realPatch];
    NSMutableArray<NSString *> *realDots = [NSMutableArray arrayWithCapacity:3];
    if (realVersionStr.length > 0) [realDots addObject:realVersionStr];
    if (![realDots containsObject:threePart]) [realDots addObject:threePart];
    if (![realDots containsObject:majorMinor]) [realDots addObject:majorMinor];

    NSString *spoofUnder = [spoofVersion stringByReplacingOccurrencesOfString:@"." withString:@"_"];
    NSString *out = ua;

    for (NSString *ver in realDots) {
        if (!ver.length || [ver isEqualToString:spoofVersion]) continue;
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
                                                 withString:[NSString stringWithFormat:@"iOS %@;", spoofVersion]];
        }
        NSString *igDotParen = [NSString stringWithFormat:@"iOS %@)", ver];
        if ([out containsString:igDotParen]) {
            out = [out stringByReplacingOccurrencesOfString:igDotParen
                                                 withString:[NSString stringWithFormat:@"iOS %@)", spoofVersion]];
        }
        NSString *wkUnder = [NSString stringWithFormat:@"OS %@ like Mac OS X", verUnder];
        if ([out containsString:wkUnder]) {
            out = [out stringByReplacingOccurrencesOfString:wkUnder
                                                 withString:[NSString stringWithFormat:@"OS %@ like Mac OS X", spoofUnder]];
        }
        NSString *wkVer = [NSString stringWithFormat:@"Version/%@ ", ver];
        if ([out containsString:wkVer]) {
            out = [out stringByReplacingOccurrencesOfString:wkVer
                                                 withString:[NSString stringWithFormat:@"Version/%@ ", spoofVersion]];
        }
        NSString *fbSemi = [NSString stringWithFormat:@"FBSV/%@;", ver];
        if ([out containsString:fbSemi]) {
            out = [out stringByReplacingOccurrencesOfString:fbSemi
                                                 withString:[NSString stringWithFormat:@"FBSV/%@;", spoofVersion]];
        }
        NSString *fbBracket = [NSString stringWithFormat:@"FBSV/%@]", ver];
        if ([out containsString:fbBracket]) {
            out = [out stringByReplacingOccurrencesOfString:fbBracket
                                                 withString:[NSString stringWithFormat:@"FBSV/%@]", spoofVersion]];
        }
    }

    if (realBuildStr.length > 0 && spoofBuild.length > 0 && ![realBuildStr isEqualToString:spoofBuild]) {
        NSString *mobileSpace = [NSString stringWithFormat:@"Mobile/%@ ", realBuildStr];
        if ([out containsString:mobileSpace]) {
            out = [out stringByReplacingOccurrencesOfString:mobileSpace
                                                 withString:[NSString stringWithFormat:@"Mobile/%@ ", spoofBuild]];
        }
        NSString *mobileSemi = [NSString stringWithFormat:@"Mobile/%@;", realBuildStr];
        if ([out containsString:mobileSemi]) {
            out = [out stringByReplacingOccurrencesOfString:mobileSemi
                                                 withString:[NSString stringWithFormat:@"Mobile/%@;", spoofBuild]];
        }
        NSString *mobileParen = [NSString stringWithFormat:@"Mobile/%@)", realBuildStr];
        if ([out containsString:mobileParen]) {
            out = [out stringByReplacingOccurrencesOfString:mobileParen
                                                 withString:[NSString stringWithFormat:@"Mobile/%@)", spoofBuild]];
        }
        NSString *mobileExact = [NSString stringWithFormat:@"Mobile/%@", realBuildStr];
        if ([out hasSuffix:mobileExact]) {
            out = [[out substringToIndex:(out.length - mobileExact.length)]
                stringByAppendingFormat:@"Mobile/%@", spoofBuild];
        }
    }
    return out;
}

#endif // __OBJC__
