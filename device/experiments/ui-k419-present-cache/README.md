# K419: present-path cache witness plus upstream trace in one run

K418 (c82a47e) froze but emitted no presenter-cache witnesses.
K419 uses the same XR geometry as the existing converter, including
surfaces advertising planes when the linear pixel range still meets the
converter's bounds. Read CTR_EL0.DminLine, accept 16–128 byte values,
validate the line-aligned extent of the chosen mapping, and log the
observed geometry once before trying the bounded reread. This removes
unverified gate assumptions without relaxing the real byte bounds.
The probe touches only the same 144 sample locations, not all rows.

Enable the already-built K416 passive path (metal_diag=1) in this same
boot, not K417's extra GPU readbacks. Attempt unlock/swap between 105 and
145 seconds from the iOS boot. Collect presenter gate/pairs, final-surface
fingerprints, input/attachment metadata, writeback masks, group fences,
and standalone regression from one retained SWEETLOG. If in-scope pairs
are unchanged while the image is frozen, inspect actual upstream inputs,
not another cache flush. If samples are missing or unstable, treat that
as inconclusive. If a one-off differing hash appears, check for concurrent
writes and seek repeatability before changing the permanent path.

Rebuilt the kernel using original K416-reuse link inputs except the
presenter object, checked SHA and exact reconstruction of the old
payload, and verified both ramdisks and Android tail are unchanged.
Boot arguments only enable passive tracing and spell the same debug
value in decimal. No modem, CPU fallback, or stock backup changes.
This is a diagnostic and not a claim of a Lock Screen fix.
