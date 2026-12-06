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
