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

## Hardware result

[Capture](../../captures/lapis_wifi_adie_sleep_top_2026-12-06.txt).
All 22 words were at hardware reset defaults at the handoff
(`+0x10..0x28` = `0xa001..0xa007`, `+0x30..0x48` = `0xfffffff1..7`,
`+0x50..0x68` = `1..7`, `+0x04` = `0xee01`), so the table really had
never been programmed. All 22 were written and verified. The MT6631
ID, eFuse, PART2 and the fresh PHY calibration (`0x81`) passed again.
Scan TX retired (`0xc4e80000`); RX2 stayed at DIDX 6 / DDONE `0x20`
with six offered credits, no new RX, no SCAN_DONE, no reply to the
delayed `0x8a`. WM samples moved into `0x009011b8–0x00901214` within
25 ms of the scan doorbell (the exception handler after an RF-SPI read
per the N10 snapshot). Stock boot_a was restored and hash-verified;
Android Wi-Fi enabled.

The sleep-top table is now known-stock but is not sufficient.
`consys_spi_clock_switch_mt6878` (26/64 MHz RF-SPI clock) is exported
but no vendor Wi-Fi/BT/GPS module imports it.

## Next: whole-block comparison against Android (read-only)

[Android blocks, Wi-Fi on](../../captures/lapis_wifi_android_conn_blocks_2026-12-06.txt):
conn_cfg `0x18003000–0x18003200`, AFE `0x18041000–0x1804113c`, RF-SPI
`0x18042000–0x18042320`; 384 readable words (26 holes read `0xdeadfeed`).
`LAPIS_WIFI_CONN_BLOCK_DIFF` (on top of the sleep-top image) reads
the same 384 words just before the SCAN_REQ_V2 doorbell and logs only
the words that differ, then runs the same scan. No writes.

- `artifacts/.wifi-block-diff/wifi-block-diff.img`
- SHA-256 `e04dadf8159f18bc47edd69bb902639f1a4ab042fd2dd42034cea4ae3d0a4dd8`

## Block diff on hardware

[Capture](../../captures/lapis_wifi_block_diff_2026-12-06.txt). 384 words
compared just before SCAN_REQ_V2, 17 differed. Using the stock register
map (MiCode `lapis-v-oss`, `connv2/platform/mt6878/include/CODA/conn_rf_spi_mst_reg.h`):

| Address | Shim | Android | Meaning |
| --- | --- | --- | --- |
| `0x18003120` | `0x11` | `0x10` | A-die top clock still on (stock turns it off after A-die cfg) |
| `0x18003128` | `0` | `1` | WT_SLP (unknown field) |
| `0x18041020` | `0x6dd42d36` | `0x6dd40d33` | AFE, small field differences |
| `0x18042050` | `0xb080` | `0xb084` | last TOP SPI address (live) |
| `0x18042060/64` | `0xafff`/`0` | `0xa084`/`0xffffffff` | SPI_SLP_ADDR / SLP_WDAT |
| `0x18042078` | `0x64051326` | `0x64051426` | THM_RDAT (thermal, live) |
| `0x18042094` | `0x00080000` | `0x08000000` | SPI_STA1 |
| `0x18042300–0x320` | all 0 | table, CTL `0x1ff` | SPI_MCU_RECORD (last 4 MCU SPI writes; debug) |

The recorder is only a debug aid, but it is set by stock
`connsys_low_power_setting_mt6878_gen` (MiCode `mt6878_pos_gen.c`), whose
other writes the shim never did: CFG_ON PWRCTRL0/OSC/RC_CTL, bus timeouts
and DCM, the RF-SPI clock source (CLKGEN `0x18012038`: BPLL/13) and the
rfspi_2 SW clock mode (`0x18012034`), and a 1024-word **cmdbt** sleep/wake
program copied to SYSRAM `0x18050000` with fetch start `0x18050200`
(`0x18011050`). Then it puts conn_infra under hardware sleep control.

## Next: low-power-setting and cmdbt diff (read-only)

[Android values](../../captures/lapis_wifi_android_low_power_regs_2026-12-06.txt)
for the 26 written registers and CLKGEN `0x18012000–0x94` (64 words).
`LAPIS_WIFI_LPS_DIFF` (on the block-diff image) compares those 64 words
with Android and the 1024 SYSRAM words with the stock cmdbt array just
before SCAN_REQ_V2. No writes.

- `artifacts/.wifi-lps-diff/wifi-lps-diff.img`
- SHA-256 `59adafba1d165a010e68dd3d3ae3dfe607f7e048f1509e94ba0972ba67742801`

## Low-power-setting diff on hardware

[Capture](../../captures/lapis_wifi_lps_diff_2026-12-06.txt). 34 of 64
words differ from Android, e.g. RF-SPI clock control `0x18012038` =
`0x05050000` (Android `0x05050050`: BPLL, div-13 enable), OSC_CTL_0
`0x18001300` = `0x00979628` (Android `0x00080706`), all four RC_CTL_1
words `0x32656428` (Android `0x02080706`), CMDBT fetch start `0x18011050`
= 0 (Android `0x00050200`), bus timeouts unset, HOST_CSR sleep count 0.
All 1024 SYSRAM cmdbt words differ from the stock program (random
contents). The stock low-power setting has never run on the shim path.
Stock boot_a was restored and hash-verified; Android Wi-Fi enabled.

## Next: replay the stock low-power setting

`LAPIS_WIFI_LOW_POWER_SETTING` replays `connsys_low_power_setting_mt6878_gen`
statement by statement, generated from MiCode `mt6878_pos_gen.c` (RC-mode
branch, as Android: [ops](low-power-setting-ops.txt)), after the verified
MT6631 ID / eFuse / PART2 / sleep-top and before WFSYS. It leaves out the
last two writes (PWRCTRL0 bits 6 and 0, hardware-controlled conn_infra
deep sleep): the shim never wakes conn_infra through HOST_CSR `0x180601a0`.
The read-only diffs stay in the image and show what remains different
just before SCAN_REQ_V2.

- `artifacts/.wifi-lps-apply/wifi-lps-apply.img`
- SHA-256 `1ad093c350c8609eaa58ce751fcdcb32041eb5c086b9ca16729e7caf142c7570`

## Low-power setting replay on hardware: first SCAN_DONE

[Capture](../../captures/lapis_wifi_lps_apply_scan_done_2026-12-06.txt).
All 64 replay steps ran; the cmdbt program verified (0 mismatches), RF-SPI
clock `0x18012038` = `0x05050050`, CMDBT fetch `0x00050200`. Fresh PHY
calibration `0x81`. Before SCAN_REQ_V2 the low-power diff was down to 5
words (PWRCTRL0 bits 6/0 left out on purpose, RGU_ON bit 7, light-security
bit 7, debug AO high half, CLKGEN `0x1801200c` bit 0 -- later runtime
changes) and the cmdbt diff to 0.

**The passive channel-6 scan completed**: six new RX completions, a matched
SCAN_DONE (state `0x00040701`, 5 beacons), WM stayed at the idle PC
`0x00901424` with no exception, and the delayed `0x8a` query matched with 25
elements (late SCAN_DONE also seen). This is the first completed Wi-Fi scan
from the shim. No network names or addresses were logged.

The missing piece was stock `connsys_low_power_setting_mt6878_gen`
(most likely the RF-SPI clock source / cmdbt sleep-wake program the WM
firmware's RF-SPI access depends on); it is not yet isolated to a single
write. Stock boot_a was restored and hash-verified; Android Wi-Fi enabled.

Working set for the scan (on the `wifi-no-bss0-pair` baseline): stock A-die
pinmux, MT6631 ID + eFuse + PART2, sleep-top table, low-power setting
(without the hardware deep-sleep bits), fresh PHY calibration.
