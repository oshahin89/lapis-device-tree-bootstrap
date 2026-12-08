#!/usr/bin/env python3
"""libhakios_orient27.py SRC_DIR: hakios's hid_orientation.h (in a copy of its userland src, ~/ios27/obj/src) made to
give iOS 27's locationd an orientation it can read.

k148 (2026-12-08): with locationd running at last, it said "Received invalid orientation 0" for every event of ours.
locationd 27.2 takes an orientation event (type 10), reads IOHIDEventGetIntegerValue(event, 0xa0004) and accepts
0x63..0x6a only; it read 0. The event was made by IOHIDEventCreate(type 10) with its kind set through
IOHIDEventSetIntegerValue(0xa0003, 1): the orientation type is read-only now (IOHIDFamily's HIDEventAccessors: only the
creating functions set it), so the event stayed "polar" and its usage field read 0. iOS 27's IOKit has a creating
function of its own for this: IOHIDEventCreateDeviceOrientationEventWithUsage. It is used here, its result read back;
the arguments are tried as (allocator, time, usage, options), then (allocator, time, page, usage, options), then the
old way, and the first whose usage reads back is kept (said once on the console).
"""
import sys

OLD_SEND_START = '/* One orientation (1..6) sent through SERVICE, carrying the time STAMP. False: an event could not be made. */'
OLD_SEND_END = '/* One look at the kernel\'s orientation at NOW_MS, and what it calls for sent through SERVICE. */'

NEW_SEND = r'''/* iOS 27 (lapis, libhakios_orient27.py): the event made by IOKit's own device-orientation constructor */
extern CFIndex IOHIDEventGetIntegerValue(IOHIDEventRef event, uint32_t field);
typedef IOHIDEventRef (*orientation_usage4_fn)(CFAllocatorRef allocator, uint64_t time, uint32_t usage, uint32_t options);
typedef IOHIDEventRef (*orientation_usage5_fn)(CFAllocatorRef allocator, uint64_t time, uint32_t page, uint32_t usage,
    uint32_t options);
static void *orientation_with_usage;    /* IOHIDEventCreateDeviceOrientationEventWithUsage, when there is one */
static int orientation_form;            /* 0: not chosen yet; 1, 2: the constructor's two shapes; 3: the old way */

static IOHIDEventRef
orientation_make(int form, uint32_t usage, uint64_t stamp)
{
	IOHIDEventRef event = NULL;

	if (form == 1 && orientation_with_usage != NULL) {
		event = ((orientation_usage4_fn)orientation_with_usage)(NULL, stamp, usage, 0);
	} else if (form == 2 && orientation_with_usage != NULL) {
		event = ((orientation_usage5_fn)orientation_with_usage)(NULL, stamp, HID_PAGE_SENSOR, usage, 0);
	} else if (form == 3) {
		if ((event = orientation_event_create(NULL, HID_EVENT_ORIENTATION, stamp, 0)) != NULL) {
			IOHIDEventSetIntegerValue(event, FIELD_ORIENTATION_KIND, ORIENTATION_KIND_USAGE);
			IOHIDEventSetIntegerValue(event, FIELD_ORIENTATION_USAGE, (CFIndex)usage);
		}
	}
	return event;
}

/* One orientation (1..6) sent through SERVICE, carrying the time STAMP. False: an event could not be made. */
static bool
orientation_send(IOHIDServiceClientRef service, int orientation, uint64_t stamp)
{
	uint8_t when[8];
	IOHIDEventRef event = NULL, child;
	uint32_t usage = orientation_usage(orientation);

	for (unsigned i = 0; i < sizeof(when); i++) {
		when[i] = (uint8_t)(stamp >> (8 * i));          /* (as the processor's own: little-endian) */
	}
	if (orientation_form == 0) {
		orientation_with_usage = dlsym(RTLD_DEFAULT, "IOHIDEventCreateDeviceOrientationEventWithUsage");
		for (int form = 1; form <= 3 && orientation_form == 0; form++) {
			IOHIDEventRef e = orientation_make(form, usage, stamp);
			CFIndex got = e != NULL ? IOHIDEventGetIntegerValue(e, FIELD_ORIENTATION_USAGE) : -1;
			CFIndex kind = e != NULL ? IOHIDEventGetIntegerValue(e, FIELD_ORIENTATION_KIND) : -1;

			say("hakios: orientation: form %d (%s): usage %#lx reads back %#lx, type %ld\n", form,
			    form == 3 ? "IOHIDEventCreate" : orientation_with_usage != NULL ? "WithUsage" : "no WithUsage",
			    (unsigned long)usage, (unsigned long)got, (long)kind);
			if (e != NULL && got == (CFIndex)usage) {
				orientation_form = form;
				event = e;
			} else if (e != NULL) {
				CFRelease(e);
			}
		}
		if (orientation_form == 0) {
			orientation_form = 3;           /* (none reads back: the old way, as before) */
			say("hakios: orientation: no form gives the usage back: the old way\n");
		}
	}
	if (event == NULL && (event = orientation_make(orientation_form, usage, stamp)) == NULL) {
		return false;
	}
	if ((child = orientation_vendor_create(NULL, stamp, HID_PAGE_SENSOR_TIME, HID_USAGE_SENSOR_TIME, 0, when, sizeof(when), 0))
	    == NULL) {
		CFRelease(event);
		return false;
	}
	IOHIDEventSetIntegerValue(event, FIELD_IS_BUILT_IN, 1);
	IOHIDEventAppendEvent(event, child, 0);
	CFRelease(child);
	IOHIDVirtualServiceClientDispatchEvent(service, event);
	CFRelease(event);
	return true;
}

'''


def main():
    path = sys.argv[1].rstrip('/') + '/hid_orientation.h'
    s = open(path).read()
    if 'libhakios_orient27' in s:
        print('already done')
        return
    a = s.index(OLD_SEND_START)
    b = s.index(OLD_SEND_END)
    s = s[:a] + NEW_SEND + s[b:]
    open(path, 'w').write(s)
    print('hid_orientation.h: iOS 27 orientation events')


if __name__ == '__main__':
    main()
