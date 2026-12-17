# Exact K425 replay with warm shaders

The operator saw a black panel. Full SWEETLOG preserved locally:
4,198,400 bytes, unwrapped, 455 flushes, 2,757,899 payload bytes and 29,096
lines. Verified stock boot_a by full partition readback.

This was not an iOS startup failure. SpringBoard reached Home/Dock hit
tests, BackBoard initialized its GPU compositor, and the XR-to-BGRA
presenter logged beyond 1,200 conversions. No SpringBoard or BackBoard
signal exit or watchdog occurred in this capture. The repeated early AS2
fault and later nonfatal 0x858 also occurred in the original K425 run.
The old standalone test passed 16 defined first reads, exit 0.
The K427 test's separate SIGSEGV remains unresolved.

Both runs executed the same image, but original loaded persistent state
367 and replay loaded 369, then saved 370. We cannot reconstruct generation
367 from the available slots. The replay had warm serialized NIR, at least
747 reported hits in a late cache summary. Both scans had stable, equal
before/after samples with the existing scoped cache operation (13 original,
15 replay). The replay's 190 successful completion fingerprints settled
at bb6f4f2b and f3221845, not the original 7afd96e5 and e60fa3fd.
Sampled BGRA frames late in the original showed 13,044/13,104 nonblack
pixels with center ff374931. In the replay they alternate between zero and
72 nonblack samples, center ff000000 in both cases. Repeated replay XR
samples have center ffff004e00660054, converting to opaque black as expected
from the near-zero RGB words. The sampled scene is nearly black *before*
panel scanout; a failed boot or backlight-only issue cannot explain that
observation. It does not prove what first changed in the GPU/compositor,
nor which persistent state or timing variable is responsible.

Cold step: use the exact original image and an offline copy of current
generation 370 with only identified shader-cache payloads omitted, retaining
cache directory metadata and byte-identical remaining records, including
preferences and other state. Both input archives must be private, CRC-valid
and restorable. The inactive slot uses an invalid-header, payload, verify,
finalize-header sequence; original active warm slot is never written by the
installer. This targets the reserved state archive, not APFS, Android's
filesystem, the modem, or a GPU cache. Later iOS may rotate its normal
state saves, which is why both original archives are kept offline. Perform
a separately verified cache-only restoration if isolation adds no value.
Cold result and compile counters are hardware evidence still to collect.

Verified setup: original generations 369 and 370 validated by full payload
and header checksums. Staged generation 371 to the inactive reserved slot,
omitting 2,186 cache files, then verified the complete body and finalized
header by block readback. The warm slot header remained byte-identical.
Reflashed and independently verified the exact K425 boot image. Android is
still running; no cold iOS run or compiler result has been observed yet.
No persisted K427 content-test crash report was found in generation 370;
the console-only SIGSEGV cannot be attributed to a particular instruction.
