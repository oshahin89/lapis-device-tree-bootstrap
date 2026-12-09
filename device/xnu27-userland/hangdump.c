/*
 * libhakios-hangdump: when an app's main thread stops answering, its call stack to the console (k118).
 * Inserted into Preferences by /hakios/etc/inject.conf.
 *
 * k117: About > Name: the new name typed, Done pressed, and Settings hangs until FrontBoard's watchdog kills it
 * (0x8badf00d). lockdownd runs. Which call it waits in is not in any log: a thread here asks the main queue for a
 * reply every second; when none comes for 3 s, the main thread is suspended, its frames walked (frame pointers) and
 * each return address said with dladdr's image and nearest symbol. Again every 5 s while it stays stuck, 4 times
 * a hang at most, 12 dumps a process at most. Nothing but code addresses and names is said.
 *
 * k118: Settings waits in lockdown_set_value's recvfrom: lockdownd never answers. Its log stops at start-up
 * ("dirtied by changing -UseRaptorCerts") and its CPU time stands still. So in lockdownd every thread's stack is
 * said 30 s and 90 s after it starts (k119).
 *
 * k211: SpringBoard too. From k207 on (GPU on), a few seconds after the unlock the screen stands still and touches do
 * nothing, while backboardd goes on drawing and the touches reach it: SpringBoard's main thread, watched from 20 s
 * after its start (its own start-up keeps it busy longer than 3 s), and every thread's stack at 60 s and 90 s.
 */
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static mach_port_t main_thread;
static _Atomic unsigned long answered;
static unsigned dumps;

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

static void
say_frame(unsigned i, uintptr_t pc)
{
	Dl_info info;
	const char *image = "?", *slash;

	pc &= 0x0000007fffffffffUL;
	if (dladdr((void *)pc, &info) != 0 && info.dli_fname != NULL) {
		image = (slash = strrchr(info.dli_fname, '/')) != NULL ? slash + 1 : info.dli_fname;
		say("hangdump: %s[%d] #%u %s+0x%lx %s+0x%lx\n", getprogname(), getpid(), i, image,
		    (unsigned long)(pc - (uintptr_t)info.dli_fbase), info.dli_sname != NULL ? info.dli_sname : "?",
		    info.dli_saddr != NULL ? (unsigned long)(pc - (uintptr_t)info.dli_saddr) : 0UL);
	} else {
		say("hangdump: %s[%d] #%u 0x%lx\n", getprogname(), getpid(), i, (unsigned long)pc);
	}
}

/* THREAD's return addresses into PCS (48 at most), it suspended meanwhile: how many */
static unsigned
walk(mach_port_t thread, uintptr_t *pcs)
{
	arm_thread_state64_t state;
	mach_msg_type_number_t count = ARM_THREAD_STATE64_COUNT;
	unsigned n = 0;

	if (thread_suspend(thread) != KERN_SUCCESS) {
		return 0;
	}
	if (thread_get_state(thread, ARM_THREAD_STATE64, (thread_state_t)&state, &count) == KERN_SUCCESS) {
		uintptr_t fp = (uintptr_t)state.__fp, sp = (uintptr_t)state.__sp;

		pcs[n++] = (uintptr_t)state.__pc;
		pcs[n++] = (uintptr_t)state.__lr;
		/* frames: [fp] = the caller's fp, [fp + 8] = the return address; stay on the stack, going up */
		while (n < 48 && fp != 0 && (fp & 7) == 0 && fp >= sp && fp - sp < (8u << 20)) {
			uintptr_t next = ((uintptr_t *)fp)[0], ret = ((uintptr_t *)fp)[1];

			if (ret == 0) {
				break;
			}
			pcs[n++] = ret;
			if (next <= fp) {
				break;
			}
			fp = next;
		}
	}
	thread_resume(thread);
	return n;
}

static void
dump_main(unsigned waited)
{
	uintptr_t pcs[48];
	unsigned n = walk(main_thread, pcs);

	say("hangdump: %s[%d]: the main thread has not answered for %u s; its stack (%u frames):\n", getprogname(),
	    getpid(), waited, n);
	for (unsigned i = 0; i < n; i++) {
		say_frame(i, pcs[i]);
	}
}

static void *
watch(void *unused)
{
	(void)unused;
	if (strcmp(getprogname(), "SpringBoard") == 0) {
		sleep(20);
	}
	for (;;) {
		unsigned long before = atomic_load(&answered);
		unsigned waited = 0, dumped = 0;

		dispatch_async(dispatch_get_main_queue(), ^{
			atomic_fetch_add(&answered, 1);
		});
		for (;;) {
			sleep(1);
			if (atomic_load(&answered) != before) {
				break;
			}
			waited++;
			if (dumps < 12 && dumped < 4 && (waited == 3 || (waited > 3 && (waited - 3) % 5 == 0))) {
				dump_main(waited);
				dumps++;
				dumped++;
			}
		}
		sleep(1);
	}
	return NULL;
}

/* a daemon: every thread's stack (but this one's) at 30 s and at 90 s */
static void *
dump_all(void *unused)
{
	static const unsigned at_lockdownd[] = { 30, 90 }, at_springboard[] = { 60, 90 };
	const unsigned *at = strcmp(getprogname(), "SpringBoard") == 0 ? at_springboard : at_lockdownd;
	unsigned slept = 0;

	(void)unused;
	for (unsigned k = 0; k < 2; k++) {
		thread_act_array_t threads;
		mach_msg_type_number_t count = 0;
		mach_port_t self = mach_thread_self();

		sleep(at[k] - slept);
		slept = at[k];
		if (task_threads(mach_task_self(), &threads, &count) != KERN_SUCCESS) {
			continue;
		}
		say("hangdump: %s[%d] %u s on: %u threads\n", getprogname(), getpid(), at[k], count);
		for (mach_msg_type_number_t t = 0; t < count; t++) {
			uintptr_t pcs[48];
			unsigned n = threads[t] == self ? 0 : walk(threads[t], pcs);

			if (n != 0) {
				say("hangdump: %s[%d] thread %u (%u frames):\n", getprogname(), getpid(), t, n);
			}
			for (unsigned i = 0; i < n && i < 24; i++) {
				say_frame(i, pcs[i]);
			}
			mach_port_deallocate(mach_task_self(), threads[t]);
		}
		mach_port_deallocate(mach_task_self(), self);
		vm_deallocate(mach_task_self(), (vm_address_t)threads, count * sizeof(threads[0]));
	}
	return NULL;
}

__attribute__((constructor)) static void
hangdump_start(void)
{
	pthread_t thread;
	const char *name = getprogname();

	if (name != NULL && strcmp(name, "lockdownd") == 0) {
		if (pthread_create(&thread, NULL, dump_all, NULL) == 0) {
			pthread_detach(thread);
			say("hangdump: %s[%d]: every thread's stack at 30 s and 90 s\n", name, getpid());
		}
		return;
	}
	if (name == NULL || (strcmp(name, "Preferences") != 0 && strcmp(name, "SpringBoard") != 0)) {
		return;
	}
	if (strcmp(name, "SpringBoard") == 0 && pthread_create(&thread, NULL, dump_all, NULL) == 0) {
		pthread_detach(thread);
	}
	main_thread = mach_thread_self();
	if (pthread_create(&thread, NULL, watch, NULL) == 0) {
		pthread_detach(thread);
		say("hangdump: watching %s[%d]'s main thread\n", name, getpid());
	}
}
