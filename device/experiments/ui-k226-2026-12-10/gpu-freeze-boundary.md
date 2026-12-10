# GPU-only follow-up: measured freeze boundary

No handset action. Reprocessed the k226 (GPU) and k227 (CPU control)
captures and checked representative Settings-path GPU captures.
These are sampled fingerprints, not exact onset or full-scene captures.

* k226 swap 127 (100.396724 s) was the last different XR sample. Swap
  128 (100.552648 s) began the 325-swap, 141.408275 s stable tail.
  Both alternating IOSurfaces yielded the same XR fingerprint from
  swap 129 onward; conversion expectation matched for the full tail.
  Presenter completion continued.
* In the first five seconds of that tail, 51 of 51 traced Metal
  completions had a successful fence. In the same window, all 51
  complete backboardd handoff records reported zero omitted draws or
  draw errors. There was one batch with 97 accepted draws, then 31
  with 17 and 19 with 16. Across the remaining tail 229 additional
  traced fence completions succeeded. K is logged after the fence
  wait, not simply when work is submitted. It still does not prove
  that any draw changed visible content.
* k222 repeat, k224 and k225 had a different repeated XR fingerprint
  at Settings opening but also kept retiring work. The k223 terminal
  trace stopped presenting altogether and is not that pattern. The
  k227 CPU control, with the same root image, continued changing
  sampled pixels through its final windows and had no observed hang.
* Fewer draws can be natural after a transition. This is not proof
  that important draws were dropped. Missing optional shader variants
  during earlier work remain possible, but there is no omission
  around this measured onset that would justify raising the global
  compile wait again. The nonfatal event recorded later cannot
  explain the first stable sample by timing alone.

Next discriminator: correlate a specific final-target submission
with the very same IOSurface in the presenter, recording backing
identity at each endpoint plus sparse raw content immediately after
the producer fence and after the existing presenter cache sync.
The current Q probes captured candidate BGRA sources, not this last
XR write. Do not equate matching SID/time alone with the same
backing instance, or a CPU sample with a GPU-side readback. If both
endpoint samples stay stale, follow the inputs and final pass first;
if the producer changes but the presenter does not, investigate
surface reuse and visibility. No global cache/shader tuning based
on this comparison. Keep Settings artwork investigation paused.
