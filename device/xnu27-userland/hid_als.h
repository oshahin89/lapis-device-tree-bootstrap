/*
 * lapis k167: the ambient light sensor, given to Darwin as an iPhone's ALS service is (for auto-brightness).
 *
 * The kernel reads the SCP's sip1328_als (device/xnu27-patches/lapis_touch/lapis_keys.c): hw.sensors.lux, the latest
 * reading in lux (-1 before the first), hw.sensors.lux_number how many so far. This makes a service beside the motion
 * ones: Apple's vendor page 0xff00, usage 0x04 (ambient light sensor), built in, and sends each new reading (and the
 * last one again every second, as a sensor that is read on and on) as an event of type 12 made by
 * IOHIDEventCreateAmbientLightSensorEvent, its level the lux, channel 0 the lux too, the other channels 0.
 *
 * Whether backboardd's brightness system (CoreBrightness) takes this service, and what more it wants of it (properties,
 * the illuminance as a float field), is not yet seen: the event server's settings on the service are said by
 * inject.c as for the others ("the event server sets ...").
 *
 * Included after hid_compass.h (device/xnu27-userland/libhakios_orient27.py puts it into a copy of hakios' src).
 */
#ifndef LAPIS_HID_ALS_H
#define LAPIS_HID_ALS_H

#define HID_USAGE_ALS                   0x04

typedef IOHIDEventRef (*als_event_fn)(CFAllocatorRef allocator, uint64_t time, uint32_t level, uint32_t ch0, uint32_t ch1,
    uint32_t ch2, uint32_t ch3, uint32_t options);

static void *
als_thread(void *client)
{
	als_event_fn als_event_create;
	struct service *kept = NULL;
	IOHIDServiceClientRef service;
	long long said_interval = -2;
	long long last_number = -1, sent = 0;
	int last_lux = -1, waited;
	uint64_t last_sent = 0;
	static mach_timebase_info_data_t base;

	pthread_setname_np("lapis ambient light");
	mach_timebase_info(&base);
	for (waited = 0; orientation_kernel_number("hw.sensors.lux_number") <= 0; sleep(1)) {
		if (++waited > 2 * ORIENTATION_WAIT_S) {
			say("lapis: light: the kernel gives no light readings (hw.sensors.lux_number): no light service\n");
			return NULL;
		}
	}
	als_event_create = (als_event_fn)dlsym(RTLD_DEFAULT, "IOHIDEventCreateAmbientLightSensorEvent");
	if (als_event_create == NULL) {
		say("lapis: light: this Darwin's IOKit has no IOHIDEventCreateAmbientLightSensorEvent: no light service\n");
		return NULL;
	}
	service = make_service_kept((IOHIDEventSystemClientRef)client, "HakiOS ambient light", HID_PAGE_APPLE_VENDOR, HID_USAGE_ALS,
	    false, &kept);
	say("lapis: light: service %p (page %#x, usage %#x)\n", (void *)service, HID_PAGE_APPLE_VENDOR, HID_USAGE_ALS);
	if (service == NULL) {
		return NULL;
	}
	for (;;) {
		long long number = orientation_kernel_number("hw.sensors.lux_number");
		int lux = (int)orientation_kernel_number("hw.sensors.lux");
		uint64_t now = mach_absolute_time();
		uint64_t ms = (now - last_sent) * base.numer / base.denom / 1000000;

		if (kept->report_interval != said_interval) {
			say("lapis: light: asked for a reading every %lld us\n", kept->report_interval);
			said_interval = kept->report_interval;
		}
		if (lux >= 0 && (number != last_number || ms >= 1000)) {
			IOHIDEventRef event = als_event_create(NULL, now, (uint32_t)lux, (uint32_t)lux, 0, 0, 0, 0);

			if (event != NULL) {
				IOHIDEventSetIntegerValue(event, FIELD_IS_BUILT_IN, 1);
				IOHIDVirtualServiceClientDispatchEvent(service, event);
				CFRelease(event);
				if (sent++ < 3 || (lux != last_lux && sent % 50 == 0)) {
					say("lapis: light: %d lux sent (%lld so far)\n", lux, sent);
				}
			}
			last_number = number;
			last_lux = lux;
			last_sent = now;
		}
		usleep(100 * 1000);
	}
	return NULL;
}

static void
als_start(IOHIDEventSystemClientRef client)
{
	pthread_t thread;

	if (orientation_kernel_number("hw.sensors.lux_number") < 0) {
		return;                 /* (a kernel from before k167) */
	}
	if (pthread_create(&thread, NULL, als_thread, (void *)client) == 0) {
		pthread_detach(thread);
	}
}

#endif /* LAPIS_HID_ALS_H */
