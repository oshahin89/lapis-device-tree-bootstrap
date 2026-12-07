/*
 * libhakios-fltrace: the flashlight's Objective-C calls in SpringBoard and Control Center's controls extension, to
 * the console (k134). Inserted by /hakios/etc/inject.conf.
 *
 * k132: AVFlashlight -> cameracaptured -> /dev/hakios-torch works (torch_test lit it). But Control Center's
 * flashlight and the lock screen's flashlight button do nothing: no client ever reaches cameracaptured, and the
 * icon does not even react. Their code is in the shared cache, where libhakios-btlog's interposed os_log does not
 * reach. Here every method of the classes whose name has "Flashlight" in it (but views and accessibility) whose
 * type is one of a few simple ones (those named, and the program's own) is replaced by one that says the call and what it returned, then calls Apple's:
 * the first 12 calls of each. Classes are looked for at start and again later (bundles load late).
 *
 * k134: SpringBoard's AVFlashlight, made early in its start-up, says -isAvailable 0 for good (and so
 * -[SBUIFlashlightController isAvailable] 0, -[CSFlashlightQuickAction allowsInteraction] 0, Control Center's module
 * dead), while one made later (torch_test, k132) says 1 and lights. k135: 15 s to 3 minutes into SpringBoard, if the
 * controller's flashlight is still unavailable, it is asked to reconnect to its server (-_reconnectToServer); if it
 * still says 0, the controller is given a new AVFlashlight (-_main_configureWithFlashlight:, as its own start-up
 * does). The old one is kept (retained): it has the controller's key-value observers.
 *
 * k135: the new one said 1, the controller and Control Center's module took it -- and at once cameracaptured's
 * flashlight server said "unavailable" to every client: -[FigFlashlightLocal
 * _handleDeviceAvailabilityChangedNotification:] passes on the capture device vendor's "no camera device" as the
 * flashlight's availability (the light here is the kernel's, no camera's). k136: in cameracaptured that handler
 * (both forms) does nothing, and says so the first times.
 *
 * k136: still "unavailable" a moment after each new client: -[FigFlashlightLocal notifyForCurrentState] posts the
 * availability from the (camera) device, not from -isAvailable. k137: -[FigFlashlightLocal _postNotification:withValue:]
 * posts an availability notification's value as true (every notification's name and value said, the first 40 times).
 * And SpringBoard's repair looks at the controller's own -isAvailable (the controller kept its first AVFlashlight in
 * its variable, so every check made another). k137: Control Center's and the lock screen's flashlight work.
 *
 * Built (hakios darwin/userland/env.sh sourced): $DYN -dynamiclib -install_name /hakios/lib/libhakios-fltrace.dylib -lobjc
 * -framework CoreFoundation, pac_strip, ldid -S; into root26-darwin-tree/lib; inject.conf:
 * "/hakios/lib/libhakios-fltrace.dylib SpringBoard ControlCenterControlsExtension cameracaptured".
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

				*say_it = hooked[i].calls++ < 12;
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

static const char *
name_of(id object, char *out, size_t size)
{
	if (object == NULL) {
		return "nil";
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

#define PFX "fltrace: %s[%d] %c[%s %s]"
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
	char t[100], u[100];

	BEGIN(nil)
	id r = ((id (*)(id, SEL, id))imp)(self, sel, a);
	if (say_it) {
		say(PFX " %s -> %s\n", PARGS, name_of(a, t, sizeof(t)), name_of(r, u, sizeof(u)));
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
		{ "c@:f^@", (IMP)w_B_f_err }, { "@@:@", (IMP)w_at_at },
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
	return strstr(name, "Flashlight") != NULL && strstr(name, "View") == NULL && strstr(name, "Accessibility") == NULL &&
	       strstr(name, "Layer") == NULL && strstr(name, "Analytics") == NULL && strncmp(name, "Hakios", 6) != 0 &&
	       strncmp(name, "NSKVONotifying", 14) != 0;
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
		say("fltrace: %s[%d]: %u methods of %s watched\n", getprogname(), getpid(), made, class_getName(cls));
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

/* the classes by name (not objc_copyClassList: it would realize every class of SpringBoard), and the main program's own */
static void
scan(void)
{
	static const char *const names[] = {
		"SBUIFlashlightController", "SBFlashlightActivityManager", "CSFlashlightQuickAction", "AVFlashlight",
		"CCUIFlashlightModule", "CCUIFlashlightModuleViewController", "SBFlashlightElement", "SBFlashlightActivityElement",
		"WFFlashlightSettingsClient", "CBFlashlightManager", "FigFlashlightLocal",
	};
	const char *main_image = _dyld_get_image_name(0);
	unsigned count = 0;
	const char **own;

	for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		scan_name(names[i]);
	}
	own = main_image != NULL ? objc_copyClassNamesForImage(main_image, &count) : NULL;
	for (unsigned i = 0; own != NULL && i < count; i++) {
		if (wanted_class(own[i])) {
			scan_name(own[i]);
		}
	}
	free(own);
}

/* ---- k135: SpringBoard's flashlight made available ----------------------------------------------------- */

static id
controller_flashlight(id controller, Ivar *where)
{
	unsigned count = 0;
	Ivar *ivars = class_copyIvarList(object_getClass(controller), &count);
	id found = nil;

	for (unsigned i = 0; i < count && found == nil; i++) {
		const char *type = ivar_getTypeEncoding(ivars[i]);

		if (type != NULL && strcmp(type, "@\"AVFlashlight\"") == 0) {
			found = object_getIvar(controller, ivars[i]);
			*where = ivars[i];
		}
	}
	free(ivars);
	return found;
}

static BOOL
available(id object)
{
	return object != nil && ((BOOL (*)(id, SEL))objc_msgSend)(object, sel_registerName("isAvailable"));
}

static void
repair(unsigned step)
{
	Class cls = objc_lookUpClass("SBUIFlashlightController"), av = objc_lookUpClass("AVFlashlight");
	id controller, light, fresh;
	Ivar ivar = NULL;

	if (cls == NULL || av == NULL) {
		say("fltrace: repair: no SBUIFlashlightController or AVFlashlight\n");
		return;
	}
	controller = ((id (*)(id, SEL))objc_msgSend)((id)cls, sel_registerName("sharedInstance"));
	light = controller != nil ? controller_flashlight(controller, &ivar) : nil;
	if (light == nil) {
		say("fltrace: repair %u: the controller has no AVFlashlight (yet)\n", step);
		return;
	}
	if (available(light) || ((BOOL (*)(id, SEL))objc_msgSend)(controller, sel_registerName("isAvailable"))) {
		say("fltrace: repair %u: SpringBoard's flashlight is available: nothing to do\n", step);
		return;
	}
	if (step == 0) {
		if (class_getInstanceMethod(av, sel_registerName("_reconnectToServer")) != NULL) {
			((void (*)(id, SEL))objc_msgSend)(light, sel_registerName("_reconnectToServer"));
			say("fltrace: repair 0: SpringBoard's flashlight unavailable: reconnected; now available %d\n", (int)available(light));
		}
		return;
	}
	fresh = ((id (*)(id, SEL))objc_msgSend)(((id (*)(id, SEL))objc_msgSend)((id)av, sel_registerName("alloc")),
	    sel_registerName("init"));
	say("fltrace: repair 1: still unavailable: a new AVFlashlight (available %d) given to the controller\n", (int)available(fresh));
	if (fresh == nil) {
		return;
	}
	((id (*)(id, SEL))objc_msgSend)(light, sel_registerName("retain"));      /* (kept: the old one's observers) */
	((void (*)(id, SEL, id))objc_msgSend)(controller, sel_registerName("_main_configureWithFlashlight:"), fresh);
	say("fltrace: repair 1: the controller now says available %d\n",
	    (int)((BOOL (*)(id, SEL))objc_msgSend)(controller, sel_registerName("isAvailable")));
}

/* ---- k136: cameracaptured: the camera device's availability is not the flashlight's ------------------ */

static unsigned ignored;

static void
ignore_1(id self, SEL sel, id a)
{
	(void)self;
	(void)a;
	if (ignored++ < 12) {
		say("fltrace: cameracaptured: -[FigFlashlightLocal %s] ignored (the flashlight stays available)\n", sel_getName(sel));
	}
}

static void
ignore_2(id self, SEL sel, id a, id b)
{
	(void)self;
	(void)a;
	(void)b;
	if (ignored++ < 12) {
		say("fltrace: cameracaptured: -[FigFlashlightLocal %s] ignored (the flashlight stays available)\n", sel_getName(sel));
	}
}

/* k137: an availability notification of the flashlight server: always "available" */
typedef void (*post_fn)(id, SEL, const void *, const void *);
static post_fn original_post;
static unsigned posts;

static void
post_available(id self, SEL sel, const void *name, const void *value)
{
	char text[96] = "?", was[48] = "?";
	bool availability = false;

	if (name != NULL && CFGetTypeID(name) == CFStringGetTypeID()) {
		CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
		availability = strstr(text, "vailab") != NULL;
	}
	if (value == NULL) {
		snprintf(was, sizeof(was), "nil");
	} else if (CFGetTypeID(value) == CFBooleanGetTypeID()) {
		snprintf(was, sizeof(was), "%s", CFBooleanGetValue(value) ? "true" : "false");
	} else if (CFGetTypeID(value) == CFNumberGetTypeID()) {
		double number = 0;

		CFNumberGetValue(value, kCFNumberDoubleType, &number);
		snprintf(was, sizeof(was), "%g", number);
	}
	if (posts++ < 40) {
		say("fltrace: cameracaptured: the flashlight posts %s = %s%s\n", text, was, availability ? " -> true" : "");
	}
	original_post(self, sel, name, availability ? kCFBooleanTrue : value);
}

static void
keep_available(void)
{
	static const struct {
		const char *sel;
		const char *types;
		IMP imp;
	} table[] = {
		{ "_handleDeviceAvailabilityChangedNotification:", "v@:@", (IMP)ignore_1 },
		{ "_handleDeviceAvailabilityChangedNotification:withWeakReference:", "v@:@@", (IMP)ignore_2 },
	};
	Class local = objc_lookUpClass("FigFlashlightLocal");

	if (local == NULL) {
		say("fltrace: cameracaptured: no FigFlashlightLocal\n");
		return;
	}
	for (unsigned i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
		Method m = class_getInstanceMethod(local, sel_registerName(table[i].sel));
		char plain[64];

		if (m == NULL) {
			say("fltrace: cameracaptured: no -[FigFlashlightLocal %s]\n", table[i].sel);
			continue;
		}
		plain_types(method_getTypeEncoding(m), plain, sizeof(plain));
		if (strcmp(plain, table[i].types) != 0) {
			say("fltrace: cameracaptured: -[FigFlashlightLocal %s] is %s, not %s: left alone\n", table[i].sel, plain,
			    table[i].types);
			continue;
		}
		method_setImplementation(m, table[i].imp);
		say("fltrace: cameracaptured: -[FigFlashlightLocal %s]: the camera's availability is not passed on\n", table[i].sel);
	}

	Method post = class_getInstanceMethod(local, sel_registerName("_postNotification:withValue:"));

	if (post == NULL || method_getNumberOfArguments(post) != 4) {
		say("fltrace: cameracaptured: no -[FigFlashlightLocal _postNotification:withValue:] of two arguments\n");
		return;
	}
	char a2[32] = "", a3[32] = "", r[8] = "";

	method_getArgumentType(post, 2, a2, sizeof(a2));
	method_getArgumentType(post, 3, a3, sizeof(a3));
	method_getReturnType(post, r, sizeof(r));
	if (r[0] != 'v' || (a2[0] != '@' && a2[0] != '^') || (a3[0] != '@' && a3[0] != '^')) {
		say("fltrace: cameracaptured: -[FigFlashlightLocal _postNotification:withValue:] is %s %s %s: left alone\n", r, a2, a3);
		return;
	}
	original_post = (post_fn)method_setImplementation(post, (IMP)post_available);
	say("fltrace: cameracaptured: -[FigFlashlightLocal _postNotification:withValue:] (%s %s): availability posted as true\n", a2, a3);
}

__attribute__((constructor)) static void
fltrace_start(void)
{
	static const int later[] = { 3, 10, 30, 90 };
	const char *name = getprogname();

	if (name == NULL || (strcmp(name, "SpringBoard") != 0 && strcmp(name, "ControlCenterControlsExtension") != 0 &&
	    strcmp(name, "cameracaptured") != 0)) {
		return;
	}
	if (strcmp(name, "cameracaptured") == 0) {
		keep_available();
	}
	scan();
	if (strcmp(name, "SpringBoard") == 0) {
		/* (k135: the controller had its AVFlashlight only after 20 s; checked until 3 minutes) */
		static const int at[] = { 20, 40, 60, 90, 120, 180 };

		for (unsigned i = 0; i < sizeof(at) / sizeof(at[0]); i++) {
			dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)at[i] * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
				repair(1);
			});
		}
	}
	for (unsigned i = 0; i < sizeof(later) / sizeof(later[0]); i++) {
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)later[i] * NSEC_PER_SEC),
		    dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
			scan();
		});
	}
}
