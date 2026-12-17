# K439 display lineage and retained diagnostics

K438 confirmed functional touch, Home scrolling and call answering
while sampled display content continued alternating between stale
dark frames. K439 keeps that renderer as the comparison and adds
measurements. See the [K438 result](../ui-k438-gpu-controls/hardware-result.md).

## Three diagnostic changes

1. **Retain the result through a wrapped log.** The SWEETLOG writer
   recognizes bounded, numbered console records from the sampler
   supervisor. It snapshots 32 fixed 120-byte slots in padding of
   the existing header block, with marker K439REC1 at byte 32 and
   records starting at byte 64. It scans already published ring bytes
   once, including across split writes, and drops a partial record if
   the writer was overtaken. The original header version, offsets,
   ring capacity and partition range are unchanged. Matrix rows
   contain the requested bindings and, when produced, three pixel
   samples and both mismatch counts. Process rows retain monotonic
   seconds, raw wait status, spawn errors, timeout and skipped state.
   If a test exits before validating, its initial row stays pending
   and its terminal status is independently visible. No replay spam,
   storage layout change or new on-device file is needed.
2. **Measure native group allocation pressure.** The kernel records
   the last teardown summary and last page allocation failure in
   dedicated slots. Totals include created, destroyed and retired
   groups, unused tail pages and recycled single pages. The failure
   mask identifies ring, input, output, sync, suspend and protected
   suspend allocation failures as bits 0–5. The recycled count remains
   useful even when a multi-page request requires tail space. A small
   tail and large recycled count with a failed multi-page request
   supports exhaustion despite successful group teardown. Missing
   destroys or retirements instead direct attention to client
   lifecycle. This adds accounting and records to the same allocator.
3. **Join the display memory address to the swap.** At the existing
   sampled presentation points, reuse the established converted and
   panel-memory tags and add swap ID, surface, kernel time, mapped
   destination and staging addresses, and pitch. Swap ID is the
   submission sequence for that destination. The addresses are kernel
   mappings and can be redacted by kernel printf. They cannot be
   treated as the live controller's hardware address. This variant
   adds no pixel readback and issues no panel register writes. It
   may add slight logging overhead at sampled swaps.

The relink reconstitutes the archived K431 kernel except for UUID before
replacing `ufs.o`, `lapis_gpu.o` and `MiniIOMobileFramebuffer.cpo`.
The verified K438 APFS has exactly one changed path,
`/bin/lapis_content_test`. The adapter, Gallium, boot args, ADT, initial
ramdisk and Android tail were checked against the baseline. Modem and
CPU fallback code were preserved. Physical behavior awaits testing.

## Separate calibration and live trace

K439 should be tested with a short deliberate sequence of unlock,
Home scrolling and an incoming call. The ring keeps the diagnostic
summary even if the visible exercise runs long. Record approximate
gesture/call timing externally. If the first matched output after the
gesture has a new XR fingerprint but the expected drawable ID goes
missing or changes, instrument the swap/layer selection. If XR is
stale at the matching producer, trace the first RGBA16Float blur edge.
Trace-only points are encoder generation, draw ID, texture/view/BO
generation, plane and exact mip/layer, attachment actions, resolve
masks and dependency sequence. K439 does not expose actual live
sampled subresource or add an intermediate GPU readback.

A separate presentation control should submit four labeled, opaque
red/green frames at leisurely intervals on the existing framebuffer
path. Use a CPU-filled BGRA IOSurface first, then a GPU-rendered one
with the same geometry, cadence and layer actions. Independently
verify source pixels before submission and read a small converted and
destination sample after the same swap. A film of the display with
the expected sequence is the independent physical readout. A
correct changing source and final destination with a physically
stale screen would isolate the boundary after the memory copy. A
wrong source or converted pixel moves inspection earlier. Keep this
control and the calibrated live blur readback separate from K439
because both could perturb batching or replace the target scene.
The control is specified here and has no hardware result yet.

## Offline verification and collection

```sh
out=$(mktemp -d artifacts/.gpu-k439-display.XXXXXX)
bash device/experiments/ui-k439-display/build.sh "$out"
cc -std=c11 -Wall -Wextra -Werror device/experiments/ui-k439-display/test-retention.c -o "$out/test-retention"
"$out/test-retention"
```

The synthetic test exercises partial lines, invalid records and over
one ring of subsequent ordinary console output. The existing 4,198,400
byte LapisLab collection script captures both records and ring. Read
the fixed slots with `python3 -B device/experiments/ui-k439-display/read-retained.py PRIVATE_SWEETLOG`.
Keep the raw file and any addresses private.

| Delivery file | Bytes | SHA-256 |
|---|---:|---|
| k439-display-retentiona.img | 67108864 | 49eae65647220d5d03c08ebc0e59ba8a6fc8ffc46705c1c7084da8965fe0337f |
| k439-display-retentiona.img.gz | 26927581 | 95bdb2095ad323ef6b5d7fd1c0b08f8fc8dc9c883922c4dbdef5d93652a03f85 |
| k439-part-01.zip | 6732070 | 8de71e6be957c48b8b2477614aa8430108fa3bac2046fd8e20f9a439421b7f32 |
| k439-part-02.zip | 6732070 | 4af3ae7970a2c0ed39b6504108a0730a53e717d4c650df52a2ed91728eefc659 |
| k439-part-03.zip | 6732070 | c4a15cd41169cfa83706fd3696df664ef7517bffe97a3f153fdd1407674eb769 |
| k439-part-04.zip | 6732067 | 0d800fc8448b27510c51edbc34397f06010bfbf2c9487d5b5fbbde06439d5cd5 |
