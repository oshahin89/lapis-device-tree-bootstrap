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

## Matched-cache symbolication

The original and installed stripped cache have matching UUID and image
tables. Local symbols in the original cache resolve the previously
redacted frames in the same captured stack:

- Main thread: `CCSModuleRepository` filters Control Center modules by
  associated bundle availability, invokes
  `-[LSApplicationRecord initWithBundleIdentifier:fetchingPlaceholder:error:]`,
  then waits taking an unfair lock in `_LSContextInitCommon`, through
  `LaunchServices::Database::Context::_get`.
- Concurrent SpringBoard worker (lines 4182–4195): synchronous Foundation
  XPC reply wait under
  `__LAUNCH_SERVICES_IS_RESEEDING_ITS_DATABASE_AND_MAY_BLOCK__`.
  A separate ChronoServices extension-subscription worker also waited on
  XPC, but there is no evidence it owned the Launch Services lock.

This narrows the startup stall to a Launch Services database context
lookup during reseeding. The worker is a strong candidate, not a proven
owner: k217 did not record the lock word, the RPC destination, or the
worker's caller beyond the reseed helper. For a follow-up, correlate
Launch Services reseed entry/exit with lock-wait timestamps and capture
deeper worker stacks. Keep rendering and the shader cache unchanged.
