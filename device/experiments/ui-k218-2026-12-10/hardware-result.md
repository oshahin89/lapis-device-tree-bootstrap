# k218 hardware result, 2026-12-10

The flash was verified before reboot. SWEETLOG was read after Android
returned with a different boot ID. The ring contains 2,248,161 bytes
and k218 markers. Android completed boot; boot_a still matches k218.
No further flash or reboot was done to collect the log.

| Time since iOS boot | Observation |
| --- | --- |
| 36.330, 43.384, 50.407 s | Main thread waits on the unfair lock in Launch Services while Control Center filters modules. Concurrent worker enumerates the app database, enters the same context initializer, then waits synchronously in _LSCopyServerStore during reseed. |
| 58.634 s | Main thread running in IconServices/CFBundle, no longer in the previously sampled wait. |
| 60.633 s | First SpringBoard locked notification. backboardd reports four commits and four completions at its corresponding notification. |
| 62.655 s | First logged main queue response, after 32 missed checks. Unlock later registers zero missed checks. |

Local symbols resolve worker frames: CoreServices +0x1345ac (reseed
helper), +0x2b760 (_LSCopyServerStore), +0x1e54 (_LSContextInitCommon),
+0x2720 (Database::Context::_get), and +0x38878 (_LSDBEnumeratorGetNextObject).
The main thread is in the same initializer at +0x1cd4, in the locking path.
This is strong evidence of contention while fetching the Launch Services
store; the stack samples do not prove exact owner identity, reseed duration,
or the cause of later visible flicker. The nonfatal GPU 0x858 event occurred
later. Keep the raw capture out of Git.
