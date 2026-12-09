/*
 * lapis k150: the magnetometer, given to Darwin's motion stack as an iPhone's motion processor gives its compass.
 *
 * The kernel reads the SCP's qmc6308 (device/xnu27-patches/lapis_touch/lapis_keys.c) and says each sample in
 * hw.sensors.mag: "NUMBER TIME X Y Z ACCURACY", nano-tesla on Darwin's axes (Android's: a field has no gravity sign to
 * flip), TIME mach_absolute_time; hw.sensors.compass says 1 from the first. This makes a service beside the
 * accelerometer's and the gyroscope's: Apple's vendor page 0xff00, usage 0x0a (compass), built in, and sends each sample
 * as an event of type 21 (compass) made by IOHIDEventCreateCompassEvent, x y z in micro-tesla (CoreMotion's unit for a
 * magnetic field), as often as the service is asked ("ReportInterval", as hid_motion.h's feed).
 *
 * That locationd 27.2 opens this service, and that the unit is micro-tesla, are not yet seen: the usage is Apple's
 * vendor table's (accelerometer 0x03, gyroscope 0x09, compass 0x0a), the unit CMMagneticField's.
 *
 * Included after hid_gyro.h (device/xnu27-userland/libhakios_orient27.py puts it into a copy of hakios' src).
 */
#ifndef LAPIS_HID_COMPASS_H
#define LAPIS_HID_COMPASS_H

#include <math.h>

#define HID_USAGE_COMPASS               0x0a

typedef IOHIDEventRef (*compass_event_fn)(CFAllocatorRef allocator, uint64_t time, double x, double y, double z, uint32_t options);

static compass_event_fn compass_event_create;

struct compass_sample {
	uint32_t number;
	uint64_t time;                  /* mach_absolute_time */
	int nt[3];                      /* nano-tesla, Darwin's axes */
	int accuracy;
};

static bool
compass_kernel_sample(struct compass_sample *s)
{
	char text[128];
	size_t size = sizeof(text) - 1;
	unsigned long long time;

	if (sysctlbyname("hw.sensors.mag", text, &size, NULL, 0) != 0) {
		return false;
	}
	text[size < sizeof(text) ? size : sizeof(text) - 1] = 0;
	if (sscanf(text, "%u %llu %d %d %d %d", &s->number, &time, &s->nt[0], &s->nt[1], &s->nt[2], &s->accuracy) != 6) {
		return false;
	}
	s->time = time;
	return s->number != 0;
}

/*
 * k160: the hard-iron offset (k161: per axis, kept; see below). k159's locationd ran its legacy compass on these samples and the Compass app did not
 * turn: the SCP had not calibrated this time (accuracy 0 all along) and its uncalibrated field is the earth's ~25-50 uT
 * plus ~400 uT of the phone's own, which turns the needle by a few degrees at most. While the SCP says accuracy 0 the
 * offset is worked out here: the middle of the smallest and largest value seen on each axis, once each axis has spanned
 * at least 40 uT (turning the phone round once does it); until then (and when the SCP has calibrated itself: accuracy
 * 1..3) the samples are given as they are. Said when it is found and every 20 s after (offset, spans).
 */
struct compass_offset {
	int lo[3], hi[3];
	bool any, loaded;
	bool ready[3];          /* the offset of each axis is known */
	bool paired;            /* ... from a raw sample next to a calibrated one (exact: the min/max middle no longer moves it) */
	int saved[3];
	int last_raw[3], last_cal[3];
	double last_raw_time, last_cal_time;
	double z_sum;
	int z_n;
	double said;
};

/*
 * k164: k163 showed the SCP's accuracy is no guide to what a sample is: it gives raw samples (the earth's ~43 uT plus
 * ~450 uT of the phone's own) and calibrated ones (~43 uT) in turns, a calibrated one at times marked accuracy 0, so
 * k161-k163's offset was learnt from both kinds and came out wrong (24 -12 -16 uT, kept in the file). What a sample is
 * is told here by its length: over COMPASS_RAW_NT, raw. Calibrated ones are given as they are. Raw ones have the
 * offset taken off: exact, from a raw sample and a calibrated one under 0.2 s apart (the one minus the other, all three
 * axes), else per axis the middle of the raw values' range once it spans 25 uT, z (which turning flat never spans)
 * else from the earth's field (k163). Kept in COMPASS_OFFSET_FILE2 (a new file: the old one holds k163's wrong offset),
 * an offset shorter than COMPASS_RAW_NT never taken (it cannot be the phone's own).
 */
#define COMPASS_OFFSET_FILE2    "/private/var/mobile/Library/Preferences/lapis_compass_offset4.txt"   /* (k166: a new file again: k165 learnt from empty samples) */
#define COMPASS_SPAN_NT         25000
#define COMPASS_FIELD_NT        43000
#define COMPASS_RAW_NT          150000

static double
compass_len(const int v[3])
{
	return sqrt((double)v[0] * v[0] + (double)v[1] * v[1] + (double)v[2] * v[2]);
}

static void
compass_keep(struct compass_offset *o, const char *how)
{
	FILE *f;

	say("lapis: compass: offset %d %d %d nT (%s; known %d %d %d)\n", o->saved[0], o->saved[1], o->saved[2], how, o->ready[0],
	    o->ready[1], o->ready[2]);
	if ((f = fopen(COMPASS_OFFSET_FILE2 ".part", "w")) != NULL) {
		fprintf(f, "%d %d %d %d %d %d %d\n", o->saved[0], o->saved[1], o->saved[2], o->ready[0], o->ready[1], o->ready[2],
		    o->paired);
		fclose(f);
		rename(COMPASS_OFFSET_FILE2 ".part", COMPASS_OFFSET_FILE2);
	}
}

/* RAW minus CAL, taken when the two are under 0.2 s apart and the result is the phone's own (long enough) */
static void
compass_pair(struct compass_offset *o, const int raw[3], const int cal[3])
{
	int off[3] = { raw[0] - cal[0], raw[1] - cal[1], raw[2] - cal[2] };

	if (compass_len(off) < COMPASS_RAW_NT) {
		return;
	}
	if (o->paired && abs(off[0] - o->saved[0]) < 3000 && abs(off[1] - o->saved[1]) < 3000 && abs(off[2] - o->saved[2]) < 3000) {
		return;                 /* (the same again) */
	}
	for (int i = 0; i < 3; i++) {
		o->saved[i] = off[i];
		o->ready[i] = true;
	}
	o->paired = true;
	compass_keep(o, "a raw sample next to a calibrated one");
}

static void
compass_correct(struct compass_offset *o, struct compass_sample *s, double now)
{
	bool raw = compass_len(s->nt) > COMPASS_RAW_NT, changed = false;

	if (!o->loaded) {
		FILE *f = fopen(COMPASS_OFFSET_FILE2, "r");
		int r[3], p = 0;

		o->loaded = true;
		if (f != NULL) {
			if (fscanf(f, "%d %d %d %d %d %d %d", &o->saved[0], &o->saved[1], &o->saved[2], &r[0], &r[1], &r[2], &p) == 7 &&
			    compass_len(o->saved) > COMPASS_RAW_NT) {
				for (int i = 0; i < 3; i++) {
					o->ready[i] = r[i] != 0;
				}
				o->paired = p != 0;
				say("lapis: compass: offset from the last boot %d %d %d nT (known %d %d %d, exact %d)\n", o->saved[0],
				    o->saved[1], o->saved[2], o->ready[0], o->ready[1], o->ready[2], o->paired);
			}
			fclose(f);
		}
	}
	if (!raw) {
		memcpy(o->last_cal, s->nt, sizeof(o->last_cal));
		o->last_cal_time = now;
		if (o->last_raw_time > 0 && now - o->last_raw_time < 0.2) {
			compass_pair(o, o->last_raw, s->nt);
		}
		return;                 /* (calibrated already) */
	}
	memcpy(o->last_raw, s->nt, sizeof(o->last_raw));
	o->last_raw_time = now;
	if (o->last_cal_time > 0 && now - o->last_cal_time < 0.2) {
		compass_pair(o, s->nt, o->last_cal);
	}
	for (int i = 0; i < 3; i++) {
		if (!o->any || s->nt[i] < o->lo[i]) {
			o->lo[i] = s->nt[i];
		}
		if (!o->any || s->nt[i] > o->hi[i]) {
			o->hi[i] = s->nt[i];
		}
	}
	o->any = true;
	if (!o->paired) {
		for (int i = 0; i < 3; i++) {
			int mid = (o->hi[i] + o->lo[i]) / 2;

			if (o->hi[i] - o->lo[i] >= COMPASS_SPAN_NT && (!o->ready[i] || abs(mid - o->saved[i]) > 1000)) {
				o->saved[i] = mid;
				o->ready[i] = true;
				changed = true;
			}
		}
		if (o->ready[0] && o->ready[1] && !o->ready[2]) {
			double x = s->nt[0] - o->saved[0], y = s->nt[1] - o->saved[1], h2 = x * x + y * y;
			double b2 = (double)COMPASS_FIELD_NT * COMPASS_FIELD_NT;

			if (h2 < b2) {
				o->z_sum += s->nt[2] + sqrt(b2 - h2);
				if (++o->z_n == 200) {
					o->saved[2] = (int)(o->z_sum / o->z_n);
					o->ready[2] = true;
					compass_keep(o, "z from the earth's field");
				}
			}
		}
		if (changed) {
			compass_keep(o, "the middle of the raw values' range");
		}
	}
	if (now - o->said > 30) {
		say("lapis: compass: raw sample %d %d %d nT, offset %d %d %d (known %d %d %d, exact %d)\n", s->nt[0], s->nt[1], s->nt[2],
		    o->saved[0], o->saved[1], o->saved[2], o->ready[0], o->ready[1], o->ready[2], o->paired);
		o->said = now;
	}
	for (int i = 0; i < 3; i++) {
		if (o->ready[i]) {
			s->nt[i] -= o->saved[i];
		}
	}
}

static bool
compass_send(IOHIDServiceClientRef service, const struct compass_sample *s)
{
	IOHIDEventRef event = compass_event_create(NULL, s->time, s->nt[0] / 1000.0, s->nt[1] / 1000.0, s->nt[2] / 1000.0, 0);

	if (event == NULL) {
		return false;
	}
	IOHIDEventSetIntegerValue(event, FIELD_IS_BUILT_IN, 1);
	IOHIDVirtualServiceClientDispatchEvent(service, event);
	CFRelease(event);
	return true;
}

static void *
compass_thread(void *client)
{
	static mach_timebase_info_data_t base;
	struct motion_feed feed = { 0 };
	struct compass_sample sample;
	struct compass_offset offset = { 0 };
	unsigned spread = 0;
	int lo[3] = { 0 }, hi[3] = { 0 };
	struct service *kept = NULL;
	IOHIDServiceClientRef service;
	long long said = -2;
	unsigned sent = 0;
	bool failed = false;
	int waited = 0;

	pthread_setname_np("lapis compass");
	mach_timebase_info(&base);
	for (waited = 0; orientation_kernel_number("hw.sensors.compass") != 1; sleep(1)) {
		if (++waited > 2 * ORIENTATION_WAIT_S) {
			say("lapis: compass: the kernel gives no magnetometer samples (hw.sensors.compass): no compass service\n");
			return NULL;
		}
	}
	compass_event_create = (compass_event_fn)dlsym(RTLD_DEFAULT, "IOHIDEventCreateCompassEvent");
	if (compass_event_create == NULL) {
		say("lapis: compass: this Darwin's IOKit has no IOHIDEventCreateCompassEvent: no compass service\n");
		return NULL;
	}
	service = make_service_kept((IOHIDEventSystemClientRef)client, "HakiOS compass", HID_PAGE_APPLE_VENDOR, HID_USAGE_COMPASS,
	    false, &kept);
	say("lapis: compass: service %p (page %#x, usage %#x)\n", (void *)service, HID_PAGE_APPLE_VENDOR, HID_USAGE_COMPASS);
	if (service == NULL) {
		return NULL;
	}
	for (;;) {
		long long asked = kept->report_interval;

		if (asked != said) {
			say("lapis: compass: asked for a sample every %lld us\n", asked);
			said = asked;
		}
		if (motion_interval(asked) != 0 && compass_kernel_sample(&sample) &&
		    motion_feed_take(&feed, sample.number, sample.time * base.numer / base.denom / 1000, asked)) {
			/*
			 * k166: k165's uncalibrated samples came now and then as nothing (500 samples spanned the whole 394 uT
			 * of the phone's offset): taken for "calibrated" ones they gave a wrong exact offset, and in the range
			 * they moved its middle. A field under 15 uT is no field here (the earth's alone is ~43): left out.
			 */
			if (compass_len(sample.nt) < 15000) {
				static unsigned nothing;

				if (nothing++ % 500 == 0) {
					say("lapis: compass: an empty sample (%d %d %d nT) left out (%u so far)\n", sample.nt[0], sample.nt[1],
					    sample.nt[2], nothing);
				}
				usleep(20 * 1000);
				continue;
			}
			/* (k160: what the samples did in the last 500 sent: does the field move when the phone turns) */
			for (int i = 0; i < 3; i++) {
				lo[i] = spread == 0 || sample.nt[i] < lo[i] ? sample.nt[i] : lo[i];
				hi[i] = spread == 0 || sample.nt[i] > hi[i] ? sample.nt[i] : hi[i];
			}
			if (++spread == 500) {
				say("lapis: compass: last 500 samples spanned %d %d %d nT, accuracy %d\n", hi[0] - lo[0], hi[1] - lo[1],
				    hi[2] - lo[2], sample.accuracy);
				spread = 0;
			}
			compass_correct(&offset, &sample, sample.time * (double)base.numer / base.denom / 1e9);
			if (compass_send(service, &sample)) {
				if (sent++ == 0 || sent % 3000 == 0) {
					say("lapis: compass: sample %u sent: %d %d %d nT, accuracy %d\n", sent, sample.nt[0], sample.nt[1],
					    sample.nt[2], sample.accuracy);
				}
			} else if (!failed) {
				say("lapis: compass: no event could be made\n");
				failed = true;
			}
		}
		usleep(20 * 1000);
	}
	return NULL;
}

static void
compass_start(IOHIDEventSystemClientRef client)
{
	pthread_t thread;

	if (orientation_kernel_number("hw.sensors.compass") < 0) {
		return;                 /* (a kernel from before k150) */
	}
	if (pthread_create(&thread, NULL, compass_thread, (void *)client) == 0) {
		pthread_detach(thread);
	}
}

#endif /* LAPIS_HID_COMPASS_H */
