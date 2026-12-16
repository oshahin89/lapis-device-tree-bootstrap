# K243 CPU renderer build

The GPU investigation is paused. This image uses the K243 diagnostic base, with
`lapisgpu=0` and `metal=1` removed from the iOS boot arguments so CoreAnimation
uses its CPU renderer. The command line was read back from the packed SWEETXNU
payload after repacking.

- Image: `artifacts/.xnu27-k243/package/k243a.img` (64 MiB)
- SHA-256: `7df712ec7578bfb65407ea5c6080c9b44b334931d3a158a1e84859dce4482322`
- Installer expects K242 image hash `4811e5d30d4e9b81cc069455f1e3269d4d69c1b8aa590bfac3037605d8a3d570` on `boot_a`.
- The image was assembled and its payload boot arguments verified. It has not been tested on the phone.

After the CPU-rendered build is booted, the next work is cellular data and calls.
See `artifacts/.xnu27-k243/package/README-termux.txt` for the install flow.
