# Stock MT6631 sleep-top table after PART2, December 6, 2026

The installed `conninfra.ko` runs, after `connsys_a_die_cfg_mt6878`'s
PART2 and the semaphore release, `connsys_wt_slp_top_power_saving_ctrl_adie6631_mt6878_gen`.
It programs the WT_SLP controller's MT6631 sleep/wake command table
at `0x18003004–0x18003068` (22 words: `+0x04` low five bits = 7,
`+0x10..0x28` = `a0c0 aa10 aa04 aa08 a080 a084 aa10`, `+0x30` =
`0x38200001`, `+0x34`/`+0x48`/`+0x68` = `0xffffffff`, `+0x50` =
`0x20200001`, the rest 0). Then it clears the A-die top clock
(`0x18003120` bit 0; Android reads `0x10`, the shim leaves `0x11`).

Stock power-on order (ops table, conninfra.ko `.data+0x24a0`):
clock buffer, co-clock, conninfra on, if-pinmux, chip ID, D-die,
SPI master (sleep-top ctrl), A-die cfg, AFE SW patch, AFE WBG cal,
subsys PLL init, low-power setting. LK already leaves the PLL words
(`0x18041004 = 0x32057`, `0x180410f4 = 0x03140521`) at the Android
values; the A-die path (reset, pinmux) was not done by LK, so the
end of A-die cfg and the WBG calibration pulses are unlikely to have
run before the shim. The shim has never read `0x18003004–0x68`.

[Android values, Wi-Fi on](../../captures/lapis_wifi_android_wtslp_2026-12-06.txt)
(read through `/proc/driver/conninfra_dbg`): all 22 words equal the stock
writes. Plain config registers; no semaphore was touched.

`LAPIS_WIFI_ADIE_SLEEP_TOP_PROBE` is the only change on top of the
hardware-tested `wifi-no-bss0-pair` tree (fresh PHY calibration,
passive channel 6, no CID 0x58 pair, delayed 0x8a). After the ID
matches `0x66318b01` and PART2 completes, it logs every incoming word,
writes the stock value where it differs and verifies the readback;
a mismatch returns through the Android warm reset. It does not touch
the top clock, WBG calibration or low-power setting. The options-off
rebuild matched the tested `wifi-no-bss0-pair` Image byte for byte.

- `artifacts/.wifi-adie-sleep-top/wifi-adie-sleep-top.img`
- SHA-256 `64cf487ffe6499338124bf5a95891ca42a348414d321018369f0e42ceeffc4ab`

Apply `sleep-top.patch` to the isolated `wifi-no-bss0-pair` shim and add
`-DLAPIS_WIFI_ADIE_SLEEP_TOP_PROBE` to its flags. Not flashed yet;
boot_a was verified stock before building.
