#ifndef IGIMMORTAL_JAILED_HOOK_H
#define IGIMMORTAL_JAILED_HOOK_H

#import <objc/runtime.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct igimmortal_rebinding {
    const char *name;
    void *replacement;
    void **replaced;
};

#ifdef IGIMMORTAL_JAILED
void MSHookMessageEx(Class _class, SEL message, IMP hook, IMP *old);
#endif
int igimmortal_rebind_symbols(struct igimmortal_rebinding rebindings[], size_t rebindings_nel);

#ifdef __cplusplus
}
#endif

#endif
