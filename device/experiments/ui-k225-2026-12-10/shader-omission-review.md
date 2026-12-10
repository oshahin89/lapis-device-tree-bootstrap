# Missing draws: code review after the k225 content test

The tested Metal source queues specialization of heavy fragment shaders
on two workers. The key is a mask-selected subset of the bound constant
buffer, plus the program generation. A ready variant is used immediately.
A new key or pending variant skips the draw. The same skip result also
covers a full 64-variant table. A failed compile removes its entry, so
a later draw can requeue it; an obsolete generation is not installed.
Current k225 logs don't label each skipped operation with its cause.

The caller replaces that operation with the pass's clear path; it does
not retain the original draw for replay. The worker caches the compiled
variant, but does not invalidate or redraw a Core Animation frame.
A future frame is only fixed by this mechanism if the caller records the
draw again with a usable matching variant. Neither a successful fence
nor a cached compiled variant tells us that happened.

| Capture | Logged cumulative omissions just before / during entry burst | Visible Settings entry |
| --- | ---: | --- |
| k222 repeat | 13 / 136 | No |
| k223 | 13 / 118 | Yes |
| k224 | 12 / 113 | No |
| k225 | 21 / 147 | No |

The worker counters are per backboardd process and emitted only at sampled
completions. They cannot be subtracted to infer a particular surface's
missing commands. The separate per-batch H records establish 84 and 85
omissions on the large-target transition batches in k224/k225. No
explicit refused shader compilation appeared in these four captures.
That does not distinguish pending vs table-full per draw. The successful
k223 entry already shows that omissions in general are insufficient to
explain a persistent freeze.

## Single-variable test worth doing next

Preserve k225 trace and default behavior for all other passes. For the
backboardd full-size shared BGRA target path only, give a pending variant
one short, shared wait budget per command buffer, outside GPU and submit
locks. Do not turn specialization off: historical full shader compilation
can itself stall the render thread for many seconds. Do not replay after
submission; the render pass's ordering and buffer lifetime would then
change. Avoid a separate full timeout for every omitted draw.

Use a completion notification and recheck the same key and generation
while waiting; do not keep an array-entry pointer across the wait. Timeout,
compile failure, full table or stale generation retain the existing skip
path and get separate counters. Do not change driver recovery, cache
policy or GPU readback. Success requires reducing pending omissions on
the transition batch and seeing Settings visibly open in repeated trials.
If omissions drop but the same image persists, prioritize actual shader
texture binding/store and the recurring nonfatal CS event over more
generic frame tracing. This is a proposed comparison, not a built fix.
