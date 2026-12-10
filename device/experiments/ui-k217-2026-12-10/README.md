# Lapis k217: lock-screen startup capture (2026-12-10)

Read-only capture after Android returned. The SWEETLOG ring had 1,977,187
bytes and k217 markers; no repeat boot, flash, or source changes were made.

- At 43.719 s, SpringBoard's main thread was in `__ulock_wait2` via
  CoreServices and ControlCenterServices (capture lines 4155–4168). The
  same path was still sampled at 30 s of unanswered checks (5269–5296).
- The first locked notifications arrived at 69.410 s in backboardd
  (6534, four Metal commits and four completions) and 70.152 s in
  SpringBoard (6718, 40 misses). The main queue answered after 42 missed
  checks (6964); it answered after unlock with zero misses (11084–11085).
- Other threads were waiting on synchronous XPC in the all-thread
  snapshot. The capture does not establish which thread owned the
  CoreServices lock, or prove that this startup delay explains later
  display flicker. A nonfatal GPU event (22375) was recorded much later.
- Next, identify the caller of the synchronous CoreServices lookup and
  the service it waits on before changing render or cache behavior.

Only these observations are checked in, not the raw hardware capture.
