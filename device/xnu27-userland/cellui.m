/*
 * libhakios-cell (k258): calls with iOS's own call screens. Inserted into callservicesd by /hakios/etc/inject.conf.
 *
 * k257 (cell.c): the Phone app's dial request is caught in callservicesd (-[CSDDialingInterventionController
 * interveneIfNeededForDialRequest:]) and its number written to hw.cell.dial; the kernel (lapis_modem_state.c) dials it.
 * But iOS knew nothing of the call: no screen, no hang-up button, incoming calls answered by the kernel after 2 s.
 *
 * k258: a CallKit provider (the public CXProvider API, as a VoIP app has) inside callservicesd, between the call
 * screens and the kernel's hw.cell sysctls:
 *  - hw.cell.state (idle / incoming / dialing / alerting / active) polled every 250 ms: an incoming call is reported
 *    (-reportNewIncomingCallWithUUID:, the caller's number from hw.cell.number) -> iOS's incoming-call screen;
 *    the call's end (idle) is reported; an outgoing call's connecting and connected times are reported;
 *  - the screen's actions: answer -> hw.cell.answer, end / decline -> hw.cell.hangup, mute -> hw.cell.mute,
 *    start (a dial) -> hw.cell.dial;
 *  - the Phone app's dial request (caught as in k257) becomes a CXStartCallAction for this provider
 *    (CXCallController), so the outgoing call gets the in-call screen;
 *  - hw.cell.ui = 1 once the provider is made: the kernel then waits for the screen's answer.
 * Fallbacks, so calls still work if CallKit refuses: an incoming report's error -> hw.cell.answer (k253's auto
 * answer); a start transaction's error -> hw.cell.dial directly (k257).
 * Numbers are never said (only their length); every step and error is said on the console.
 *
 * k258 result: the provider is made and begins, but CallKit refuses it: the incoming report fails
 * (com.apple.CallKit.error 0) and the start transaction too (requesttransaction 1 = unentitled); the fallbacks
 * answered and dialed. A provider over XPC needs an app identity with VoIP rights; callservicesd's own providers
 * (FaceTime, ...) are in-process: CXInProcessProvider / CXInProcessCallSource.
 * k259: the provider is a CXInProcessProvider when that class is there (else CXProvider as before), and once, 20 s
 * on, every method, property and ivar of CallKit's provider / call-source classes and of callservicesd's classes
 * whose name has CallSource or ProviderManager in it is said, for the next step if this one is refused too.
 *
 * k259 result: -[CXInProcessProvider initWithConfiguration:] gives nil (it wants -initWithConfiguration:callSource:),
 * and hw.cell.ui stayed 2, so the kernel waited for a screen that never came (no auto answer). The dump: in-process
 * providers are a CXInProcessCallSource (-initWithIdentifier:bundleIdentifier:fallbackLocalizedName:, property
 * provider) + CXInProcessProvider (-initWithConfiguration:callSource:), added with -[CXCallSourceManager
 * addCallSource:]; an in-process source asks for transactions with -callSource:requestedTransaction:completion:.
 * k260: so, as the telephony provider "com.apple.coretelephony" (see -start).
 * k260 result: CALL SCREENS WORK (incoming answer / decline, outgoing, hang-up).
 *
 * k261: the call's sound follows the screen's audio button: every -pickRoute: / -pickRoute:error: of callservicesd's
 * classes and TURouteController is wrapped; a picked route with isSpeaker -> hw.cell.speaker = 1, isReceiver -> 0
 * (the kernel: 0 = the top amp only, the earpiece; 1 = both amps). The routes iOS offers are said at each call state
 * change (name, receiver / speaker, picked) and at each pick, with CSDRouteManager / TURoute's API once, for the next
 * step if iOS offers no receiver route.
 * k261 result: no pick was seen: the in-call picks go through -[CSDRouteController pickRouteWithUniqueIdentifier:
 * shouldWaitUntilAvailable:routeSelectionProvenance:] (an identifier; the routes are its routesByUniqueIdentifier).
 * The HAL's volume stayed full in the call: iOS's call volume does not reach the HAL.
 * k262: that pick wrapped (the route looked up by its identifier -> hw.cell.speaker); -updateStateWithCalls: wrapped
 * to say the routes after each call change (on the controller's own queue); during a call iOS's call volume
 * (AVSystemController -getActiveCategoryVolume:andName:, MediaExperience) polled with the state -> hw.cell.volume
 * (0..100), which the kernel turns into the modem's downlink level.
 * k262 result: the earpiece works (bottom amp powered down) and the volume buttons set the call's level; but iOS
 * offers NO audio routes (routes after a call change: 0), so the Speaker button picks nothing.
 * k263: two routes of our own, TURoute "iPhone" (receiver, default) and "Speaker" (speaker), given wherever iOS's
 * route lists are empty: -[CSDRouteController routesByUniqueIdentifier], -[CSDCallStateController
 * handleLocalRoutesByUniqueIdentifierUpdated:] and (if it returns a dictionary) -localRoutesByUniqueIdentifier:.
 * A pick of one of them (CSDCallStateController's or CSDRouteController's) is ours: hw.cell.speaker, the picked flags,
 * and the state controller told (handleLocalRoutesByUniqueIdentifierUpdated:, on its queue); Apple's pick is not
 * called for them. Each call starts on "iPhone". The keypad: CXPlayDTMFCallAction -> hw.cell.dtmf (AT+VTS).
 * k263 result: the Speaker button switches the amps, the keypad works. But "Speaker" stayed picked for the next calls
 * (the start action sets the state to dialing itself, so the poll never saw idle -> a call): k264 resets the routes
 * on the start action, on an incoming report and at the end. (The hang-up fix is in the kernel: AT+CHUP.)
 *
 * Built (source darwin/userland/env.sh): $DYN -dynamiclib -fobjc-arc -install_name /hakios/lib/libhakios-cell.dylib
 * -framework Foundation -framework CallKit; pac_strip; ldid -S; into root26-darwin-tree/lib (replaces k257's cell.c
 * build); inject.conf: "/hakios/lib/libhakios-cell.dylib callservicesd".
 */
#import <CallKit/CallKit.h>
#import <Foundation/Foundation.h>
#include <fcntl.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdarg.h>
#include <sys/sysctl.h>
#include <unistd.h>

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

static const char *
err_text(NSError *e)
{
	return e ? [[NSString stringWithFormat:@"%@ %ld", e.domain, (long)e.code] UTF8String] : "none";
}

static bool
set_int(const char *name, int v)
{
	int rc = sysctlbyname(name, NULL, NULL, &v, sizeof(v));

	if (rc != 0) {
		say("cell: %s = %d FAILED\n", name, v);
	}
	return rc == 0;
}

static NSString *
get_string(const char *name)
{
	char buf[64] = { 0 };
	size_t size = sizeof(buf) - 1;

	if (sysctlbyname(name, buf, &size, NULL, 0) != 0) {
		return nil;
	}
	return [NSString stringWithUTF8String:buf];
}

static bool
dial_direct(NSString *number)
{
	const char *n = number.UTF8String;
	int rc = n ? sysctlbyname("hw.cell.dial", NULL, NULL, (void *)n, strlen(n) + 1) : -1;

	say("cell: hw.cell.dial (%zu characters) %s\n", n ? strlen(n) : 0, rc == 0 ? "ok" : "FAILED");
	return rc == 0;
}

/* digits, + * # only */
static NSString *
clean_number(NSString *s)
{
	NSMutableString *out = [NSMutableString string];

	for (NSUInteger i = 0; i < s.length; i++) {
		unichar c = [s characterAtIndex:i];

		if ((c >= '0' && c <= '9') || c == '+' || c == '*' || c == '#') {
			[out appendFormat:@"%C", c];
		}
	}
	return out;
}

@interface LapisCell : NSObject <CXProviderDelegate>
@property (strong) CXProvider *provider;
@property (strong) CXCallController *controller;
@property (strong) dispatch_queue_t queue;
@property (strong) dispatch_source_t timer;
@property (strong) NSUUID *call;
@property (copy) NSString *state;
@property BOOL outgoing, answered, connectedReported, inProcess;
@property (strong) id source;
@end

static LapisCell *cell;
static void fake_reset(void);
static id state_ctl;
static id route_ctl;      /* k304: the CSDRouteController that picked our route */
static bool fake_pick(id uid);
static id source_manager;       /* k260: callservicesd's CXCallSourceManager, caught as it is made */

@implementation LapisCell

- (void)start
{
	self.queue = dispatch_queue_create("lapis.cell", DISPATCH_QUEUE_SERIAL);
	self.state = @"idle";
	dispatch_async(self.queue, ^{
		CXProviderConfiguration *cfg;

		if ([CXProviderConfiguration instancesRespondToSelector:@selector(initWithLocalizedName:)]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
			cfg = [[CXProviderConfiguration alloc] initWithLocalizedName:@"Cellular"];
#pragma clang diagnostic pop
		} else {
			cfg = [[CXProviderConfiguration alloc] init];
		}
		cfg.supportsVideo = NO;
		cfg.maximumCallGroups = 1;
		cfg.maximumCallsPerCallGroup = 1;
		cfg.supportedHandleTypes = [NSSet setWithObject:@(CXHandleTypePhoneNumber)];
		cfg.includesCallsInRecents = YES;
		/*
		 * k260: in-process, as callservicesd's own providers: a CXInProcessCallSource (identifier, bundle id),
		 * a CXInProcessProvider on it (-initWithConfiguration:callSource:), the source added to callservicesd's
		 * CXCallSourceManager (caught when it was made). First as iOS's own telephony provider
		 * ("com.apple.coretelephony", the Phone app's bundle): its calls are phone calls everywhere, and the Phone
		 * app's dials come here as start actions. hw.cell.ui is 2 or 3 while trying: a callservicesd that died
		 * trying leaves it, and the next one takes the next way (2 -> a provider of its own, 3 -> none).
		 */
		int ui = 0;
		size_t usz = sizeof(ui);
		int way = 0;

		if (sysctlbyname("hw.cell.ui", &ui, &usz, NULL, 0) == 0 && (ui == 2 || ui == 3)) {
			way = ui - 1;
			say("cell: the last callservicesd died at way %d: way %d now\n", ui - 2, way);
		}
		Class srcClass = objc_getClass("CXInProcessCallSource"), provClass = objc_getClass("CXInProcessProvider");
		id manager = source_manager;

		if (way < 2 && srcClass != nil && provClass != nil && manager != nil) {
			NSString *ident = way == 0 ? @"com.apple.coretelephony" : @"com.lapis.cellular";
			id src = ((id (*)(id, SEL, id, id, id))objc_msgSend)([srcClass alloc],
			    sel_registerName("initWithIdentifier:bundleIdentifier:fallbackLocalizedName:"), ident,
			    @"com.apple.mobilephone", @"Cellular");

			set_int("hw.cell.ui", 2 + way);
			say("cell: way %d: call source %s (%s)\n", way, ident.UTF8String, src ? "made" : "nil");
			if (src != nil) {
				self.provider = ((id (*)(id, SEL, id, id))objc_msgSend)([provClass alloc],
				    sel_registerName("initWithConfiguration:callSource:"), cfg, src);
				if (self.provider != nil) {
					[src setValue:self.provider forKey:@"provider"];
					self.source = src;
					[self.provider setDelegate:self queue:self.queue];
					((void (*)(id, SEL, id))objc_msgSend)(manager, sel_registerName("addCallSource:"), src);
					say("cell: way %d: provider %s added to the call source manager\n", way,
					    class_getName(object_getClass(self.provider)));
				}
			}
		}
		if (self.provider == nil) {
			say("cell: no in-process provider (manager %s): calls without screens (k257 / k253 ways)\n",
			    manager ? "found" : "NOT found");
			set_int("hw.cell.ui", 0);
		} else {
			set_int("hw.cell.ui", 1);
			self.inProcess = YES;
		}
		self.timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, self.queue);
		dispatch_source_set_timer(self.timer, dispatch_time(DISPATCH_TIME_NOW, 0), 250 * NSEC_PER_MSEC, 50 * NSEC_PER_MSEC);
		dispatch_source_set_event_handler(self.timer, ^{
			[self poll];
		});
		dispatch_resume(self.timer);
	});
}

- (void)pollVolume
{
	static Class avsc;
	static int last = -2, tried;
	float v = -1.0f;
	NSString *name = nil;

	if (avsc == nil && !tried) {
		tried = 1;
		avsc = objc_getClass("AVSystemController");
		say("cell: AVSystemController %s\n", avsc ? "there" : "NOT there");
	}
	id sc = avsc ? ((id (*)(id, SEL))objc_msgSend)(avsc, sel_registerName("sharedAVSystemController")) : nil;
	SEL s1 = sel_registerName("getActiveCategoryVolume:andName:");
	if (sc == nil || ![sc respondsToSelector:s1] ||
	    !((BOOL (*)(id, SEL, float *, NSString **))objc_msgSend)(sc, s1, &v, &name)) {
		if (last != -1) {
			say("cell: iOS's call volume: not readable\n");
			last = -1;
		}
		return;
	}
	int pct = (int)(v * 100.0f + 0.5f);
	pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
	if (pct != last) {
		say("cell: iOS's volume %d%% (%s)\n", pct, name ? name.UTF8String : "?");
		last = pct;
		set_int("hw.cell.volume", pct);
	}
}

- (void)poll
{
	NSString *st = get_string("hw.cell.state");

	if (self.call != nil) {
		[self pollVolume];
	}

	if (st == nil || [st isEqualToString:self.state]) {
		return;
	}
	NSString *was = self.state;
	self.state = st;
	say("cell: state %s -> %s\n", was.UTF8String, st.UTF8String);
	if ([was isEqualToString:@"idle"]) {
		fake_reset();   /* k263: every call starts on the earpiece (the kernel does too) */
	}

	if ([st isEqualToString:@"incoming"] && self.call == nil) {
		NSUUID *u = [NSUUID UUID];
		NSString *number = clean_number(get_string("hw.cell.number") ?: @"");
		CXCallUpdate *up = [[CXCallUpdate alloc] init];

		up.remoteHandle = [[CXHandle alloc] initWithType:CXHandleTypePhoneNumber value:number.length ? number : @"Unknown"];
		up.hasVideo = NO;
		up.supportsHolding = NO;
		up.supportsGrouping = NO;
		up.supportsUngrouping = NO;
		up.supportsDTMF = NO;
		fake_reset();
		self.call = u;
		self.outgoing = NO;
		self.answered = NO;
		[self.provider reportNewIncomingCallWithUUID:u update:up completion:^(NSError *e) {
			say("cell: incoming call (%lu characters) reported: error %s\n", (unsigned long)number.length, err_text(e));
			if (e != nil) {
				/* CallKit said no: answer as k253 did, so the call still works */
				dispatch_async(self.queue, ^{
					self.call = nil;
				});
				set_int("hw.cell.answer", 1);
			}
		}];
	} else if ([st isEqualToString:@"alerting"] && self.call != nil && self.outgoing) {
		[self.provider reportOutgoingCallWithUUID:self.call startedConnectingAtDate:nil];
		say("cell: outgoing call: ringing at the other side\n");
	} else if ([st isEqualToString:@"active"] && self.call != nil && self.outgoing && !self.connectedReported) {
		self.connectedReported = YES;
		[self.provider reportOutgoingCallWithUUID:self.call connectedAtDate:nil];
		say("cell: outgoing call: answered\n");
	} else if ([st isEqualToString:@"idle"] && self.call != nil) {
		CXCallEndedReason reason = (!self.outgoing && !self.answered) ? CXCallEndedReasonUnanswered : CXCallEndedReasonRemoteEnded;

		[self.provider reportCallWithUUID:self.call endedAtDate:nil reason:reason];
		say("cell: call ended (reason %ld)\n", (long)reason);
		fake_reset();
		self.call = nil;
		self.connectedReported = NO;
	}
}

/* the Phone app's number (callservicesd's own dial request): a start action for this provider */
- (void)dialFromPhoneApp:(NSString *)number
{
	dispatch_async(self.queue, ^{
		if (self.provider == nil || source_manager == nil || self.source == nil) {
			dial_direct(number);
			return;
		}
		if (self.call != nil) {
			say("cell: a dial request during a call: ignored (use the call screen)\n");
			return;
		}
		/* as the telephony provider, the Phone app's dial comes here by itself as a start action: wait 2 s for it */
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC), self.queue, ^{
			if (self.call != nil) {
				return;
			}
			CXHandle *h = [[CXHandle alloc] initWithType:CXHandleTypePhoneNumber value:number];
			CXStartCallAction *a = [[CXStartCallAction alloc] initWithCallUUID:[NSUUID UUID] handle:h];
			CXTransaction *tr = [[CXTransaction alloc] initWithAction:a];

			a.video = NO;
			say("cell: no start action came: asking the call source manager for one\n");
			((void (*)(id, SEL, id, id, id))objc_msgSend)(source_manager,
			    sel_registerName("callSource:requestedTransaction:completion:"), self.source, tr, ^(NSError *e) {
				say("cell: start-call transaction: error %s\n", err_text(e));
				if (e != nil) {
					dispatch_async(self.queue, ^{
						if (self.call == nil) {
							dial_direct(number);
						}
					});
				}
			});
		});
	});
}

- (void)providerDidReset:(CXProvider *)provider
{
	say("cell: provider reset (CallKit dropped it)\n");
	if (self.call != nil) {
		set_int("hw.cell.hangup", 1);
	}
	self.call = nil;
}

- (void)providerDidBegin:(CXProvider *)provider
{
	say("cell: provider began\n");
}

- (void)provider:(CXProvider *)provider performStartCallAction:(CXStartCallAction *)action
{
	NSString *number = clean_number(action.handle.value ?: @"");

	say("cell: start-call action (%lu characters)\n", (unsigned long)number.length);
	if (number.length == 0 || !dial_direct(number)) {
		[action fail];
		return;
	}
	fake_reset();
	self.call = action.callUUID;
	self.outgoing = YES;
	self.answered = YES;
	self.connectedReported = NO;
	self.state = @"dialing";
	[action fulfill];
	[provider reportOutgoingCallWithUUID:action.callUUID startedConnectingAtDate:[NSDate date]];
}

- (void)provider:(CXProvider *)provider performAnswerCallAction:(CXAnswerCallAction *)action
{
	say("cell: answer action\n");
	self.answered = YES;
	if (set_int("hw.cell.answer", 1)) {
		[action fulfill];
	} else {
		[action fail];
	}
}

- (void)provider:(CXProvider *)provider performEndCallAction:(CXEndCallAction *)action
{
	say("cell: end action (%s)\n", self.answered ? "hang up" : "decline");
	set_int("hw.cell.hangup", 1);
	self.call = nil;
	self.connectedReported = NO;
	fake_reset();
	[action fulfill];
}

- (void)provider:(CXProvider *)provider performSetMutedCallAction:(CXSetMutedCallAction *)action
{
	say("cell: mute %d\n", (int)action.muted);
	set_int("hw.cell.mute", action.muted ? 1 : 0);
	[action fulfill];
}

- (void)provider:(CXProvider *)provider performSetHeldCallAction:(CXSetHeldCallAction *)action
{
	say("cell: hold: not supported\n");
	[action fail];
}

- (void)provider:(CXProvider *)provider performPlayDTMFCallAction:(CXPlayDTMFCallAction *)action
{
	const char *d = action.digits.UTF8String;
	int rc = d ? sysctlbyname("hw.cell.dtmf", NULL, NULL, (void *)d, strlen(d) + 1) : -1;

	say("cell: keypad: %zu tones %s\n", d ? strlen(d) : 0, rc == 0 ? "sent" : "FAILED");
	if (rc == 0) {
		[action fulfill];
	} else {
		[action fail];
	}
}

- (void)provider:(CXProvider *)provider timedOutPerformingAction:(CXAction *)action
{
	say("cell: action timed out: %s\n", class_getName(object_getClass(action)));
}

- (void)provider:(CXProvider *)provider didActivateAudioSession:(id)audioSession
{
	say("cell: audio session on\n");
}

- (void)provider:(CXProvider *)provider didDeactivateAudioSession:(id)audioSession
{
	say("cell: audio session off\n");
}

@end

/* k259: what CallKit's provider and call-source classes are, for the next step */
static void
dump_class(Class c)
{
	unsigned n = 0;

	say("cell: class %s (super %s, image %s)\n", class_getName(c),
	    class_getSuperclass(c) ? class_getName(class_getSuperclass(c)) : "-", class_getImageName(c) ?: "?");
	for (int meta = 0; meta < 2; meta++) {
		Method *ms = class_copyMethodList(meta ? object_getClass((id)c) : c, &n);

		for (unsigned i = 0; i < n; i++) {
			say("cell:   %c%s %s\n", meta ? '+' : '-', sel_getName(method_getName(ms[i])),
			    method_getTypeEncoding(ms[i]) ?: "?");
		}
		free(ms);
	}
	objc_property_t *ps = class_copyPropertyList(c, &n);
	for (unsigned i = 0; i < n; i++) {
		say("cell:   property %s %s\n", property_getName(ps[i]), property_getAttributes(ps[i]) ?: "?");
	}
	free(ps);
	Ivar *vs = class_copyIvarList(c, &n);
	for (unsigned i = 0; i < n; i++) {
		say("cell:   ivar %s %s\n", ivar_getName(vs[i]) ?: "?", ivar_getTypeEncoding(vs[i]) ?: "?");
	}
	free(vs);
	unsigned np = 0;
	Protocol *__unsafe_unretained *pr = class_copyProtocolList(c, &np);
	for (unsigned i = 0; i < np; i++) {
		say("cell:   protocol %s\n", protocol_getName(pr[i]));
	}
	free(pr);
}

static void
dump_callkit(void)
{
	unsigned count = 0;
	Class *classes = objc_copyClassList(&count);

	for (unsigned i = 0; i < count; i++) {
		const char *name = class_getName(classes[i]);
		const char *image = class_getImageName(classes[i]) ?: "";

		if (strstr(name, "View") != NULL) {
			continue;
		}
		if ((strncmp(name, "CX", 2) == 0 && (strstr(name, "Provider") || strstr(name, "CallSource") ||
		    strstr(name, "CallController") || strstr(name, "Host") || strstr(name, "Transaction"))) ||
		    (strstr(image, "callservicesd") != NULL && (strstr(name, "CallSource") || strstr(name, "ProviderManager") ||
		    strstr(name, "CallKit") || strstr(name, "InProcess")))) {
			dump_class(classes[i]);
		}
	}
	free(classes);
	say("cell: CallKit dump done\n");
}

/* k260: callservicesd's CXCallSourceManager, and the call sources added to it (who they are) */
static id (*original_csm_init)(id, SEL, id, id);
static void (*original_add_source)(id, SEL, id);

static id
w_csm_init(id self, SEL sel, id delegate, id queue)
{
	id r = original_csm_init(self, sel, delegate, queue);

	if (r != nil && source_manager == nil) {
		source_manager = r;
	}
	say("cell: CXCallSourceManager made (%s)\n", source_manager == r ? "kept" : "another");
	return r;
}

static void
w_add_source(id self, SEL sel, id src)
{
	NSString *ident = [src respondsToSelector:@selector(identifier)] ? [src performSelector:@selector(identifier)] : nil;

	say("cell: call source added: %s %s\n", class_getName(object_getClass(src)), ident ? ident.UTF8String : "?");
	if (source_manager == nil) {
		source_manager = self;
	}
	original_add_source(self, sel, src);
}

/* k261: route picks (the in-call audio button) -> hw.cell.speaker */
static id route_manager;
#define PICK_MAX 16
static struct { Class cls; SEL sel; IMP imp; } picks[PICK_MAX];
static unsigned npicks;

static BOOL
obj_bool(id o, const char *sel)
{
	SEL s = sel_registerName(sel);

	return [o respondsToSelector:s] ? ((BOOL (*)(id, SEL))objc_msgSend)(o, s) : NO;
}

static NSString *
obj_str(id o, const char *sel)
{
	SEL s = sel_registerName(sel);
	id v = [o respondsToSelector:s] ? ((id (*)(id, SEL))objc_msgSend)(o, s) : nil;

	return [v isKindOfClass:[NSString class]] ? v : nil;
}

static void
say_route(const char *why, id r)
{
	say("cell: %s: route %s \"%s\" receiver %d speaker %d picked %d type %ld\n", why, class_getName(object_getClass(r)),
	    (obj_str(r, "name") ?: @"?").UTF8String, obj_bool(r, "isReceiver"), obj_bool(r, "isSpeaker"),
	    obj_bool(r, "isCurrentlyPicked"), [r respondsToSelector:sel_registerName("deviceType")] ?
	    ((long (*)(id, SEL))objc_msgSend)(r, sel_registerName("deviceType")) : -1L);
}

static void
say_routes(const char *why)
{
	id m = route_manager;
	SEL s = sel_registerName("routes");
	id rs = (m && [m respondsToSelector:s]) ? ((id (*)(id, SEL))objc_msgSend)(m, s) : nil;

	if (![rs isKindOfClass:[NSArray class]]) {
		say("cell: %s: no route list (manager %s)\n", why, m ? class_getName(object_getClass(m)) : "not seen");
		return;
	}
	say("cell: %s: %lu routes\n", why, (unsigned long)[rs count]);
	for (id r in rs) {
		say_route("  ", r);
	}
}

static void
route_picked(id self, id route)
{
	BOOL spk = obj_bool(route, "isSpeaker"), rcv = obj_bool(route, "isReceiver");

	if (route_manager == nil && [self respondsToSelector:sel_registerName("routes")]) {
		route_manager = self;
	}
	say_route("pick", route);
	if (spk || rcv) {
		set_int("hw.cell.speaker", spk ? 1 : 0);
	}
}

static IMP
pick_original(id self, SEL sel)
{
	for (Class c = object_getClass(self); c != nil; c = class_getSuperclass(c)) {
		for (unsigned i = 0; i < npicks; i++) {
			if (picks[i].cls == c && picks[i].sel == sel) {
				return picks[i].imp;
			}
		}
	}
	return NULL;
}

static uintptr_t
w_pick1(id self, SEL sel, id route)
{
	IMP o = pick_original(self, sel);

	say("cell: %s -%s\n", class_getName(object_getClass(self)), sel_getName(sel));
	route_picked(self, route);
	return o ? ((uintptr_t (*)(id, SEL, id))o)(self, sel, route) : 0;
}

static uintptr_t
w_pick2(id self, SEL sel, id route, id err)
{
	IMP o = pick_original(self, sel);

	say("cell: %s -%s\n", class_getName(object_getClass(self)), sel_getName(sel));
	route_picked(self, route);
	return o ? ((uintptr_t (*)(id, SEL, id, id))o)(self, sel, route, err) : 0;
}

static id (*original_rm_init)(id, SEL);

static id
w_rm_init(id self, SEL sel)
{
	id r = original_rm_init(self, sel);

	if (route_manager == nil) {
		route_manager = r;
	}
	say("cell: CSDRouteManager made\n");
	return r;
}

/* the pickLocalRoute... of CSDCallStateController (the identifier only: said as picked) */
static uintptr_t (*original_pick_local)(id, SEL, id, BOOL, long);

static uintptr_t
w_pick_local(id self, SEL sel, id uid, BOOL wait, long prov)
{
	state_ctl = self;
	if (fake_pick(uid)) {
		return 0;
	}
	say("cell: pick local route (wait %d, provenance %ld)\n", (int)wait, prov);
	uintptr_t r = original_pick_local(self, sel, uid, wait, prov);
	say_routes("after the pick");     /* on the picker's own queue */
	return r;
}

static void
say_dict_routes(const char *why, id ctl)
{
	SEL s = sel_registerName("routesByUniqueIdentifier");
	id d = [ctl respondsToSelector:s] ? ((id (*)(id, SEL))objc_msgSend)(ctl, s) : nil;

	if (![d isKindOfClass:[NSDictionary class]]) {
		say("cell: %s: no routes\n", why);
		return;
	}
	say("cell: %s: %lu routes\n", why, (unsigned long)[d count]);
	for (id k in d) {
		say_route("  ", d[k]);
	}
}

/* k263: our two routes */
static id fake_rcv, fake_spk;

static void
msg_bool(id o, const char *sel, BOOL v)
{
	SEL s = sel_registerName(sel);

	if ([o respondsToSelector:s]) {
		((void (*)(id, SEL, BOOL))objc_msgSend)(o, s, v);
	}
}

/*
 * k302: a pick makes two NEW route objects. k263-k301 changed the picked flags of the same two objects, so the new
 * dictionary equalled the old one and the call screen never saw "Speaker" picked: its audio button then picked
 * "Speaker" again and the call could not go back to the earpiece.
 */
static void
make_routes(BOOL spk)
{
	Class tr = objc_getClass("TURoute");
	SEL in = sel_registerName("initWithUniqueIdentifier:name:");

	if (tr == nil || ![tr instancesRespondToSelector:in]) {
		say("cell: no TURoute: no routes of our own\n");
		return;
	}
	id rcv = ((id (*)(id, SEL, id, id))objc_msgSend)([tr alloc], in, @"lapis.receiver", @"iPhone");
	id sp = ((id (*)(id, SEL, id, id))objc_msgSend)([tr alloc], in, @"lapis.speaker", @"Speaker");
	msg_bool(rcv, "setReceiver:", YES);
	msg_bool(rcv, "setDefaultRoute:", YES);
	msg_bool(rcv, "setCurrentlyPicked:", !spk);
	msg_bool(sp, "setSpeaker:", YES);
	msg_bool(sp, "setCurrentlyPicked:", spk);
	fake_rcv = rcv;
	fake_spk = sp;
}

static NSDictionary *
fake_routes(void)
{
	static dispatch_once_t once;

	dispatch_once(&once, ^{
		make_routes(NO);
		say("cell: routes of our own made\n");
	});
	if (fake_rcv == nil || fake_spk == nil) {
		return nil;
	}
	return @{ @"lapis.receiver" : fake_rcv, @"lapis.speaker" : fake_spk };
}

static void
tell_state_controller(void)
{
	id sc = state_ctl;
	SEL h = sel_registerName("handleLocalRoutesByUniqueIdentifierUpdated:"), q = sel_registerName("queue");
	NSDictionary *d = fake_routes();

	if (sc == nil || d == nil || ![sc respondsToSelector:h]) {
		say("cell: the state controller not told (%s)\n", sc ? "no handler" : "not seen yet");
		return;
	}
	id queue = [sc respondsToSelector:q] ? ((id (*)(id, SEL))objc_msgSend)(sc, q) : nil;
	void (^tell)(void) = ^{
		((void (*)(id, SEL, id))objc_msgSend)(sc, h, d);
	};
	if (queue != nil) {
		dispatch_async(queue, tell);
	} else {
		tell();
	}
}

/*
 * k304: the route controller's own change handlers called with our new routes. k303 still could not go back to the
 * earpiece: the state controller had no handler to tell ("not told (no handler)") and nothing told the call screen
 * that Speaker was picked. A block is only called if its signature is the one expected (callservicesd has
 * v16@?0@"NSDictionary"8 and v16@?0@"TURoute"8 blocks).
 */
struct lapis_block {
	void *isa;
	int flags, reserved;
	void (*invoke)(void *, id);
	struct { unsigned long reserved, size; void *rest[3]; } *desc;
};

static const char *
block_sig(id blk)
{
	struct lapis_block *b = (__bridge struct lapis_block *)blk;

	if (b == NULL || !(b->flags & (1 << 30)) || b->desc == NULL) {
		return NULL;
	}
	return (const char *)b->desc->rest[(b->flags & (1 << 25)) ? 2 : 0];
}

static void
call_handler(id rc, const char *getter, const char *want, id arg)
{
	SEL g = sel_registerName(getter);
	id blk = [rc respondsToSelector:g] ? ((id (*)(id, SEL))objc_msgSend)(rc, g) : nil;
	const char *sig = blk ? block_sig(blk) : NULL;

	if (blk == nil) {
		say("cell: k304: %s: none\n", getter);
		return;
	}
	if (sig == NULL || strcmp(sig, want) != 0) {
		say("cell: k304: %s: signature %s, not called\n", getter, sig ? sig : "(none)");
		return;
	}
	((struct lapis_block *)(__bridge void *)blk)->invoke((__bridge void *)blk, arg);    /* a block with no argument ignores it */
	say("cell: k304: %s called\n", getter);
}

static void
tell_route_controller(BOOL spk)
{
	id rc = route_ctl;
	NSDictionary *d = fake_routes();

	if (rc == nil || d == nil) {
		say("cell: k304: no route controller seen\n");
		return;
	}
	id picked = spk ? fake_spk : fake_rcv;
	Ivar qi = class_getInstanceVariable(object_getClass(rc), "queue");
	id queue = qi ? object_getIvar(rc, qi) : nil;
	void (^tell)(void) = ^{
		call_handler(rc, "routesDidChangeHandler", "v8@?0", nil);      /* k307: it takes no argument (k306 log) */
		call_handler(rc, "pickedRouteDidChangeHandler", "v16@?0@\"TURoute\"8", picked);
	};
	if (queue != nil && [queue isKindOfClass:NSClassFromString(@"OS_dispatch_queue")]) {
		dispatch_async((dispatch_queue_t)queue, tell);
	} else {
		tell();
	}
}

static BOOL on_spk;     /* k307: the call is on the speaker */

/* a pick of our routes: true if it was one */
static bool
fake_pick(id uid)
{
	if (![uid isKindOfClass:[NSString class]] || fake_routes() == nil ||
	    !([uid isEqualToString:@"lapis.receiver"] || [uid isEqualToString:@"lapis.speaker"])) {
		return false;
	}
	BOOL spk = [uid isEqualToString:@"lapis.speaker"];

	/*
	 * k307: the call screen still asks for "Speaker" at every press (k306: five "picked Speaker" in one call), so a
	 * Speaker pick while already on the speaker goes back to the earpiece: the button toggles as the user expects.
	 */
	if (spk && on_spk) {
		spk = NO;
		say("cell: k307: Speaker picked again: back to the earpiece\n");
	}
	on_spk = spk;

	make_routes(spk);
	tell_route_controller(spk);
	say("cell: picked %s\n", spk ? "Speaker" : "iPhone (the earpiece)");
	set_int("hw.cell.speaker", spk ? 1 : 0);
	tell_state_controller();
	return true;
}

/*
 * k312: our routes always, not only when iOS has none: in k311 iOS gave a real list of one route ("Speaker",
 * picked) from the second call on, the call screen took it and its Speaker button never reached callservicesd.
 */
static id
our_routes(id real, const char *where)
{
	static int said;

	if (fake_routes() == nil) {
		return real;
	}
	if ([real isKindOfClass:[NSDictionary class]] && [real count] > 0 && said < 4) {
		said++;
		say("cell: k312: iOS's own %lu route(s) replaced by ours (%s)\n", (unsigned long)[real count], where);
	}
	return fake_routes();
}

static void
fake_reset(void)
{
	if (fake_routes() != nil) {
		on_spk = NO;
		make_routes(NO);
		tell_state_controller();
		tell_route_controller(NO);
	}
}

static id (*original_rc_routes)(id, SEL);

static id
w_rc_routes(id self, SEL sel)
{
	id r = original_rc_routes(self, sel);

	if (route_ctl == nil && [NSStringFromClass(object_getClass(self)) isEqualToString:@"CSDRouteController"]) {
		route_ctl = self;       /* k306: k305's picks came from the state controller: no route controller seen */
		say("cell: k306: route controller seen (routesByUniqueIdentifier)\n");
	}

	return our_routes(r, "route controller");
}

static void (*original_sc_handle)(id, SEL, id);

static void
w_sc_handle(id self, SEL sel, id d)
{
	state_ctl = self;
	d = our_routes(d, "state controller update");
	original_sc_handle(self, sel, d);
}

static id (*original_sc_local)(id, SEL, id);

static id
w_sc_local(id self, SEL sel, id arg)
{
	id r = original_sc_local(self, sel, arg);

	state_ctl = self;
	return our_routes(r, "state controller");
}

static void (*original_rc_pick)(id, SEL, id, BOOL, long);

static void
w_rc_pick(id self, SEL sel, id uid, BOOL wait, long prov)
{
	SEL s = sel_registerName("routesByUniqueIdentifier");
	id d = [self respondsToSelector:s] ? ((id (*)(id, SEL))objc_msgSend)(self, s) : nil;
	id r = [d isKindOfClass:[NSDictionary class]] ? d[uid] : nil;

	route_ctl = self;
	if (fake_pick(uid)) {
		return;
	}
	say("cell: route controller pick (wait %d, provenance %ld): %s\n", (int)wait, prov, r ? "found" : "not in the list");
	if (r != nil) {
		route_picked(self, r);
	}
	original_rc_pick(self, sel, uid, wait, prov);
}

static void (*original_rc_update)(id, SEL, id);

static void
w_rc_update(id self, SEL sel, id calls)
{
	if (route_ctl == nil) {
		route_ctl = self;       /* k306 */
		say("cell: k306: route controller seen (updateStateWithCalls:)\n");
	}
	original_rc_update(self, sel, calls);
	say_dict_routes("routes after a call change", self);
}

static void
hook_routes(void)
{
	Class rcc = objc_getClass("CSDRouteController");
	Method rm1 = rcc ? class_getInstanceMethod(rcc,
	    sel_registerName("pickRouteWithUniqueIdentifier:shouldWaitUntilAvailable:routeSelectionProvenance:")) : NULL;
	Method rm2 = rcc ? class_getInstanceMethod(rcc, sel_registerName("updateStateWithCalls:")) : NULL;
	if (rm1 != NULL) {
		original_rc_pick = (void (*)(id, SEL, id, BOOL, long))method_setImplementation(rm1, (IMP)w_rc_pick);
	}
	if (rm2 != NULL) {
		original_rc_update = (void (*)(id, SEL, id))method_setImplementation(rm2, (IMP)w_rc_update);
	}
	say("cell: CSDRouteController pick %s, update %s\n", rm1 ? "wrapped" : "NOT there", rm2 ? "wrapped" : "NOT there");
	Method rm3 = rcc ? class_getInstanceMethod(rcc, sel_registerName("routesByUniqueIdentifier")) : NULL;
	if (rm3 != NULL) {
		original_rc_routes = (id (*)(id, SEL))method_setImplementation(rm3, (IMP)w_rc_routes);
	}
	Class scc = objc_getClass("CSDCallStateController");
	Method sm1 = scc ? class_getInstanceMethod(scc, sel_registerName("handleLocalRoutesByUniqueIdentifierUpdated:")) : NULL;
	Method sm2 = scc ? class_getInstanceMethod(scc, sel_registerName("localRoutesByUniqueIdentifier:")) : NULL;
	const char *e1 = sm1 ? method_getTypeEncoding(sm1) : NULL, *e2 = sm2 ? method_getTypeEncoding(sm2) : NULL;

	if (sm1 != NULL && e1 != NULL && strcmp(e1, "v24@0:8@16") == 0) {
		original_sc_handle = (void (*)(id, SEL, id))method_setImplementation(sm1, (IMP)w_sc_handle);
	}
	if (sm2 != NULL && e2 != NULL && strcmp(e2, "@24@0:8@16") == 0) {
		original_sc_local = (id (*)(id, SEL, id))method_setImplementation(sm2, (IMP)w_sc_local);
	}
	say("cell: routes of our own: route list %s, state handler %s (%s), state list %s (%s)\n",
	    rm3 ? "wrapped" : "NOT there", original_sc_handle ? "wrapped" : "not", e1 ?: "-",
	    original_sc_local ? "wrapped" : "not", e2 ?: "-");

	unsigned count = 0;
	Class *classes = objc_copyClassList(&count);
	SEL s1 = sel_registerName("pickRoute:"), s2 = sel_registerName("pickRoute:error:");

	for (unsigned i = 0; i < count && npicks < PICK_MAX; i++) {
		const char *image = class_getImageName(classes[i]) ?: "";
		const char *name = class_getName(classes[i]);

		if (strstr(image, "callservicesd") == NULL && strcmp(name, "TURouteController") != 0) {
			continue;
		}
		for (int k = 0; k < 2 && npicks < PICK_MAX; k++) {
			SEL sel = k ? s2 : s1;
			unsigned n = 0;
			Method *ms = class_copyMethodList(classes[i], &n);      /* own methods only */

			for (unsigned j = 0; j < n; j++) {
				if (method_getName(ms[j]) == sel) {
					picks[npicks].cls = classes[i];
					picks[npicks].sel = sel;
					picks[npicks].imp = method_setImplementation(ms[j], k ? (IMP)w_pick2 : (IMP)w_pick1);
					npicks++;
					say("cell: wrapped -[%s %s]\n", name, sel_getName(sel));
				}
			}
			free(ms);
		}
	}
	free(classes);
	Class rm = objc_getClass("CSDRouteManager");
	Method m = rm ? class_getInstanceMethod(rm, sel_registerName("init")) : NULL;
	if (m != NULL) {
		original_rm_init = (id (*)(id, SEL))method_setImplementation(m, (IMP)w_rm_init);
	}
	Class sc = objc_getClass("CSDCallStateController");
	m = sc ? class_getInstanceMethod(sc,
	    sel_registerName("pickLocalRouteWithUniqueIdentifier:shouldWaitUntilAvailable:routeSelectionProvenance:")) : NULL;
	if (m != NULL) {
		original_pick_local = (uintptr_t (*)(id, SEL, id, BOOL, long))method_setImplementation(m, (IMP)w_pick_local);
	}
	say("cell: %u route pickers wrapped, route manager init %s, pick local %s\n", npicks, rm ? "wrapped" : "not there",
	    original_pick_local ? "wrapped" : "not there");
}

static void
dump_routes_api(void)
{
	const char *names[] = { "CSDRouteManager", "TURoute", "CSDRouteController" };

	for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		Class c = objc_getClass(names[i]);
		if (c != nil) {
			dump_class(c);
		}
	}
}

/* k257's catch of the Phone app's dial request */
static BOOL (*original_intervene)(id, SEL, id);

static BOOL
w_intervene(id self, SEL sel, id request)
{
	BOOL r = original_intervene(self, sel, request);
	id handle = [request respondsToSelector:@selector(handle)] ? [request performSelector:@selector(handle)] : nil;
	id value = [handle respondsToSelector:@selector(value)] ? [handle performSelector:@selector(value)] : nil;
	NSString *number = [value isKindOfClass:[NSString class]] ? clean_number(value) : nil;

	say("cell: Phone app dial request (%lu characters), Apple's answer %d\n", (unsigned long)number.length, (int)r);
	if (number.length > 0) {
		[cell dialFromPhoneApp:number];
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

	cell = [[LapisCell alloc] init];
	Class csm = objc_getClass("CXCallSourceManager");
	Method mi = csm ? class_getInstanceMethod(csm, sel_registerName("initWithDelegate:queue:")) : NULL;
	Method ma = csm ? class_getInstanceMethod(csm, sel_registerName("addCallSource:")) : NULL;

	if (mi != NULL) {
		original_csm_init = (id (*)(id, SEL, id, id))method_setImplementation(mi, (IMP)w_csm_init);
	}
	if (ma != NULL) {
		original_add_source = (void (*)(id, SEL, id))method_setImplementation(ma, (IMP)w_add_source);
	}
	if (m != NULL) {
		original_intervene = (BOOL (*)(id, SEL, id))method_setImplementation(m, (IMP)w_intervene);
	}
	say("cell: callservicesd[%d]: k264 call screens + routes + volume + keypad; dial hook %s; the provider in 8 s\n", getpid(), m ? "on" : "NOT FOUND");
	/* after callservicesd's own start-up (its XPC listeners, CallKit's host among them) */
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 8 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
		[cell start];
	});
	(void)dump_callkit;       /* k259's dump: done (device/lapis_ios27_cellular_plan.md) */
	hook_routes();
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 25 * NSEC_PER_SEC), dispatch_get_global_queue(0, 0), ^{
		dump_routes_api();
	});
}
