/*
 * libhakios-bluetool: the job com.apple.BlueTool for the Lapis (MT6878), served from inside Apple's own BlueTool
 * (inserted by /hakios/etc/inject.conf; k106, Bluetooth step B5).
 *
 * Apple's BlueTool brings a Broadcom chip up (boot script, firmware patch, UART speed) before bluetoothd opens the
 * transport. Here the kernel has already powered the MT6878's BGFSYS on, run the WMT power-on and handed the controller to
 * Darwin (lapis_bt.c, lapisbt=2: service "bluetooth", the Skywalk pipe, com.apple.uart.sk.bluetooth). So the service only
 * answers bluetoothd's requests ({"script": "boot" | "init" | ..., "btaddress", ...}) as done: "result" 0, and the chip's
 * "manufacturer" and "firmware" (bluetoothd prints "%lld/%s" of them). Same answer as hakios-mt6768's inject.c bluetool_serves.
 *
 * k104/k105 ran this as a program of its own instead of /usr/sbin/BlueTool (exec_swap): the phone panicked at that exec,
 * before the program's first line. So, as on the X6826B, it is a library in the real process: its constructor serves and
 * never returns (BlueTool's own main never runs).
 *
 * The log (console) gets each request's keys and its "script" only: never "btaddress" or any other value.
 */
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef void *xpc_object_t;
typedef xpc_object_t xpc_connection_t;
typedef bool (^xpc_dictionary_applier_t)(const char *key, xpc_object_t value);
extern const struct _xpc_type_s _xpc_type_connection, _xpc_type_dictionary, _xpc_type_error;
extern xpc_connection_t xpc_connection_create_mach_service(const char *name, dispatch_queue_t targetq, uint64_t flags);
extern void xpc_connection_set_event_handler(xpc_connection_t connection, void (^handler)(xpc_object_t object));
extern void xpc_connection_resume(xpc_connection_t connection);
extern void xpc_connection_send_message(xpc_connection_t connection, xpc_object_t message);
extern const struct _xpc_type_s *xpc_get_type(xpc_object_t object);
extern xpc_object_t xpc_dictionary_create_reply(xpc_object_t original);
extern void xpc_dictionary_set_int64(xpc_object_t xdict, const char *key, int64_t value);
extern void xpc_dictionary_set_string(xpc_object_t xdict, const char *key, const char *string);
extern const char *xpc_dictionary_get_string(xpc_object_t xdict, const char *key);
extern bool xpc_dictionary_apply(xpc_object_t xdict, xpc_dictionary_applier_t applier);
extern pid_t xpc_connection_get_pid(xpc_connection_t connection);
extern void xpc_release(xpc_object_t object);
#define XPC_CONNECTION_MACH_SERVICE_LISTENER (1 << 0)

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

__attribute__((constructor)) static void
bluetool_serves(void)
{
	const char *name = getprogname();

	static unsigned asked;
	static char keybuf[160];
	xpc_connection_t listener;

	if (name == NULL || strcmp(name, "BlueTool") != 0) {
		return;
	}
	listener = xpc_connection_create_mach_service("com.apple.BlueTool", NULL, XPC_CONNECTION_MACH_SERVICE_LISTENER);
	if (listener == NULL) {
		say("lapis bluetool: com.apple.BlueTool could not be listened on: Apple's BlueTool goes on\n");
		return;
	}
	say("lapis bluetool: com.apple.BlueTool is ours (the kernel has the MT6878 controller on)\n");
	xpc_connection_set_event_handler(listener, ^(xpc_object_t peer) {
		if (xpc_get_type(peer) != &_xpc_type_connection) {
			return;
		}
		xpc_connection_set_event_handler(peer, ^(xpc_object_t message) {
			if (xpc_get_type(message) != &_xpc_type_dictionary) {
				return;
			}
			const char *script = xpc_dictionary_get_string(message, "script");
			__block char *keys = keybuf;
			__block size_t used = 0;

			keys[0] = 0;
			xpc_dictionary_apply(message, ^bool (const char *key, xpc_object_t value) {
				(void)value;
				int n = snprintf(keys + used, sizeof(keybuf) - used, "%s%s", used != 0 ? "," : "", key);
				if (n > 0 && used + (size_t)n < sizeof(keybuf)) {
					used += (size_t)n;
				}
				return true;
			});
			if (asked++ < 40) {
				say("lapis bluetool: asked by pid %d: script \"%s\", keys %s: answered result 0\n",
				    xpc_connection_get_pid(peer), script != NULL ? script : "(none)", keys);
			}
			xpc_object_t reply = xpc_dictionary_create_reply(message);

			if (reply != NULL) {
				xpc_dictionary_set_int64(reply, "result", 0);
				xpc_dictionary_set_int64(reply, "manufacturer", 15);    /* as the X6826B answered (proven there) */
				xpc_dictionary_set_string(reply, "firmware", "MT6631");
				xpc_dictionary_set_string(reply, "output", "");
				xpc_connection_send_message(peer, reply);
				xpc_release(reply);
			}
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);
	dispatch_main();
}
