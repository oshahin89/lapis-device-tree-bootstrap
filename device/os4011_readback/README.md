# Lapis boot_a after the OS4.0.11.0.XPPMIXM update (2026-12-06)

Read back from the phone's boot_a (active slot a) with root, 67,108,864 bytes,
SHA-256 `93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`
(the same hash the Wi-Fi Termux bundles check as stock). The image itself is
git-ignored (Xiaomi proprietary). Restore: `dd` it back to boot_a.

Dual images for slot a: `LAPIS_STOCK=device/os4011_readback/boot.img tools/lapis_dual_image.sh PAYLOAD OUT`.
