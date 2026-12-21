// SPDX-License-Identifier: MIT
// libbgstui.dylib: tiny pure-ObjC constructor injected into arm64e .app/ processes before main()
// so SystemStatusUI picks STUIStatusBarVisualProvider_Split1080_Wide on Begonia's native 1080x2340 @3x
// canvas instead of caching STUIStatusBarVisualProvider_Fallback (red "rdar:45025538").
// Links only libobjc + libSystem (zero Metal/Foundation/Mesa overhead).
#include <mach-o/dyld.h>
#include <objc/runtime.h>
#include <stddef.h>
#include <sys/stat.h>

static Class g_stui_ios_cls;
static Class g_stui_fallback_cls;
static Class (*g_orig_stui_vp)(id, SEL, id, id);
static volatile int g_stui_hooked;

int bgmtl_statusbar_hooked(void) { return g_stui_hooked; }

static Class
bgstui_vp(id self, SEL _cmd, id screen, id info)
{
	Class c = g_orig_stui_vp ? g_orig_stui_vp(self, _cmd, screen, info) : Nil;
	if ((!c || (g_stui_fallback_cls && c == g_stui_fallback_cls)) &&
	    self == (id)g_stui_ios_cls) {
		Class split = objc_getClass("STUIStatusBarVisualProvider_Split1080_Wide");
		if (!split)
			split = objc_getClass("STUIStatusBarVisualProvider_Split1080");
		if (split)
			c = split;
	}
	return c;
}

static void
bgstui_try_hook(void)
{
	if (__sync_val_compare_and_swap(&g_stui_hooked, 0, 0))
		return;
	Class cls = objc_getClass("STUIStatusBarVisualProvider_iOS");
	if (!cls)
		return;
	if (!__sync_bool_compare_and_swap(&g_stui_hooked, 0, 1))
		return;
	SEL sel = sel_registerName("visualProviderSubclassForScreen:visualProviderInfo:");
	Method m = class_getClassMethod(cls, sel);
	if (!m)
		return;
	g_stui_ios_cls = cls;
	g_stui_fallback_cls = objc_getClass("STUIStatusBarVisualProvider_Fallback");
	g_orig_stui_vp = (Class (*)(id, SEL, id, id))method_setImplementation(m, (IMP)bgstui_vp);
}

static void
bgstui_on_image(const struct mach_header *mh, intptr_t slide)
{
	(void)mh;
	(void)slide;
	if (!g_stui_hooked)
		bgstui_try_hook();
}

__attribute__((constructor)) static void
bgstui_init(void)
{
	struct stat st;
	if (stat("/private/var/tmp/bgmtl.nostatusbar", &st) == 0) {
		g_stui_hooked = 1;
		return;
	}
	bgstui_try_hook();
	if (!g_stui_hooked)
		_dyld_register_func_for_add_image(bgstui_on_image);
}
