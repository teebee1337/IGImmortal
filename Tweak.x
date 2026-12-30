#import <UIKit/UIKit.h>
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <dlfcn.h>
#if __has_feature(ptrauth_calls)
#include <ptrauth.h>
#endif
#import "JailedHook.h"
#import "IGImmortalShared.h"
#import "IGAlertHelpers.h"
#ifndef IGIMMORTAL_JAILED
#include <substrate.h>
#endif
#import "IGVersionRuntime.h"

@interface IGQPFullscreenViewController : UIViewController
- (void)qpFullscreenViewDidTapDismissButton;
@end

// -------------------------------------------------------------
// 1. Dual-layer SystemVersion.plist hooks
// -------------------------------------------------------------
%hook NSDictionary

+ (NSDictionary *)dictionaryWithContentsOfFile:(NSString *)path {
    NSDictionary *res = %orig(path);
    return igimmortal_isSystemVersionPath(path) ? igimmortal_rewriteSystemVersionDict(res) : res;
}

- (instancetype)initWithContentsOfFile:(NSString *)path {
    id res = %orig(path);
    return igimmortal_isSystemVersionPath(path) ? igimmortal_rewriteSystemVersionDict(res) : res;
}

+ (NSDictionary *)dictionaryWithContentsOfURL:(NSURL *)url {
    NSDictionary *res = %orig(url);
    return igimmortal_isSystemVersionPath(url) ? igimmortal_rewriteSystemVersionDict(res) : res;
}

+ (NSDictionary *)dictionaryWithContentsOfURL:(NSURL *)url error:(NSError **)error {
    NSDictionary *res = %orig(url, error);
    return igimmortal_isSystemVersionPath(url) ? igimmortal_rewriteSystemVersionDict(res) : res;
}

- (instancetype)initWithContentsOfURL:(NSURL *)url {
    id res = %orig(url);
    return igimmortal_isSystemVersionPath(url) ? igimmortal_rewriteSystemVersionDict(res) : res;
}

- (instancetype)initWithContentsOfURL:(NSURL *)url error:(NSError **)error {
    id res = %orig(url, error);
    return igimmortal_isSystemVersionPath(url) ? igimmortal_rewriteSystemVersionDict(res) : res;
}

%end

%hook NSData

+ (instancetype)dataWithContentsOfFile:(NSString *)path {
    id res = %orig(path);
    return igimmortal_rewriteSystemVersionData(res, path);
}

+ (instancetype)dataWithContentsOfFile:(NSString *)path options:(NSDataReadingOptions)mask error:(NSError **)errorPtr {
    id res = %orig(path, mask, errorPtr);
    return igimmortal_rewriteSystemVersionData(res, path);
}

+ (instancetype)dataWithContentsOfURL:(NSURL *)url {
    id res = %orig(url);
    return igimmortal_rewriteSystemVersionData(res, url);
}

+ (instancetype)dataWithContentsOfURL:(NSURL *)url options:(NSDataReadingOptions)mask error:(NSError **)errorPtr {
    id res = %orig(url, mask, errorPtr);
    return igimmortal_rewriteSystemVersionData(res, url);
}

- (instancetype)initWithContentsOfFile:(NSString *)path {
    id res = %orig(path);
    return igimmortal_rewriteSystemVersionData(res, path);
}

- (instancetype)initWithContentsOfFile:(NSString *)path options:(NSDataReadingOptions)mask error:(NSError **)errorPtr {
    id res = %orig(path, mask, errorPtr);
    return igimmortal_rewriteSystemVersionData(res, path);
}

- (instancetype)initWithContentsOfURL:(NSURL *)url {
    id res = %orig(url);
    return igimmortal_rewriteSystemVersionData(res, url);
}

- (instancetype)initWithContentsOfURL:(NSURL *)url options:(NSDataReadingOptions)mask error:(NSError **)errorPtr {
    id res = %orig(url, mask, errorPtr);
    return igimmortal_rewriteSystemVersionData(res, url);
}

%end

// -------------------------------------------------------------
// 2. Defense-in-depth HTTP User-Agent header rewrite
// -------------------------------------------------------------
%hook NSMutableURLRequest

- (void)setValue:(NSString *)value forHTTPHeaderField:(NSString *)field {
    if (value && field && field.length == 10 &&
        [field caseInsensitiveCompare:@"User-Agent"] == NSOrderedSame) {
        value = igimmortal_rewriteUserAgentString(value);
    }
    %orig(value, field);
}

- (void)addValue:(NSString *)value forHTTPHeaderField:(NSString *)field {
    if (value && field && field.length == 10 &&
        [field caseInsensitiveCompare:@"User-Agent"] == NSOrderedSame) {
        value = igimmortal_rewriteUserAgentString(value);
    }
    %orig(value, field);
}

- (void)setAllHTTPHeaderFields:(NSDictionary<NSString *, NSString *> *)headerFields {
    %orig(igimmortal_rewriteHeaderDictionary(headerFields));
}

%end

// -------------------------------------------------------------
// 3. OS Security Alert / Quick Promotion Interstitial Suppression
// -------------------------------------------------------------
%hook IGQPFullscreenViewController

- (void)viewDidAppear:(BOOL)animated {
    %orig(animated);
    if (igimmortal_shouldBlockPresentedViewController(self)) {
        igimmortal_dismissOSSecurityController(self, YES);
    }
}

%end

%hook UIViewController

- (void)presentViewController:(UIViewController *)viewControllerToPresent animated:(BOOL)flag completion:(void (^)(void))completion {
    if (!igimmortal_isAlertOrQPController(viewControllerToPresent)) {
        %orig(viewControllerToPresent, flag, completion);
        return;
    }
    if (igimmortal_shouldBlockPresentedViewController(viewControllerToPresent)) {
        igimmortal_dismissOSSecurityController(viewControllerToPresent, NO);
        if (completion) completion();
        return;
    }
    if ([viewControllerToPresent isKindOfClass:[UIAlertController class]]) {
        %orig(viewControllerToPresent, flag, completion);
        return;
    }
    __weak UIViewController *weakPresented = viewControllerToPresent;
    %orig(viewControllerToPresent, flag, ^{
        if (completion) completion();
        // Bloks/QP interstitials may populate text after initial presentation.
        int64_t delaysMs[2] = {300, 1000};
        for (int i = 0; i < 2; i++) {
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, delaysMs[i] * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
                UIViewController *vc = weakPresented;
                if (!vc || vc.isBeingDismissed || !vc.presentingViewController) return;
                if (igimmortal_shouldBlockPresentedViewController(vc)) {
                    igimmortal_dismissOSSecurityController(vc, YES);
                }
            });
        }
    });
}

%end

// -------------------------------------------------------------
// 4. Constructor
// -------------------------------------------------------------
%ctor {
    @autoreleasepool {
        if (igimmortal_isAppExtensionProcess() || igimmortal_disabledAtLaunch()) {
            return;
        }
        NSLog(@"[IGImmortal] Initializing v%s dual-layer OS spoof...", IGIMMORTAL_VERSION);
        igimmortal_prepareCoreRuntime("IGImmortal");
        %init;
        igimmortal_installCoreRuntimeHooks("IGImmortal");
    }
}
