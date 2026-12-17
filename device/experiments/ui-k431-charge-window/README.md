# K431 charging-window trace

K430 reproduced the persistent freeze during the Lock Screen charging
transition with Safari closed. The operator has seen this transition
freeze before and usually avoids it by disconnecting the charger.
The trace confirms repeated compositor pixels in this run. It does
not establish a dependency on charging.

## K430 evidence

The complete capture contains 2,983,168 payload bytes, 435 flushes,
and no wrap. Stock boot_a was restored and independently read back
against its original SHA-256. All six isolated children exited zero.
The eight Store/DontCare cases ran with 16 defined Store consumer
reads matching. The native controls, live draw/blit, and 12 R32Float
writer phases passed. The K427 SIGSEGV did not recur.

Charging was present at the initial kernel battery report. There is no
monotonic charger edge or charging-animation callback in this build.
The existing sampler reads VBUS every five seconds and prints only the
first three successful readings. The SpringBoard charging-ring method
hook also declined to patch an unexpected address. This records a
hook mismatch, not a diagnosis of the charging visual.

Boot-relative timeline:

| Time | Observed result |
|---|---|
| 78.351 s | SID 3 has a different pre-conversion tag, `18516a55`. |
| 80.774 s | SID 1 still has the earlier pre-conversion tag `ae4d838f`. |
| 81.677 s | SID 3 has its later repeating tag, `6b3a08ce`. |
| 82.459 s | Completed producer commit `82113758` reads `a9196074` for SID 1. Swap 102 reads the same source tag after group 1 sequence 74 succeeds. |
| 82.483 s | Swap 102 records converted BGRA `cf525e0a` and panel backing memory `61fd7d77`. |
| 113.919 s onward | UIKit receives main-thread gestures; Cover Sheet and Home views appear in later hit tests. |
| 212.740 s | Swap 1233 joins SID 3 producer/source `6b3a08ce` with converted `2490c2d2` and panel `323cf8bd`. Group 1 sequence 1779 succeeds. |
| 277–288.941 s | Power-off and power-on are logged. Tags stay the same across wake and subsequent gestures. The last joined sample, swap 2085, has sequence 4127. |

All 91 joined swaps repeat the same three tags for each respective
SID, with 89 same-SID comparisons and zero observed changes. Full
producer hashes also repeat from the first samples showing the final
images, including SID 3 at 82.597 s and SID 1 at 91.267 s. BackBoard
reports 1,800 command buffers, 37,674 draws, zero errors and zero
omitted pieces at its last periodic count. The familiar `0x858`
event is logged as nonfatal after the first joined sample. The trace
localizes the repeating image to the completed producer's XR surface
or earlier. It neither binds the charger animation to a specific
command buffer nor independently reads every GPU intermediate.

The visible XR targets stayed `&w4a`/552 with 9,984-byte rows. The
startup period also imports a SpringBoard `LA08` surface and a
full-screen BGRA surface. Their role in charging is unproven.
Early render and blend logs show both XR0 and auxiliary writes and
path-mask variants. Later full-screen trace shows RT0/RT1/RT2
formats 552/115/55. The observed transient specialization activity
does not explain persistent stale output after the normal completions.
Memory snapshots settle at six or seven surfaces and about 77 MiB of
surface memory. They do not expose every reuse or lifetime.
There is no `&w3r`, BGR10_XR, or format 554/555 match in K430. K429's
packed transition refusal is a separate confirmed defect that is not
recorded here. The charging-specific surface and exact failing draw
remain unresolved.

K220 and K226 produced repeated compositor source fingerprints during
ordinary Home use, and K222 did so during a Settings transition. Those
runs also had continuing successful fences. K429 initially showed
changing frames and froze later; its producer capture ended before
the freeze. K430 confirms the shared visible symptom and the old
upstream repetition signature under a separate reproduction condition.
Safari stays an independent investigation.

## Diagnostic and controlled runs

K431 marks each observed known VBUS change immediately before the
existing battery report. It reuses the already-read value, preserves
the five-second poll cadence, and changes neither battery policy nor
compositor behavior. Presentation sampling starts earlier and
temporarily increases during late startup or for eight seconds after
a detected edge. A separate bounded startup budget logs live
attachment and submission metadata. Producer samples and panel
backing reads retain their existing synchronization.

Use the **same K431 image** for the unplugged boot, hot-plug, and
charger-connected boot. Start with a sustained unplugged run and
ordinary app/Home transitions, Settings, idle and sleep/wake. Avoid
Safari and Computer USB power. If responsive, connect a wall charger
during a separate observed interval, note what is on screen, and
repeat an app transition afterwards. A separate cold boot with the
charger attached is the third condition. Record the last changing
screen, gesture, and sleep/wake outcome. Restore stock after each
capture. At most five seconds of detection delay is inherent in the
existing polling; the logged edge is the software report, not the
exact time of electrical contact.

```sh
D=device/experiments/ui-k431-charge-window
O=$(mktemp -d "$PWD/artifacts/.gpu-k431-charge-build.XXXXXX")
python3 "$D/build.py" "$O"
python3 "$D/compare-power.py" --self-test
PYTHONDONTWRITEBYTECODE=1 python3 "$D/package.py" "$O"
(cd "$O" && sha256sum -c SHA256SUMS)
```

The K430 baseline relink matched except LC_UUID; the trace kernel and
adapter compiled. The K429 standalone test, Gallium, and all other
APFS entries matched K430, with the instrumented adapter the single
changed file in the 96-entry inventory. The compare script passed its
offline checks and parsed all 91 joined K430 swaps. The cache key,
IOSurface, coverage binding, pass boundary, live texture and shader
wait host regressions passed.

Verified 64 MiB image SHA-256:
`375d267c2e310774e653432c3fb6290a3f4f6ae53449c875d74cf24c2eb5b4b8`.
K431 hardware results are pending.
