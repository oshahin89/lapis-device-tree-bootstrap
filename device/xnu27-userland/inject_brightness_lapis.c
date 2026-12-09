/*
 * libhakios-brightness.dylib: Darwin's brightness slider and its automatic brightness switch, to the kernel's
 * backlight (hw.backlight.*: drivers/board/backlight.c).
 *
 * On an iPhone the slider of Control Center and of Settings, and the switch of Auto-Brightness, are
 * properties of CoreBrightness: a process sets "DisplayBrightness" (0.0 to 1.0) or "DisplayBrightnessAuto"
 * on a BrightnessSystemClient, which hands it to the BrightnessSystem in backboardd, which sets the panel.
 * Here CoreBrightness has no panel it knows (there is no Apple display driver), so the value goes nowhere.
 *
 * This library is put into the processes that set those properties and into backboardd (root26-darwin.sh's
 * inject.conf), and replaces -setProperty:forKey: and -copyPropertyForKey: of both classes, whichever of
 * them the process has:
 *
 *   set DisplayBrightness          hw.backlight.level = value x 1000, then CoreBrightness's own as before
 *   set DisplayBrightnessAuto      hw.backlight.auto
 *   copy DisplayBrightness         the light on the panel now (it moves when the brightness is automatic)
 *   copy DisplayBrightnessAuto     the kernel's switch
 *
 * so the kernel decides, and every process sees the same values. Nothing else is touched. A method that is
 * not there, or whose types are not the expected ones, is left alone and said so on standard error. A class
 * whose framework is loaded later (a Control Center module's) is looked for again once an image is loaded, on the
 * main queue: the Objective-C runtime tells of a new image with its own lock held, and looking a class up takes it.
 *
 * lapis (iOS 27): the slider no longer comes through those two methods; the LAPIS HOOKS below
 * also take CoreBrightness's other setters (BLControl, CBDisplayModule, the client's newer ones), log what
 * they are given, and send DisplayBrightness to the kernel the same way.
 *
 * Boot-arg bl_trace=1: every key set or asked for through these methods, with its value, on standard error
 * (to find the keys of a newer Darwin).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

typedef signed char (*set_fn)(id, SEL, id, id);
typedef id (*copy_fn)(id, SEL, id);

/* the two classes: client (any process) and server (backboardd) */
enum { CLIENT, SERVER, CLASSES };
static const char *const class_names[CLASSES] = { "BrightnessSystemClient", "BrightnessSystem" };
static set_fn original_set[CLASSES];
static copy_fn original_copy[CLASSES];
static bool trace;
static char process[64] = "?";

static void
say(const char *text)
{
	write(2, text, strlen(text));
}

static bool
read_value(const char *name, int *value)
{
	size_t size = sizeof(*value);

	return sysctlbyname(name, value, &size, NULL, 0) == 0;
}

static bool
write_value(const char *name, int value)
{
	return sysctlbyname(name, NULL, NULL, &value, sizeof(value)) == 0;
}

/* a number or a boolean, as a double; false if it is neither */
static bool
number_of(CFTypeRef value, double *out)
{
	if (value == NULL) {
		return false;
	}
	if (CFGetTypeID(value) == CFBooleanGetTypeID()) {
		*out = CFBooleanGetValue((CFBooleanRef)value) ? 1.0 : 0.0;
		return true;
	}
	if (CFGetTypeID(value) == CFNumberGetTypeID()) {
		return CFNumberGetValue((CFNumberRef)value, kCFNumberDoubleType, out);
	}
	return false;
}

static bool
key_is(CFTypeRef key, CFStringRef name)
{
	return key != NULL && CFGetTypeID(key) == CFStringGetTypeID() && CFEqual(key, name);
}

static void
trace_key(const char *what, int which, CFTypeRef key, CFTypeRef value)
{
	char k[96] = "?", line[256];
	double number = 0;

	if (!trace) {
		return;
	}
	if (key != NULL && CFGetTypeID(key) == CFStringGetTypeID()) {
		CFStringGetCString((CFStringRef)key, k, sizeof(k), kCFStringEncodingUTF8);
	}
	if (number_of(value, &number)) {
		snprintf(line, sizeof(line), "hakios-brightness: %s: %s %s %s = %g\n", process, class_names[which], what, k, number);
	} else {
		snprintf(line, sizeof(line), "hakios-brightness: %s: %s %s %s%s\n", process, class_names[which], what, k,
		    value != NULL ? " (not a number)" : "");
	}
	say(line);
}

/*
 * lapis: iOS 27 hands DisplayBrightness over as a dictionary, not a number: its entries said (the first few
 * times), and the brightness taken from the first number under one of these keys.
 */
static int lapis_dicts_said;

static void
lapis_say_entry(const void *key, const void *value, void *context)
{
	char k[64] = "?", v[96] = "?", line[220];
	double number;

	(void)context;
	if (key != NULL && CFGetTypeID(key) == CFStringGetTypeID()) {
		CFStringGetCString((CFStringRef)key, k, sizeof(k), kCFStringEncodingUTF8);
	}
	if (number_of((CFTypeRef)value, &number)) {
		snprintf(v, sizeof(v), "%.6g", number);
	} else if (value != NULL && CFGetTypeID(value) == CFStringGetTypeID()) {
		CFStringGetCString((CFStringRef)value, v, sizeof(v), kCFStringEncodingUTF8);
	} else if (value != NULL) {
		CFStringRef type = CFCopyTypeIDDescription(CFGetTypeID(value));
		if (type != NULL) {
			CFStringGetCString(type, v, sizeof(v), kCFStringEncodingUTF8);
			CFRelease(type);
		}
	}
	snprintf(line, sizeof(line), "hakios-brightness: lapis: %s:   %s = %s\n", process, k, v);
	say(line);
}

static bool
lapis_number_in(CFTypeRef value, double *out)
{
	static const char *const keys[] = { "value", "Value", "Brightness", "brightness", "DisplayBrightness", "Level",
		"level", "Slider", "UserBrightness", "Nits" };

	if (value == NULL || CFGetTypeID(value) != CFDictionaryGetTypeID()) {
		return false;
	}
	if (__atomic_fetch_add(&lapis_dicts_said, 1, __ATOMIC_RELAXED) < 12) {
		char line[120];

		snprintf(line, sizeof(line), "hakios-brightness: lapis: %s: DisplayBrightness is a dictionary of %ld:\n",
		    process, (long)CFDictionaryGetCount((CFDictionaryRef)value));
		say(line);
		CFDictionaryApplyFunction((CFDictionaryRef)value, lapis_say_entry, NULL);
	}
	for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
		CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, keys[i], kCFStringEncodingUTF8);
		CFTypeRef v = k ? CFDictionaryGetValue((CFDictionaryRef)value, k) : NULL;
		bool found = number_of(v, out);

		if (k != NULL) {
			CFRelease(k);
		}
		if (found) {
			if (strcmp(keys[i], "Nits") == 0) {
				*out = *out / 500.0;	/* (500 nits, all of this panel) */
			}
			return true;
		}
	}
	return false;
}

/* What the kernel is told, for a property of ours (any other is not looked at). */
static void
to_kernel(CFTypeRef key, CFTypeRef value)
{
	double number;

	if (!number_of(value, &number) && !(key_is(key, CFSTR("DisplayBrightness")) && lapis_number_in(value, &number))) {
		return;
	}
	if (key_is(key, CFSTR("DisplayBrightness"))) {
		/*
		 * (kept to 0..1 as a double, before it is made an integer: one out of an int's range does not convert,
		 * and a NaN, which no comparison keeps out, became level 0 -- a dark panel -- on this processor)
		 */
		if (!(number == number)) {
			return;
		}
		number = number < 0.0 ? 0.0 : number > 1.0 ? 1.0 : number;
		write_value("hw.backlight.level", (int)(number * 1000.0 + 0.5));
	} else if (key_is(key, CFSTR("DisplayBrightnessAuto"))) {
		write_value("hw.backlight.auto", number != 0.0);
	}
}

/* The kernel's answer for one of ours, retained (a copy); NULL for any other key. */
static CFTypeRef
from_kernel(CFTypeRef key)
{
	int value;

	if (key_is(key, CFSTR("DisplayBrightness"))) {
		int automatic = 0;
		float level;

		/*
		 * lapis: always the level the user set: with automatic on (backboardd turns it on), "shown" lags behind
		 * the panel's fade, and Control Center's slider, which reads the value back as it is dragged, was held
		 * there
		 */
		(void)automatic;
		if (!read_value("hw.backlight.level", &value)) {
			return NULL;
		}
		level = (float)value / 1000.0f;
		return CFNumberCreate(kCFAllocatorDefault, kCFNumberFloatType, &level);
	}
	if (key_is(key, CFSTR("CBBrightnessControlAvailable"))) {
		/*
		 * lapis: SpringBoard's SBDisplayBrightnessController asks this (and watches it) before it lets Control
		 * Center's slider set anything; CoreBrightness, which has no display of its own here, says no, and the
		 * slider springs back. The kernel has a backlight (brightness_init checked): yes.
		 */
		return CFRetain(kCFBooleanTrue);
	}
	if (key_is(key, CFSTR("DisplayBrightnessAuto"))) {
		if (!read_value("hw.backlight.auto", &value)) {
			return NULL;
		}
		return CFRetain(value ? kCFBooleanTrue : kCFBooleanFalse);
	}
	return NULL;
}

static signed char
set_property(int which, id self, SEL selector, id value, id key)
{
	trace_key("set", which, (CFTypeRef)key, (CFTypeRef)value);
	to_kernel((CFTypeRef)key, (CFTypeRef)value);
	return original_set[which](self, selector, value, key);
}

static id
copy_property(int which, id self, SEL selector, id key)
{
	CFTypeRef ours = from_kernel((CFTypeRef)key);
	id theirs;

	if (ours != NULL) {
		static int lapis_copies;

		if (__atomic_fetch_add(&lapis_copies, 1, __ATOMIC_RELAXED) < 80) {	/* lapis: who reads it back */
			char k[64] = "?", line[200];
			double number = 0;

			CFStringGetCString((CFStringRef)key, k, sizeof(k), kCFStringEncodingUTF8);
			number_of(ours, &number);
			snprintf(line, sizeof(line), "hakios-brightness: lapis: %s: %s copyPropertyForKey: %s = %g\n", process,
			    class_names[which], k, number);
			say(line);
		}
		trace_key("copy (ours)", which, (CFTypeRef)key, ours);
		return (id)ours;
	}
	theirs = original_copy[which](self, selector, key);
	trace_key("copy", which, (CFTypeRef)key, (CFTypeRef)theirs);
	return theirs;
}

static signed char client_set(id s, SEL c, id v, id k) { return set_property(CLIENT, s, c, v, k); }
static signed char server_set(id s, SEL c, id v, id k) { return set_property(SERVER, s, c, v, k); }
static id client_copy(id s, SEL c, id k) { return copy_property(CLIENT, s, c, k); }
static id server_copy(id s, SEL c, id k) { return copy_property(SERVER, s, c, k); }
static const IMP set_imps[CLASSES] = { (IMP)client_set, (IMP)server_set };
static const IMP copy_imps[CLASSES] = { (IMP)client_copy, (IMP)server_copy };

/* a method's type encoding without the offsets ("B32@0:8@16@24" -> "B@:@@") */
static bool
types_of(Method m, char *out, size_t size)
{
	const char *t = method_getTypeEncoding(m);
	size_t n = 0;

	if (t == NULL) {
		return false;
	}
	for (; *t != '\0' && n + 1 < size; t++) {
		if (*t < '0' || *t > '9') {
			out[n++] = *t;
		}
	}
	out[n] = '\0';
	return true;
}

static bool looked[CLASSES];           /* (written on the main queue, or in the constructor before anything else runs) */

static void
hook(int which)
{
	Class cls = __atomic_load_n(&looked[which], __ATOMIC_ACQUIRE) ? NULL : objc_getClass(class_names[which]);
	Method set = cls ? class_getInstanceMethod(cls, sel_registerName("setProperty:forKey:")) : NULL;
	Method copy = cls ? class_getInstanceMethod(cls, sel_registerName("copyPropertyForKey:")) : NULL;
	char set_types[32] = "?", copy_types[32] = "?", line[256];

	if (cls == NULL) {
		return;                 /* (this process has not got that half, or not yet) */
	}
	__atomic_store_n(&looked[which], true, __ATOMIC_RELEASE);
	if (set != NULL && types_of(set, set_types, sizeof(set_types)) &&
	    (strcmp(set_types, "B@:@@") == 0 || strcmp(set_types, "c@:@@") == 0)) {
		/* (the original kept before ours is in: another thread may call it the moment it is) */
		original_set[which] = (set_fn)method_getImplementation(set);
		method_setImplementation(set, set_imps[which]);
	}
	if (copy != NULL && types_of(copy, copy_types, sizeof(copy_types)) && strcmp(copy_types, "@@:@") == 0) {
		original_copy[which] = (copy_fn)method_getImplementation(copy);
		method_setImplementation(copy, copy_imps[which]);
	}
	snprintf(line, sizeof(line), "hakios-brightness: %s: %s: setProperty:forKey: %s (%s), copyPropertyForKey: %s (%s)\n",
	    process, class_names[which], original_set[which] ? "ours" : "LEFT ALONE", set_types,
	    original_copy[which] ? "ours" : "LEFT ALONE", copy_types);
	say(line);
}

/* ---- LAPIS HOOKS: the other setters of iOS 27's CoreBrightness ---------------------------------------- */
typedef uint64_t (*lapis_fn)(id, SEL, void *, void *, void *, void *);
struct lapis_hook {
	const char *cls, *sel;
	int key, value;                 /* which argument is which */
	lapis_fn original;
	bool looked;
};
static struct lapis_hook lapis_hooks[] = {
	{ "BLControl", "setPropertyWithKey:property:client:", 0, 1 },
	{ "BLControl", "setPropertyInternalWithKey:property:client:", 0, 1 },
	{ "BLControl", "setProperty:forKey:andHandle:error:", 1, 0 },
	{ "CBDisplayModule", "setProperty:forKey:", 1, 0 },
	{ "BrightnessSystemClient", "setProperty:withKey:andDisplay:", 1, 0 },
	{ "BrightnessSystemClient", "setProperty:forKey:withHandle:error:", 1, 0 },
	{ "BrightnessSystemClient", "setSyncProperty:forKey:withHandle:error:", 1, 0 },
};
#define LAPIS_HOOKS (sizeof(lapis_hooks) / sizeof(lapis_hooks[0]))
static int lapis_said;

static uint64_t
lapis_set(int n, id self, SEL selector, void *a0, void *a1, void *a2, void *a3)
{
	struct lapis_hook *h = &lapis_hooks[n];
	void *args[4] = { a0, a1, a2, a3 };
	CFTypeRef key = (CFTypeRef)args[h->key], value = (CFTypeRef)args[h->value];

	if (__atomic_fetch_add(&lapis_said, 1, __ATOMIC_RELAXED) < 300) {
		char k[96] = "?", line[300];
		double number = 0;

		if (key != NULL && CFGetTypeID(key) == CFStringGetTypeID()) {
			CFStringGetCString((CFStringRef)key, k, sizeof(k), kCFStringEncodingUTF8);
		}
		if (number_of(value, &number)) {
			snprintf(line, sizeof(line), "hakios-brightness: lapis: %s: %s %s %s = %g\n", process, h->cls, h->sel, k, number);
		} else {
			snprintf(line, sizeof(line), "hakios-brightness: lapis: %s: %s %s %s%s\n", process, h->cls, h->sel, k,
			    value != NULL ? " (not a number)" : " (nil)");
		}
		say(line);
	}
	if (key != NULL && CFGetTypeID(key) == CFStringGetTypeID()) {
		to_kernel(key, value);
	}
	return h->original(self, selector, a0, a1, a2, a3);
}
#define LAPIS_IMP(n) static uint64_t lapis_set##n(id s, SEL c, void *a, void *b, void *d, void *e) \
	{ return lapis_set(n, s, c, a, b, d, e); }
LAPIS_IMP(0) LAPIS_IMP(1) LAPIS_IMP(2) LAPIS_IMP(3) LAPIS_IMP(4) LAPIS_IMP(5) LAPIS_IMP(6)
static const IMP lapis_imps[] = { (IMP)lapis_set0, (IMP)lapis_set1, (IMP)lapis_set2, (IMP)lapis_set3,
	(IMP)lapis_set4, (IMP)lapis_set5, (IMP)lapis_set6 };
_Static_assert(sizeof(lapis_imps) / sizeof(lapis_imps[0]) == LAPIS_HOOKS, "one IMP a hook");

static void
lapis_hook(unsigned n)
{
	struct lapis_hook *h = &lapis_hooks[n];
	Class cls = __atomic_load_n(&h->looked, __ATOMIC_ACQUIRE) ? NULL : objc_getClass(h->cls);
	Method m = cls ? class_getInstanceMethod(cls, sel_registerName(h->sel)) : NULL;
	char types[48] = "?", line[300];
	bool ok;

	if (cls == NULL) {
		return;
	}
	__atomic_store_n(&h->looked, true, __ATOMIC_RELEASE);
	/* every argument an object or a pointer, and an answer in x0 (or none) */
	ok = m != NULL && types_of(m, types, sizeof(types)) && strchr("vBcCiIqQ@", types[0]) != NULL &&
	    (int)method_getNumberOfArguments(m) - 2 > (h->key > h->value ? h->key : h->value) &&
	    (int)method_getNumberOfArguments(m) - 2 <= 4 && strpbrk(types + 1, "fd{") == NULL;
	if (ok) {
		h->original = (lapis_fn)method_getImplementation(m);
		method_setImplementation(m, lapis_imps[n]);
	}
	snprintf(line, sizeof(line), "hakios-brightness: lapis: %s: %s %s %s (%s)\n", process, h->cls, h->sel,
	    ok ? "ours" : m ? "LEFT ALONE" : "not there", types);
	say(line);
}

static bool
lapis_wanted(void)
{
	for (unsigned n = 0; n < LAPIS_HOOKS; n++) {
		if (!__atomic_load_n(&lapis_hooks[n].looked, __ATOMIC_ACQUIRE)) {
			return true;
		}
	}
	return false;
}

static void
lapis_hook_all(void)
{
	for (unsigned n = 0; n < LAPIS_HOOKS; n++) {
		lapis_hook(n);
	}
}

static bool hook_queued;                /* a look on the main queue is asked for and has not begun */

static void
hook_late(void *context __attribute__((unused)))
{
	__atomic_store_n(&hook_queued, false, __ATOMIC_SEQ_CST);
	for (int which = 0; which < CLASSES; which++) {
		hook(which);
	}
	lapis_hook_all();
}

/*
 * (the Objective-C runtime has read an image's classes: those of a framework loaded only now). It calls this with
 * its lock held, and objc_getClass and the method functions take that lock again, which aborts the process: so
 * here only whether a class is still to be found is asked, and the looking is done on the main queue, outside it.
 */
static void
image_loaded(const struct mach_header *header __attribute__((unused)))
{
	bool wanted = false;

	for (int which = 0; which < CLASSES; which++) {
		wanted = wanted || !__atomic_load_n(&looked[which], __ATOMIC_ACQUIRE);
	}
	wanted = wanted || lapis_wanted();
	if (wanted && !__atomic_exchange_n(&hook_queued, true, __ATOMIC_SEQ_CST)) {
		dispatch_async_f(dispatch_get_main_queue(), NULL, hook_late);
	}
}

__attribute__((constructor)) static void
brightness_init(void)
{
	char arguments[1024];
	size_t size = sizeof(arguments);
	int backend_ok;
	char backend[16] = "?";
	size_t backend_size = sizeof(backend);

	if (sysctlbyname("kern.bootargs", arguments, &size, NULL, 0) == 0) {
		arguments[sizeof(arguments) - 1] = '\0';
		trace = strstr(arguments, "bl_trace=1") != NULL;
	}
	{
		const char *name = getprogname();

		if (name != NULL) {
			strlcpy(process, name, sizeof(process));
		}
	}
	backend_ok = sysctlbyname("hw.backlight.backend", backend, &backend_size, NULL, 0) == 0;
	if (!backend_ok || strcmp(backend, "none") == 0) {
		char line[160];

		snprintf(line, sizeof(line), "hakios-brightness: %s: the kernel has no backlight (%s): CoreBrightness left alone\n",
		    process, backend_ok ? backend : "no hw.backlight");
		say(line);
		return;
	}
	for (int which = 0; which < CLASSES; which++) {
		hook(which);
	}
	lapis_hook_all();
	objc_addLoadImageFunc(image_loaded);
}

/*
 * lapis k168: the Auto-Brightness switch. Settings (Accessibility > Display & Text Size, AccessibilitySettings.bundle's
 * AXDisplayController) shows it only when MGGetBoolAnswer("ambient-light-sensor") is true, and MobileGestalt, which
 * knows no such phone, says no. The phone has one now (the SCP's sip1328_als, lapis_keys.c k167/k168), and the
 * kernel's automatic curve (hw.backlight.auto, hw.backlight.lux) is what the switch turns on: yes, when the kernel
 * has had a light reading at all (hw.sensors.lux_number). Every other key is MobileGestalt's own answer.
 * Interposed: AccessibilitySettings is not in the shared cache, so its call to libMobileGestalt goes through here.
 */
extern int MGGetBoolAnswer(CFStringRef key);

static int
lapis_MGGetBoolAnswer(CFStringRef key)
{
	int number = 0;

	if (key != NULL && CFGetTypeID(key) == CFStringGetTypeID() &&
	    CFStringCompare(key, CFSTR("ambient-light-sensor"), 0) == kCFCompareEqualTo &&
	    read_value("hw.sensors.lux_number", &number) && number > 0) {
		static bool said;

		if (!said) {
			said = true;
			say("hakios-brightness: MGGetBoolAnswer(ambient-light-sensor): yes (the SCP's light sensor)\n");
		}
		return 1;
	}
	return MGGetBoolAnswer(key);
}

__attribute__((used)) static const struct {
	const void *replacement;
	const void *replacee;
} lapis_brightness_interpose[] __attribute__((section("__DATA,__interpose"))) = {
	{ (const void *)lapis_MGGetBoolAnswer, (const void *)MGGetBoolAnswer },
};
