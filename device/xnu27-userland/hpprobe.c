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
 * AudioToolbox is opened with dlopen, so only libSystem is linked.
 */
#include <dlfcn.h>
#include <mach/mach_time.h>
#include <stdint.h>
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

int
main(void)
{
	static const uint32_t sounds[] = { 4095, 1519, 1520, 1521 };
	void *at = dlopen("/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox", RTLD_NOW);
	play_fn play = at ? (play_fn)dlsym(at, "AudioServicesPlaySystemSound") : NULL;
	play_fn alert = at ? (play_fn)dlsym(at, "AudioServicesPlayAlertSound") : NULL;

	setvbuf(stderr, NULL, _IONBF, 0);
	if (play == NULL || alert == NULL) {
		fprintf(stderr, "hpprobe: no AudioToolbox (%s)\n", dlerror());
		return 1;
	}
	sleep(100);
	for (int round = 0; round < 5; round++) {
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
	fprintf(stderr, "hpprobe: done\n");
	return 0;
}
