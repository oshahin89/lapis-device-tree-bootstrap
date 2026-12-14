/*
 * libhakios-cell: the Phone app's dialing, to the kernel's modem (k257). Inserted into callservicesd by
 * /hakios/etc/inject.conf.
 *
 * k256 (libhakios-cttrace): when a number is dialed in the Phone app, callservicesd gets a TUDialRequest and asks
 * -[CSDDialingInterventionController interveneIfNeededForDialRequest:] (B24@0:8@16) about it first; then the call
 * goes nowhere (no CommCenter on this root: CoreTelephonyClient's contexts and subscriptions are nil).
 * Here that method is wrapped: Apple's answer is kept, and a dial request for a phone number has its handle's value
 * (digits, +, *, #) written to hw.cell.dial; the kernel (lapis_modem_state.c, k257) dials it with the call audio on.
 * Dialing again while a call is up hangs it up (no in-call screen yet). The number is never said, only its length.
 *
 * Built like libhakios-fltrace (source darwin/userland/env.sh; $DYN -dynamiclib -lobjc -framework CoreFoundation;
 * pac_strip; ldid -S); into root26-darwin-tree/lib; inject.conf: "/hakios/lib/libhakios-cell.dylib callservicesd".
 */
#include <CoreFoundation/CoreFoundation.h>
#include <fcntl.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

static BOOL (*original_intervene)(id, SEL, id);

static void
say(const char *fmt, ...)
{
	char line[300];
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

static id
send_id(id o, const char *sel)
{
	if (o == nil || !class_respondsToSelector(object_getClass(o), sel_registerName(sel))) {
		return nil;
	}
	return ((id (*)(id, SEL))objc_msgSend)(o, sel_registerName(sel));
}

static long
send_long(id o, const char *sel, long fallback)
{
	if (o == nil || !class_respondsToSelector(object_getClass(o), sel_registerName(sel))) {
		return fallback;
	}
	return ((long (*)(id, SEL))objc_msgSend)(o, sel_registerName(sel));
}

/* the dial request's phone number, digits + * # only; false if there is none */
static bool
number_of(id request, char *out, size_t size)
{
	id handle = send_id(request, "handle");
	id value = send_id(handle, "value");
	const char *text;
	size_t n = 0;

	if (value == nil) {
		return false;
	}
	/* TUHandleType: 2 = phone number (1 generic, 3 email); a generic handle of digits is taken too */
	long type = send_long(handle, "type", 2);
	if (type == 3) {
		return false;
	}
	text = ((const char *(*)(id, SEL))objc_msgSend)(value, sel_registerName("UTF8String"));
	if (text == NULL) {
		return false;
	}
	for (size_t i = 0; text[i] != 0 && n + 1 < size; i++) {
		char c = text[i];

		if ((c >= '0' && c <= '9') || c == '+' || c == '*' || c == '#') {
			out[n++] = c;
		}
	}
	out[n] = 0;
	return n > 0;
}

static BOOL
w_intervene(id self, SEL sel, id request)
{
	BOOL r = original_intervene(self, sel, request);
	char number[40];

	if (number_of(request, number, sizeof(number))) {
		int rc = sysctlbyname("hw.cell.dial", NULL, NULL, number, strlen(number) + 1);

		say("cell: callservicesd[%d]: dial request (%zu characters) -> hw.cell.dial %s; Apple's answer %d\n", getpid(),
		    strlen(number), rc == 0 ? "ok" : "FAILED", (int)r);
		memset(number, 0, sizeof(number));
	} else {
		say("cell: callservicesd[%d]: a dial request with no phone number (Apple's answer %d)\n", getpid(), (int)r);
	}
	return r;
}

__attribute__((constructor)) static void
cell_init(void)
{
	if (strcmp(getprogname(), "callservicesd") != 0) {
		return;
	}
	Class c = objc_getClass("CSDDialingInterventionController");
	Method m = c ? class_getInstanceMethod(c, sel_registerName("interveneIfNeededForDialRequest:")) : NULL;

	if (m == NULL) {
		say("cell: callservicesd[%d]: CSDDialingInterventionController -interveneIfNeededForDialRequest: not found\n",
		    getpid());
		return;
	}
	original_intervene = (BOOL (*)(id, SEL, id))method_setImplementation(m, (IMP)w_intervene);
	say("cell: callservicesd[%d]: dialing goes to hw.cell.dial (k257)\n", getpid());
}
