/*
 * hptrace: where UIKit's feedbacks stop on the lapis iOS 27 port (k92).
 *
 * k91: the keyboard's taps and CoreHaptics itself (hpprobe's CHHapticEngine) reach the motor, but the long press on an
 * icon and UIKit's UIImpactFeedbackGenerator write nothing to /dev/hakios-haptic. Injected into SpringBoard and
 * Preferences (etc/inject.conf), this logs on standard error the calls UIKit's feedback path makes, from the
 * generator (_isEnabled, _setupEnginesIfNeededForFeedback:, _playFeedback:, ...) to _UIFeedbackEngine and its
 * CoreHaptics engine, with their answers. Only methods whose arguments and answer are integers or pointers are
 * hooked (the hooks pass x0-x5 through and leave the floating-point registers alone).
 * k93: k92 showed SpringBoard's -[_UIFeedbackCoreHapticsEngine _internal_createCoreHapticsEngine] answering nil (the
 * long press's feedback then has no engine). Also traced: CHHapticEngine's initializers with their options and the
 * NSError they give back, and CoreHaptics' supportsHapticServer / supports1stPartyHaptics.
 * k96: k95 showed UIKit's whole path succeeding (pattern, privileged player), yet nothing reaching the motor; its
 * engines alone ask for Locality FullGamut. The engines' options lose their Locality here (the fix tried).
 */
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <Block.h>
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
	int err;                        /* k93: which argument (from 1) is an NSError **, said after the call */
	int blk;                        /* k94: which argument (from 1) is a ^(NSError *) completion, said when it runs */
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
	/* k93: k92 showed UIKit's _internal_createCoreHapticsEngine answering nil: CoreHaptics' side */
	{ "CHHapticEngine", "initWithOptions:error:", false, 2 },
	{ "CHHapticEngine", "initWithAudioSession:sessionIsShared:options:error:", false, 4 },
	{ "CHHapticEngine", "initWithAudioSessionID:options:error:", false, 3 },
	{ "CHHapticEngine", "doInitWithOptions:error:", false, 2 },
	{ "CHHapticEngine", "doInit:sessionIsShared:options:bypassAudioSession:error:", false, 5 },
	{ "CHHapticEngine", "initAndReturnError:", false, 1 },
	{ "CHHapticEngine", "supportsHapticServer", true },
	{ "CHHapticEngine", "supports1stPartyHaptics", true },
	{ "_UIFeedbackCoreHapticsEngine", "_additionalEngineOptions", true },
	/* k94: k93 showed CHHapticEngine made fine, but UIKit's main engine never plays and its haptics-only one stops
	 * right after each start: CoreHaptics' starts, stops and players */
	{ "CHHapticEngine", "startWithCompletionHandler:", false, 0, 1 },
	{ "CHHapticEngine", "doStartWithCompletionHandler:", false, 0, 1 },
	{ "CHHapticEngine", "startAndReturnError:", false, 1 },
	{ "CHHapticEngine", "stopWithCompletionHandler:", false, 0, 1 },
	{ "CHHapticEngine", "doStopWithCompletionHandler:", false, 0, 1 },
	{ "CHHapticEngine", "createPlayerWithPattern:error:", false, 2 },
	{ "CHHapticEngine", "createAdvancedPlayerWithPattern:error:", false, 2 },
	{ "CHHapticEngine", "doPlayPattern:error:", false, 2 },
	{ "CHHapticEngine", "handleFinish:" },
	{ "CHHapticEngine", "notifyWhenPlayersFinished:" },
	{ "CHHapticEngine", "setPlaysHapticsOnly:" },
	{ "CHHapticEngine", "startIdleTimerWithHandler:" },
	{ "CHHapticEngine", "stopPrewarm" },
	{ "CHHapticEngine", "finishInit:" },
	/* k95: k94 showed every engine starting with no error and players dequeued, yet nothing reaches the motor on
	 * the long press: UIKit's player, from the feedback to the pattern and the CoreHaptics player */
	{ "_UIFeedbackCoreHapticsPlayer", "_internal_createPatternForFeedbackData:feedback:engine:" },
	{ "_UIFeedbackCoreHapticsPlayer", "_internal_createPlayerWithPattern:" },
	{ "_UIFeedbackCoreHapticsPlayer", "_internal_createEventsForFeedbackData:engine:parameters:parameterCurves:" },
	{ "_UIFeedbackCoreHapticsPlayer", "_internal_createEventsForLibraryFeedbackData:engine:parameters:parameterCurves:" },
	{ "_UIFeedbackCoreHapticsPlayer", "_internal_createEventsForFileFeedbackData:engine:parameters:parameterCurves:" },
	{ "_UIFeedbackCoreHapticsPlayer", "_internal_createEventsForLegacyFeedbackData:" },
	{ "_UIFeedbackCoreHapticsPlayer", "_internal_createEventsForTransientHapticData:" },
	{ "_UIFeedbackCoreHapticsPlayer", "_internal_immediateParametersForFeedbackData:" },
	{ "_UIFeedbackCoreHapticsPlayer", "_stopFeedback:" },
	{ "_UIFeedbackCoreHapticsPlayer", "initWithEngine:" },
	{ "CHHapticPattern", "initWithEvents:parameters:error:", false, 3 },
	{ "CHHapticPattern", "initWithEvents:parameterCurves:error:", false, 3 },
	{ "CHHapticPattern", "initWithDictionary:error:", false, 2 },
	{ "CHHapticEngine", "createPrivilegedPlayerWithPlayable:error:", false, 2 },
};
#define HOOKS (sizeof(hooks) / sizeof(hooks[0]))
#define SAY_EACH 40
static char process[64] = "?";
static bool remove_locality = true;     /* k96: the fix tried: UIKit's engines without Locality FullGamut */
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
	if (type == '@' && v != 0 && (strstr(object_getClassName((id)v), "Dictionary") != NULL ||
	    strstr(object_getClassName((id)v), "Error") != NULL || strstr(object_getClassName((id)v), "String") != NULL ||
	    strstr(object_getClassName((id)v), "Array") != NULL)) {
		id d = ((id (*)(id, SEL))objc_msgSend)((id)v, sel_registerName("description"));
		const char *text = d ? ((const char *(*)(id, SEL))objc_msgSend)(d, sel_registerName("UTF8String")) : NULL;
		snprintf(out, size, "<%s %s>", object_getClassName((id)v), text ? text : "?");
		for (char *q = out; *q != '\0'; q++) {
			if (*q == '\n') {
				*q = ' ';
			}
		}
	} else if (type == '@' && v != 0) {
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
	uint64_t errp = h->err >= 1 && h->err <= 4 ? args[h->err - 1] : 0;

	if (errp != 0) {
		*(id *)errp = NULL;
	}
	if (h->blk >= 1 && h->blk <= 4 && args[h->blk - 1] != 0) {
		/* k94: say the completion's NSError when it runs */
		void (^orig)(id) = (void (^)(id))(void *)args[h->blk - 1];
		const char *cls = h->cls, *name = h->sel;
		void (^wrap)(id) = ^(id e) {
			char line[900], piece[700];

			show(piece, sizeof(piece), '@', (uint64_t)e);
			snprintf(line, sizeof(line), "hptrace: %s: -[%s %s] completion: %s\n", process, cls, name, e ? piece : "no error");
			say(line);
			orig(e);
		};
		args[h->blk - 1] = (uint64_t)(void *)Block_copy(wrap);
	}
	if (strcmp(h->cls, "CHHapticEngine") == 0 && (strcmp(h->sel, "initWithAudioSession:sessionIsShared:options:error:") == 0 ||
	    strcmp(h->sel, "initWithOptions:error:") == 0)) {
		/* k96: UIKit's engines ask for Locality FullGamut, and nothing they play reaches the motor; hpprobe's engine
		 * (no Locality) does. Ask for the default locality instead. */
		int at = h->sel[4] == 'O' ? 0 : 2;
		id options = (id)(void *)args[at];

		if (options != NULL && remove_locality) {
			id key = ((id (*)(id, SEL, const char *))objc_msgSend)((id)objc_getClass("NSString"),
			    sel_registerName("stringWithUTF8String:"), "Locality");

			if (((id (*)(id, SEL, id))objc_msgSend)(options, sel_registerName("objectForKey:"), key) != NULL) {
				id copy = ((id (*)(id, SEL))objc_msgSend)(options, sel_registerName("mutableCopy"));

				((void (*)(id, SEL, id))objc_msgSend)(copy, sel_registerName("removeObjectForKey:"), key);
				args[at] = (uint64_t)(void *)copy;
				say("hptrace: k96: Locality taken out of a CHHapticEngine's options\n");
			}
		}
	}
	r = h->original(self, sel, args[0], args[1], args[2], args[3]);
	if (said < SAY_EACH) {
		char line[1400], piece[600];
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
		if (errp != 0 && *(id *)errp != NULL && len < (int)sizeof(line)) {
			show(piece, sizeof(piece), '@', (uint64_t)*(id *)errp);
			len += snprintf(line + len, sizeof(line) - len, " error %s", piece);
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
IMP_N(23) IMP_N(24) IMP_N(25) IMP_N(26) IMP_N(27) IMP_N(28) IMP_N(29) IMP_N(30) IMP_N(31) IMP_N(32) IMP_N(33)
IMP_N(34) IMP_N(35) IMP_N(36) IMP_N(37) IMP_N(38) IMP_N(39) IMP_N(40) IMP_N(41) IMP_N(42) IMP_N(43) IMP_N(44)
IMP_N(45) IMP_N(46) IMP_N(47) IMP_N(48) IMP_N(49) IMP_N(50) IMP_N(51) IMP_N(52) IMP_N(53) IMP_N(54) IMP_N(55)
IMP_N(56) IMP_N(57) IMP_N(58) IMP_N(59) IMP_N(60) IMP_N(61) IMP_N(62)
static const IMP imps[] = { (IMP)imp0, (IMP)imp1, (IMP)imp2, (IMP)imp3, (IMP)imp4, (IMP)imp5, (IMP)imp6,
	(IMP)imp7, (IMP)imp8, (IMP)imp9, (IMP)imp10, (IMP)imp11, (IMP)imp12, (IMP)imp13, (IMP)imp14, (IMP)imp15,
	(IMP)imp16, (IMP)imp17, (IMP)imp18, (IMP)imp19, (IMP)imp20, (IMP)imp21, (IMP)imp22, (IMP)imp23, (IMP)imp24,
	(IMP)imp25, (IMP)imp26, (IMP)imp27, (IMP)imp28, (IMP)imp29, (IMP)imp30, (IMP)imp31, (IMP)imp32, (IMP)imp33,
	(IMP)imp34, (IMP)imp35, (IMP)imp36, (IMP)imp37, (IMP)imp38, (IMP)imp39, (IMP)imp40, (IMP)imp41, (IMP)imp42,
	(IMP)imp43, (IMP)imp44, (IMP)imp45, (IMP)imp46, (IMP)imp47, (IMP)imp48, (IMP)imp49, (IMP)imp50, (IMP)imp51,
	(IMP)imp52, (IMP)imp53, (IMP)imp54, (IMP)imp55, (IMP)imp56, (IMP)imp57, (IMP)imp58, (IMP)imp59, (IMP)imp60,
	(IMP)imp61, (IMP)imp62 };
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
	/* k93: CoreHaptics before UIKit opens it itself, for its first engine to be seen */
	(void)dlopen("/System/Library/Frameworks/CoreHaptics.framework/CoreHaptics", RTLD_LAZY);
	dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 2), dispatch_get_main_queue(), NULL, hook_later);
}
