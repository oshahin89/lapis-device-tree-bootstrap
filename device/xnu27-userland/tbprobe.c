/*
 * tbprobe: what time looks like from user space on the lapis iOS 27 port (device/lapis_ios27_plan.md, k33).
 * The audio HAL plug-in kept up at ~0.68 of real time; this prints mach_timebase_info(), and how far
 * mach_absolute_time() and the kernel's clocks move across the same sleep.
 */
#include <mach/mach_time.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

int
main(void)
{
	mach_timebase_info_data_t tb;
	struct timespec r0, r1, m0, m1;

	mach_timebase_info(&tb);
	for (int round = 0; round < 3; round++) {
		clock_gettime(CLOCK_REALTIME, &r0);
		clock_gettime(CLOCK_MONOTONIC_RAW, &m0);
		uint64_t a0 = mach_absolute_time();
		sleep(2);
		uint64_t a1 = mach_absolute_time();
		clock_gettime(CLOCK_MONOTONIC_RAW, &m1);
		clock_gettime(CLOCK_REALTIME, &r1);
		double dt_mach = (double)(a1 - a0) * tb.numer / tb.denom / 1e9;
		double dt_mono = (m1.tv_sec - m0.tv_sec) + (m1.tv_nsec - m0.tv_nsec) / 1e9;
		double dt_real = (r1.tv_sec - r0.tv_sec) + (r1.tv_nsec - r0.tv_nsec) / 1e9;
		printf("tbprobe: timebase %u/%u, sleep(2): %llu mach ticks = %.4f s by the timebase, monotonic_raw %.4f s, "
		    "realtime %.4f s, ticks/s by monotonic %.0f\n", tb.numer, tb.denom, (unsigned long long)(a1 - a0), dt_mach,
		    dt_mono, dt_real, dt_mono > 0 ? (a1 - a0) / dt_mono : 0);
		fflush(stdout);
	}
	return 0;
}
