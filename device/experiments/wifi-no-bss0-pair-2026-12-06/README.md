# Passive scan without the BSS 0 notification pair, December 6, 2026

The [stock runtime comparison](../wifi-rx2-fw-progress-2026-12-06/stock-runtime-command-order.md)
showed two successful ordinary scans with no nearby CID 0x58
suspend/resume commands. The old no-resume test dropped only the
resume; this variant omits both notifications. It keeps fresh PHY
calibration, passive channel 6 and the existing observation and
query path. The post-dispatch observer still waits to the normal
29 ms gate but does not send a resume. An unintended CID 0x58
through the common submit helper aborts into the existing warm
reset rather than changing BSS state.

TX slots are compacted, not left empty. BSS activation, its capability
checkpoint and scan keep wire sequences 0x38, 0x39 and 0x3a
respectively; the delayed capability query keeps 0x3c but its physical
slot is 1 instead of 3. Compile-time checks exercised the ring size,
relative positions and both sequence calculations. With the option
off, the raw Image matches the previous tested passive build byte for
byte. The new image pack was verified with the original Android
fallback. This tests the paired policy, not each command's individual
effect. No phone operation took place.

Patch is relative to the isolated passive shim from
`wifi-rx2-fw-progress-2026-12-06`. Replay with
`git apply --unidiff-zero` in matching scratch source. Exact flags
and existing private inputs remain beside the local artifact.

- `artifacts/.wifi-no-bss0-pair.b5hz5C/wifi-no-bss0-pair.img`
- SHA-256 `a78418a234198a631a67dcbeeccd286b513beb12162328dccb8b5065770ad6a8`

## Hardware result

[Sanitized capture](../../captures/lapis_wifi_no_bss0_pair_2026-12-06.txt).
Fresh PHY calibration and all seven pre-scan capability queries
passed, including preserved sequence 0x39 after activation. Both
omission markers appeared and scan TX retired. DIDX stayed at 6
with DDONE 0x20 and six offered RX2 slots in the first second.
No new RX completion or late SCAN_DONE appeared; the delayed 0x8a
retired at the expected compacted position (DIDX 2) with wire
sequence 0x3c but received no matched reply.

Omitting the notification pair did not cure this reproducible
failure; the pair is not necessary for reproducing it. Keep that
fact separate from hypotheses about stock scan initialization,
firmware command processing, and event routing. Prefer a targeted
stock-versus-shim comparison of initialization or command/event
paths over replaying unrelated telemetry or changing timeouts.

Stock boot_a was restored and hash-verified. Android completed
boot and Wi-Fi was enabled.
