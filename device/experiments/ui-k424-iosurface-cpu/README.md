# K424: correct CPU read visibility of Mali-imported IOSurfaces

The normal public IOSurface read lock used by the GPU regression only returned
a seed; unlike the framebuffer's existing copy path, it performed no CPU cache
maintenance. In K416-reuse and K418–423, completed Store renders into reused
surfaces could be stale at this lock even when a full-size GPU copy was correct.
The same bounded operation on the CPU alias restored every defined failed case
in K423. K423's exact K205 backend did not change either this result or the
visible freeze. This patch fixes the demonstrated CPU alias defect rather than
adding another measurement-only boot. It is not a confirmed fix for Lock Screen
composition; the hardware test separately evaluates both outcomes.

On successful LapisGPU import, mark that IOSurface lifetime under its table
lock. On explicit entering read-only lock, skip CPU-only surfaces and opt-out
AvoidSync callers. Retain the object while synchronizing just its pixel
allocation outside the table lock. Reuse the existing clean/invalidate helper
and completion barrier (not a global flush); no additional GPU wait, no unlock
transfer, no changes to write locks, header bytes, GPU completion policy or
framebuffer presenter. A caller still waits its producer fence normally.
The marker remains until the surface lifetime ends and cannot leak to the
next object reusing that ID. IOSurfaces backed by external client memory are
not imported by this path. The marker adds no public or cross-object layout
change.

For this build, applied the patch in an isolated overlay over the verified
K419/K422 kernel objects, replacing only MiniIOSurface.cpo and LapisGPU.cpo.
Rebuilt the baseline from the original link list; every loadable section and
entry point matched the verified baseline. Compiled gate tests cover read,
write, AvoidSync, unlock and no GPU import. The emitted object contains the
scoped cache operation/barrier. The K422 staged ramdisks, modern Gallium,
kernel boot arguments, modem, Android payload, CPU fallback and unchanged
GPU self-test are retained. Do not judge GPU success from scope tests alone.
