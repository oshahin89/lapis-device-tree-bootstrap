/*
 * libhakios-btlog: bluetoothd's own log lines (os_log) about its start-up, errors and restarts, to the console (k109, B5).
 * Inserted into bluetoothd by /hakios/etc/inject.conf; since k118 into lockdownd too, every line of its (About > Name
 * hangs Settings in k117: what lockdownd says when asked to set the name); since k119 into wifid, its lines about
 * joining (a saved network is not joined after a restart; all of them since k120) with numbers only: no string argument is said there, so no
 * network's name.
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

static bool in_bluetoothd, in_lockdownd, in_wifid;
static unsigned said;
#define SAY_MOST 600

__attribute__((constructor)) static void
btlog_start(void)
{
	const char *name = getprogname();

	in_bluetoothd = name != NULL && strcmp(name, "bluetoothd") == 0;
	in_lockdownd = name != NULL && strcmp(name, "lockdownd") == 0;
	in_wifid = name != NULL && strcmp(name, "wifid") == 0;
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
	char line[512], text[300] = "";
	const uint8_t *at = buf + 2, *end = buf + size;
	unsigned arg = 0, count = buf[1];
	int fd;

	if (said >= SAY_MOST || (in_wifid ? !wanted_wifid(format) : !in_lockdownd && !wanted(format))) {
		return;
	}
	for (const char *f = format; *f != 0 && arg < count && at + 2 <= end; f++) {
		char conversion;
		uint8_t length;
		bool hidden = false;    /* %{private}...: not said (names, addresses) */

		if (*f != '%') {
			continue;
		}
		f++;
		if (*f == '%') {
			continue;
		}
		if (*f == '{') {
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
		if (hidden || (in_wifid && strchr("sS@P", conversion) != NULL)) {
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
	snprintf(line, sizeof(line), "%s %s: %.300s |%s\n", in_lockdownd ? "ldlog" : in_wifid ? "wflog" : "btlog", how, format, text);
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
	if ((in_bluetoothd || in_lockdownd || in_wifid) && format != NULL && buf != NULL && size >= 2) {                                    \
		watched(how, format, buf, size);                                                               \
	}                                                                                                      \
	name(dso, log, type, format, buf, size);                                                               \
}
WATCHED(_os_log_impl, "log")
WATCHED(_os_log_error_impl, "error")
WATCHED(_os_log_fault_impl, "fault")

__attribute__((used)) static const struct {
	const void *replacement;
	const void *replacee;
} btlog_interpose[] __attribute__((section("__DATA,__interpose"))) = {
	{ (const void *)_os_log_impl_watched, (const void *)_os_log_impl },
	{ (const void *)_os_log_error_impl_watched, (const void *)_os_log_error_impl },
	{ (const void *)_os_log_fault_impl_watched, (const void *)_os_log_fault_impl },
};
