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
#include <dlfcn.h>
#include <signal.h>
#include <sys/ucontext.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>

extern void _os_log_impl(void *dso, void *log, int type, const char *format, uint8_t *buf, uint32_t size);
extern void _os_log_error_impl(void *dso, void *log, int type, const char *format, uint8_t *buf, uint32_t size);
extern void _os_log_fault_impl(void *dso, void *log, int type, const char *format, uint8_t *buf, uint32_t size);

static bool in_bluetoothd, in_lockdownd, in_wifid, in_torch, in_orient, in_locationd, in_camera;
static unsigned said;
#define SAY_MOST 600

/*
 * k152: locationd ends by SIGBUS three times at its start (k151, with Location Services on): where. The faulting pc
 * and lr, the image each is in and the offset in it, the address and si_code; then the signal as before (default).
 */
/*
 * k157: k156's locationd lived past its three crashes at start, then a thread of it burnt the CPU ("more than 50% over
 * 180 seconds") and Settings had no Location Services from it. Where: from 60 s on, every 20 s (8 times), the thread
 * that used the most CPU since the last look is stopped a moment, its pc, lr and frame-pointer chain copied, let go, and
 * said as image+offset (dladdr only after it runs again: it may hold dyld's lock).
 */
static void *
burn_sampler(void *unused)
{
	(void)unused;
	pthread_setname_np("lapis burn sampler");
	sleep(60);
	for (int round = 0; round < 8; round++) {
		thread_act_array_t threads;
		mach_msg_type_number_t count = 0;
		thread_t self = mach_thread_self(), top = MACH_PORT_NULL;
		integer_t best = -1;
		uint64_t frames[14] = { 0 };
		int nframes = 0;
		char line[300];
		int fd;

		if (task_threads(mach_task_self(), &threads, &count) == KERN_SUCCESS) {
			for (mach_msg_type_number_t i = 0; i < count; i++) {
				thread_basic_info_data_t info;
				mach_msg_type_number_t n = THREAD_BASIC_INFO_COUNT;

				if (threads[i] != self && thread_info(threads[i], THREAD_BASIC_INFO, (thread_info_t)&info, &n) == KERN_SUCCESS &&
				    info.cpu_usage > best) {
					best = info.cpu_usage;
					top = threads[i];
				}
			}
			if (top != MACH_PORT_NULL && thread_suspend(top) == KERN_SUCCESS) {
				arm_thread_state64_t st;
				mach_msg_type_number_t n = ARM_THREAD_STATE64_COUNT;

				if (thread_get_state(top, ARM_THREAD_STATE64, (thread_state_t)&st, &n) == KERN_SUCCESS) {
					uint64_t fp = st.__fp;

					frames[nframes++] = st.__pc & 0x0000007fffffffffULL;
					frames[nframes++] = st.__lr & 0x0000007fffffffffULL;
					while (nframes < 14 && fp > 0x100000000ULL && (fp & 7) == 0 && fp < 0x0000008000000000ULL) {
						frames[nframes++] = ((uint64_t *)fp)[1] & 0x0000007fffffffffULL;
						fp = ((uint64_t *)fp)[0];
					}
				}
				thread_resume(top);
			}
			for (mach_msg_type_number_t i = 0; i < count; i++) {
				mach_port_deallocate(mach_task_self(), threads[i]);
			}
			vm_deallocate(mach_task_self(), (vm_address_t)threads, count * sizeof(thread_t));
		}
		mach_port_deallocate(mach_task_self(), self);
		fd = open("/dev/console", O_WRONLY | O_NOCTTY);
		if (fd < 0) {
			continue;
		}
		snprintf(line, sizeof(line), "btlog: %s[%d] k157 busiest thread (cpu %d/1000, %u threads):\n", getprogname(), getpid(),
		    best, count);
		write(fd, line, strlen(line));
		for (int i = 0; i < nframes; i++) {
			Dl_info d = { 0 };

			dladdr((void *)frames[i], &d);
			snprintf(line, sizeof(line), "btlog: %s[%d]   %s %#llx = %s+%#llx (%s)\n", getprogname(), getpid(),
			    i == 0 ? "pc" : i == 1 ? "lr" : "  ", (unsigned long long)frames[i], d.dli_fname ? d.dli_fname : "?",
			    (unsigned long long)(d.dli_fname ? frames[i] - (uint64_t)d.dli_fbase : 0), d.dli_sname ? d.dli_sname : "?");
			write(fd, line, strlen(line));
		}
		close(fd);
		sleep(20);
	}
	return NULL;
}

static void
crash_where(int sig, siginfo_t *info, void *context)
{
	ucontext_t *uc = context;
	uint64_t pc = uc->uc_mcontext->__ss.__pc, lr = uc->uc_mcontext->__ss.__lr;
	Dl_info dp = { 0 }, dl = { 0 };
	char line[400];
	int fd;

	dladdr((void *)pc, &dp);
	dladdr((void *)(lr & 0x0000007fffffffffULL), &dl);
	/*
	 * k154: k153 showed it: libdispatch adopts the voucher of a queued block (_dispatch_set_priority_and_voucher,
	 * +0x5abc, the voucher in x1, taken from the continuation's +24) and that "voucher" is CoreFoundation's constant
	 * CFSTR("com.apple.locationd"), in the shared cache's read-only data: its retain (ldadd at +0x5bb8) faults there
	 * (SIGBUS), or, where the page could be written, finds a count of 0 and libdispatch stops itself (brk at +0x5be0,
	 * SIGTRAP). A voucher only carries importance and activity ids: a "voucher" that is no heap object at all (it lies
	 * inside a loaded image) is dropped here, the block run with none (x1 = 0, on at +0x5af4, as for a block without
	 * one), and what queued the block said (the continuation, x25 in the caller, its words and what they point into).
	 */
	if (in_locationd && dp.dli_fname != NULL && strstr(dp.dli_fname, "/libdispatch.dylib") != NULL) {
		uint64_t off = pc - (uint64_t)dp.dli_fbase, x1 = uc->uc_mcontext->__ss.__x[1];
		Dl_info dv = { 0 };

		if (((sig == SIGBUS && off == 0x5bb8) || (sig == SIGTRAP && off == 0x5be0)) && x1 != 0 &&
		    dladdr((void *)x1, &dv) != 0 && dv.dli_fname != NULL) {
			static int dropped;

			if (dropped++ < 6) {
				uint64_t *dc = (uint64_t *)uc->uc_mcontext->__ss.__x[25];

				fd = open("/dev/console", O_WRONLY | O_NOCTTY);
				if (fd >= 0) {
					snprintf(line, sizeof(line), "btlog: %s[%d] k154: block's voucher %#llx is in %s (signal %d): dropped (%d)\n",
					    getprogname(), getpid(), (unsigned long long)x1, dv.dli_fname, sig, dropped);
					write(fd, line, strlen(line));
					for (int i = 0; dc != NULL && (uint64_t)dc > 0x100000000ULL && i < 8; i++) {
						uint64_t w = dc[i] & 0x0000007fffffffffULL;
						Dl_info dw = { 0 };

						dladdr((void *)w, &dw);
						snprintf(line, sizeof(line), "btlog: %s[%d]   dc[%d] %#llx = %s+%#llx (%s)\n", getprogname(), getpid(), i,
						    (unsigned long long)dc[i], dw.dli_fname ? dw.dli_fname : "-",
						    (unsigned long long)(dw.dli_fname ? w - (uint64_t)dw.dli_fbase : 0), dw.dli_sname ? dw.dli_sname : "?");
						write(fd, line, strlen(line));
					}
					close(fd);
				}
			}
			/* (k154: run on, the next step stopped too (brk at +0x5990): the "block" was none, the queue's memory
			 * damaged; k155 says it and lets locationd end) */
		}
	}
	/*
	 * k155: locationd's own, every time a client is let in (k154, 4 of 8 ends): +0x5787c asks whether the client's
	 * bundle is one of locationd's own (LocationPromptUI ...) by strlen([path UTF8String]), and the client's bundlePath
	 * is nil: strlen(NULL). A nil path is no such bundle: strlen is given "" (0, "not one of them") and goes on.
	 */
	if (in_locationd && sig == SIGSEGV && dp.dli_sname != NULL && strcmp(dp.dli_sname, "_platform_strlen") == 0 &&
	    uc->uc_mcontext->__ss.__x[0] == 0 && dl.dli_fname != NULL && strstr(dl.dli_fname, "/locationd") != NULL &&
	    (lr & 0x0000007fffffffffULL) - (uint64_t)dl.dli_fbase == 0x578dc) {
		static int nil_paths;

		if (nil_paths++ < 3) {
			snprintf(line, sizeof(line), "btlog: %s[%d] k155: a client with no bundle path: taken as not locationd's own (%d)\n",
			    getprogname(), getpid(), nil_paths);
			fd = open("/dev/console", O_WRONLY | O_NOCTTY);
			if (fd >= 0) {
				write(fd, line, strlen(line));
				close(fd);
			}
		}
		/* (k156: from strlen's start: it had made its aligned copy of x0 before the fault, k155 ran on with that) */
		uc->uc_mcontext->__ss.__x[0] = (uint64_t)"";
		uc->uc_mcontext->__ss.__pc = (uint64_t)dp.dli_saddr;
		return;
	}
	snprintf(line, sizeof(line), "btlog: %s[%d] signal %d code %d addr %p: pc %#llx = %s+%#llx (%s); lr %#llx = %s+%#llx (%s)\n",
	    getprogname(), getpid(), sig, info->si_code, info->si_addr, (unsigned long long)pc,
	    dp.dli_fname ? dp.dli_fname : "?", (unsigned long long)(pc - (uint64_t)dp.dli_fbase), dp.dli_sname ? dp.dli_sname : "?",
	    (unsigned long long)lr, dl.dli_fname ? dl.dli_fname : "?", (unsigned long long)((lr & 0x0000007fffffffffULL) - (uint64_t)dl.dli_fbase),
	    dl.dli_sname ? dl.dli_sname : "?");
	fd = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (fd >= 0) {
		write(fd, line, strlen(line));
		/* k153: who called: the frame-pointer chain, 16 frames, each as image+offset (symbol if exported) */
		uint64_t fp = uc->uc_mcontext->__ss.__fp;
		for (int i = 0; i < 16 && fp != 0 && (fp & 7) == 0 && fp > 0x100000000ULL; i++) {
			uint64_t ret = ((uint64_t *)fp)[1] & 0x0000007fffffffffULL;
			Dl_info d = { 0 };

			dladdr((void *)ret, &d);
			snprintf(line, sizeof(line), "btlog: %s[%d]   #%d %#llx = %s+%#llx (%s)\n", getprogname(), getpid(), i,
			    (unsigned long long)ret, d.dli_fname ? d.dli_fname : "?", (unsigned long long)(ret - (uint64_t)d.dli_fbase),
			    d.dli_sname ? d.dli_sname : "?");
			write(fd, line, strlen(line));
			fp = ((uint64_t *)fp)[0];
		}
		/* the registers that carry the arguments */
		snprintf(line, sizeof(line), "btlog: %s[%d]   x0 %#llx x1 %#llx x2 %#llx x19 %#llx x20 %#llx x21 %#llx\n",
		    getprogname(), getpid(), (unsigned long long)uc->uc_mcontext->__ss.__x[0],
		    (unsigned long long)uc->uc_mcontext->__ss.__x[1], (unsigned long long)uc->uc_mcontext->__ss.__x[2],
		    (unsigned long long)uc->uc_mcontext->__ss.__x[19], (unsigned long long)uc->uc_mcontext->__ss.__x[20],
		    (unsigned long long)uc->uc_mcontext->__ss.__x[21]);
		write(fd, line, strlen(line));
		close(fd);
	}
	signal(sig, SIG_DFL);
	raise(sig);
}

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
	if (in_locationd) {
		struct sigaction sa = { 0 };

		sa.sa_sigaction = crash_where;
		sa.sa_flags = SA_SIGINFO;
		sigaction(SIGBUS, &sa, NULL);
		sigaction(SIGSEGV, &sa, NULL);
		sigaction(SIGILL, &sa, NULL);
		sigaction(SIGTRAP, &sa, NULL);   /* k153: libdispatch's own crash (brk) too */
		{
			pthread_t t;

			if (pthread_create(&t, NULL, burn_sampler, NULL) == 0) {
				pthread_detach(t);
			}
		}
	}
	/* k199: the camera's preview (cameracaptured's and Camera's lines about it) */
	in_camera = name != NULL && (strcmp(name, "cameracaptured") == 0 || strcmp(name, "Camera") == 0);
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

/* k199: the preview: is it started, shown, covered (the Camera app keeps a black cover until it is told it shows) */
static bool
wanted_camera(const char *f)
{
	static const char *const words[] = { "review", "mageQueue", "irst frame", "isplay", "ession", "rror", "ail", "nterrupt",
		"tart", "top", "ris", "hutter", "aptur", "ink", "ayer" };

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
	/* k150: the compass (the orientation's lines dropped: it rotates since k149) */
	static const char *const words[] = { "ompass", "agnetometer", "agnetic", "eading", "DeviceMotion", "Mag" };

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
	if (in_camera) {
		if (said >= 500u || !(wanted_camera(format) || (in_torch && wanted_torch(format)))) {
			return;
		}
	} else if (!in_orient && (said >= (in_torch ? 300u : SAY_MOST) || (in_torch ? !wanted_torch(format) : in_wifid ? !wanted_wifid(format) : !in_lockdownd && !wanted(format)))) {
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

/*
 * k158: the compass. k157's locationd (27.2) started "Compass for AOP": an iPhone's compass is read from its always-on
 * processor (the SPU), and that service does not exist here, so our magnetometer service (hid_compass.h) was never
 * asked for. Which one is made is chosen at +0xae9d04: the AOP compass when +0x233a84 says so (bits 6 or 5 of the
 * model's capability mask, +0x454f4: kept at +0x25c10d8 once worked out, dispatch_once token +0x25c10d0), else the
 * legacy one (CLHidManager, as for the accelerometer). On locationd's first log line of its own (its static set-up done,
 * before any compass is made) the mask is worked out (+0x454f4 called) and bits 5 and 6 cleared: no AOP compass. Only
 * when the code at these places is what it was read as (this locationd's build).
 */
static void
legacy_compass(const void *dso)
{
	static int done;
	const struct mach_header_64 *main_header = (const struct mach_header_64 *)_dyld_get_image_header(0);
	intptr_t slide;
	const uint32_t *check, *getter;
	uint64_t *mask, before;
	char line[200];
	int fd;

	Dl_info di = { 0 };

	/* (k159: k158 compared DSO with image 0's header and never matched: locationd is known by its path instead, and
	 * its slide is its own header's distance from its link address) */
	(void)main_header;
	{
		static int seen;        /* (whose logs come here: the first 3 images, said once each call) */

		if (!done && seen < 3 && dso != NULL && dladdr(dso, &di) != 0 && di.dli_fname != NULL) {
			seen++;
			snprintf(line, sizeof(line), "btlog: locationd k159: a log line from %s (header %p)\n", di.dli_fname, dso);
			fd = open("/dev/console", O_WRONLY | O_NOCTTY);
			if (fd >= 0) {
				write(fd, line, strlen(line));
				close(fd);
			}
		}
	}
	if (done || dso == NULL || dladdr(dso, &di) == 0 || di.dli_fname == NULL || strcmp(di.dli_fname, "/usr/libexec/locationd") != 0) {
		return;
	}
	done = 1;
	slide = (intptr_t)di.dli_fbase - (intptr_t)0x100000000;
	check = (const uint32_t *)(slide + 0x100233a90);       /* bl +0x454f4; tbnz w0, #6 */
	getter = (const uint32_t *)(slide + 0x1000454f4);      /* adrp x8, ...; ldr x8, [x8, #0xd0]; cmn x8, #1 */
	if (check[0] != 0x97f84699u || check[1] != 0x37300080u || getter[2] != 0xb100051fu) {
		snprintf(line, sizeof(line), "btlog: locationd k158: not the locationd read (%#x %#x %#x): compass left as it is\n",
		    check[0], check[1], getter[2]);
	} else {
		((uint64_t (*)(void))(void *)getter)();
		mask = (uint64_t *)(slide + 0x1025c10d8);
		before = *mask;
		/* (k162: bit 4 too: with it the device motion the legacy compass asks for (mode 3, accelerometer + gyroscope) is
		 * CLSensorFusionService6AxisSPU (+0x1011ea958), the motion processor's, which is not here: k161's compass started
		 * it and our accelerometer and gyroscope services were never asked; without bit 4 it is 6AxisAP, worked out here) */
		*mask &= ~(uint64_t)0x70;
		snprintf(line, sizeof(line), "btlog: locationd k162: capability mask %#llx -> %#llx: the legacy compass (HID) and the AP's own sensor fusion, not the AOP's\n",
		    (unsigned long long)before, (unsigned long long)*mask);
	}
	fd = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (fd >= 0) {
		write(fd, line, strlen(line));
		close(fd);
	}
}

#define WATCHED(name, how)                                                                                     \
static void                                                                                                    \
name##_watched(void *dso, void *log, int type, const char *format, uint8_t *buf, uint32_t size)               \
{                                                                                                              \
	if (in_locationd) {                                                                                    \
		legacy_compass(dso);                                                                           \
	}                                                                                                      \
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
	/* (k155: no longer: locationd's memory is damaged at its start with Location Services on; its own choice again) */
	if (in_locationd) {
		legacy_compass(__builtin_return_address(0));    /* (k159: locationd's own code asks this before most of its logs) */
	}
	return os_log_type_enabled(log, type);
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
