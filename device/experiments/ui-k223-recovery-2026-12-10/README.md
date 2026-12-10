# k223: GPU recovery wait, host-only follow-up

The complete k223 ring contains an explicit 10,000 ms dependency timeout,
with one outstanding timeline point, immediately followed by Mesa's
“Group became unusable, re-initializing context.” The subsequent render
stack is in that context's cleanup wait and the renderer never resumes.
The fault came approximately 3.7 s after the last presented frame. This
explains a failure to recover, not necessarily why frames first stopped.

In the local driver, the kernel returns an I/O error for a fatal group,
as distinct from a normal timeout. The IOKit bridge keeps that distinction,
but the userspace DRM shim's fence lookup collapses both replies to false.
The timeline wait treats false as still pending. Submit's 10-second limit
eventually expires; the Mesa CSF context cleanup calls the same path with
an effectively unlimited deadline, before terminating the group. The log
establishes the call sites, not the exact identities of all their fences.

Run `python3 device/experiments/ui-k223-recovery-2026-12-10/wait_witness.py`
to verify the current shader-independent wait implementation on the host.
It compiles the exact current shim wait logic with a fake clock and kernel
replies. A normal completion advances the point, a real timeout respects
the deadline, and a terminal error is retried 101 and 201 times for two
increasing fake deadlines. The script is a witness for current behavior,
not a test of a fix or an induction of a real GPU error.

A fix needs to preserve failed-vs-pending, terminate or retire the failed
group before its resources can be released, and handle its failed timeline
dependencies without reporting successful rendering. Simply shortening the
wait or signaling the failed fence as complete is not safe. The pending
point in the submit log should not be assumed to be the cleanup wait's
point. Watch for stale fences when a group slot is reused.

The existing k222 image passed its stored checksum, and its Gallium
library is byte-identical to k223's. If a hardware comparison is approved,
k222 can run the same Settings → Wi-Fi → notification panel → Home route
without k223's scratch-copy measurement and without building again. Its
previous test froze opening Settings so it did not provide that comparison.
No phone or boot partition was accessed in this follow-up.
