/*
 * libhakios-fairplay: fairplayd's MIG services answered "failed" at once, from inside fairplayd (k120).
 * Inserted into fairplayd.H2 by /hakios/etc/inject.conf.
 *
 * k119: About > Name hangs Settings in lockdown_set_value: lockdownd never answers, because lockdownd itself is still
 * in its start-up, its main thread in mach_msg on a MIG request (id 1203) to fairplayd -- FairPlay's obfuscated code
 * around it. fairplayd exits as soon as it starts here (it wants the IOKit user client
 * com_apple_driver_FairPlayIOKitUserClient, which this kernel has not got: hakios's mkjobs.py), launchd keeps its ports
 * and does not start it again for ten minutes (FAIRPLAYD_THROTTLE), so the request waits in the port, for ever.
 *
 * Here fairplayd checks in com.apple.fairplayd and com.apple.fairplayd.versioned itself, before its own code runs,
 * and answers every request on them with a MIG error reply (RetCode KERN_FAILURE): the client's routine returns that
 * error at once instead of waiting. Its own main never runs (as libhakios-bluetool in BlueTool). The xpc service and
 * the host special port are left to launchd. The log gets each request's id, the first 40 times.
 */
#include <fcntl.h>
#include <mach/mach.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern mach_port_t bootstrap_port;
extern kern_return_t bootstrap_check_in(mach_port_t bp, const char *service_name, mach_port_t *sp);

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
fairplay_answers(void)
{
	static const char *const names[] = { "com.apple.fairplayd", "com.apple.fairplayd.versioned" };
	const char *name = getprogname();
	mach_port_t set = MACH_PORT_NULL;
	unsigned have = 0, answered = 0;

	if (name == NULL || strncmp(name, "fairplayd", 9) != 0) {
		return;
	}
	if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &set) != KERN_SUCCESS) {
		return;
	}
	for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		mach_port_t port = MACH_PORT_NULL;
		kern_return_t kr = bootstrap_check_in(bootstrap_port, names[i], &port);

		if (kr == KERN_SUCCESS && mach_port_insert_member(mach_task_self(), port, set) == KERN_SUCCESS) {
			have++;
		} else {
			say("lapis fairplay: %s not checked in: %d\n", names[i], kr);
		}
	}
	if (have == 0) {
		say("lapis fairplay: no service checked in: fairplayd's own code goes on\n");
		return;
	}
	say("lapis fairplay: %s[%d] answers fairplayd's %u MIG services \"failed\" (no FairPlay driver here)\n", name,
	    getpid(), have);
	for (;;) {
		union {
			mach_msg_header_t head;
			uint8_t bytes[64 << 10];
		} *in = malloc(sizeof(*in));
		mig_reply_error_t reply;
		kern_return_t kr;

		if (in == NULL) {
			sleep(1);
			continue;
		}
		kr = mach_msg(&in->head, MACH_RCV_MSG | MACH_RCV_LARGE, 0, sizeof(*in), set, MACH_MSG_TIMEOUT_NONE,
		    MACH_PORT_NULL);
		if (kr != KERN_SUCCESS) {
			free(in);
			if (kr == MACH_RCV_TOO_LARGE) {
				/* (the message stays queued; a 64 KiB request is not one of these) */
				say("lapis fairplay: a request over 64 KiB: left\n");
				sleep(1);
			}
			continue;
		}
		if (answered++ < 40) {
			say("lapis fairplay: request %d answered \"failed\"\n", in->head.msgh_id);
		}
		if (MACH_MSGH_BITS_REMOTE(in->head.msgh_bits) != 0 && in->head.msgh_remote_port != MACH_PORT_NULL) {
			memset(&reply, 0, sizeof(reply));
			reply.Head.msgh_bits = MACH_MSGH_BITS(MACH_MSGH_BITS_REMOTE(in->head.msgh_bits), 0);
			reply.Head.msgh_size = sizeof(reply);
			reply.Head.msgh_remote_port = in->head.msgh_remote_port;
			reply.Head.msgh_local_port = MACH_PORT_NULL;
			reply.Head.msgh_id = in->head.msgh_id + 100;
			reply.NDR = NDR_record;
			reply.RetCode = KERN_FAILURE;
			kr = mach_msg(&reply.Head, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(reply), 0, MACH_PORT_NULL, 1000,
			    MACH_PORT_NULL);
			if (kr == KERN_SUCCESS) {
				in->head.msgh_remote_port = MACH_PORT_NULL;     /* (the send-once right went with the reply) */
			}
		}
		mach_msg_destroy(&in->head);
		free(in);
	}
}
