/*
 * What the lapis build of hakios's Metal plug-in answers differently from hakios's own, added to HakiosMetalDevice when
 * the bundle loads (tools/lapis_metal/build-hakiosmetal.sh builds this file into it).
 *
 * -supportsExtendedXR10Formats: NO. With metal=1 on the phone (g4c) CoreAnimation drew the screen into IOSurfaces of
 * MTLPixelFormatBGRA10_XR (552, FourCC '&w4a', 8 bytes a pixel: each channel ten bits at the top of sixteen, 0.0 = 384
 * and 1.0 = 894), where with its software renderer the same surfaces are 'BGRA'. The Mali has no such format:
 * liblapis_gallium stores the XR formats as half floats, which the display reads in Apple's packing -- 1.0 as 240, below
 * zero, a black screen with every frame drawn. Not offered, the window server keeps to BGRA8, which the GPU renders as it
 * is.
 */
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <unistd.h>

static BOOL
lapis_no_xr10(id self, SEL _cmd)
{
	static int said;
	(void)self;
	if (!said) {
		said = 1;
		char line[160];
		int n = snprintf(line, sizeof(line), "lapis-metal[%s %d]: %s asked: NO (no XR10 formats on the Mali)\n",
		    getprogname(), getpid(), sel_getName(_cmd));
		if (n > 0)
			(void)!write(2, line, (size_t)n);
	}
	return NO;
}

__attribute__((constructor)) static void
lapis_metal_quirks(void)
{
	Class c = objc_getClass("HakiosMetalDevice");
	if (c == Nil)
		return;
	class_replaceMethod(c, sel_registerName("supportsExtendedXR10Formats"), (IMP)lapis_no_xr10, "c@:");
}
