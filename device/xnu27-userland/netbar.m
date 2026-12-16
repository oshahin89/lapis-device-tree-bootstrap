/*
 * libhakios-netbar (k290): the cellular signal bars, network type (LTE / 5G) and operator name in iOS's status bar.
 * Inserted into SpringBoard by /hakios/etc/inject.conf.
 *
 * There is no CommCenter on this root, so StatusKit's telephony domain (STTelephonyStateProvider, fed by
 * CoreTelephony) has nothing to say and the status bar shows no cellular item. The kernel (lapis_modem_state.c, k290)
 * asks the modem AT+CESQ / AT+COPS? / AT+CSQ every 10 s and gives hw.cell.net = "<bars 0-4> <type> <operator>", type
 * as StatusKit's STStatusBarDataCellularType (from -[STUIStatusBarCellularItem _stringForCellularType:] in the iOS 27
 * cache: 1 1x, 2 GPRS, 3 EDGE, 4 3G, 5 4G, 6 LTE, 7 5GE, 8 LTE-A, 9 LTE+, 10 5G, 11 5G+, 12 5GUW, 13 5GUC, 14 SAT, 15 5GA).
 *
 * Here SpringBoard (entitled for the "status-bar-overrides" publisher domain) publishes a status bar override with
 * a cellular entry, as the simulator's status bar overrides do: STStatusBarOverridesStatusDomainPublisher -setData:
 * with STStatusBarOverridesStatusDomainData -initWithCustomOverrides: (an STMutableStatusBarData whose cellularEntry
 * is +[STStatusBarDataCellularEntry entryWithType:...]). The entry's fields as +[STUIStatusBarDataConverter
 * _cellularEntryWithData:...] makes them for a registered phone: status 5 (in service), displayValue = bars.
 * Every 5 s hw.cell.net is read; the override is published when it changes. Nothing is published until the modem is
 * registered (an operator name), so a boot without the modem keeps iOS's own status bar.
 * The operator's name is never said (only its length).
 *
 * Built (source darwin/userland/env.sh): $DYN -dynamiclib -fobjc-arc -install_name /hakios/lib/libhakios-netbar.dylib
 * -framework Foundation; pac_strip; ldid -S; into root26-darwin-tree/lib; inject.conf:
 * "/hakios/lib/libhakios-netbar.dylib SpringBoard".
 */
#import <Foundation/Foundation.h>
#include <fcntl.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>

static void
say(const char *fmt, ...)
{
	char line[400];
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
	}
	line[n++] = '\n';
	fd = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (fd >= 0) {
		(void)write(fd, line, (size_t)n);
		close(fd);
	}
}

static id publisher;
static char last[64];
static int failures;

static const char *
types_of(Class c, SEL s, BOOL meta)
{
	Method m = meta ? class_getClassMethod(c, s) : class_getInstanceMethod(c, s);

	return m ? method_getTypeEncoding(m) : "(none)";
}

static void
publish(int bars, long type, NSString *name)
{
	Class cPub = NSClassFromString(@"STStatusBarOverridesStatusDomainPublisher");
	Class cEntry = NSClassFromString(@"STStatusBarDataCellularEntry");
	Class cData = NSClassFromString(@"STMutableStatusBarData");
	Class cOver = NSClassFromString(@"STStatusBarOverridesStatusDomainData");
	SEL sEntry = sel_registerName("entryWithType:stringValue:crossfadeStringValue:badgeStringValue:wifiCalling:"
	    "callForwarding:showsSOSWhenDisabled:sosAvailable:isBootstrapCellular:status:lowDataMode:rawValue:displayValue:"
	    "displayRawValue:");
	static BOOL said_types;

	if (!cPub || !cEntry || !cData || !cOver || !class_getClassMethod(cEntry, sEntry)) {
		say("netbar: StatusKit classes missing (publisher %p, entry %p, data %p, overrides %p)", cPub, cEntry, cData, cOver);
		failures++;
		return;
	}
	if (!said_types) {
		said_types = YES;
		say("netbar: entryWithType... %s", types_of(cEntry, sEntry, YES));
		say("netbar: setCellularEntry: %s; initWithCustomOverrides: %s; setData: %s",
		    types_of(cData, sel_registerName("setCellularEntry:"), NO),
		    types_of(cOver, sel_registerName("initWithCustomOverrides:"), NO),
		    types_of(cPub, sel_registerName("setData:"), NO));
	}
	if (publisher == nil) {
		publisher = [[cPub alloc] init];
		say("netbar: overrides publisher %p", (__bridge void *)publisher);
		if (publisher == nil) {
			failures++;
			return;
		}
	}
	/* type, string, crossfade, badge, wifiCalling, callForwarding, showsSOSWhenDisabled, sosAvailable,
	 * isBootstrapCellular, status, lowDataMode, rawValue, displayValue, displayRawValue */
	id entry = ((id (*)(Class, SEL, long long, id, id, id, BOOL, BOOL, BOOL, BOOL, BOOL, long long, BOOL, long long,
	    long long, BOOL))objc_msgSend)(cEntry, sEntry, (long long)type, name, nil, nil, NO, NO, NO, NO, NO, 5LL, NO,
	    (long long)bars, (long long)bars, NO);
	id data = [[cData alloc] init];

	((void (*)(id, SEL, id))objc_msgSend)(data, sel_registerName("setCellularEntry:"), entry);
	id over = ((id (*)(id, SEL, id))objc_msgSend)([cOver alloc], sel_registerName("initWithCustomOverrides:"), data);

	((void (*)(id, SEL, id))objc_msgSend)(publisher, sel_registerName("setData:"), over);
	say("netbar: published: %d bars, type %ld, operator name %lu chars (entry %p, overrides %p)", bars, type,
	    (unsigned long)name.length, (__bridge void *)entry, (__bridge void *)over);
}

static void
tick(void)
{
	char net[64] = { 0 }, name[48] = { 0 };
	size_t len = sizeof(net) - 1;
	int bars = 0, type = 0, n = 0;

	if (sysctlbyname("hw.cell.net", net, &len, NULL, 0) != 0) {
		return;
	}
	if (strcmp(net, last) == 0 || failures > 3) {
		return;
	}
	if (sscanf(net, "%d %d %n", &bars, &type, &n) < 2) {
		return;
	}
	strlcpy(name, net + n, sizeof(name));
	if (name[0] == 0 && last[0] == 0) {
		return;         /* not registered yet: iOS's own status bar */
	}
	strlcpy(last, net, sizeof(last));
	@try {
		publish(bars, type, name[0] ? [NSString stringWithUTF8String:name] : @"No Service");
	} @catch (NSException *e) {
		say("netbar: publishing threw %s: %.200s", e.name.UTF8String, e.reason.UTF8String);
		failures++;
	}
}

__attribute__((constructor)) static void
netbar_init(void)
{
	static dispatch_source_t timer;

	say("netbar: in SpringBoard[%d]: hw.cell.net every 5 s from 20 s on", getpid());
	timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
	dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC), 5 * NSEC_PER_SEC,
	    NSEC_PER_SEC);
	dispatch_source_set_event_handler(timer, ^{
		tick();
	});
	dispatch_resume(timer);
}
