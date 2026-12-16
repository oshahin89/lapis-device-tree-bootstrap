# k223: compare one surface at rendering and at display

Keep the k222 integrated trace: touch, lock state and queue response,
named rendering attachments and fences, swaps, source XR10, expected
conversion, converted RGB, and framebuffer RGB. Change no search assets,
shader code, display settings, or original render targets.

The Metal backend remembers a direct, full-screen 1242×2688 XR10
attachment of an executed draw/clear. After that batch's normal flush,
in the serialized submission section, it copies three 12×12 regions to
a private texture and fences the copy separately. Start no earlier than
85 seconds into boot; sample at most once per two seconds (four seconds
if the same surface repeats). The completion worker reads only the
scratch, reports its hash, surface ID, timestamps, submit-count change
and result in `tl: R`. No raw pixels are logged. The framebuffer adds
`tile` to its existing record, hashing the same original regions before
conversion. Both hash 432 packed words in the same tile/row/column order.

A jobs-positive probe is evidence of hardware submissions during the
copy window, not proof every copy took a GPU path: the Gallium operation
can route through a fallback. Zero jobs is explicitly inconclusive for
independent GPU visibility. The probe itself may affect timing or cache
visibility; retain k222 as a control if the behavior changes. Hashes are
sparse and compare boot-monotonic neighborhoods, not a shared exact frame
serial. Read errors and changing display content should be excluded from
stable-interval comparisons. `compare_tiles.py` brackets each probe with
nearby samples of the same surface; it separates success/difference by
jobs observed and lists unbracketed probes rather than filling gaps.

Host checks: both components built and both patches replay cleanly.
The only md1 file replacement is the Metal plugin; APFS metadata and
file content comparison passed across all 83 entries. The exact old
k222 payload was reconstructed; the new boot image round-trips and the
Android tail, md0, boot args, trailer and vbmeta are unchanged.

Hardware trial: unlock, swipe Home left/right as before, then tap
Settings. If frozen, swipe once clearly and wait about 10–15 seconds
before returning to Android with the cable attached. This is diagnostic,
not a fix; no hardware result at the prepare checkpoint.

Local k223 image SHA-256: d8483931effa7d0566a9a93343386af923ea3f7b616c424a88168502824fdda6
