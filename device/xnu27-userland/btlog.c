/*
 * libhakios-btlog: bluetoothd's own log lines (os_log) about its start-up, errors and restarts, to the console (k109, B5).
 * Inserted into bluetoothd by /hakios/etc/inject.conf; since k118 into lockdownd too, every line of its (About > Name
 * hangs Settings in k117: what lockdownd says when asked to set the name); since k119 into wifid, its lines about
 * joining (a saved network is not joined after a restart; all of them since k120) with numbers only: no string argument is said there, so no
 * network's name. Since k132 into SpringBoard and cameracaptured too, their flashlight lines only; since k133 ControlCenterControlsExtension,
 * linkd and chronod, lines about intents and controls, with the objects' descriptions (Control Center's
 * button did nothing in k130 and cameracaptured's flashlight server was never asked for a light).
 *
 * k107/k108: bluetoothd sends 38 commands, all answered with status 0, then the vendor commands bt_host answers
 * itself (0xfdfd, 0xfff2, 0xfdda, 0xfce2 x2), waits ~15 s and restarts ("FirmwareErrorCount"). Its log says why; its
 * console says nothing. As hakios-mt6768/xnu-kernel-mtk-helio's inject.c (os_log_watched) did on the X6826B, the
 * _os_log_*_impl calls are interposed and those whose format looks relevant are said with their numbers and strings.
 *
 * Never an address or a name: %P (BD_ADDR and other byte buffers), %@ and %{private}/%{bluetooth:...} arguments are
 * skipped (but %{bluetooth:OI_STATUS}, a status number, k116),
 * scans' lines are not wanted, and the kernel's log turns
 * anything shaped like hh:hh:hh:hh:hh:hh into x's as well.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern void _os_log_impl(void *dso, void *log, int type, const char *format, uint8_t *buf, uint32_t size);
extern void _os_log_error_impl(void *dso, void *log, int type, const char *format, uint8_t *buf, uint32_t size);
extern void _os_log_fault_impl(void *dso, void *log, int type, const char *format, uint8_t *buf, uint32_t size);

static bool in_bluetoothd, in_lockdownd, in_wifid, in_torch, in_orient, in_locationd;
static unsigned said;
#define SAY_MOST 600

__attribute__((constructor)) static void
btlog_start(void)
{
	const char *name = getprogname();

	in_bluetoothd = name != NULL && strcmp(name, "bluetoothd") == 0;
	in_lockdownd = name != NULL && strcmp(name, "lockdownd") == 0;
	in_wifid = name != NULL && strcmp(name, "wifid") == 0;
	/* k146: the orientation from backboardd's HID service on: locationd's notifier, backboardd's auto-rotate */
	in_locationd = name != NULL && strcmp(name, "locationd") == 0;
	in_orient = in_locationd || (name != NULL && strcmp(name, "backboardd") == 0);
	in_torch = name != NULL && (strcmp(name, "SpringBoard") == 0 || strcmp(name, "cameracaptured") == 0 ||
	    strcmp(name, "ControlCenterControlsExtension") == 0 || strcmp(name, "linkd") == 0 || strcmp(name, "chronod") == 0);
}

/* k133: the flashlight's control (SetFlashlightIntent, run for Control Center through chronod and linkd) */
static bool
wanted_torch(const char *f)
{
	static const char *const words[] = { "lashlight", "orch", "FigFlash", "ntent", "erform", "ontrol", "rientation", "otation" };

	for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
		if (strstr(f, words[i]) != NULL) {
			return true;
		}
	}
	return false;
}

/* k146: orientation lines only; numbers and plain strings, no objects (locationd's may hold places) */
static bool
wanted_orient(const char *f)
{
	static const char *const words[] = { "rientation", "otation", "otate", "DeviceMotion", "ccelerometer", "No gyro", "stale" };

	if (strstr(f, "deltaWeightThreshold") != NULL || strstr(f, "FaceUp/Down") != NULL) {
		return false;  /* (each sample's) */
	}
	for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
		if (strstr(f, words[i]) != NULL) {
			return true;
		}
	}
	return false;
}

/* an object argument's description (k133, the flashlight's processes only: intents' names and errors) */
static void
describe(char *out, size_t size, const void *object)
{
	CFStringRef text;
	char buffer[160];

	if (object == NULL || (uintptr_t)object < 0x100000000UL) {
		snprintf(out, size, " (null)");
		return;
	}
	text = CFCopyDescription((CFTypeRef)object);
	if (text != NULL && CFStringGetCString(text, buffer, sizeof(buffer), kCFStringEncodingUTF8)) {
		snprintf(out, size, " <%s>", buffer);
	} else {
		snprintf(out, size, " <?>");
	}
	if (text != NULL) {
		CFRelease(text);
	}
}

static bool
wanted_wifid(const char *f)
{
	/* k120: every line but these (k119's words found 7 lines, none before the user's own join): numbers only */
	static const char *const noise[] = {
		"Power Debug", "WiFiUsage", "TBDataSource", "TBCoreData", "Settlement", "LQM", "Lexicon", "telemetry",
	};

	for (unsigned i = 0; i < sizeof(noise) / sizeof(noise[0]); i++) {
		if (strstr(f, noise[i]) != NULL) {
			return false;
		}
	}
	return true;
}

static bool
wanted(const char *f)
{
	static const char *const words[] = {
		"rror", "ail", "VSC", "stall", "Stall", "estart", "imeout", "imed out", "Sending", "ompleted", "ower", "tate",
		"ransport", "tack", "hipset", "irmware", "SubOpcode", "sub-opcode", "nexpected", "nknown", "eset", "Fatal",
		"ssert", "HCI", "eady", "nitiali", "nvalid", "not supported",
	};
	/* k109: these repeated thousands of times and pushed the rest out */
	static const char *const noise[] = {
		"TCC", "session attached", "needsR", "Returning bluetooth power state", "PowerAssertionHistory", "signing ID",
		"fNeedsRestrictedState", "Power state changed. PowerSta", "Restricted mode", "Sending the reply now",
	};

	for (unsigned i = 0; i < sizeof(noise) / sizeof(noise[0]); i++) {
		if (strstr(f, noise[i]) != NULL) {
			return false;
		}
	}

	for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
		if (strstr(f, words[i]) != NULL) {
			return true;
		}
	}
	return false;
}

static void
watched(const char *how, const char *format, const uint8_t *buf, uint32_t size)
{
	char line[700], text[500] = "";
	const uint8_t *at = buf + 2, *end = buf + size;
	unsigned arg = 0, count = buf[1];
	int fd;

	if (in_orient && (said >= 400u || !wanted_orient(format))) {
		return;
	}
	if (!in_orient && (said >= (in_torch ? 300u : SAY_MOST) || (in_torch ? !wanted_torch(format) : in_wifid ? !wanted_wifid(format) : !in_lockdownd && !wanted(format)))) {
		return;
	}
	for (const char *f = format; *f != 0 && arg < count && at + 2 <= end; f++) {
		char conversion;
		uint8_t length;
		bool hidden = false;    /* %{private}...: not said (names, addresses) */
		bool pub = false;       /* %{public}...: k147, the only objects said for locationd and backboardd */

		if (*f != '%') {
			continue;
		}
		f++;
		if (*f == '%') {
			continue;
		}
		if (*f == '{') {
			pub = strncmp(f, "{public", 7) == 0;
			hidden = strncmp(f, "{private", 8) == 0 || strncmp(f, "{sensitive", 10) == 0 || strstr(f, "ADDR") == f + 1 ||
			    (strncmp(f, "{bluetooth:", 11) == 0 && strncmp(f, "{bluetooth:OI_STATUS}", 21) != 0);
			while (*f != 0 && *f != '}') {
				f++;
			}
			if (*f == '}') {
				f++;
			}
		}
		while (*f != 0 && strchr("diouxXcsSpf@P", *f) == NULL) {
			f++;
		}
		conversion = *f;
		if (conversion == 0) {
			break;
		}
		length = at[1];
		if (at + 2 + length > end) {
			break;
		}
		if (in_torch && (at[0] & 1) != 0) {
			hidden = true;  /* (the argument's own private flag: Swift's Logger marks it there, not in the format) */
		}
		if (in_orient && !pub && strchr("sS@P", conversion) != NULL) {
			snprintf(text + strlen(text), sizeof(text) - strlen(text), " (private)");
		} else if ((in_torch || in_orient) && !hidden && conversion == '@' && length == 8) {
			const void *object;

			memcpy(&object, at + 2, 8);
			describe(text + strlen(text), sizeof(text) - strlen(text), object);
		} else if (in_torch && !hidden && conversion == 's' && length == 8) {
			const char *string;

			memcpy(&string, at + 2, 8);
			if (string != NULL && (uintptr_t)string > 0x100000000UL) {
				snprintf(text + strlen(text), sizeof(text) - strlen(text), " \"%.100s\"", string);
			}
		} else if (hidden || ((in_wifid || in_torch) && strchr("sS@P", conversion) != NULL)) {
			snprintf(text + strlen(text), sizeof(text) - strlen(text), " (private)");
		} else if (conversion == 's' && length == 8) {
			const char *string;

			memcpy(&string, at + 2, 8);
			if (string != NULL && (uintptr_t)string > 0x100000000UL) {
				snprintf(text + strlen(text), sizeof(text) - strlen(text), " \"%.120s\"", string);
			}
		} else if (strchr("diouxXc", conversion) != NULL && (length == 1 || length == 2 || length == 4 || length == 8)) {
			long long number = 0;

			memcpy(&number, at + 2, length);
			snprintf(text + strlen(text), sizeof(text) - strlen(text), " %lld", number);
		} else {
			snprintf(text + strlen(text), sizeof(text) - strlen(text), " -");
		}
		at += 2 + length;
		arg++;
	}
	said++;
	snprintf(line, sizeof(line), "%s%s %s: %.200s |%s\n", in_orient ? (in_locationd ? "L " : "B ") : "", in_orient ? "orlog" : in_lockdownd ? "ldlog" : in_wifid ? "wflog" : in_torch ? "fllog" : "btlog", how, format, text);
	for (char *c = line; *c != 0 && c[1] != 0; c++) {
		if (*c == '\n') {
			*c = ' ';
		}
	}
	fd = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (fd >= 0) {
		(void)write(fd, line, strlen(line));
		close(fd);
	}
}

#define WATCHED(name, how)                                                                                     \
static void                                                                                                    \
name##_watched(void *dso, void *log, int type, const char *format, uint8_t *buf, uint32_t size)               \
{                                                                                                              \
	if ((in_bluetoothd || in_lockdownd || in_wifid || in_torch || in_orient) && format != NULL && buf != NULL && size >= 2) {                                    \
		watched(how, format, buf, size);                                                               \
	}                                                                                                      \
	name(dso, log, type, format, buf, size);                                                               \
}
WATCHED(_os_log_impl, "log")
WATCHED(_os_log_error_impl, "error")
WATCHED(_os_log_fault_impl, "fault")

/* k147: locationd's orientation lines are debug and info: let them be made there (each still filtered above) */
extern bool os_log_type_enabled(void *log, uint8_t type);
static bool
os_log_type_enabled_watched(void *log, uint8_t type)
{
	return in_locationd ? true : os_log_type_enabled(log, type);
}

__attribute__((used)) static const struct {
	const void *replacement;
	const void *replacee;
} btlog_interpose[] __attribute__((section("__DATA,__interpose"))) = {
	{ (const void *)_os_log_impl_watched, (const void *)_os_log_impl },
	{ (const void *)os_log_type_enabled_watched, (const void *)os_log_type_enabled },
	{ (const void *)_os_log_error_impl_watched, (const void *)_os_log_error_impl },
	{ (const void *)_os_log_fault_impl_watched, (const void *)_os_log_fault_impl },
};
