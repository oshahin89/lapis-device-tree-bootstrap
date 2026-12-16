/*
 * libhakios-ctsettings: Settings' Cellular row (k351). Inserted into Preferences by /hakios/etc/inject.conf.
 *
 * Settings (Preferences.app) shows "Cellular" only when CoreTelephony gives it a subscription: k350's trace saw
 * -[CoreTelephonyClient getSubscriptionInfoWithError:] -> nil (and getMobileEquipmentInfo: -> nil); there is no
 * CommCenter on this root, so every CoreTelephony question fails. Here that one answer is made up from what the
 * kernel knows: one subscription, slot 1, SIM present and good, the data and voice line. The kernel's modem state
 * (hw.cell.net) is only said: Settings' sandbox may refuse the read, and the row is wanted either way.
 * Every answer is said once on the console (no numbers, no names).
 *
 * Built like libhakios-cttrace ($DYN -dynamiclib -lobjc -framework CoreFoundation; pac_strip; ldid -S).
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
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <errno.h>
#include <stdlib.h>
#include <mach-o/dyld.h>
#include <unistd.h>

static void
say(const char *fmt, ...)
{
	char line[512];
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

/* the modem is up: the kernel's status-bar string is there */
static bool
modem_up(void)
{
	char net[96];
	size_t len = sizeof(net) - 1;

	memset(net, 0, sizeof(net));
	return sysctlbyname("hw.cell.net", net, &len, NULL, 0) == 0 && len > 1;
}

#define MSG(ret, ...) ((ret (*)(__VA_ARGS__))objc_msgSend)

static id fake_info;

static id
make_info(void)
{
	Class ctx_c = objc_getClass("CTXPCServiceSubscriptionContext");
	Class info_c = objc_getClass("CTXPCServiceSubscriptionInfo");
	Class uuid_c = objc_getClass("NSUUID");
	Class arr_c = objc_getClass("NSArray");
	Class num_c = objc_getClass("NSNumber");
	id uuid, ctx, info, arr, yes;

	if (ctx_c == Nil || info_c == Nil || uuid_c == Nil || arr_c == Nil || num_c == Nil) {
		say("ctsettings: a class is missing: no subscription made\n");
		return nil;
	}
	/* a fixed UUID: the same subscription every boot (Settings keeps per-subscription preferences) */
	uuid = MSG(id, id, SEL, CFStringRef)(MSG(id, id, SEL)((id)uuid_c, sel_registerName("alloc")),
	    sel_registerName("initWithUUIDString:"), CFSTR("4C415049-5300-4345-4C4C-000000000001"));
	ctx = MSG(id, id, SEL, id, long)(MSG(id, id, SEL)((id)ctx_c, sel_registerName("alloc")),
	    sel_registerName("initWithUUID:andSlot:"), uuid, 1);
	if (ctx == nil) {
		say("ctsettings: initWithUUID:andSlot: gave nil\n");
		return nil;
	}
	yes = MSG(id, id, SEL, BOOL)((id)num_c, sel_registerName("numberWithBool:"), YES);
	MSG(void, id, SEL, BOOL)(ctx, sel_registerName("setIsSimPresent:"), YES);
	MSG(void, id, SEL, BOOL)(ctx, sel_registerName("setIsSimGood:"), YES);
	MSG(void, id, SEL, BOOL)(ctx, sel_registerName("setIsSimHidden:"), NO);
	MSG(void, id, SEL, BOOL)(ctx, sel_registerName("setIsSimDataOnly:"), NO);
	MSG(void, id, SEL, id)(ctx, sel_registerName("setLabel:"), (id)CFSTR("Primary"));
	MSG(void, id, SEL, id)(ctx, sel_registerName("setLabelID:"), (id)CFSTR("4C415049-5300-4345-4C4C-000000000002"));
	MSG(void, id, SEL, id)(ctx, sel_registerName("setUserDataPreferred:"), yes);
	MSG(void, id, SEL, id)(ctx, sel_registerName("setUserDefaultVoice:"), yes);
	arr = MSG(id, id, SEL, id)((id)arr_c, sel_registerName("arrayWithObject:"), ctx);
	info = MSG(id, id, SEL)(MSG(id, id, SEL)((id)info_c, sel_registerName("alloc")), sel_registerName("init"));
	MSG(void, id, SEL, id)(info, sel_registerName("setSubscriptions:"), arr);
	MSG(void, id, SEL, id)(info, sel_registerName("setSubscriptionsInUse:"), arr);
	return info;
}

static id (*orig_get_info)(id, SEL, id *);

static id
w_get_info(id self, SEL _cmd, id *error)
{
	static bool said;
	id r = orig_get_info(self, _cmd, error);

	if (r != nil) {
		return r;
	}
	if (fake_info == nil) {
		fake_info = make_info();
	}
	if (fake_info != nil) {
		if (error != NULL) {
			*error = nil;
		}
		if (!said) {
			said = true;
			say("ctsettings: %s[%d] getSubscriptionInfoWithError: one subscription (slot 1, SIM good)\n",
			    getprogname(), getpid());
		}
		return fake_info;
	}
	return r;
}

static void (*orig_get_info_cb)(id, SEL, void *);

/* the callback form: block(info, error) */
static void
w_get_info_cb(id self, SEL _cmd, void *block)
{
	struct blk {
		void *isa;
		int flags, reserved;
		void (*invoke)(void *, id, id);
	} *b = block;

	if (b != NULL) {
		if (fake_info == nil) {
			fake_info = make_info();
		}
		if (fake_info != nil) {
			static bool said;

			if (!said) {
				said = true;
				say("ctsettings: %s[%d] getSubscriptionInfo: (callback) one subscription\n", getprogname(), getpid());
			}
			b->invoke(b, fake_info, nil);
			return;
		}
	}
	orig_get_info_cb(self, _cmd, block);
}

/*
 * k352: k351's subscription reached Settings (it read slot, SIM good, data+voice), but the row stayed hidden:
 * -[CoreTelephonyClient supportsCellular] -> 0 (the device's own capability) and getSIMStatus:error: (nil, no
 * CommCenter). Here: supportsCellular YES, the SIM status "ready" for our subscription.
 */
static BOOL (*orig_supports_cellular)(id, SEL);

static BOOL
w_supports_cellular(id self, SEL _cmd)
{
	static bool said;

	if (!said) {
		said = true;
		say("ctsettings: %s[%d] supportsCellular: was %d, now YES\n", getprogname(), getpid(),
		    (int)orig_supports_cellular(self, _cmd));
	}
	return YES;
}

static id (*orig_sim_status)(id, SEL, id, id *);

static id
w_sim_status(id self, SEL _cmd, id ctx, id *error)
{
	id r = orig_sim_status(self, _cmd, ctx, error);

	if (r == nil) {
		static bool said;

		if (error != NULL) {
			*error = nil;
		}
		if (!said) {
			said = true;
			say("ctsettings: %s[%d] getSIMStatus:error: ready\n", getprogname(), getpid());
		}
		return (id)CFSTR("kCTSIMSupportSIMStatusReady");
	}
	return r;
}

/*
 * k354: the Cellular page is up (k353). Its Cellular Data switch is read and set through CoreTelephony's XPC proxy
 * (-[CoreTelephonyClient synchronousProxyWithErrorHandler:] / proxyWithErrorHandler:), not through a traced method.
 * Here each proxy is wrapped in a forwarder (an NSProxy subclass) that says every message's selector and types once
 * (at most 300), then passes it on unchanged: what to answer comes next.
 */
static Class fwd_class;
static Ivar fwd_ivar;
static const char *fwd_seen[300];
static unsigned fwd_nseen;

static id
fwd_real(id self)
{
	return object_getIvar(self, fwd_ivar);
}

static id
fwd_sig(id self, SEL _cmd, SEL s)
{
	return MSG(id, id, SEL, SEL)(fwd_real(self), sel_registerName("methodSignatureForSelector:"), s);
}

static BOOL
fwd_responds(id self, SEL _cmd, SEL s)
{
	return MSG(BOOL, id, SEL, SEL)(fwd_real(self), sel_registerName("respondsToSelector:"), s);
}

static void
fwd_invoke(id self, SEL _cmd, id inv)
{
	SEL s = MSG(SEL, id, SEL)(inv, sel_registerName("selector"));
	const char *name = sel_getName(s);
	bool seen = false;

	for (unsigned i = 0; i < fwd_nseen && !seen; i++) {
		seen = fwd_seen[i] == name;
	}
	if (!seen && fwd_nseen < 300) {
		id sig = MSG(id, id, SEL)(inv, sel_registerName("methodSignature"));
		unsigned long n = MSG(unsigned long, id, SEL)(sig, sel_registerName("numberOfArguments"));
		char types[160];
		size_t k = 0;

		fwd_seen[fwd_nseen++] = name;
		types[0] = 0;
		for (unsigned long a = 2; a < n && k + 12 < sizeof(types); a++) {
			const char *t = MSG(const char *, id, SEL, unsigned long)(sig, sel_registerName("getArgumentTypeAtIndex:"), a);
			k += (size_t)snprintf(types + k, sizeof(types) - k, "%s%s", a > 2 ? " " : "", t);
		}
		say("ctsettings: %s[%d] proxy %s <%s> (%s)\n", getprogname(), getpid(), name, types,
		    class_getName(object_getClass(fwd_real(self))));
	}
	MSG(void, id, SEL, id)(inv, sel_registerName("invokeWithTarget:"), fwd_real(self));
}

static id
fwd_wrap(id real)
{
	id w;

	if (real == nil || fwd_class == Nil) {
		return real;
	}
	w = class_createInstance(fwd_class, 0);
	object_setIvar(w, fwd_ivar, MSG(id, id, SEL)(real, sel_registerName("retain")));
	return w;
}

static id (*orig_sync_proxy)(id, SEL, id);
static id (*orig_async_proxy)(id, SEL, id);

static id
w_sync_proxy(id self, SEL _cmd, id handler)
{
	return fwd_wrap(orig_sync_proxy(self, _cmd, handler));
}

static id
w_async_proxy(id self, SEL _cmd, id handler)
{
	return fwd_wrap(orig_async_proxy(self, _cmd, handler));
}

static void
fwd_setup(Class c)
{
	Class proxy = objc_getClass("NSProxy");
	Method m;

	if (proxy == Nil) {
		return;
	}
	fwd_class = objc_allocateClassPair(proxy, "LapisCTProxyForwarder", 0);
	if (fwd_class == Nil) {
		return;
	}
	class_addIvar(fwd_class, "real", sizeof(id), 3, "@");
	class_addMethod(fwd_class, sel_registerName("methodSignatureForSelector:"), (IMP)fwd_sig, "@24@0:8:16");
	class_addMethod(fwd_class, sel_registerName("respondsToSelector:"), (IMP)fwd_responds, "B24@0:8:16");
	class_addMethod(fwd_class, sel_registerName("forwardInvocation:"), (IMP)fwd_invoke, "v24@0:8@16");
	objc_registerClassPair(fwd_class);
	fwd_ivar = class_getInstanceVariable(fwd_class, "real");
	m = class_getInstanceMethod(c, sel_registerName("synchronousProxyWithErrorHandler:"));
	if (m != NULL) {
		orig_sync_proxy = (id (*)(id, SEL, id))method_setImplementation(m, (IMP)w_sync_proxy);
	}
	m = class_getInstanceMethod(c, sel_registerName("proxyWithErrorHandler:"));
	if (m != NULL) {
		orig_async_proxy = (id (*)(id, SEL, id))method_setImplementation(m, (IMP)w_async_proxy);
	}
}

/*
 * k355: the Cellular Data switch. k354: it is not a CoreTelephony proxy message: Settings' cellular controller has
 * -cellularDataEnabled: (the switch's getter, specifier -> NSNumber) and -setCellularDataEnabled:specifier: (setter),
 * which call CoreTelephony's C functions (no CommCenter: they fail). Whatever class has them (looked for in every image
 * as it loads) answers from the kernel's hw.cell.data and sets it (k355 kernel: off = en1 down, session kept).
 */
static int
data_on(void)
{
	int v = 1;
	size_t len = sizeof(v);

	if (sysctlbyname("hw.cell.data", &v, &len, NULL, 0) != 0) {
		return 1;
	}
	return v != 0;
}

static id
w_data_get(id self, SEL _cmd, id specifier)
{
	static int said = -1;
	int on = data_on();

	if (said != on) {
		said = on;
		say("ctsettings: %s[%d] Cellular Data switch reads %s\n", getprogname(), getpid(), on ? "on" : "off");
	}
	return MSG(id, id, SEL, BOOL)((id)objc_getClass("NSNumber"), sel_registerName("numberWithBool:"), on ? YES : NO);
}

static void
w_data_set(id self, SEL _cmd, id value, id specifier)
{
	int v = value != nil && MSG(BOOL, id, SEL)(value, sel_registerName("boolValue")) ? 1 : 0;
	int r = sysctlbyname("hw.cell.data", NULL, NULL, &v, sizeof(v));

	say("ctsettings: %s[%d] Cellular Data switch set %s: %s\n", getprogname(), getpid(), v ? "on" : "off",
	    r == 0 ? "done" : strerror(errno));
}

/*
 * k356: k355 looked for -cellularDataEnabled: / -setCellularDataEnabled:specifier: on one class and found none. The
 * real ones (SettingsCellularUI, loaded when the page opens): PSUICoreTelephonyDataCache -isCellularDataEnabled (B) /
 * -setCellularDataEnabled: (B), the switch's specifier PSUICellularDataSpecifier -isCellularDataEnabled: (specifier ->
 * NSNumber) / -setCellularDataEnabled:specifier:. All four answer from / set hw.cell.data.
 */
static BOOL
w_cache_get(id self, SEL _cmd)
{
	static int said = -1;
	int on = data_on();

	if (said != on) {
		said = on;
		say("ctsettings: %s[%d] data cache reads %s\n", getprogname(), getpid(), on ? "on" : "off");
	}
	return on ? YES : NO;
}

static void
w_cache_set(id self, SEL _cmd, BOOL on)
{
	int v = on ? 1 : 0;
	int r = sysctlbyname("hw.cell.data", NULL, NULL, &v, sizeof(v));

	say("ctsettings: %s[%d] data cache set %s: %s\n", getprogname(), getpid(), v ? "on" : "off",
	    r == 0 ? "done" : strerror(errno));
}

static bool data_hooked;

/*
 * k358: k357's switch works both ways, but after it the page's other cellular rows came back greyed:
 * -[PSUICellularController shouldCellularDataSpecifiersBeEnabled] asks CoreTelephony's data state (none). Now: the
 * rows are enabled whenever Cellular Data is on.
 */
static BOOL
w_rows_enabled(id self, SEL _cmd)
{
	static int said = -1;
	int on = data_on();

	/*
	 * k360: k358 answered "data on" here, so with data off every row greyed, the Cellular Data switch too (it could not
	 * be turned on again). Always YES: the switch must stay usable.
	 */
	if (said != on) {
		said = on;
		say("ctsettings: %s[%d] cellular rows enabled (data %s)\n", getprogname(), getpid(), on ? "on" : "off");
	}
	return YES;
}

static void
hook_one(const char *cls, const char *sel, const char *types, IMP imp)
{
	Class c = objc_getClass(cls);
	Method m = c != Nil ? class_getInstanceMethod(c, sel_registerName(sel)) : NULL;

	if (m == NULL) {
		say("ctsettings: %s[%d] no -[%s %s]\n", getprogname(), getpid(), cls, sel);
		return;
	}
	if (strcmp(method_getTypeEncoding(m), types) != 0) {
		say("ctsettings: %s[%d] -[%s %s] is %s, not %s: left\n", getprogname(), getpid(), cls, sel,
		    method_getTypeEncoding(m), types);
		return;
	}
	method_setImplementation(m, imp);
	say("ctsettings: %s[%d] -[%s %s] hooked\n", getprogname(), getpid(), cls, sel);
}

/*
 * k357: k356 hooked from the image-added callback, which comes before the Objective-C runtime has the image's classes
 * (all four "no -[...]"). Now from the main queue, tried every 100 ms (at most 50 times) until the classes are there.
 */
static void
data_hook_later(int tries)
{
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
		if (objc_getClass("PSUICoreTelephonyDataCache") == Nil || objc_getClass("PSUICellularDataSpecifier") == Nil ||
		    objc_getClass("PSUICellularController") == Nil) {
			if (tries < 50) {
				data_hook_later(tries + 1);
			} else {
				say("ctsettings: %s[%d] the switch classes never came\n", getprogname(), getpid());
			}
			return;
		}
		say("ctsettings: %s[%d] switch classes there after %d00 ms\n", getprogname(), getpid(), tries + 1);
		hook_one("PSUICoreTelephonyDataCache", "isCellularDataEnabled", "B16@0:8", (IMP)w_cache_get);
		hook_one("PSUICoreTelephonyDataCache", "setCellularDataEnabled:", "v20@0:8B16", (IMP)w_cache_set);
		hook_one("PSUICellularDataSpecifier", "isCellularDataEnabled:", "@24@0:8@16", (IMP)w_data_get);
		hook_one("PSUICellularDataSpecifier", "setCellularDataEnabled:specifier:", "v32@0:8@16@24", (IMP)w_data_set);
		hook_one("PSUICellularController", "shouldCellularDataSpecifiersBeEnabled", "B16@0:8", (IMP)w_rows_enabled);
	});
}

static void
data_image_added(const struct mach_header *mh, intptr_t slide)
{
	Dl_info info;

	(void)slide;
	if (data_hooked || dladdr(mh, &info) == 0 || info.dli_fname == NULL ||
	    strstr(info.dli_fname, "SettingsCellularUI") == NULL) {
		return;
	}
	data_hooked = true;
	data_hook_later(0);
}

/*
 * k359: (1) the "en0"-style Ethernet entry: Settings' EthernetListItemProvider asks
 * -[PSSystemConfigurationDynamicStoreEthernetWatcher hasEthernetNetworkInterfaces]; en1 (our modem link) is an
 * Ethernet-type interface. Now: no Ethernet interfaces. (2) Voice & Data (4G/5G): Settings' registration cache asks
 * CoreTelephony for the supported data rates and the max data rate (no CommCenter: nothing, so no Voice & Data).
 * Now made up: rates 0-3, max 3 (CTRegistrationDataRate values not known yet: each object's description is said, and
 * every completion block's signature, so the next build can be exact). A choice (setMaxDataRate:) is only remembered
 * and said: the modem is not told (that needs its own OK).
 */
static BOOL
w_no_ethernet(id self, SEL _cmd)
{
	static bool said;

	if (!said) {
		said = true;
		say("ctsettings: %s[%d] hasEthernetNetworkInterfaces: no (en1 is the modem)\n", getprogname(), getpid());
	}
	return NO;
}

static long long max_rate = 3;

static const char *
block_sig(void *block)
{
	struct blk {
		void *isa;
		int flags, reserved;
		void *invoke;
		struct {
			unsigned long reserved, size;
			void *rest[2];
		} *desc;
	} *b = block;
	int i = 0;

	if (b == NULL || !(b->flags & (1 << 30))) {
		return "?";
	}
	if (b->flags & (1 << 25)) {
		i = 2;  /* copy and dispose helpers come first */
	}
	return (const char *)((void **)&b->desc->rest)[i];
}

static id
make_rates(void)
{
	Class rc = objc_getClass("CTSupportedMaxDataRates");
	Class nc = objc_getClass("NSNumber");
	id nums[4], arr;

	if (rc == Nil) {
		return nil;
	}
	for (int i = 0; i < 4; i++) {
		nums[i] = MSG(id, id, SEL, long long)((id)nc, sel_registerName("numberWithLongLong:"), i);
	}
	arr = MSG(id, id, SEL, id *, unsigned long)((id)objc_getClass("NSArray"), sel_registerName("arrayWithObjects:count:"), nums, 4);
	return MSG(id, id, SEL, id)(MSG(id, id, SEL)((id)rc, sel_registerName("alloc")), sel_registerName("initWithRates:"), arr);
}

static void
say_obj(const char *what, id o)
{
	id d = o != nil ? MSG(id, id, SEL)(o, sel_registerName("description")) : nil;
	const char *c = d != nil ? MSG(const char *, id, SEL)(d, sel_registerName("UTF8String")) : "nil";

	say("ctsettings: %s[%d] %s: %.300s\n", getprogname(), getpid(), what, c);
}

static id
w_rates_sync(id self, SEL _cmd, id ctx, id *error)
{
	static bool said;
	id r = make_rates();

	if (error != NULL) {
		*error = nil;
	}
	if (!said) {
		said = true;
		say_obj("getSupportedDataRates:error: made up", r);
	}
	return r;
}

static void (*orig_rates_cb)(id, SEL, id, void *);

static void
w_rates_cb(id self, SEL _cmd, id ctx, void *block)
{
	const char *sig = block_sig(block);
	static bool said;

	if (!said) {
		said = true;
		say("ctsettings: %s[%d] getSupportedDataRates:completion: block %s\n", getprogname(), getpid(), sig);
	}
	if (strcmp(sig, "v24@?0@\"CTSupportedMaxDataRates\"8@\"NSError\"16") == 0 || strcmp(sig, "v24@?0@8@16") == 0) {
		((void (*)(void *, id, id))((void **)block)[2])(block, make_rates(), nil);
		return;
	}
	orig_rates_cb(self, _cmd, ctx, block);
}

static long long
w_max_sync(id self, SEL _cmd, id ctx, id *error)
{
	static bool said;

	if (error != NULL) {
		*error = nil;
	}
	if (!said) {
		said = true;
		say("ctsettings: %s[%d] getMaxDataRate:error: %lld\n", getprogname(), getpid(), max_rate);
	}
	return max_rate;
}

static void (*orig_max_cb)(id, SEL, id, void *);

static void
w_max_cb(id self, SEL _cmd, id ctx, void *block)
{
	const char *sig = block_sig(block);
	static bool said;

	if (!said) {
		said = true;
		say("ctsettings: %s[%d] getMaxDataRate:completion: block %s\n", getprogname(), getpid(), sig);
	}
	if (strncmp(sig, "v24@?0q8@", 9) == 0) {
		((void (*)(void *, long long, id))((void **)block)[2])(block, max_rate, nil);
		return;
	}
	orig_max_cb(self, _cmd, ctx, block);
}

static void (*orig_set_max_cb)(id, SEL, id, long long, void *);

static void
w_set_max_cb(id self, SEL _cmd, id ctx, long long rate, void *block)
{
	const char *sig = block_sig(block);

	say("ctsettings: %s[%d] setMaxDataRate: %lld chosen (remembered only; the modem is not told); block %s\n",
	    getprogname(), getpid(), rate, sig);
	max_rate = rate;
	if (strncmp(sig, "v16@?0@", 7) == 0) {
		((void (*)(void *, id))((void **)block)[2])(block, nil);
		return;
	}
	orig_set_max_cb(self, _cmd, ctx, rate, block);
}

static id
w_supports_5g(id self, SEL _cmd, id ctx, id *error)
{
	static bool said;

	if (error != NULL) {
		*error = nil;
	}
	if (!said) {
		said = true;
		say("ctsettings: %s[%d] getSupports5G:error: yes\n", getprogname(), getpid());
	}
	return MSG(id, id, SEL, BOOL)((id)objc_getClass("NSNumber"), sel_registerName("numberWithBool:"), YES);
}

static IMP
swap(Class c, const char *sel, const char *types, IMP imp)
{
	Method m = c != Nil ? class_getInstanceMethod(c, sel_registerName(sel)) : NULL;

	if (m == NULL || strcmp(method_getTypeEncoding(m), types) != 0) {
		say("ctsettings: %s[%d] %s: %s, left\n", getprogname(), getpid(), sel, m == NULL ? "none" : method_getTypeEncoding(m));
		return NULL;
	}
	return method_setImplementation(m, imp);
}

static void
k359_setup(Class ct)
{
	Class w = objc_getClass("PSSystemConfigurationDynamicStoreEthernetWatcher");

	(void)swap(w, "hasEthernetNetworkInterfaces", "B16@0:8", (IMP)w_no_ethernet);
	(void)swap(ct, "getSupportedDataRates:error:", "@32@0:8@16^@24", (IMP)w_rates_sync);
	orig_rates_cb = (void (*)(id, SEL, id, void *))swap(ct, "getSupportedDataRates:completion:", "v32@0:8@16@?24", (IMP)w_rates_cb);
	(void)swap(ct, "getMaxDataRate:error:", "q32@0:8@16^@24", (IMP)w_max_sync);
	orig_max_cb = (void (*)(id, SEL, id, void *))swap(ct, "getMaxDataRate:completion:", "v32@0:8@16@?24", (IMP)w_max_cb);
	orig_set_max_cb = (void (*)(id, SEL, id, long long, void *))swap(ct, "setMaxDataRate:rate:completion:", "v40@0:8@16q24@?32",
	    (IMP)w_set_max_cb);
	(void)swap(ct, "getSupports5G:error:", "@32@0:8@16^@24", (IMP)w_supports_5g);
	{
		/* what the rate numbers mean: CTSupportedMaxDataRates' own description of 0..3 */
		say_obj("rates 0..3 are", make_rates());
	}
}

__attribute__((constructor)) static void
ctsettings_init(void)
{
	Class c = objc_getClass("CoreTelephonyClient");
	Method m;

	if (c == Nil) {
		say("ctsettings: %s[%d]: no CoreTelephonyClient\n", getprogname(), getpid());
		return;
	}
	m = class_getInstanceMethod(c, sel_registerName("getSubscriptionInfoWithError:"));
	if (m != NULL && strcmp(method_getTypeEncoding(m), "@24@0:8^@16") == 0) {
		orig_get_info = (id (*)(id, SEL, id *))method_setImplementation(m, (IMP)w_get_info);
	}
	m = class_getInstanceMethod(c, sel_registerName("getSubscriptionInfo:"));
	if (m != NULL && strcmp(method_getTypeEncoding(m), "v24@0:8@?16") == 0) {
		orig_get_info_cb = (void (*)(id, SEL, void *))method_setImplementation(m, (IMP)w_get_info_cb);
	}
	fwd_setup(c);
	k359_setup(c);
	_dyld_register_func_for_add_image(data_image_added);
	m = class_getInstanceMethod(c, sel_registerName("supportsCellular"));
	if (m != NULL && method_getTypeEncoding(m)[0] == 'B') {
		orig_supports_cellular = (BOOL (*)(id, SEL))method_setImplementation(m, (IMP)w_supports_cellular);
	}
	m = class_getInstanceMethod(c, sel_registerName("getSIMStatus:error:"));
	if (m != NULL && strcmp(method_getTypeEncoding(m), "@32@0:8@16^@24") == 0) {
		orig_sim_status = (id (*)(id, SEL, id, id *))method_setImplementation(m, (IMP)w_sim_status);
	}
	say("ctsettings: %s[%d]: hooked (sync %d, callback %d, supportsCellular %d, SIM status %d); modem %s\n",
	    getprogname(), getpid(), orig_get_info != NULL, orig_get_info_cb != NULL, orig_supports_cellular != NULL,
	    orig_sim_status != NULL, modem_up() ? "up" : "not up yet");
}

/*
 * k353: k352 answered every CoreTelephony question, the row stayed hidden: Settings' own binary asks MobileGestalt
 * directly (imports MobileGestalt_get_cellularDataCapability and MobileGestalt_get_telephonyCapability, the device's
 * fixed capabilities: no for a phone it does not know). Those imports are the app's own, so interposed here: yes.
 */
extern bool MobileGestalt_get_cellularDataCapability(void *device);
extern bool MobileGestalt_get_telephonyCapability(void *device);

static bool
lapis_cellular_data_cap(void *device)
{
	static bool said;

	if (!said) {
		said = true;
		say("ctsettings: %s[%d] MobileGestalt cellularDataCapability: was %d, now yes\n", getprogname(), getpid(),
		    (int)MobileGestalt_get_cellularDataCapability(device));
	}
	return true;
}

static bool
lapis_telephony_cap(void *device)
{
	static bool said;

	if (!said) {
		said = true;
		say("ctsettings: %s[%d] MobileGestalt telephonyCapability: was %d, now yes\n", getprogname(), getpid(),
		    (int)MobileGestalt_get_telephonyCapability(device));
	}
	return true;
}

__attribute__((used)) static const struct {
	const void *replacement;
	const void *replacee;
} lapis_ctsettings_interpose[] __attribute__((section("__DATA,__interpose"))) = {
	{ (const void *)lapis_cellular_data_cap, (const void *)MobileGestalt_get_cellularDataCapability },
	{ (const void *)lapis_telephony_cap, (const void *)MobileGestalt_get_telephonyCapability },
};
