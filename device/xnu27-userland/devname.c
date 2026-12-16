/*
 * devname: give the device a name when it has none (k114). Run in the background from /hakios/etc/rc.jobs.
 *
 * k113: Settings' Bluetooth pane said "Now discoverable as null": BluetoothSettings asks SCDynamicStoreCopyComputerName
 * and the system configuration's preferences (/private/var/preferences/SystemConfiguration/preferences.plist) had no
 * System/System/ComputerName -- a restored iPhone has it from its set-up. Written the way the system writes it, and only
 * after configd has made its own configuration (CurrentSet): preferences with nothing but a name would be taken for a
 * configuration and the Wi-Fi's network service would not be made. Same as xnu-kernel-mtk-helio's net_test device_name.
 * Boot-arg devname=NAME names it otherwise (no spaces); default "iPhone". The name is kept by prefsync with the rest.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

typedef const struct __SCPreferences *SCPreferencesRef;
typedef const struct __SCDynamicStore *SCDynamicStoreRef;
extern SCPreferencesRef SCPreferencesCreate(CFAllocatorRef allocator, CFStringRef name, CFStringRef prefsID);
extern CFPropertyListRef SCPreferencesGetValue(SCPreferencesRef prefs, CFStringRef key);
extern Boolean SCPreferencesLock(SCPreferencesRef prefs, Boolean wait);
extern Boolean SCPreferencesUnlock(SCPreferencesRef prefs);
extern Boolean SCPreferencesCommitChanges(SCPreferencesRef prefs);
extern Boolean SCPreferencesApplyChanges(SCPreferencesRef prefs);
extern Boolean SCPreferencesSetComputerName(SCPreferencesRef prefs, CFStringRef name, CFStringEncoding encoding);
extern CFStringRef SCDynamicStoreCopyComputerName(SCDynamicStoreRef store, CFStringEncoding *encoding);
extern int SCError(void);
extern const char *SCErrorString(int status);

static double
seconds(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + t.tv_nsec / 1e9;
}

static void
say_name(const char *what, CFStringRef name, double took)
{
	char text[128] = "?";

	CFStringGetCString(name, text, sizeof(text), kCFStringEncodingUTF8);
	printf("devname: %s \"%s\" (%.1f s)\n", what, text, took);
}

int
main(void)
{
	char arguments[1024] = "", chosen[64] = "iPhone";
	size_t size = sizeof(arguments) - 1;
	double start = seconds();
	SCPreferencesRef preferences = NULL;

	if (sysctlbyname("kern.bootargs", arguments, &size, NULL, 0) == 0) {
		for (const char *word = strtok(arguments, " "); word != NULL; word = strtok(NULL, " ")) {
			if (strncmp(word, "devname=", 8) == 0 && word[8] != 0) {
				snprintf(chosen, sizeof(chosen), "%s", word + 8);
			}
		}
	}
	for (;;) {
		CFStringRef has = SCDynamicStoreCopyComputerName(NULL, NULL);

		if (has != NULL) {
			say_name("the device is already named", has, seconds() - start);
			CFRelease(has);
			return 0;
		}
		if (preferences != NULL) {
			CFRelease(preferences);
		}
		preferences = SCPreferencesCreate(NULL, CFSTR("devname"), NULL);
		if (preferences != NULL && SCPreferencesGetValue(preferences, CFSTR("CurrentSet")) != NULL) {
			break;
		}
		if (seconds() - start > 180) {
			printf("devname: configd has made no configuration in 180 s: the name is left unset\n");
			return 1;
		}
		sleep(1);
	}
	CFStringRef name = CFStringCreateWithCString(NULL, chosen, kCFStringEncodingUTF8);
	bool locked = SCPreferencesLock(preferences, true);
	bool done = name != NULL && SCPreferencesSetComputerName(preferences, name, kCFStringEncodingUTF8) &&
	    SCPreferencesCommitChanges(preferences) && SCPreferencesApplyChanges(preferences);
	int error = done ? 0 : SCError();

	if (locked) {
		SCPreferencesUnlock(preferences);
	}
	if (!done) {
		printf("devname: \"%s\" not set: %s\n", chosen, SCErrorString(error));
		return 1;
	}
	for (int i = 0; i < 20; i++) {
		CFStringRef has = SCDynamicStoreCopyComputerName(NULL, NULL);

		if (has != NULL) {
			say_name("the device is named", has, seconds() - start);
			CFRelease(has);
			return 0;
		}
		usleep(250000);
	}
	printf("devname: \"%s\" written, configd does not say it yet\n", chosen);
	return 0;
}
