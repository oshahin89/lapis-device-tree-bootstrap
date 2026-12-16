/*
 * libhakios-cttrace: callservicesd's telephony side, to the console (k254). Inserted by /hakios/etc/inject.conf.
 *
 * Calls work under iOS through the kernel's own AT path (lapis_modem_state.c, k253), but the Phone app cannot
 * dial: its request goes MobilePhone -> callservicesd -> CoreTelephony -> CommCenter, and there is no CommCenter
 * on this root (it would want Apple's baseband anyway). The place to bridge is callservicesd's
 * CSDCoreTelephonyClient (its link to CoreTelephony). Before hooking it for real, this says what it is and what
 * it does when the Phone app dials:
 *  - once: every method (with its types) of the telephony classes below, and of their delegate protocols;
 *  - every call (the first 25 of each method) of those classes' methods whose arguments are all integers or
 *    pointers (at most 6) and whose result is one too (or void): arguments and result, objects by class, strings
 *    and numbers by value, TU / CT / CSD objects by their description. Digit runs of 4 or more are masked (#),
 *    so no phone number reaches the log.
 * Classes are looked for at start, then 5, 30 and 90 s later (bundles load late).
 * k254: callservicesd aborted at start four times (+alloc of CoreTelephonyClient failed under the hooks): k255
 * hooks instance methods only.
 * k255: still +alloc of CoreTelephonyClient failed: object construction calls -.cxx_construct, which was hooked (its
 * nil means "failed"). k256: never a method whose name starts with '.' or '_'.
 *
 * Built like libhakios-fltrace (source darwin/userland/env.sh; $DYN -dynamiclib -lobjc -framework CoreFoundation;
 * pac_strip; ldid -S); into root26-darwin-tree/lib; inject.conf: "/hakios/lib/libhakios-cttrace.dylib callservicesd".
 */
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MOST 4000
#define CALLS 25

static struct hooked {
	Class cls;
	SEL sel;
	IMP original;
	unsigned calls;
	char ret;
	char args[6];
	unsigned nargs;
} hooked[MOST];
static unsigned nhooked;
static Class done_classes[512];
static unsigned ndone;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

/* class names: exact, or (for CSD classes) containing one of these */
static const char *const exact_names[] = { "CSDCoreTelephonyClient", "CoreTelephonyClient", "CSDCTCallCapabilities",
	                                   "CSDTelephonyCallCapabilities", "CTXPCServiceSubscriptionContext",
	                                   /* k350: what Settings' Cellular row is built from */
	                                   "CTXPCServiceSubscriptionInfo", "CTRegistrationDisplayStatus",
	                                   "CTXPCServiceActiveContexts", "CTXPCContexts", "CTDataSettings", "CTCarrier",
	                                   "CTServiceDescriptor", "CTRatSelection", "CTSIMStatus", NULL };
static const char *const csd_parts[] = { "Telephony", "CTCall", "CallCapabilit", "DialRequest", "Dial", "SIM",
	                                 "Subscription", NULL };

static void
mask_digits(char *s)
{
	size_t run = 0;

	for (size_t i = 0; s[i] != 0; i++) {
		if (s[i] >= '0' && s[i] <= '9') {
			if (++run == 4) {
				for (size_t j = i - 3; j <= i; j++) {
					s[j] = '#';
				}
			} else if (run > 4) {
				s[i] = '#';
			}
		} else {
			run = 0;
		}
	}
}

static void
say(const char *fmt, ...)
{
	char line[1100];
	va_list ap;
	int fd, n;

	va_start(ap, fmt);
	n = vsnprintf(line, sizeof(line) - 1, fmt, ap);
	va_end(ap);
	if (n <= 0) {
		return;
	}
	if (n >= (int)sizeof(line) - 1) {
		n = sizeof(line) - 2;
		line[n++] = '\n';
		line[n] = 0;
	}
	mask_digits(line);
	fd = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (fd >= 0) {
		(void)write(fd, line, (size_t)n);
		close(fd);
	}
}

static const char *
cstr_of(id s, char *out, size_t size)
{
	const char *(*utf8)(id, SEL) = (const char *(*)(id, SEL))objc_msgSend;
	const char *c = utf8(s, sel_registerName("UTF8String"));

	snprintf(out, size, "%s", c != NULL ? c : "(null)");
	for (char *p = out; *p; p++) {
		if (*p == '\n' || *p == '\r') {
			*p = ' ';
		}
	}
	return out;
}

/* an argument or a result, as text */
static const char *
show(char type, uint64_t v, char *out, size_t size)
{
	if (type == '@') {
		id o = (id)(uintptr_t)v;

		if (o == NULL) {
			return "nil";
		}
		Class c = object_getClass(o);
		const char *name = class_getName(c);
		char text[300];

		if (class_respondsToSelector(c, sel_registerName("UTF8String"))) {
			snprintf(out, size, "\"%s\"", cstr_of(o, text, sizeof(text)));
		} else if (strstr(name, "Number") != NULL || strstr(name, "UUID") != NULL || strncmp(name, "TU", 2) == 0 ||
		    strncmp(name, "CT", 2) == 0 || strncmp(name, "CSD", 3) == 0 || strstr(name, "Error") != NULL) {
			id d = ((id (*)(id, SEL))objc_msgSend)(o, sel_registerName("description"));

			snprintf(out, size, "<%s %s>", name, d != NULL ? cstr_of(d, text, sizeof(text)) : "?");
		} else {
			snprintf(out, size, "<%s>", name);
		}
		return out;
	}
	if (type == 'B' || type == 'c' || type == 'C') {
		snprintf(out, size, "%d", (int)(v & 0xff));
	} else if (type == '?' || type == '^' || type == ':' || type == '#' || type == '*') {
		snprintf(out, size, "%s", v ? "(ptr)" : "NULL");
	} else {
		snprintf(out, size, "%lld", (long long)v);
	}
	return out;
}

/* the calls in progress on this thread: a [super ...] call of a traced method reaches w_gen again with the
 * same self and SEL, and must go on with the class above the one already called */
static __thread struct frame {
	id self;
	SEL sel;
	Class used;
} frames[32];
static __thread unsigned nframes;

static struct hooked *
entry_for(id self, SEL sel)
{
	Class c = object_getClass(self);

	for (unsigned i = nframes; i > 0; i--) {
		if (frames[i - 1].self == self && frames[i - 1].sel == sel) {
			c = class_getSuperclass(frames[i - 1].used);
			break;
		}
	}

	pthread_mutex_lock(&lock);
	for (; c != NULL; c = class_getSuperclass(c)) {
		for (unsigned i = 0; i < nhooked; i++) {
			if (hooked[i].cls == c && hooked[i].sel == sel) {
				pthread_mutex_unlock(&lock);
				return &hooked[i];
			}
		}
	}
	pthread_mutex_unlock(&lock);
	return NULL;
}

/* every hooked method: integer / pointer arguments in x2..x7, the result in x0 */
static uint64_t
w_gen(id self, SEL sel, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7)
{
	struct hooked *h = entry_for(self, sel);

	if (h == NULL) {
		return 0;
	}
	unsigned f = nframes;

	if (f < 32) {
		frames[f].self = self;
		frames[f].sel = sel;
		frames[f].used = h->cls;
		nframes = f + 1;
	}
	uint64_t r = ((uint64_t (*)(id, SEL, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))h->original)(self,
	    sel, a2, a3, a4, a5, a6, a7);
	nframes = f;

	if (__atomic_fetch_add(&h->calls, 1, __ATOMIC_RELAXED) < CALLS) {
		uint64_t a[6] = { a2, a3, a4, a5, a6, a7 };
		char line[1000], t[320];
		size_t n = 0;

		n += (size_t)snprintf(line + n, sizeof(line) - n, "%c[%s %s]", object_isClass(self) ? '+' : '-',
		    class_getName(h->cls), sel_getName(sel));
		for (unsigned i = 0; i < h->nargs && n < sizeof(line); i++) {
			n += (size_t)snprintf(line + n, sizeof(line) - n, " %s", show(h->args[i], a[i], t, sizeof(t)));
		}
		if (h->ret != 'v' && n < sizeof(line)) {
			n += (size_t)snprintf(line + n, sizeof(line) - n, " -> %s", show(h->ret, r, t, sizeof(t)));
		}
		say("cttrace: %s[%d] %s\n", getprogname(), getpid(), line);
	}
	return r;
}

/* the first character of a type, qualifiers skipped */
static char
type_char(const char *t)
{
	while (*t != 0 && strchr("rnNoORVA", *t) != NULL) {
		t++;
	}
	return *t;
}

static bool
simple(char c)
{
	return c != 0 && strchr("@#:*^?cCiIsSlLqQB", c) != NULL;
}

static void
hook_methods(Class cls, bool meta)
{
	unsigned count = 0;
	Method *methods = class_copyMethodList(cls, &count);

	for (unsigned i = 0; i < count && nhooked < MOST; i++) {
		Method m = methods[i];
		SEL sel = method_getName(m);
		const char *name = sel_getName(sel);
		unsigned nargs = method_getNumberOfArguments(m);
		char rt[64], at[64], ret, args[6];
		bool ok = nargs >= 2 && nargs - 2 <= 6;

		method_getReturnType(m, rt, sizeof(rt));
		ret = type_char(rt);
		ok = ok && (ret == 'v' || simple(ret));
		for (unsigned k = 2; ok && k < nargs; k++) {
			method_getArgumentType(m, k, at, sizeof(at));
			args[k - 2] = type_char(at);
			ok = simple(args[k - 2]);
		}
		say("cttrace: %s[%d] %c[%s %s] %s%s\n", getprogname(), getpid(), meta ? '+' : '-', class_getName(cls), name,
		    method_getTypeEncoding(m) ? method_getTypeEncoding(m) : "?", ok ? "" : " (not traced)");
		/* never the object's own life cycle or what description calls */
		if (!ok || meta || name[0] == '.' || name[0] == '_' || strcmp(name, "dealloc") == 0 || strcmp(name, "description") == 0 || strcmp(name, ".cxx_destruct") == 0 ||
		    strcmp(name, "debugDescription") == 0 || strcmp(name, "retain") == 0 || strcmp(name, "release") == 0 ||
		    strcmp(name, "class") == 0 || strcmp(name, "hash") == 0 || strcmp(name, "isEqual:") == 0 ||
		    strncmp(name, "init", 4) == 0 || strcmp(name, "alloc") == 0 || strcmp(name, "allocWithZone:") == 0) {
			continue;
		}
		pthread_mutex_lock(&lock);
		hooked[nhooked].cls = cls;
		hooked[nhooked].sel = sel;
		hooked[nhooked].ret = ret;
		memcpy(hooked[nhooked].args, args, sizeof(args));
		hooked[nhooked].nargs = nargs - 2;
		hooked[nhooked].calls = 0;
		hooked[nhooked].original = method_getImplementation(m);
		nhooked++;
		pthread_mutex_unlock(&lock);
		method_setImplementation(m, (IMP)w_gen);
	}
	free(methods);
}

static void
say_protocol(Protocol *p)
{
	for (int req = 1; req >= 0; req--) {
		unsigned count = 0;
		struct objc_method_description *d = protocol_copyMethodDescriptionList(p, req, YES, &count);

		for (unsigned i = 0; i < count; i++) {
			say("cttrace: %s[%d] protocol %s %s: %s %s\n", getprogname(), getpid(), protocol_getName(p),
			    req ? "required" : "optional", sel_getName(d[i].name), d[i].types ? d[i].types : "?");
		}
		free(d);
	}
}

static bool
wanted(const char *name)
{
	for (int i = 0; exact_names[i] != NULL; i++) {
		if (strcmp(name, exact_names[i]) == 0) {
			return true;
		}
	}
	if (strncmp(name, "CSD", 3) != 0 || strstr(name, "View") != NULL || strstr(name, "Accessib") != NULL) {
		return false;
	}
	for (int i = 0; csd_parts[i] != NULL; i++) {
		if (strstr(name, csd_parts[i]) != NULL) {
			return true;
		}
	}
	return false;
}

static void
scan(const char *when)
{
	unsigned count = 0;
	Class *classes = objc_copyClassList(&count);
	unsigned before = nhooked;

	for (unsigned i = 0; i < count && ndone < 512; i++) {
		const char *name = class_getName(classes[i]);
		bool seen = false;

		if (!wanted(name)) {
			continue;
		}
		for (unsigned k = 0; k < ndone; k++) {
			seen = seen || done_classes[k] == classes[i];
		}
		if (seen) {
			continue;
		}
		done_classes[ndone++] = classes[i];
		say("cttrace: %s[%d] class %s (super %s)\n", getprogname(), getpid(), name,
		    class_getSuperclass(classes[i]) ? class_getName(class_getSuperclass(classes[i])) : "-");
		hook_methods(classes[i], false);
		/* k255: class methods are only listed: in k254 hooking them made +[CoreTelephonyClient alloc] fail
		 * (NSMallocException) and callservicesd abort at start */
		hook_methods(object_getClass((id)classes[i]), true);
	}
	free(classes);
	say("cttrace: %s[%d] %s: %u methods traced (%u new), %u classes\n", getprogname(), getpid(), when, nhooked,
	    nhooked - before, ndone);
	if (strcmp(when, "at start") == 0) {
		const char *protos[] = { "CSDCoreTelephonyClientDelegate", "CSDTelephonyCallCapabilitiesDelegate",
			                 "CoreTelephonyClientCallDelegate", "CoreTelephonyClientDelegate",
			                 "CoreTelephonyClientSubscriberDelegate", "CoreTelephonyClientDataDelegate",
			                 "CoreTelephonyClientRegistrationDelegate", "CTXPCServiceSubscriberInterface",
			                 "CTXPCServiceDataInterface", "CTXPCServiceRegistrationInterface", NULL };

		for (int i = 0; protos[i] != NULL; i++) {
			Protocol *p = objc_getProtocol(protos[i]);

			if (p != NULL) {
				say_protocol(p);
			} else {
				say("cttrace: %s[%d] protocol %s: not here\n", getprogname(), getpid(), protos[i]);
			}
		}
	}
}

__attribute__((constructor)) static void
cttrace_init(void)
{
	/* k350: Settings too (its Cellular row and page; k349 was inserted there but stopped here) */
	if (strcmp(getprogname(), "callservicesd") != 0 && strcmp(getprogname(), "Preferences") != 0) {
		return;
	}
	scan("at start");
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC), dispatch_get_global_queue(0, 0), ^{
		scan("5 s later");
	});
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 30 * NSEC_PER_SEC), dispatch_get_global_queue(0, 0), ^{
		scan("30 s later");
	});
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 90 * NSEC_PER_SEC), dispatch_get_global_queue(0, 0), ^{
		scan("90 s later");
	});
}
