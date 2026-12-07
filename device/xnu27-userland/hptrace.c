/*
 * hptrace: where UIKit's feedbacks stop on the lapis iOS 27 port (k92).
 *
 * k91: the keyboard's taps and CoreHaptics itself (hpprobe's CHHapticEngine) reach the motor, but the long press on an
 * icon and UIKit's UIImpactFeedbackGenerator write nothing to /dev/hakios-haptic. Injected into SpringBoard and
 * Preferences (etc/inject.conf), this logs on standard error the calls UIKit's feedback path makes, from the
 * generator (_isEnabled, _setupEnginesIfNeededForFeedback:, _playFeedback:, ...) to _UIFeedbackEngine and its
 * CoreHaptics engine, with their answers. Only methods whose arguments and answer are integers or pointers are
 * hooked (the hooks pass x0-x5 through and leave the floating-point registers alone).
 */
#include <dispatch/dispatch.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef uint64_t (*fn6)(id, SEL, uint64_t, uint64_t, uint64_t, uint64_t);

struct hp_hook {
	const char *cls, *sel;
	bool meta;                      /* a class method */
	fn6 original;
	bool done;
	unsigned said;
};
static struct hp_hook hooks[] = {
	{ "UIFeedbackGenerator", "_isEnabled" },
	{ "UIFeedbackGenerator", "_setupEnginesIfNeededForFeedback:" },
	{ "UIFeedbackGenerator", "_setupForFeedback:" },
	{ "UIFeedbackGenerator", "_playFeedback:" },
	{ "UIFeedbackGenerator", "__activateWithStyle:forFeedback:completionBlock:" },
	{ "UIFeedbackGenerator", "_outputMode" },
	{ "UIFeedbackGenerator", "prepare" },
	{ "UIFeedbackGenerator", "engines" },
	{ "_UIFeedbackEngine", "isEnabled" },
	{ "_UIFeedbackEngine", "_setEnabled:" },
	{ "_UIFeedbackEngine", "_internal_activateEngine" },
	{ "_UIFeedbackEngine", "_internal_activate:andPerformWhenRunning:" },
	{ "_UIFeedbackEngine", "_internal_isSuspended" },
	{ "_UIFeedbackEngine", "_internal_setSuspended:" },
	{ "_UIFeedbackEngine", "_supportsPlayingFeedback:", true },
	{ "_UIFeedbackEngine", "sharedEngine", true },
	{ "_UIFeedbackCoreHapticsEngine", "sharedEngine", true },
	{ "_UIFeedbackCoreHapticsEngine", "_supportsPlayingIndividualFeedback:", true },
	{ "_UIFeedbackCoreHapticsEngine", "_supportsPlayingIndividualFeedback:allowsIgnoreCapture:", true },
	{ "_UIFeedbackCoreHapticsEngine", "_internal_createCoreHapticsEngine" },
	{ "_UIFeedbackCoreHapticsEngine", "_internal_initializeCoreHapticsEngine" },
	{ "_UIFeedbackCoreHapticsEngine", "_internal_activateUnderlyingPlayerWithCompletion:" },
	{ "_UIFeedbackCoreHapticsEngine", "_internal_startRunningFeedbackPlayerWithCompletion:" },
	{ "_UIFeedbackCoreHapticsEngine", "_internal_dequeueReusableFeedbackPlayerWithCompletionBlock:" },
	{ "_UIFeedbackCoreHapticsEngine", "_internal_coreHapticsEngineFinishedWithError:completion:" },
	{ "_UIFeedbackCoreHapticsEngine", "_coreHapticsEngineStoppedForReason:" },
};
#define HOOKS (sizeof(hooks) / sizeof(hooks[0]))
#define SAY_EACH 40
static char process[64] = "?";
static char types[HOOKS][48];

static void
say(const char *text)
{
	write(2, text, strlen(text));
}

/* an argument or an answer, by its type: an object's class, or the number */
static void
show(char *out, size_t size, char type, uint64_t v)
{
	if (type == '@' && v != 0) {
		snprintf(out, size, "<%s %#llx>", object_getClassName((id)v), (unsigned long long)v);
	} else {
		snprintf(out, size, "%#llx", (unsigned long long)v);
	}
}

static uint64_t
traced(unsigned n, id self, SEL sel, uint64_t a, uint64_t b, uint64_t c, uint64_t d)
{
	struct hp_hook *h = &hooks[n];
	uint64_t args[4] = { a, b, c, d }, r;
	unsigned said = __atomic_fetch_add(&h->said, 1, __ATOMIC_RELAXED);
	const char *t = types[n];       /* answer, self, _cmd, the arguments */
	size_t nargs = strlen(t) >= 3 ? strlen(t) - 3 : 0;

	r = h->original(self, sel, a, b, c, d);
	if (said < SAY_EACH) {
		char line[512], piece[96];
		int len = snprintf(line, sizeof(line), "hptrace: %s: %c[%s %s]", process, h->meta ? '+' : '-',
		    object_getClassName(self), h->sel);

		for (size_t i = 0; i < nargs && i < 4 && len < (int)sizeof(line); i++) {
			show(piece, sizeof(piece), t[3 + i], args[i]);
			len += snprintf(line + len, sizeof(line) - len, " %s", piece);
		}
		if (t[0] != 'v' && len < (int)sizeof(line)) {
			show(piece, sizeof(piece), t[0], r);
			len += snprintf(line + len, sizeof(line) - len, " -> %s", piece);
		}
		if (len < (int)sizeof(line)) {
			snprintf(line + len, sizeof(line) - len, "%s\n", said + 1 == SAY_EACH ? " (no more of these)" : "");
		}
		say(line);
	}
	return r;
}
#define IMP_N(n) static uint64_t imp##n(id s, SEL c, uint64_t a, uint64_t b, uint64_t d, uint64_t e) \
	{ return traced(n, s, c, a, b, d, e); }
IMP_N(0) IMP_N(1) IMP_N(2) IMP_N(3) IMP_N(4) IMP_N(5) IMP_N(6) IMP_N(7) IMP_N(8) IMP_N(9) IMP_N(10) IMP_N(11)
IMP_N(12) IMP_N(13) IMP_N(14) IMP_N(15) IMP_N(16) IMP_N(17) IMP_N(18) IMP_N(19) IMP_N(20) IMP_N(21) IMP_N(22)
IMP_N(23) IMP_N(24) IMP_N(25)
static const IMP imps[] = { (IMP)imp0, (IMP)imp1, (IMP)imp2, (IMP)imp3, (IMP)imp4, (IMP)imp5, (IMP)imp6,
	(IMP)imp7, (IMP)imp8, (IMP)imp9, (IMP)imp10, (IMP)imp11, (IMP)imp12, (IMP)imp13, (IMP)imp14, (IMP)imp15,
	(IMP)imp16, (IMP)imp17, (IMP)imp18, (IMP)imp19, (IMP)imp20, (IMP)imp21, (IMP)imp22, (IMP)imp23, (IMP)imp24,
	(IMP)imp25 };
_Static_assert(sizeof(imps) / sizeof(imps[0]) == HOOKS, "one IMP a hook");

/* the type encoding without its offsets: answer, self, _cmd, arguments */
static bool
types_of(Method m, char *out, size_t size)
{
	const char *t = method_getTypeEncoding(m);
	size_t n = 0;

	if (t == NULL) {
		return false;
	}
	/* one letter a value: digits, qualifiers and blocks' '?' dropped; a pointer is '^' whatever it points to */
	for (; *t != '\0' && n + 1 < size; t++) {
		if (*t == '^') {
			out[n++] = '^';
			if (t[1] == '{' || t[1] == '(') {
				out[n++] = '{';         /* (refused below) */
			}
			while (t[1] != '\0' && (t[1] < '0' || t[1] > '9')) {
				t++;
			}
		} else if ((*t < '0' || *t > '9') && strchr("rnNoOV?", *t) == NULL) {
			out[n++] = *t;
		}
	}
	out[n] = '\0';
	return true;
}

static unsigned
hook_all(void)
{
	unsigned missing = 0;

	for (unsigned n = 0; n < HOOKS; n++) {
		struct hp_hook *h = &hooks[n];
		Class cls;
		Method m;
		char line[300];
		bool ok;

		if (h->done) {
			continue;
		}
		cls = objc_getClass(h->cls);
		if (cls == NULL) {
			missing++;
			continue;
		}
		h->done = true;
		m = h->meta ? class_getClassMethod(cls, sel_registerName(h->sel)) :
		    class_getInstanceMethod(cls, sel_registerName(h->sel));
		ok = m != NULL && types_of(m, types[n], sizeof(types[n])) && strchr("vBcCiIqQ@#:^*", types[n][0]) != NULL &&
		    method_getNumberOfArguments(m) <= 6 && strpbrk(types[n] + 1, "fd{(") == NULL;
		if (ok) {
			h->original = (fn6)method_getImplementation(m);
			method_setImplementation(m, imps[n]);
		}
		snprintf(line, sizeof(line), "hptrace: %s: %c[%s %s] %s (%s)\n", process, h->meta ? '+' : '-', h->cls, h->sel,
		    ok ? "traced" : m ? "LEFT ALONE" : "not there", m ? types[n] : "-");
		say(line);
	}
	return missing;
}

static void
hook_later(void *context __attribute__((unused)))
{
	if (hook_all() != 0) {
		dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC), dispatch_get_main_queue(), NULL, hook_later);
	}
}

__attribute__((constructor)) static void
hptrace_init(void)
{
	const char *name = getprogname();

	if (name != NULL) {
		strlcpy(process, name, sizeof(process));
	}
	dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 2), dispatch_get_main_queue(), NULL, hook_later);
}
