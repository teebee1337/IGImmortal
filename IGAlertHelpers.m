#import "IGAlertHelpers.h"
#import <objc/runtime.h>
#import <objc/message.h>

BOOL igimmortal_isProxyObject(id obj) {
    if (!obj) return YES;
    Class cls = object_getClass(obj);
    if (!cls || class_isMetaClass(cls)) return YES;
    Class proxyClass = [NSProxy class];
    while (cls) {
        if (cls == proxyClass) return YES;
        cls = class_getSuperclass(cls);
    }
    return NO;
}

static inline BOOL igimmortal_containsLiteralCI(NSString *haystack, NSString *needle) {
    return [haystack rangeOfString:needle options:(NSCaseInsensitiveSearch | NSLiteralSearch)].location != NSNotFound;
}

NSString *igimmortal_normalizeText(NSString *rawText) {
    if (![rawText isKindOfClass:[NSString class]] || !rawText.length) return @"";
    NSString *text = rawText.precomposedStringWithCanonicalMapping ?: rawText;
    static NSCharacterSet *specialChars = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        specialChars = [NSCharacterSet characterSetWithCharactersInString:@"\u00A0\u202F\u2018\u2019\u2010\u2011\uFF1A\u00AD\u200B\u200C\u200D\u200E\u200F\u202A\u202B\u202C\u202D\u202E\u2066\u2067\u2068\u2069"];
    });
    if ([text rangeOfCharacterFromSet:specialChars].location != NSNotFound) {
        NSMutableString *clean = [text mutableCopy];
        [clean replaceOccurrencesOfString:@"\u00A0" withString:@" " options:0 range:NSMakeRange(0, clean.length)];
        [clean replaceOccurrencesOfString:@"\u202F" withString:@" " options:0 range:NSMakeRange(0, clean.length)];
        [clean replaceOccurrencesOfString:@"\u2019" withString:@"'" options:0 range:NSMakeRange(0, clean.length)];
        [clean replaceOccurrencesOfString:@"\u2018" withString:@"'" options:0 range:NSMakeRange(0, clean.length)];
        [clean replaceOccurrencesOfString:@"\u2010" withString:@"-" options:0 range:NSMakeRange(0, clean.length)];
        [clean replaceOccurrencesOfString:@"\u2011" withString:@"-" options:0 range:NSMakeRange(0, clean.length)];
        [clean replaceOccurrencesOfString:@"\uFF1A" withString:@":" options:0 range:NSMakeRange(0, clean.length)];
        static NSArray<NSString *> *stripChars = nil;
        static dispatch_once_t stripOnce;
        dispatch_once(&stripOnce, ^{
            stripChars = @[
                @"\u00AD",
                @"\u200B", @"\u200C", @"\u200D", @"\u200E", @"\u200F",
                @"\u202A", @"\u202B", @"\u202C", @"\u202D", @"\u202E",
                @"\u2066", @"\u2067", @"\u2068", @"\u2069"
            ];
        });
        for (NSString *ch in stripChars) {
            [clean replaceOccurrencesOfString:ch withString:@"" options:0 range:NSMakeRange(0, clean.length)];
        }
        return clean;
    }
    return text;
}

// Specific phrases for Meta's iOS/iPadOS security update alerts and OS deprecation prompts.
// Deliberately narrow so normal 2FA, login challenge, or password alerts are never matched.
static const char *const kIG_OSAlertPhrases[] = {
    // English (iPhone & iPad)
    "Security alert: Update iPhone",
    "Security alert: Update your iPhone",
    "Security alert: Update iPad",
    "Security alert: Update your iPad",
    "exploiting a security issue in your iPhone",
    "exploiting a security issue in your iPad",
    "security issue in your iPhone's software",
    "security issue in your iPad's software",
    "iOS update required",
    "iPadOS update required",
    "Update your phone's software",
    "Update to the latest version of iOS",
    "Update to the latest version of iPadOS",
    "unsupported version of iOS",
    "unsupported version of iPadOS",
    "stop supporting this version of iOS",
    "stop supporting this version of iPadOS",
    // Arabic (Meta Dec 2026 prompt)
    "تنبيه أمان: تحديث iPhone",
    "تنبيه أمان: تحديث iPad",
    "يستغلون مشكلة أمنية في إصدار برنامج iPhone",
    "يستغلون مشكلة أمنية في إصدار برنامج iPad",
    // Turkish
    "Güvenlik uyarısı: iPhone'unuzu güncelleyin",
    "Güvenlik uyarısı: iPad'inizi güncelleyin",
    "Güvenlik uyarısı: iPhone yazılımınızı güncelleyin",
    "iPhone yazılım sürümünüzdeki bir güvenlik sorununu",
    "iPad yazılım sürümünüzdeki bir güvenlik sorununu",
    "iOS güncellemesi gerekli",
    "iPadOS güncellemesi gerekli",
    // Spanish
    "Alerta de seguridad: actualiza tu iPhone",
    "Alerta de seguridad: Actualiza iPhone",
    "Alerta de seguridad: actualiza tu iPad",
    "problema de seguridad en la versión del software de tu iPhone",
    "problema de seguridad en la versión del software de tu iPad",
    // Portuguese
    "Alerta de segurança: atualize o iPhone",
    "Alerta de segurança: atualize o iPad",
    "problema de segurança na versão do software do seu iPhone",
    "problema de segurança na versão do software do seu iPad",
    // French
    "Alerte de sécurité : mettez à jour votre iPhone",
    "Alerte de sécurité: mettez à jour votre iPhone",
    "Alerte de sécurité : mettez à jour votre iPad",
    "Alerte de sécurité: mettez à jour votre iPad",
    "faille de sécurité dans la version du logiciel de votre iPhone",
    "faille de sécurité dans la version du logiciel de votre iPad",
    // German
    "Sicherheitswarnung: Aktualisiere dein iPhone",
    "Sicherheitswarnung: Aktualisiere dein iPad",
    "Sicherheitsproblem in deiner iPhone-Softwareversion",
    "Sicherheitsproblem in deiner iPad-Softwareversion",
    "iOS-Update erforderlich",
    "iPadOS-Update erforderlich",
    // Italian
    "Avviso di sicurezza: aggiorna l'iPhone",
    "Avviso di sicurezza: aggiorna l'iPad",
    "problema di sicurezza nella versione del software del tuo iPhone",
    "problema di sicurezza nella versione del software del tuo iPad",
    // Russian
    "Предупреждение безопасности: обновите iPhone",
    "Предупреждение безопасности: обновите iPad",
    "уязвимость в версии ПО вашего iPhone",
    "уязвимость в версии ПО вашего iPad",
    // Indonesian
    "Peringatan keamanan: Perbarui iPhone",
    "Peringatan keamanan: Perbarui iPad",
    "masalah keamanan pada versi perangkat lunak iPhone",
    "masalah keamanan pada versi perangkat lunak iPad",
    // Japanese / Korean / Chinese / Thai / Vietnamese / Hindi
    "セキュリティ警告: iPhoneをアップデート",
    "セキュリティ警告: iPadをアップデート",
    "보안 경고: iPhone 업데이트",
    "보안 경고: iPad 업데이트",
    "安全警报: 更新 iPhone",
    "安全警报: 更新 iPad",
    "安全警报:更新 iPhone",
    "安全警報: 更新 iPhone",
    "安全警報: 更新 iPad",
    "安全警報:更新 iPhone",
    "การแจ้งเตือนความปลอดภัย: อัปเดต iPhone",
    "การแจ้งเตือนความปลอดภัย: อัปเดต iPad",
    "Cảnh báo bảo mật: Cập nhật iPhone",
    "Cảnh báo bảo mật: Cập nhật iPad",
    "सुरक्षा अलर्ट: iPhone अपडेट करें",
    "सुरक्षा अलर्ट: iPad अपडेट करें",
};

BOOL igimmortal_textIsOSSecurityAlert(NSString *rawText) {
    if (![rawText isKindOfClass:[NSString class]] || rawText.length < 10) return NO;
    NSString *norm = igimmortal_normalizeText(rawText);
    static NSArray<NSString *> *phrases = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        size_t count = sizeof(kIG_OSAlertPhrases) / sizeof(kIG_OSAlertPhrases[0]);
        NSMutableArray<NSString *> *arr = [NSMutableArray arrayWithCapacity:count];
        for (size_t i = 0; i < count; i++) {
            NSString *p = [NSString stringWithUTF8String:kIG_OSAlertPhrases[i]];
            if (p.length) [arr addObject:igimmortal_normalizeText(p)];
        }
        phrases = [arr copy];
    });
    for (NSString *p in phrases) {
        if (igimmortal_containsLiteralCI(norm, p)) return YES;
    }
    // Multi-signal fallback for localized variants of the 3-step Software Update guide
    BOOL mentionsAppleOS = igimmortal_containsLiteralCI(norm, @"iPhone") ||
                           igimmortal_containsLiteralCI(norm, @"iPad") ||
                           igimmortal_containsLiteralCI(norm, @"iOS");
    BOOL mentionsSoftwareUpdate = igimmortal_containsLiteralCI(norm, @"Software Update") ||
                                  igimmortal_containsLiteralCI(norm, @"تحديث البرنامج") ||
                                  igimmortal_containsLiteralCI(norm, @"Yazılım Güncelleme") ||
                                  igimmortal_containsLiteralCI(norm, @"Actualización de software") ||
                                  igimmortal_containsLiteralCI(norm, @"Atualização de Software") ||
                                  igimmortal_containsLiteralCI(norm, @"Mise à jour logicielle") ||
                                  igimmortal_containsLiteralCI(norm, @"Softwareupdate") ||
                                  igimmortal_containsLiteralCI(norm, @"Обновление ПО");
    BOOL mentionsUpdateNow = igimmortal_containsLiteralCI(norm, @"Update Now") ||
                             igimmortal_containsLiteralCI(norm, @"تحديث الآن") ||
                             igimmortal_containsLiteralCI(norm, @"Şimdi Güncelle") ||
                             igimmortal_containsLiteralCI(norm, @"Actualizar ahora") ||
                             igimmortal_containsLiteralCI(norm, @"Atualizar Agora") ||
                             igimmortal_containsLiteralCI(norm, @"Mettre à jour maintenant") ||
                             igimmortal_containsLiteralCI(norm, @"Jetzt aktualisieren") ||
                             igimmortal_containsLiteralCI(norm, @"Обновить сейчас");
    if (mentionsAppleOS && mentionsSoftwareUpdate && mentionsUpdateNow) return YES;
    return NO;
}

static void igimmortal_appendTextValue(id val, NSMutableString *out) {
    if (!val || igimmortal_isProxyObject(val) || out.length > 4096) return;
    NSString *str = nil;
    if ([val isKindOfClass:[NSString class]]) {
        str = (NSString *)val;
    } else if ([val isKindOfClass:[NSAttributedString class]]) {
        str = [(NSAttributedString *)val string];
    }
    if (str.length > 0) {
        [out appendString:str];
        [out appendString:@"\n"];
    }
}

static id igimmortal_safeZeroArgObject(id obj, SEL sel) {
    if (!obj || !sel || igimmortal_isProxyObject(obj)) return nil;
    Class cls = object_getClass(obj);
    if (!cls || !class_respondsToSelector(cls, sel)) return nil;
    Method m = class_getInstanceMethod(cls, sel);
    if (!m || method_getNumberOfArguments(m) != 2) return nil;
    char ret[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    if (ret[0] != '@') return nil;
    return ((id (*)(id, SEL))objc_msgSend)(obj, sel);
}

static BOOL igimmortal_isAlertOrQPControllerDepth(UIViewController *vc, int depth) {
    if (!vc || depth > 4 || igimmortal_isProxyObject(vc)) return NO;
    if ([vc isKindOfClass:[UIAlertController class]]) return YES;
    NSString *clsName = NSStringFromClass([vc class]);
    if (clsName.length > 0 &&
        (igimmortal_containsLiteralCI(clsName, @"IGQP") ||
         igimmortal_containsLiteralCI(clsName, @"QuickPromotion") ||
         igimmortal_containsLiteralCI(clsName, @"QPFullscreen") ||
         igimmortal_containsLiteralCI(clsName, @"QPInterstitial") ||
         igimmortal_containsLiteralCI(clsName, @"QpBloks") ||
         igimmortal_containsLiteralCI(clsName, @"Bloks") ||
         igimmortal_containsLiteralCI(clsName, @"AlertDialog") ||
         igimmortal_containsLiteralCI(clsName, @"IGPopoverController"))) {
        return YES;
    }
    if ([vc isKindOfClass:[UINavigationController class]]) {
        UIViewController *top = [(UINavigationController *)vc topViewController];
        if (top && top != vc && igimmortal_isAlertOrQPControllerDepth(top, depth + 1)) return YES;
    }
    if (clsName.length > 0 &&
        (igimmortal_containsLiteralCI(clsName, @"ModalSheet") ||
         igimmortal_containsLiteralCI(clsName, @"Popover"))) {
        id content = igimmortal_safeZeroArgObject(vc, NSSelectorFromString(@"contentViewController"));
        if ([content isKindOfClass:[UIViewController class]] && content != vc &&
            igimmortal_isAlertOrQPControllerDepth((UIViewController *)content, depth + 1)) {
            return YES;
        }
        for (UIViewController *child in vc.childViewControllers) {
            if (child && child != vc && igimmortal_isAlertOrQPControllerDepth(child, depth + 1)) {
                return YES;
            }
        }
    }
    return NO;
}

BOOL igimmortal_isAlertOrQPController(UIViewController *vc) {
    return igimmortal_isAlertOrQPControllerDepth(vc, 0);
}

static void igimmortal_collectInterstitialText(UIViewController *vc, NSMutableString *out) {
    if (!vc || igimmortal_isProxyObject(vc) || out.length > 4096) return;
    Ivar iv = class_getInstanceVariable([vc class], "_interstitial");
    if (!iv) return;
    const char *enc = ivar_getTypeEncoding(iv);
    if (!enc || enc[0] != '@') return;
    id interstitial = object_getIvar(vc, iv);
    if (!interstitial || igimmortal_isProxyObject(interstitial)) return;
    static NSArray<NSString *> *textProps = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        textProps = @[@"title", @"content", @"footerText", @"primaryActionTitle", @"secondaryActionTitle"];
    });
    for (NSString *prop in textProps) {
        igimmortal_appendTextValue(igimmortal_safeZeroArgObject(interstitial, NSSelectorFromString(prop)), out);
    }
    id bullets = igimmortal_safeZeroArgObject(interstitial, NSSelectorFromString(@"bulletListItems"));
    if ([bullets isKindOfClass:[NSArray class]]) {
        for (id item in (NSArray *)bullets) {
            if (out.length > 4096) break;
            if ([item isKindOfClass:[NSString class]] || [item isKindOfClass:[NSAttributedString class]]) {
                igimmortal_appendTextValue(item, out);
            } else {
                igimmortal_appendTextValue(igimmortal_safeZeroArgObject(item, NSSelectorFromString(@"title")), out);
                igimmortal_appendTextValue(igimmortal_safeZeroArgObject(item, NSSelectorFromString(@"subtitle")), out);
                igimmortal_appendTextValue(igimmortal_safeZeroArgObject(item, NSSelectorFromString(@"text")), out);
            }
        }
    }
}

static void igimmortal_collectViewText(UIView *view, int depth, NSMutableString *out) {
    if (!view || depth > 14 || out.length > 4096 || igimmortal_isProxyObject(view)) return;
    if ([view isKindOfClass:[UILabel class]]) {
        UILabel *l = (UILabel *)view;
        igimmortal_appendTextValue(l.text ?: l.attributedText.string, out);
    } else if ([view isKindOfClass:[UITextView class]]) {
        UITextView *tv = (UITextView *)view;
        igimmortal_appendTextValue(tv.text ?: tv.attributedText.string, out);
    } else {
        // Instagram renders rich text in IGCoreTextView (styledString.attributedString) and IGDSAlertDialogView.
        id styled = igimmortal_safeZeroArgObject(view, NSSelectorFromString(@"styledString"));
        if (styled) {
            igimmortal_appendTextValue(igimmortal_safeZeroArgObject(styled, NSSelectorFromString(@"attributedString")), out);
        }
        igimmortal_appendTextValue(igimmortal_safeZeroArgObject(view, NSSelectorFromString(@"titleText")), out);
        igimmortal_appendTextValue(igimmortal_safeZeroArgObject(view, NSSelectorFromString(@"descriptionText")), out);

        NSString *acc = view.accessibilityLabel;
        if ([acc isKindOfClass:[NSString class]] && acc.length >= 10) {
            [out appendString:acc];
            [out appendString:@"\n"];
        }
    }
    for (UIView *sub in view.subviews) {
        igimmortal_collectViewText(sub, depth + 1, out);
        if (out.length > 4096) break;
    }
}

BOOL igimmortal_viewContainsOSSecurityAlert(UIView *view, int depth) {
    if (!view || depth > 14) return NO;
    NSMutableString *buf = [NSMutableString string];
    igimmortal_collectViewText(view, depth, buf);
    return buf.length > 0 && igimmortal_textIsOSSecurityAlert(buf);
}

static BOOL igimmortal_shouldBlockControllerDepth(UIViewController *vc, int depth) {
    if (!vc || depth > 4 || igimmortal_isProxyObject(vc)) return NO;
    if (depth == 0 && !igimmortal_isAlertOrQPControllerDepth(vc, 0)) return NO;
    if ([vc isKindOfClass:[UIAlertController class]]) {
        UIAlertController *ac = (UIAlertController *)vc;
        NSMutableString *buf = [NSMutableString string];
        igimmortal_appendTextValue(ac.title, buf);
        igimmortal_appendTextValue(ac.message, buf);
        return igimmortal_textIsOSSecurityAlert(buf);
    }
    NSMutableString *modelBuf = [NSMutableString string];
    igimmortal_collectInterstitialText(vc, modelBuf);
    if (modelBuf.length > 0 && igimmortal_textIsOSSecurityAlert(modelBuf)) {
        return YES;
    }
    if (vc.isViewLoaded && igimmortal_viewContainsOSSecurityAlert(vc.view, 0)) {
        return YES;
    }
    if ([vc isKindOfClass:[UINavigationController class]]) {
        UIViewController *top = [(UINavigationController *)vc topViewController];
        if (top && top != vc && igimmortal_shouldBlockControllerDepth(top, depth + 1)) {
            return YES;
        }
    }
    id content = igimmortal_safeZeroArgObject(vc, NSSelectorFromString(@"contentViewController"));
    if ([content isKindOfClass:[UIViewController class]] && content != vc &&
        igimmortal_shouldBlockControllerDepth((UIViewController *)content, depth + 1)) {
        return YES;
    }
    for (UIViewController *child in vc.childViewControllers) {
        if (child && child != vc && igimmortal_shouldBlockControllerDepth(child, depth + 1)) {
            return YES;
        }
    }
    return NO;
}

BOOL igimmortal_shouldBlockPresentedViewController(UIViewController *vc) {
    return igimmortal_shouldBlockControllerDepth(vc, 0);
}

static UIViewController *igimmortal_findQPFullscreenController(UIViewController *vc, int depth) {
    if (!vc || depth > 4 || igimmortal_isProxyObject(vc)) return nil;
    SEL dismissSel = NSSelectorFromString(@"qpFullscreenViewDidTapDismissButton");
    if ([vc respondsToSelector:dismissSel]) return vc;
    if ([vc isKindOfClass:[UINavigationController class]]) {
        UIViewController *top = [(UINavigationController *)vc topViewController];
        UIViewController *found = (top && top != vc) ? igimmortal_findQPFullscreenController(top, depth + 1) : nil;
        if (found) return found;
    }
    id content = igimmortal_safeZeroArgObject(vc, NSSelectorFromString(@"contentViewController"));
    if ([content isKindOfClass:[UIViewController class]] && content != vc) {
        UIViewController *found = igimmortal_findQPFullscreenController((UIViewController *)content, depth + 1);
        if (found) return found;
    }
    for (UIViewController *child in vc.childViewControllers) {
        if (child && child != vc) {
            UIViewController *found = igimmortal_findQPFullscreenController(child, depth + 1);
            if (found) return found;
        }
    }
    return nil;
}

void igimmortal_dismissOSSecurityController(UIViewController *vc, BOOL alreadyPresented) {
    if (!vc || igimmortal_isProxyObject(vc)) return;
    UIViewController *qpVC = igimmortal_findQPFullscreenController(vc, 0);
    if (qpVC) {
        SEL dismissSel = NSSelectorFromString(@"qpFullscreenViewDidTapDismissButton");
        if ([qpVC respondsToSelector:dismissSel]) {
            ((void (*)(id, SEL))objc_msgSend)(qpVC, dismissSel);
        }
        if (alreadyPresented && vc.presentingViewController && !vc.isBeingDismissed) {
            __weak UIViewController *weakVC = vc;
            dispatch_async(dispatch_get_main_queue(), ^{
                UIViewController *strongVC = weakVC;
                if (strongVC && strongVC.presentingViewController && !strongVC.isBeingDismissed) {
                    [strongVC dismissViewControllerAnimated:NO completion:nil];
                }
            });
        }
        return;
    }
    if (alreadyPresented && vc.presentingViewController && !vc.isBeingDismissed) {
        [vc dismissViewControllerAnimated:NO completion:nil];
    }
}
