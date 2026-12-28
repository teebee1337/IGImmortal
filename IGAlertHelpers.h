#pragma once
#import <UIKit/UIKit.h>
#import <Foundation/Foundation.h>

BOOL igimmortal_isProxyObject(id obj);
NSString *igimmortal_normalizeText(NSString *rawText);
BOOL igimmortal_textIsOSSecurityAlert(NSString *rawText);
BOOL igimmortal_isAlertOrQPController(UIViewController *vc);
BOOL igimmortal_viewContainsOSSecurityAlert(UIView *view, int depth);
BOOL igimmortal_shouldBlockPresentedViewController(UIViewController *vc);
void igimmortal_dismissOSSecurityController(UIViewController *vc, BOOL alreadyPresented);
