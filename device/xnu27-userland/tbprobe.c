/*
 * tbprobe: what time looks like from user space on the lapis iOS 27 port (device/lapis_ios27_plan.md, k33/k35).
 * The audio HAL plug-in keeps up at ~0.69 of real time with the clocks right (k33): this measures how late
 * short timed waits wake -- mach_wait_until() 10 ms ahead, 200 times, as an ordinary thread and as a real-time
 * (time constraint) one like the HAL's I/O thread. Then, every 5 s for 4 minutes, SpringBoard's ringer state
 * (com.apple.springboard.ringerstate: 1 ring, 0 silent) and its lock state, when they change (k40: system sounds
 * played once and then no more).
 */
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <notify.h>
#include <stdio.h>
#include <unistd.h>

static mach_timebase_info_data_t tb;

static double
ms(uint64_t ticks)
{
	return (double)ticks * tb.numer / tb.denom / 1e6;
}

static void
lateness(const char *what)
{
	uint64_t period = (uint64_t)(10e6 * tb.denom / tb.numer), sum = 0, worst = 0, best = ~0ULL;
	unsigned over1 = 0, over3 = 0;

	for (int i = 0; i < 200; i++) {
		uint64_t deadline = mach_absolute_time() + period;
		mach_wait_until(deadline);
		uint64_t late = mach_absolute_time() - deadline;
		sum += late;
		worst = late > worst ? late : worst;
		best = late < best ? late : best;
		over1 += ms(late) > 1.0;
		over3 += ms(late) > 3.0;
	}
	printf("tbprobe: %s: 200 waits of 10 ms: late by %.3f ms on average, %.3f .. %.3f ms, %u over 1 ms, %u over 3 ms\n",
	    what, ms(sum) / 200, ms(best), ms(worst), over1, over3);
	fflush(stdout);
}

int
main(void)
{
	mach_timebase_info(&tb);
	printf("tbprobe: timebase %u/%u\n", tb.numer, tb.denom);
	lateness("ordinary thread");
	thread_time_constraint_policy_data_t rt = {
		.period = (uint32_t)(10e6 * tb.denom / tb.numer),
		.computation = (uint32_t)(1e6 * tb.denom / tb.numer),
		.constraint = (uint32_t)(5e6 * tb.denom / tb.numer),
		.preemptible = 1,
	};
	kern_return_t kr = thread_policy_set(mach_thread_self(), THREAD_TIME_CONSTRAINT_POLICY, (thread_policy_t)&rt,
	    THREAD_TIME_CONSTRAINT_POLICY_COUNT);
	printf("tbprobe: time constraint policy: %d\n", kr);
	lateness("real-time thread");
	lateness("ordinary, again");
	{
		int ring = -1, lock = -1;
		uint64_t last_ring = ~0ULL, last_lock = ~0ULL;
		notify_register_check("com.apple.springboard.ringerstate", &ring);
		notify_register_check("com.apple.springboard.lockstate", &lock);
		for (int i = 0; i < 48; i++) {
			uint64_t r = ~0ULL - 1, l = ~0ULL - 1;
			if (ring >= 0) notify_get_state(ring, &r);
			if (lock >= 0) notify_get_state(lock, &l);
			if (r != last_ring || l != last_lock) {
				printf("tbprobe: at %d s: ringer %lld (1 ring, 0 silent), lock %lld\n", i * 5, (long long)r, (long long)l);
				fflush(stdout);
				last_ring = r;
				last_lock = l;
			}
			sleep(5);
		}
	}
	return 0;
}
