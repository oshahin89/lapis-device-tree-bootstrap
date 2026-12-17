# K430 sustained presentation diagnostic

Use the [K429 hardware result](K429-result.md) as the visual and GPU
pixel baseline. K430 keeps the independent blend fix, the K424
IOSurface change, the K425 and K427 input changes and the exact K429
regression executable and Gallium dylib. The boot image changes the
framebuffer and Metal logging paths only.

- Metal logs a direct XR producer fingerprint after completion at
  most once per second throughout the session, from 82 s onward.
- The existing sampled swap trace and per-group waits run at most
  once every two seconds across the session. The framebuffer joins
  each selected swap to source XR pixels, the converted layer and
  the panel backing memory after copy. The post-copy tag concerns
  backing memory; it does not measure light output or prove scanout.
- The samples cover a grid. Equality means those sampled pixels
  match. A rotating SID is compared with its own prior sample.
  UIKit input and backlight records provide timing markers. A
  subsequent diagnosis should account for any sample gap or log wrap.
- The unmodified production behavior and the spare trace cadence
  keep this test directly comparable with K429. There is no new
  GPU wait, additional cache maintenance or shader cache reset.

Build with the K429 and prior local artifacts named in the handover.

```sh
D=device/experiments/ui-k430-sustained-present
O=$(mktemp -d "$PWD/artifacts/.gpu-k430-sustained-present.XXXXXX")
python3 "$D/build.py" "$O"
python3 "$D/summarize.py" --self-test
PYTHONDONTWRITEBYTECODE=1 python3 "$D/package.py" "$O"
(cd "$O" && sha256sum -c SHA256SUMS)
```

The K424 baseline relink reproduced every byte except the Mach-O
UUID. The kernel and Metal adapter compiled, the K429 test executable
matched byte for byte, and all 96 APFS entries were verified. The
only replacement APFS entry is the instrumented adapter. The verified
64 MiB candidate digest is
`ad974a5846d13d28daa05c3d70491e02ec3e779313006f3659d3667626227cc5`.

## Device validation

Start with a dedicated session without Safari. Use Home page swipes,
Settings and repeated app-to-Home transitions, leave the phone idle,
then exercise display sleep/wake. Allow at least ten minutes if the
display remains usable. If it freezes, continue a few visible gesture
attempts and one sleep/wake cycle and return to Android promptly to
preserve the transition in the ring. Record the last visible app or
screen and the sequence of actions. Capture and independently restore
and verify stock after each run. Repeat the sustained test on a
separate boot, adding Safari only after the general UI sequence.
Initial unlock or a short period of correct rendering is insufficient.
