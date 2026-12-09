/*
 * libhakios-bltrace (lapis k169): how iOS 27's brightness sliders learn the brightness, to the console.
 *
 * k168: Auto-Brightness works -- the kernel's automatic curve moves the panel with the SCP's light sensor -- but neither
 * Control Center's slider nor Settings' follows, as an iPhone's does: no process asks copyPropertyForKey:
 * DisplayBrightness (libhakios-brightness answers it with the panel's level), so the sliders are told some other way
 * (CoreBrightness's notification blocks, a CBClient, SpringBoard's SBScreenBrightness* classes). This is fltrace.c's
 * watcher (k134) on the classes with "Brightness" (or "DisplayModule", "CBDisplay", CBClient) in their names, of
 * SpringBoard.framework, CoreBrightness, Control Center's DisplayModule and their neighbours, in SpringBoard,
 * Preferences and backboardd: the first 25 calls of each method of a simple type, with keys and values (brightness
 * numbers, never anything private), the slider moved by hand and by the light.
 *
 * Built by ~/ios27/scripts/bbt.sh; inject.conf: "/hakios/lib/libhakios-bltrace.dylib SpringBoard Preferences backboardd".
 */
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MOST 400

static struct hooked {
	Class cls;
	SEL sel;
	IMP original;
	unsigned calls;
} hooked[MOST];
static unsigned nhooked;
static Class done_classes[256];
static unsigned ndone;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static void
say(const char *fmt, ...)
{
	char line[400];
	va_list ap;
	int fd, n;

	va_start(ap, fmt);
	n = vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	if (n <= 0) {
		return;
	}
	if (n >= (int)sizeof(line)) {
		n = sizeof(line) - 1;
	}
	fd = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (fd >= 0) {
		(void)write(fd, line, (size_t)n);
		close(fd);
	}
}

/* Apple's method for SELF's call of SEL, and whether this call is to be said */
static IMP
original_for(id self, SEL sel, bool *say_it, const char **cls_name)
{
	Class c = object_getClass(self);

	pthread_mutex_lock(&lock);
	for (; c != NULL; c = class_getSuperclass(c)) {
		for (unsigned i = 0; i < nhooked; i++) {
			if (hooked[i].cls == c && hooked[i].sel == sel) {
				IMP imp = hooked[i].original;

				*say_it = hooked[i].calls++ < 25;
				*cls_name = class_getName(c);
				pthread_mutex_unlock(&lock);
				return imp;
			}
		}
	}
	pthread_mutex_unlock(&lock);
	*say_it = false;
	*cls_name = "?";
	return NULL;
}

/* brightness values are numbers, keys and small dictionaries: said in full (up to the line's room) */
static const char *
name_of(id object, char *out, size_t size)
{
	CFTypeRef cf = (CFTypeRef)object;
	CFTypeID t;

	if (object == NULL) {
		return "nil";
	}
	t = CFGetTypeID(cf);
	if (t == CFStringGetTypeID() || t == CFNumberGetTypeID() || t == CFBooleanGetTypeID() || t == CFDictionaryGetTypeID() ||
	    t == CFArrayGetTypeID()) {
		CFStringRef d = t == CFStringGetTypeID() ? (CFStringRef)CFRetain(cf) : CFCopyDescription(cf);
		char *p;

		snprintf(out, size, "?");
		if (d != NULL) {
			CFStringGetCString(d, out, (CFIndex)size, kCFStringEncodingUTF8);
			CFRelease(d);
		}
		for (p = out; *p; p++) {
			if (*p == '\n' || *p == '\t') {
				*p = ' ';
			}
		}
		return out;
	}
	snprintf(out, size, "<%s>", class_getName(object_getClass(object)));
	return out;
}

#define BEGIN(...)                                                                                              \
	bool say_it;                                                                                            \
	const char *cls;                                                                                        \
	IMP imp = original_for(self, sel, &say_it, &cls);                                                       \
	if (imp == NULL) {                                                                                      \
		return __VA_ARGS__;                                                                             \
	}

#define PFX "bltrace: %s[%d] %c[%s %s]"
#define PARGS getprogname(), getpid(), object_isClass(self) ? '+' : '-', cls, sel_getName(sel)

static void
w_v(id self, SEL sel)
{
	BEGIN()
	if (say_it) {
		say(PFX "\n", PARGS);
	}
	((void (*)(id, SEL))imp)(self, sel);
}

static BOOL
w_B(id self, SEL sel)
{
	BEGIN(NO)
	BOOL r = ((BOOL (*)(id, SEL))imp)(self, sel);
	if (say_it) {
		say(PFX " -> %d\n", PARGS, (int)r);
	}
	return r;
}

static id
w_at(id self, SEL sel)
{
	char t[100];

	BEGIN(nil)
	id r = ((id (*)(id, SEL))imp)(self, sel);
	if (say_it) {
		say(PFX " -> %s\n", PARGS, name_of(r, t, sizeof(t)));
	}
	return r;
}

static long
w_q(id self, SEL sel)
{
	BEGIN(0)
	long r = ((long (*)(id, SEL))imp)(self, sel);
	if (say_it) {
		say(PFX " -> %ld\n", PARGS, r);
	}
	return r;
}

static float
w_f(id self, SEL sel)
{
	BEGIN(0)
	float r = ((float (*)(id, SEL))imp)(self, sel);
	if (say_it) {
		say(PFX " -> %.3f\n", PARGS, (double)r);
	}
	return r;
}

static double
w_d(id self, SEL sel)
{
	BEGIN(0)
	double r = ((double (*)(id, SEL))imp)(self, sel);
	if (say_it) {
		say(PFX " -> %.3f\n", PARGS, r);
	}
	return r;
}

static void
w_v_at(id self, SEL sel, id a)
{
	char t[100];

	BEGIN()
	if (say_it) {
		say(PFX " %s\n", PARGS, name_of(a, t, sizeof(t)));
	}
	((void (*)(id, SEL, id))imp)(self, sel, a);
}

static void
w_v_q(id self, SEL sel, long a)
{
	BEGIN()
	if (say_it) {
		say(PFX " %ld\n", PARGS, a);
	}
	((void (*)(id, SEL, long))imp)(self, sel, a);
}

static void
w_v_B(id self, SEL sel, BOOL a)
{
	BEGIN()
	if (say_it) {
		say(PFX " %d\n", PARGS, (int)a);
	}
	((void (*)(id, SEL, BOOL))imp)(self, sel, a);
}

static void
w_v_BB(id self, SEL sel, BOOL a, BOOL b)
{
	BEGIN()
	if (say_it) {
		say(PFX " %d %d\n", PARGS, (int)a, (int)b);
	}
	((void (*)(id, SEL, BOOL, BOOL))imp)(self, sel, a, b);
}

static void
w_v_f(id self, SEL sel, float a)
{
	BEGIN()
	if (say_it) {
		say(PFX " %.3f\n", PARGS, (double)a);
	}
	((void (*)(id, SEL, float))imp)(self, sel, a);
}

static void
w_v_d(id self, SEL sel, double a)
{
	BEGIN()
	if (say_it) {
		say(PFX " %.3f\n", PARGS, a);
	}
	((void (*)(id, SEL, double))imp)(self, sel, a);
}

static BOOL
w_B_q(id self, SEL sel, long a)
{
	BEGIN(NO)
	BOOL r = ((BOOL (*)(id, SEL, long))imp)(self, sel, a);
	if (say_it) {
		say(PFX " %ld -> %d\n", PARGS, a, (int)r);
	}
	return r;
}

static BOOL
w_B_err(id self, SEL sel, id *error)
{
	BEGIN(NO)
	BOOL r = ((BOOL (*)(id, SEL, id *))imp)(self, sel, error);
	if (say_it) {
		say(PFX " -> %d%s\n", PARGS, (int)r, (!r && error != NULL && *error != NULL) ? " (an error)" : "");
	}
	return r;
}

static BOOL
w_B_f_err(id self, SEL sel, float a, id *error)
{
	BEGIN(NO)
	BOOL r = ((BOOL (*)(id, SEL, float, id *))imp)(self, sel, a, error);
	if (say_it) {
		say(PFX " %.3f -> %d%s\n", PARGS, (double)a, (int)r, (!r && error != NULL && *error != NULL) ? " (an error)" : "");
	}
	return r;
}

static id
w_at_at(id self, SEL sel, id a)
{
	char t[160], u[160];

	BEGIN(nil)
	id r = ((id (*)(id, SEL, id))imp)(self, sel, a);
	if (say_it) {
		say(PFX " %s -> %s\n", PARGS, name_of(a, t, sizeof(t)), name_of(r, u, sizeof(u)));
	}
	return r;
}

static void
w_v_at_at(id self, SEL sel, id a, id b)
{
	char t[160], u[160];

	BEGIN()
	if (say_it) {
		say(PFX " %s, %s\n", PARGS, name_of(a, t, sizeof(t)), name_of(b, u, sizeof(u)));
	}
	((void (*)(id, SEL, id, id))imp)(self, sel, a, b);
}

static BOOL
w_B_at_at(id self, SEL sel, id a, id b)
{
	char t[160], u[160];

	BEGIN(NO)
	BOOL r = ((BOOL (*)(id, SEL, id, id))imp)(self, sel, a, b);
	if (say_it) {
		say(PFX " %s, %s -> %d\n", PARGS, name_of(a, t, sizeof(t)), name_of(b, u, sizeof(u)), r);
	}
	return r;
}

/* the type encoding without its offsets and qualifiers */
static void
plain_types(const char *types, char *out, size_t size)
{
	size_t n = 0;

	for (const char *t = types; *t != 0 && n + 1 < size; t++) {
		if ((*t >= '0' && *t <= '9') || strchr("rnNoORV", *t) != NULL) {
			continue;
		}
		out[n++] = *t;
	}
	out[n] = 0;
}

static IMP
wrapper_for(const char *t)
{
	static const struct {
		const char *types;
		IMP imp;
	} table[] = {
		{ "v@:", (IMP)w_v }, { "B@:", (IMP)w_B }, { "c@:", (IMP)w_B }, { "@@:", (IMP)w_at }, { "q@:", (IMP)w_q },
		{ "Q@:", (IMP)w_q }, { "f@:", (IMP)w_f }, { "d@:", (IMP)w_d }, { "v@:@", (IMP)w_v_at },
		{ "v@:q", (IMP)w_v_q }, { "v@:Q", (IMP)w_v_q }, { "v@:B", (IMP)w_v_B }, { "v@:c", (IMP)w_v_B },
		{ "v@:BB", (IMP)w_v_BB }, { "v@:f", (IMP)w_v_f }, { "v@:d", (IMP)w_v_d }, { "B@:q", (IMP)w_B_q },
		{ "B@:^@", (IMP)w_B_err }, { "c@:^@", (IMP)w_B_err }, { "B@:f^@", (IMP)w_B_f_err },
		{ "c@:f^@", (IMP)w_B_f_err }, { "@@:@", (IMP)w_at_at }, { "v@:@@", (IMP)w_v_at_at }, { "B@:@@", (IMP)w_B_at_at },
		{ "c@:@@", (IMP)w_B_at_at },
	};

	for (unsigned i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
		if (strcmp(t, table[i].types) == 0) {
			return table[i].imp;
		}
	}
	return NULL;
}

static bool
wanted_class(const char *name)
{
	return (strstr(name, "Brightness") != NULL || strstr(name, "DisplayModule") != NULL || strcmp(name, "CBClient") == 0 ||
	           strstr(name, "CBDisplay") != NULL) &&
	       strstr(name, "View") == NULL && strstr(name, "Accessibility") == NULL && strstr(name, "Layer") == NULL &&
	       strstr(name, "Analytics") == NULL && strstr(name, "Keyboard") == NULL && strncmp(name, "NSKVONotifying", 14) != 0;
}

static bool
skipped_selector(const char *s)
{
	return s[0] == '.' || strcmp(s, "dealloc") == 0 || strcmp(s, "description") == 0 || strcmp(s, "debugDescription") == 0 ||
	       strcmp(s, "hash") == 0 || strcmp(s, "class") == 0 || strncmp(s, "observeValueForKeyPath", 22) == 0 ||
	       strcmp(s, "retain") == 0 || strcmp(s, "release") == 0 || strcmp(s, "autorelease") == 0;
}

static void
hook_class(Class cls)
{
	unsigned count = 0, made = 0;
	Method *methods;

	for (unsigned i = 0; i < ndone; i++) {
		if (done_classes[i] == cls) {
			return;
		}
	}
	if (ndone < sizeof(done_classes) / sizeof(done_classes[0])) {
		done_classes[ndone++] = cls;
	}
	methods = class_copyMethodList(cls, &count);
	for (unsigned i = 0; i < count && nhooked < MOST; i++) {
		const char *s = sel_getName(method_getName(methods[i]));
		const char *types = method_getTypeEncoding(methods[i]);
		char plain[64];
		IMP w;

		if (types == NULL || skipped_selector(s)) {
			continue;
		}
		plain_types(types, plain, sizeof(plain));
		if ((w = wrapper_for(plain)) == NULL) {
			continue;
		}
		pthread_mutex_lock(&lock);
		hooked[nhooked].cls = cls;
		hooked[nhooked].sel = method_getName(methods[i]);
		hooked[nhooked].calls = 0;
		hooked[nhooked].original = method_getImplementation(methods[i]);
		nhooked++;
		pthread_mutex_unlock(&lock);
		method_setImplementation(methods[i], w);
		made++;
	}
	free(methods);
	if (made != 0) {
		say("bltrace: %s[%d]: %u methods of %s watched\n", getprogname(), getpid(), made, class_getName(cls));
	}
}

static void
scan_name(const char *name)
{
	Class cls = objc_lookUpClass(name);

	if (cls != NULL) {
		hook_class(cls);
		hook_class(object_getClass((id)cls));   /* (the class methods) */
	}
}

/* the classes of the images that have the brightness code (not objc_copyClassList: it would realize every class) */
static void
scan(void)
{
	static const char *const images[] = { "/SpringBoard.framework/", "/CoreBrightness.framework/", "/DisplayModule.bundle/",
		"/ControlCenterUIKit.framework/", "/SpringBoardFoundation.framework/" };
	uint32_t n = _dyld_image_count();

	for (uint32_t k = 0; k < n; k++) {
		const char *image = _dyld_get_image_name(k);
		unsigned count = 0;
		const char **names;
		bool ours = false;

		for (unsigned i = 0; image != NULL && i < sizeof(images) / sizeof(images[0]); i++) {
			ours = ours || strstr(image, images[i]) != NULL;
		}
		if (!ours) {
			continue;
		}
		names = objc_copyClassNamesForImage(image, &count);
		for (unsigned i = 0; names != NULL && i < count; i++) {
			if (wanted_class(names[i])) {
				scan_name(names[i]);
			}
		}
		free(names);
	}
}

__attribute__((constructor)) static void
bltrace_start(void)
{
	static const int later[] = { 3, 10, 30, 90 };
	const char *name = getprogname();

	if (name == NULL || (strcmp(name, "SpringBoard") != 0 && strcmp(name, "Preferences") != 0 &&
	    strcmp(name, "backboardd") != 0)) {
		return;
	}
	scan();
	for (unsigned i = 0; i < sizeof(later) / sizeof(later[0]); i++) {
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)later[i] * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
			scan();
		});
	}
}

