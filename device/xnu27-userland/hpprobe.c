/*
 * hpprobe: does Darwin play its haptics at all on the lapis iOS 27 port (k84)?
 *
 * k83: the motor buzzes at boot (lapis_haptic.c), but nothing in iOS is felt: the audio server never starts the HAL
 * plug-in's "Actuator" device, so /dev/hakios-haptic is never opened. This asks for haptics without UIKit: from
 * 100 s after it starts (SpringBoard up), five rounds 20 s apart of AudioToolbox's system sounds that are pure
 * haptics -- 4095 (kSystemSoundID_Vibrate, the ringer's vibration), 1519/1520/1521 (peek, pop, nope) -- each said on
 * standard error, with the time AudioServices took. If the actuator then starts, the plug-in says "the actuator
 * plays"; if not, the audio server will not route haptics to it, whoever asks.
 * k86: each call's mach time, to set against the motor driver's "written at" (the delay the user feels).
 * k87: k86 showed the system sounds reach the motor 8-90 ms after the call (the driver adds ~1 ms), but UIKit's own
 * feedbacks (long press, switches) never play. UIKit's -[UIDevice _feedbackSupportLevel] decides (0: none, 1, 2):
 * printed at the start, with MobileGestalt's answers it reads.
 * k91: k90 played the keyboard's taps, but the long press on an icon wrote nothing to the motor. After the system
 * sounds: CoreHaptics itself (CHHapticEngine: capabilities, start, three transients from AHAP data), then UIKit's
 * UIImpactFeedbackGenerator and UISelectionFeedbackGenerator, each said with its mach time and any NSError, the main
 * run loop turning 2 s after each.
 * AudioToolbox, MobileGestalt and UIKit are opened with dlopen, so only libSystem and libobjc are linked.
 */
#include <dlfcn.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <mach/mach_time.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>

typedef void (*play_fn)(uint32_t);

static double
seconds(uint64_t ticks)
{
	static mach_timebase_info_data_t tb;

	if (tb.denom == 0) {
		mach_timebase_info(&tb);
	}
	return (double)ticks * tb.numer / tb.denom / 1e9;
}

typedef id (*msg0)(id, SEL);

static const char *
describe(id err)
{
	if (err == NULL) {
		return "no error";
	}
	id d = ((msg0)objc_msgSend)(err, sel_registerName("description"));
	return d ? ((const char *(*)(id, SEL))objc_msgSend)(d, sel_registerName("UTF8String")) : "?";
}

static void
spin(double secs)
{
	void (*run)(const void *, double, unsigned char) = (void (*)(const void *, double, unsigned char))dlsym(RTLD_DEFAULT,
	    "CFRunLoopRunInMode");
	const void **mode = (const void **)dlsym(RTLD_DEFAULT, "kCFRunLoopDefaultMode");

	if (run != NULL && mode != NULL) {
		run(*mode, secs, 0);
	} else {
		sleep((unsigned)secs);
	}
}

/* k91: CoreHaptics, as UIKit's own feedbacks use it */
static void
corehaptics(void)
{
	static const char ahap[] = "{\"Version\":1.0,\"Pattern\":["
	    "{\"Event\":{\"Time\":0.0,\"EventType\":\"HapticTransient\",\"EventParameters\":["
	    "{\"ParameterID\":\"HapticIntensity\",\"ParameterValue\":1.0},{\"ParameterID\":\"HapticSharpness\",\"ParameterValue\":0.5}]}},"
	    "{\"Event\":{\"Time\":0.6,\"EventType\":\"HapticTransient\",\"EventParameters\":["
	    "{\"ParameterID\":\"HapticIntensity\",\"ParameterValue\":0.6},{\"ParameterID\":\"HapticSharpness\",\"ParameterValue\":0.8}]}},"
	    "{\"Event\":{\"Time\":1.2,\"EventType\":\"HapticContinuous\",\"EventDuration\":0.3,\"EventParameters\":["
	    "{\"ParameterID\":\"HapticIntensity\",\"ParameterValue\":0.8},{\"ParameterID\":\"HapticSharpness\",\"ParameterValue\":0.3}]}}]}";
	Class engine_c, caps_c = NULL;
	id caps, engine, err = NULL, data;
	void *(*mkdata)(void *, const void *, long) = (void *(*)(void *, const void *, long))dlsym(RTLD_DEFAULT, "CFDataCreate");

	if (dlopen("/System/Library/Frameworks/CoreHaptics.framework/CoreHaptics", RTLD_NOW) == NULL ||
	    (engine_c = objc_getClass("CHHapticEngine")) == NULL) {
		fprintf(stderr, "hpprobe: no CoreHaptics (%s)\n", dlerror());
		return;
	}
	(void)caps_c;
	caps = ((msg0)objc_msgSend)((id)engine_c, sel_registerName("capabilitiesForHardware"));
	fprintf(stderr, "hpprobe: CHHapticEngine capabilitiesForHardware: %s, supportsHaptics %d, supportsAudio %d\n",
	    caps ? "yes" : "nil", caps ? (int)((signed char (*)(id, SEL))objc_msgSend)(caps, sel_registerName("supportsHaptics")) : -1,
	    caps ? (int)((signed char (*)(id, SEL))objc_msgSend)(caps, sel_registerName("supportsAudio")) : -1);
	engine = ((msg0)objc_msgSend)((id)engine_c, sel_registerName("alloc"));
	engine = ((id (*)(id, SEL, id *))objc_msgSend)(engine, sel_registerName("initAndReturnError:"), &err);
	fprintf(stderr, "hpprobe: CHHapticEngine initAndReturnError: %s (%s)\n", engine ? "made" : "nil", describe(err));
	if (engine == NULL) {
		return;
	}
	err = NULL;
	{
		uint64_t t0 = mach_absolute_time();
		signed char ok = ((signed char (*)(id, SEL, id *))objc_msgSend)(engine, sel_registerName("startAndReturnError:"), &err);
		fprintf(stderr, "hpprobe: CHHapticEngine start at %llu: %d after %.3f s (%s)\n", (unsigned long long)t0, ok,
		    seconds(mach_absolute_time() - t0), describe(err));
	}
	data = mkdata ? (id)mkdata(NULL, ahap, (long)strlen(ahap)) : NULL;
	for (int i = 0; i < 2 && data != NULL; i++) {
		uint64_t t0 = mach_absolute_time();
		signed char ok;

		err = NULL;
		ok = ((signed char (*)(id, SEL, id, id *))objc_msgSend)(engine, sel_registerName("playPatternFromData:error:"), data, &err);
		fprintf(stderr, "hpprobe: CHHapticEngine playPatternFromData at %llu: %d (%s)\n", (unsigned long long)t0, ok, describe(err));
		spin(3);
	}
	{	/* k96: the same pattern from an engine with UIKit's options (Locality FullGamut, UsageCategory UIFeedback) */
		Class str = objc_getClass("NSString"), dict = objc_getClass("NSDictionary");
		id (*mkstr)(id, SEL, const char *) = (id (*)(id, SEL, const char *))objc_msgSend;
		id keys[2], values[2], options, fg;

		keys[0] = mkstr((id)str, sel_registerName("stringWithUTF8String:"), "Locality");
		values[0] = mkstr((id)str, sel_registerName("stringWithUTF8String:"), "FullGamut");
		keys[1] = mkstr((id)str, sel_registerName("stringWithUTF8String:"), "UsageCategory");
		values[1] = mkstr((id)str, sel_registerName("stringWithUTF8String:"), "UIFeedback");
		for (int variant = 0; variant < 2 && data != NULL; variant++) {
			options = ((id (*)(id, SEL, id *, id *, unsigned long))objc_msgSend)((id)dict,
			    sel_registerName("dictionaryWithObjects:forKeys:count:"), values, keys, variant == 0 ? 1 : 2);
			err = NULL;
			fg = ((id (*)(id, SEL, id, id *))objc_msgSend)(((msg0)objc_msgSend)((id)engine_c, sel_registerName("alloc")),
			    sel_registerName("initWithOptions:error:"), options, &err);
			fprintf(stderr, "hpprobe: k96: CHHapticEngine with %s: %s (%s)\n", variant == 0 ? "Locality FullGamut" :
			    "Locality FullGamut + UsageCategory UIFeedback", fg ? "made" : "nil", describe(err));
			if (fg == NULL) {
				continue;
			}
			err = NULL;
			((signed char (*)(id, SEL, id *))objc_msgSend)(fg, sel_registerName("startAndReturnError:"), &err);
			for (int i = 0; i < 2; i++) {
				uint64_t t0 = mach_absolute_time();
				signed char ok;

				err = NULL;
				ok = ((signed char (*)(id, SEL, id, id *))objc_msgSend)(fg, sel_registerName("playPatternFromData:error:"), data, &err);
				fprintf(stderr, "hpprobe: k96: variant %d playPatternFromData at %llu: %d (%s)\n", variant,
				    (unsigned long long)t0, ok, describe(err));
				spin(3);
			}
		}
	}
}

/* k91: UIKit's feedback generators, as SpringBoard's long press would */
static void
uikit_feedback(void)
{
	Class impact = objc_getClass("UIImpactFeedbackGenerator"), sel = objc_getClass("UISelectionFeedbackGenerator");

	if (impact == NULL || sel == NULL) {
		fprintf(stderr, "hpprobe: no UIKit feedback generators\n");
		return;
	}
	for (long style = 0; style < 3; style++) {
		id g = ((msg0)objc_msgSend)((id)impact, sel_registerName("alloc"));
		uint64_t t0;

		g = ((id (*)(id, SEL, long))objc_msgSend)(g, sel_registerName("initWithStyle:"), style);
		((void (*)(id, SEL))objc_msgSend)(g, sel_registerName("prepare"));
		spin(0.5);
		t0 = mach_absolute_time();
		((void (*)(id, SEL))objc_msgSend)(g, sel_registerName("impactOccurred"));
		fprintf(stderr, "hpprobe: UIImpactFeedbackGenerator style %ld impactOccurred at %llu\n", style, (unsigned long long)t0);
		spin(2);
	}
	{
		id g = ((msg0)objc_msgSend)(((msg0)objc_msgSend)((id)sel, sel_registerName("alloc")), sel_registerName("init"));
		uint64_t t0;

		((void (*)(id, SEL))objc_msgSend)(g, sel_registerName("prepare"));
		spin(0.5);
		t0 = mach_absolute_time();
		((void (*)(id, SEL))objc_msgSend)(g, sel_registerName("selectionChanged"));
		fprintf(stderr, "hpprobe: UISelectionFeedbackGenerator selectionChanged at %llu\n", (unsigned long long)t0);
		spin(2);
	}
}

int
main(void)
{
	static const uint32_t sounds[] = { 4095, 1519, 1520, 1521 };
	void *at = dlopen("/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox", RTLD_NOW);
	play_fn play = at ? (play_fn)dlsym(at, "AudioServicesPlaySystemSound") : NULL;
	play_fn alert = at ? (play_fn)dlsym(at, "AudioServicesPlayAlertSound") : NULL;

	setvbuf(stderr, NULL, _IONBF, 0);
	sleep(100);
	{	/* k87: what UIKit and MobileGestalt say of the haptics */
		void *mg = dlopen("/usr/lib/libMobileGestalt.dylib", RTLD_NOW);
		int (*mgbool)(const void *) = mg ? (int (*)(const void *))dlsym(mg, "MGGetBoolAnswer") : NULL;
		void *(*cfstr)(void *, const char *, uint32_t) = (void *(*)(void *, const char *, uint32_t))dlsym(RTLD_DEFAULT,
		    "CFStringCreateWithCString");
		static const char *const keys[] = { "DeviceSupportsHaptics", "DeviceSupportsClosedLoopHaptics",
			"DeviceSupportsHapticsLevel2", "HapticFeedbackSupportLevel", "DeviceSupports1080p" };

		if (mgbool != NULL && cfstr != NULL) {
			for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
				fprintf(stderr, "hpprobe: MGGetBoolAnswer(%s) = %d\n", keys[i], mgbool(cfstr(NULL, keys[i], 0x08000100)));
			}
		} else {
			fprintf(stderr, "hpprobe: no MobileGestalt (%s)\n", dlerror());
		}
		if (dlopen("/System/Library/PrivateFrameworks/UIKitCore.framework/UIKitCore", RTLD_NOW) != NULL) {
			Class dev = objc_getClass("UIDevice");
			id device = dev ? ((id (*)(Class, SEL))objc_msgSend)(dev, sel_registerName("currentDevice")) : NULL;
			SEL level = sel_registerName("_feedbackSupportLevel");

			if (device != NULL && class_respondsToSelector(object_getClass(device), level)) {
				fprintf(stderr, "hpprobe: UIDevice _feedbackSupportLevel = %ld\n",
				    ((long (*)(id, SEL))objc_msgSend)(device, level));
			} else {
				fprintf(stderr, "hpprobe: no UIDevice _feedbackSupportLevel\n");
			}
		} else {
			fprintf(stderr, "hpprobe: no UIKitCore (%s)\n", dlerror());
		}
	}
	if (play == NULL || alert == NULL) {
		fprintf(stderr, "hpprobe: no AudioToolbox (%s)\n", dlerror());
		return 1;
	}
	for (int round = 0; round < 1; round++) {
		for (unsigned i = 0; i < sizeof(sounds) / sizeof(sounds[0]); i++) {
			uint64_t t0 = mach_absolute_time();

			play(sounds[i]);
			fprintf(stderr, "hpprobe: round %d: AudioServicesPlaySystemSound(%u) at %llu, returned after %.3f s\n", round,
			    sounds[i], (unsigned long long)t0, seconds(mach_absolute_time() - t0));
			sleep(2);
		}
		{
			uint64_t t0 = mach_absolute_time();

			alert(4095);
			fprintf(stderr, "hpprobe: round %d: AudioServicesPlayAlertSound(4095) at %llu, returned after %.3f s\n", round,
			    (unsigned long long)t0, seconds(mach_absolute_time() - t0));
		}
		sleep(12);
	}
	corehaptics();
	uikit_feedback();
	fprintf(stderr, "hpprobe: done\n");
	return 0;
}
