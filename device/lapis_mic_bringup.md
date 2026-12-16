# Lapis microphone bring-up

## Android mixer snapshot, 2026-11-27

The user recorded on Android while `tools/lapis_android_mic_snapshot.sh` took
one baseline and eight ten-second snapshots. All 733 mixer controls were read
in each snapshot. Sample 1 matched baseline; samples 2–8 consistently differed
in 16 controls. The diagnostic captured mixer and ALSA metadata, not PCM.
The script found no readable capture `hw_params` paths, so the sample rate,
format and capture endpoint are not established by this capture.

| Control | Baseline | Recording |
| --- | --- | --- |
| `adsp_capture_sharemem_scenario` | Off | On |
| `UL9_CH1 ADDA_UL_CH1`, `UL9_CH2 ADDA_UL_CH2` | Off | On |
| `UL_CM1_CH1 ADDA_UL_CH1`, `UL_CM1_CH2 ADDA_UL_CH2` | Off | On |
| `CM1_UL_MUX` | `CM1_2CH_PATH` | `CM1_16CH_PATH` |
| `PGA1 Volume`, `PGA2 Volume` | 4, 0 | 1, 1 |
| `dsp_captureul1_runtime_en`, `dsp_captureraw_runtime_en` | Off | On |
| `MISO0_MUX`, `MISO1_MUX` | `UL1_CH1`, `UL1_CH2` | `UL1_CH2`, `UL1_CH1` |
| `DMIC0_MUX`, `DMIC1_MUX` | `DMIC_DATA0`, `DMIC_DATA1_L_1` | `DMIC_DATA1_L_1`, `DMIC_DATA0` |
| `ADC_R_Mux` | Idle | Right Preamplifier |
| `PGA_R_Mux` | None | AIN2 |

The settings indicate an AIN2/right ADC path and active DSP capture in this
Android recording session. They do not establish the physical microphone's
location, register values, sample format, whether the DSP is strictly required,
or the sequence needed for an independent XNU implementation.

An independently published [MT6369 codec driver](https://github.com/mt6878-devs/android_kernel_device_modules/blob/034b70b1cbe1bb56f134bcb9d462daaec89aec7b/sound/soc/codecs/mt6369.c)
for the MT6878 family associates the same right ADC and PGA mux names with
registers described in its [MT6369 header](https://github.com/mt6878-devs/android_kernel_device_modules/blob/034b70b1cbe1bb56f134bcb9d462daaec89aec7b/sound/soc/codecs/mt6369.h).
It is a useful cross-check, not proof this device uses identical board wiring
or initialization. The next diagnostic captures Android regmap/clock events
through a private trace instance around record start and stop. Only after
matching the device's own trace and identifying a safe sample path should an
opt-in XNU microphone probe be attempted.

The current iOS HAL code can ask for `/dev/hakios-mic`, but Lapis does not yet
implement that device; missing input is padded with silence. Speaker playback,
CPU rendering and persistent audio should be preserved during microphone work.

## Android register trace and XNU probe preparation

The user's private trace had 15,105 entries in the buffer and 15,105 written.
Around 1213.66–1213.70 seconds, writes from the audio capture thread reached
the `0-05` regmap and the MT6878 AFE; around 1230.79 seconds related settings
were reversed. The saved Android boot log identifies `0-05` as chip ID `0x69`.
The codec writes include `AUDENC_ANA_CON2/3` (`0x250a/0x250b`), microphone
bias (`0x2519`), and the UL digital control (`0x238b`). The trace records writes
but not initial values or all hardware state, so it is not a replay script.

The Android AFE writes identify VUL9 base/end `0x11059000..0x110643ff`, then
VUL9 control at `0x4f30`. This observed region overlaps all 8,064 bytes of the
existing XNU speaker ring at `0x11060000..0x11061f7f`. Android's captured
address range must not be reused concurrently with that ring. Buffer allocation,
cache coherency, the producer/consumer cursor, overrun handling, routing and
format require separate design. `tools/lapis_mic_trace_analyze.py` summarizes
the relevant writes and reports overlap without exposing audio samples.

The Lapis runtime device tree gives audio SRAM as `0x11059000..0x11064fff`.
`0x11059000..0x1105cfff` is a 16 KiB capture candidate outside the XNU speaker
ring and inside the range Android used for VUL9. At 48 kHz stereo with
32-bit slots it wraps in about 42.7 ms. Ownership and address acceptance
still require validation before mapping it for capture.

The traced VUL9 control value `0x100a49` has sample-rate field `0xa` in bits
8–12. The independently published MT6878 driver maps that encoding to 48 kHz
([control mapping](https://github.com/mt6878-devs/android_kernel_device_modules/blob/034b70b1cbe1bb56f134bcb9d462daaec89aec7b/sound/soc/mediatek/mt6878/mt6878-afe-control.c),
[rate constants](https://github.com/mt6878-devs/android_kernel_device_modules/blob/034b70b1cbe1bb56f134bcb9d462daaec89aec7b/sound/soc/mediatek/common/mtk-base-afe.h)).
This is an inference about that hardware capture stage; the app-facing format
and channel packing were not measured.

The same `0x100a49` has HD mode 1 and stereo mode selected. In the published
MT6878 FE implementation, with 32-bit memif support enabled and the VUL9
descriptor's default `hd_msb_shift`, this is consistent with `S24_LE` in
32-bit slots. It is not proof of the byte alignment or microphone channel on
this device. `lapis_mic_pcm.h` offers explicit candidate converters for
S16LE stereo and low-justified S24LE-in-32 stereo; host checks cover signed
extremes, channel selection, capacity and incomplete frames. Neither
converter is attached to hardware until the actual sample packing is checked.

The same control value has the published `VUL9_ON` bit 28 clear. The change
from `0x100a48` to `0x100a49` changes bit 0 (HD mode), not bit 28 (enable).
Do not interpret that pair as proof that the AP enabled VUL9. The trace records
Linux regmap writes, not necessarily direct MMIO or DSP writes. The observed
`hd_mode=1`, together with the generic FE driver's format mapping, is not
enough on its own to prove the app-facing PCM format or sample packing.

The trace also shows the SoC UL0 source control at `0xbd0` changing from
`0x60400` to `0x60401` during capture and back on stop; the published MT6878
driver identifies bit 0 as the UL source enable. The recorder also configures
the PMIC audio serial interface before enabling the codec UL source. These
observed transitions are useful evidence, but neither they nor a raw replay
establish the complete clock, pin, DMA or calibration state.

In the captured runtime device tree, the audio clock and data MOSI pins are
164 and 166, and data MISO0/MISO1 are 170 and 171; each `on` pinmux uses
function 1. An Android boot log reports MTKAIF calibration phases 2 and 2 for
that boot. Those values and pin settings do not prove the current iOS boot
retains the same calibration or electrical pin configuration.

The Android trace also records the UL0 ADC clock enable and an MT6363 VS1
vote (`0-04`, `0x189b`) immediately before capture, with matching teardown
(`0x189c`). Confirm both dependencies before enabling the ADC from XNU.
`lapismicsnapshot=1` adds a one-time read of pinmux, MTKAIF, ADDA UL0 and VUL9
configuration after speaker-side AFE clock setup. It can be used in the same
boot as the PMIF probe and does not read sample memory.

`lapismicdmacheck=1` adds a one-shot digital DMA check on that same worker
after DL0 starts. The published MT6878 interconnect routes DL0 to VUL1, so
the check uses that route and a dedicated 8 KiB window at `0x1105b000` to
isolate DMA from codec initialization. It checks that the overlapping engines
seen in the Android trace are idle, checks configuration readback, and reports
cursor bounds and how many SRAM words the engine replaced. It restores the
tested DMA and routing registers after confirming the engine is stopped. It
reports counts only and clears the test buffer. This still needs on-device
validation and does not establish that VUL9 receives microphone input.

The existing XNU speaker worker initializes shared AFE control registers on
each speaker restart and turns parts of the output path off after inactivity.
An input implementation must coordinate shared clocks and AFE ownership with
that worker; blindly replaying Android's start/stop writes could disrupt audio
output even if a separate capture buffer were selected.

On the first XNU read-only probe boot, the user confirmed working speaker and
volume buttons. The log identified MT6369 software ID `0x69` and successfully
read all ten requested codec registers; `0x250a`, `0x250b`, and `0x2519` were
zero. This establishes register reachability at idle, not ADC operation or
capture. The probe performs its reads on the key polling thread to serialize
the existing PMIF channel; any future independent microphone worker needs a
shared PMIF transaction lock or another verified coordination mechanism.

The published MT6369 DAPM routes explicitly require `ADC_L_EN` when using
`ADC_R`, even for the right-input route. That matches captured writes to both
left and right analog controls. A right-input bring-up must account for this
dependency and check it against the device's clock, bias and speaker state.

## Next implementation boundaries

1. Provide serialized PMIF transactions for the keys and microphone paths,
   with bounded timeouts. Do not replay the Android register stream verbatim:
   regmap writes omit reads, prior state, and work done by the DSP.
2. Manage shared AFE power and clocks across input and output. The current
   speaker worker can reset shared controls when it starts; input and output
   cannot safely own those controls independently.
3. Establish an independently owned, DMA-accessible capture buffer with
   known cache behavior and a hardware write cursor; do not use Android's
   overlapping VUL9 range. Bound and detect overruns.
4. Determine channel layout and sample representation before converting to
   the HAL's 48 kHz mono signed 16-bit nonblocking input contract. Missing
   samples must be zero-filled, not stale memory.
5. Test microphone enable/disable, repeated capture, volume buttons and
   simultaneous speaker activity. Initial diagnostics should report state and
   counts without saving or transmitting microphone recordings.

`device/xnu-lapis/driver/lapis_pmif.h` contains a hardware-independent
single-byte PMIF transaction core. Its host check exercises normal reads and
writes, stale-valid handling, invalid inputs and bounded timeout paths under
address and undefined-behavior sanitizers. The keys driver now prepares a
shared mutex and exposes a serialized read adapter; if lock allocation fails,
external access is refused and key polling retains its original fallback.
The opt-in `lapispmifcheck=1` starts a second thread that reads the codec ID
100 times while key polling runs. This is prepared source, not yet validated
on the phone. A shared masked update now holds the mutex across read, write,
and readback of stable configuration fields. It is not called by a live
driver yet; a failed or timed-out write has an unknown hardware outcome.

A timed-out write has unknown hardware outcome, and an idle controller alone
does not prove codec acceptance: stable fields must be read back when a later
hardware experiment makes that safe. Any future read/modify/write operation
must hold the same mutex for the complete sequence.

`lapis_mic_queue.h` is a bounded mono S16 queue for the existing HAL contract.
Its host test covers ordering, wraparound, overflow, short reads and erasure.
It is not yet connected to DMA or a device node; hardware sample format,
permissions, lifecycle and concurrent speaker ownership remain to be solved.
The base image's `com.apple.mediaserverd` launchd plist specifies
`UserName = mobile`, so a future input device cannot assume it opens as root.
The effective UID, sandbox behavior and a restrictive access policy still need
verification before exposing actual microphone samples.

`lapis_mic_cursor.h` prepares generic read-side DMA cursor accounting with a
guard region, wrap handling, a maximum per-poll advance and a fail-closed
polling deadline. Its host test covers boundary and error cases. The caller must
verify the real DMA sample rate and format, choose a deadline shorter than a
full ring traversal, copy
offered spans immediately and provide memory ordering; the helper alone cannot
prove that the pointer or samples are valid on this hardware.

`lapis_mic_pipeline.h` combines the cursor guard, candidate PCM conversion,
mono queue and error handling into a hardware-neutral pipeline. It wipes the
queue on a cursor fault and does not register a device or start hardware.
The host-only `mic_pipeline_check.c` feeds it a simulated wrapping DMA ring in
S16LE and S24LE-in-32 and exercises ordering and a late-poll failure. This is
a synthetic software test: no codec, physical DMA, app permissions, hardware
synchronization or real microphone capture has been verified by it.

Run all software-only checks together with
`tools/lapis_audio_probe/run_host_checks.sh`. They build with address and
undefined-behavior sanitizers and do not require a phone or retain recordings.

`mic_live_check.c` prepares an optional app-independent on-device check for a
future `/dev/hakios-mic`: after a 60-second delay it reads for up to two minutes
and reports only frame counts, nonzero counts, peak and errors, wiping each
temporary buffer. It saves no PCM. The optional aggregate-report ioctl is a
proposed contract and has no kernel implementation yet; stderr capture and
on-device timing still need validation. This direct device check cannot prove
AVAudioSession routing or real app recording.

MT6363 key polling already uses PMIF SWINF channel 2. A separate microphone
thread using that channel without synchronization could corrupt transactions.
The opt-in `lapismicprobe=1` preparation performs only codec register reads,
once on the existing keys thread. It avoids AFE MMIO until the clock state
is established. It
must first be compiled and validated on-device; it does not enable the ADC,
create `/dev/hakios-mic`, or prove microphone capture.

The combined diagnostic image arms a single capture request with
`lapismiccapture=1`. Holding both volume keys for about one second queues the
request. The AFE owner services it while playback is idle. It configures the
MT6369 and VUL9, checks DMA cursor bounds, reports per-channel peak and nonzero
counts, and restores prior settings. The first ringtone playback can exercise
the separate DL0-to-VUL1 capture check in the same boot. If the codec or another
engine is busy, or power or register verification fails, the log identifies
the stage. A restoration failure stops the audio worker for that boot. This
image exercises microphone hardware in the kernel. Normal iOS app routing
through `/dev/hakios-mic` is a separate integration step.

The first combined boot confirmed the volume-key request and 100 concurrent
PMIF reads without failures. DL0-to-VUL1 replaced 766 SRAM words, and the
microphone VUL9 cursor delivered 216,784 words. Both microphone channels
were zero throughout. The cleanup reported success, VUL9 stopped, and
speaker playback restarted with no reported drops or I2C failures.

The next probe sets the codec GPIO_MODE7 transmit mux (the Android driver
uses CLR/SET aliases to obtain low bits 0x09). It also loads the observed AFE
MTKAIF1 receiver timing and ADDA UL0 coefficients. Register changes remain
subject to readback and rollback. Successful DMA alone does not establish
an active codec uplink.

The second hardware boot accepted the transmit mux, timing and filter changes.
The probe read 216,414 VUL9 words with zero in the analyzed low 24 bits of
both channels. Restoration and subsequent ringtone playback passed. The
next revision adds the codec driver's RC trim check and power retry for each
ADC, and reports full-word and low-24-bit nonzero counts independently.

The v3 retry log confirms that holding both volume buttons triggered capture.
Both ADC trim registers (0x2512 and 0x2513) read 21, so neither needed a
power retry. VUL9 delivered 217,208 words, with zero nonzero samples in
both channels even when checking all 32 bits. The probe stopped DMA and
restored the registers, and speaker playback started again afterward.

The Android trace shows an MTKAIF receiver enable sequence that v3 replaces
with final register values: 0x1204 goes from 0xb8 to 0xb9, then both 0x1190
and 0x11f0 go from 0x00010000 to 0x80010000 before UL0 is enabled. Treat
this as a candidate to verify alongside MTKAIF and UL0 monitor readings.
The v3 log does not localize where the signal becomes zero.

The combined test applies that receiver sequence and checks the enable
readbacks. During the same two-second window, it counts activity at the pad,
selected MTKAIF monitor, UL0 channel 2 and both VUL9 channels. The buffer
starts with a marker so cursor movement can be distinguished from bytes
actually written by VUL9. The log contains counts and peaks, with no PCM
dump. A quiet or static MTKAIF status alone is inconclusive because the
monitor selector and protocol limit what it exposes.

The v4 hardware log shows that the volume chord triggered the probe and the
MTKAIF and UL0 enable readbacks passed. Both ADC trims stayed at 21. VUL9
replaced 216,250 inspected words, with no remaining markers and zero nonzero
words on either channel. All five sampled monitors stayed zero. This
confirms that VUL9 wrote zeros and does not distinguish a silent codec
uplink from a receiver or AFE routing issue. DMA stopped and register
restoration passed. The separate DL0-to-VUL1 check rewrote 752 words and
two subsequent speaker starts logged no dropped frames or I2C errors.

The MT6369 driver exposes an AIF output mux that can feed a generated signal
instead of the analog uplink (AFE_TOP_CON0, UL_SINE_ON). A bounded digital
test at that mux can check the codec-to-SoC link independently of mic bias
and ADC input. The SoC-side receiver and VUL9 would still have to pass the
generated signal for the result to be positive.

The v5 image first samples the analog input for two seconds. It then enables
the codec test clock and generator, selects UL SGEN, lets the VUL9 ring
wrap, and measures another second. It adds per-channel sample-transition
counts so a constant nonzero word is distinguishable from a changing
signal. The DAC input selector is preserved. The generator and mux state
are restored with the rest of the transaction. The vendor driver confirms
the UL mux exists, but its DAPM generator path is documented for downlink.
A silent codec-tone phase alone cannot prove that the link is broken.

The v5 phone log shows 59,206 analog words and 20,634 codec-tone words
written by VUL9, all zero. Both phases ended early with cursor fault 1 at
`0x110590cc` and `0x1105931c`. Those addresses are word-aligned and land
on the second 32-bit slot of a stereo frame. The generic reader expects
a frame-aligned cursor. The VUL9 probe now validates the raw pointer and
rounds it down to a frame boundary before applying the existing read guard.
The v5 hardware log shows successful register restoration, both volume
buttons responding, and two later speaker streams reporting zero dropped
frames and I2C errors.

The v6 phone run completed both windows without cursor faults. VUL9 replaced
217,126 analog words and 107,610 codec-tone words; every word and all five
sampled monitors were zero. The separate DL0-to-VUL1 control rewrote 750
words. DMA stopped and the codec and AFE settings were restored. The user
heard the ringtone afterward, and its stream logged zero dropped frames
and I2C errors. The stable speaker boot image was restored and verified over
ADB. The data confirms a silent VUL9 stream under both configurations. The
codec generator output still lacks independent validation, so the result
does not localize the break to one side of MTKAIF.

## v7: Android register reference, MTKAIF RX format and AFE tone

Read-only regmap debugfs dumps taken on Android on 2026-11-29 show that
Android programs the MTKAIF TX/RX format registers at boot and never
rewrites them during capture, so the earlier write trace could not show them:
`0x1194=0x707063`, `0x1198=0x730`, `0x119c=0x34330`, `0x11a0=0x06300000`,
and the same values in the MTKAIF1 copies `0x11f4..0x11fc`. The v1–v6
probes never wrote these registers. The capture trace also enables the
channel merger `0xbb0` (CM1) and a second route (`0x2680`/`0x26a0`). Neither
is on the UL0→VUL9 path, so v7 leaves them alone.
`ULCF_CFG_EN` (bit 31 of `0xbd0`) stays clear in Android's capture, so the
UL compensation filter coefficients are not involved.

`tools/lapis_mic_reference_gen.py` combines the idle dumps
(`device/captures/android_*_regmap_idle_2026-11-29.txt.gz`) with the
capture trace (`android_mic_regtrace_2026-11-27.txt.gz`). It replays the
writes up to the UL0→VUL9 connection and writes
`device/xnu-lapis/driver/lapis_mic_reference.h`, with 238 AFE and codec
registers in total. Monitor, ID and set/clear alias registers are excluded.

The v7 probe:

- logs the iOS values of the MTKAIF format registers, then applies
  Android's values under the existing MMIO rollback;
- after VUL9 starts, prints every AFE and codec register that differs from
  the Android reference (`LAPIS MIC DIFF:` lines plus a summary);
- keeps the analog and codec-tone phases;
- restores the codec source, then adds an `afe-tone` phase. In that phase
  the AFE sine generator replaces interconnect inputs I16/I17 (the vendor
  "In" mode I16I17, 48 kHz, `AFE_SINEGEN_CON0=0x04ac2ac1`). Both sine
  registers are restored.

How to read the result: signal in afe-tone with silence in the first two
phases places the fault before the interconnect (UL0 source, MTKAIF RX, the
link or the codec). Silence in afe-tone points at the interconnect or VUL9.

The v7 phone run (2026-11-29, `boot_b` 776a6cf3…, log in
`captures/lapis_mic_v7_2026-11-29.txt`):

- **The AFE-tone phase produced signal in VUL9:** 53,999 changing nonzero
  words on each channel, peak about 262,000 (24-bit), and monitors
  `0x4f28`/`0x4f2c` moved. The interconnect, VUL9 and the DMA work.
- The analog and codec-tone phases still produced zero data. The fault is
  between the codec and the UL0 source.
- iOS already held Android's MTKAIF TX/RX format values (`0x1194..0x1200`),
  so those registers are not the cause.
- The AFE reference diff found only CM0/CM1 and UL1 (`0xc54`), none of which
  is on the path. The codec diff found 24 registers. Most belong to mic bias 1,
  headset detection or the downlink. The exception is `AUDIO_DIG_CFG0/1`
  (`0x23d0/0x23d1`, `RG_AUD_PAD_TOP_PHASE_MODE`/`MODE2`): Android uses 2/2,
  the phases its boot-time MTKAIF calibration chose, but iOS read 0/0.
- Register restoration passed, DMA stopped, and later speaker streams logged
  no dropped frames.

v8 sets both codec phase registers to 2 before the TX FIFO is enabled and
restores them with the rest of the codec transaction.

The v8 run (`captures/lapis_mic_v8_2026-11-29.txt`) confirmed the codec
phase registers now match Android: they no longer appear in the diff. The
analog and codec-tone phases were still silent, and the AFE tone again
reached VUL9. Phase mode alone does not explain the silence.

The Android capture trace enables `top_audio_h_sel` before capture. It
clears TOPCKGEN `CLK_CFG_12` bit 23 through the CLR register `0x100000d8`
and sets it again through `0x100000d4` after stopping. The bit is the
power-down gate of the audio_h mux (parents: 26 MHz, univpll_d7_d2, APLL1,
APLL2). The XNU driver never ungated it. The AFE sine generator,
interconnect and memif can run without it, which fits a silent
MTKAIF/UL0 path.

v9 logs `CLK_CFG_7/11/12/13` and the audio_h select and power-down bits.
It clears the gate when the bit is set and sets it again after every other
register has been restored. It also prints two samples of the MT6369
MTKAIF and pad monitors (`0x2390/91`, `0x23b0..0x23bb`, `0x23d4..0x23d6`,
`0x23da`) while UL SGEN is still selected.

The v9 run (`captures/lapis_mic_v9_2026-11-29.txt`) showed that the audio_h
gate was already open under iOS: `CFG12=0x203000d`, power-down 0, select 3
(APLL2). The analog and codec-tone phases were still silent, and the AFE
tone again reached VUL9. All 17 MT6369 MTKAIF/pad monitor registers read
zero, and `AFE_CG_EN_MON` read `0x35`.

The vendor clock driver uses the 26 MHz parent for audio_h except while an
APLL-based DAI is active: `mt6878_set_audio_h_parent` selects APLL1/APLL2
for I2S and switches back to `CLK_CLK26M`. Android's capture trace never
changes the select, so capture-only runs at 26 MHz. Our speaker setup
inherited APLL2.

v10 moves audio_h to the 26 MHz parent for the whole probe: `CLK_CFG_12_CLR`
`0x30000`, then `CLK_CFG_UPDATE1` bit 19. It restores the previous select at
the end. A fourth `ul-tone` phase enables the UL0 source's internal sine
(`AFE_ADDA_UL0_SRC_CON2` DAC_EN with amplitude 6, frequency divider 1,
sine mode 3; the mode encoding is unconfirmed) and then restores the register:
- ul-tone silent: UL0 itself is not producing data.
- ul-tone carries signal: the break is in the MTKAIF receiver or the link.

## 2026-12-07: Android ground truth during a real recording (iOS 27 track)

Read through debugfs regmap on Android (`/sys/kernel/debug/regmap/0-05` = MT6369, SID 5;
`11050000.mt6878-afe-pcm` = AFE, readable only while audio is powered). Captures are in
`device/captures/lapis_mic_android_rec_2026-12-07/` (idle codec, three codec samples while recording, AFE).

- The AFE while recording matches `lapis_mic_afe_ref` on all 95 registers, so the AFE side of the old probe is right.
- The codec matches `lapis_mic_codec_ref` on 142 of 143 registers; only 0x252a differs (0x13, not 0x1f).
- MTKAIF/UL monitors while recording: 0x23d4=0x02, 0x23d5/0x23d6 change from sample to sample, 0x23da=0x35. 0x2390/91 and
  0x23b0..bb stay zero even on Android (0x23b2/0x23b6 only flicker). So "0x23b0..bb all zero" under iOS proves nothing; the
  sign of life is 0x23d4..d6 and 0x23da.
- The codec changes from idle to recording that the old reference never had:
  - 0x00b6 0x02→0xc2
  - 0x00b9 0xc0→0x00 (looks like a clock power-down being cleared)
  - 0x0191 0x63→0x42
  - 0x042b 0x04→0x09
  - 0x240b 0x00→0x80
  - 0x240c 0x11→0xc0
  - 0x2432/0x2433/0x243a also change; 0x2436/37/3e/3f look like counters.
  The low-range ones (top clocks/LDO) are the first thing to add to an iOS 27 probe.

### k121 on the phone (2026-12-07)

- The probe ran after the speakers had played, with 0 faults, and put everything back.
- VUL9 never moved: cursor 0, no ring word written, in both phases. The codec monitors stayed 0 (0x23da=0x35, as at idle).
- k121 was the first run to move audio_h to its 26 MHz parent (CFG12 0x203000d -> 0x200000d), as Android's capture-only
  does. The iOS 16 runs (v6..v9) kept APLL2, and there VUL9 ran. That is suspect 1 for the dead DMA.
- The codec on iOS is far from Android's even at idle: 0x230c 0 (Android idle 0x64), and 0x24xx/0x251b..0x2528 differ.
  The 0x00b6 read-modify-write did not hold (0x03 -> 0x01).
- k122 keeps audio_h on APLL2 and adds three things:
  - a "full" phase that writes all 122 of Android's recording codec registers (0x00b6 through SET 0x00b7);
  - a "ul-tone" phase (the UL0 source's own sine, which takes the codec out of the path);
  - the AFE VUL9/UL0/top registers read back in each phase.

### k122 on the phone (2026-12-07)

- VUL9 still never moved, in all four phases: old, added, full, and ul-tone. ul-tone failing means the AFE side itself is
  dead for capture, whatever the codec does.
- Writing every codec register cut the codec's differences from Android's recording to 7. The ones left look like
  status or self-clearing registers (0x00b6, 0x042b, 0x2432, 0x243a, 0x2442, 0x2529, 0x252a).
- AFE readback while measuring:
  - 0x0000 = 0x80 (Android 0).
  - 0x0014 = 0, though 3 was written.
  - 0x2500 = 0 and 0x2520 = 0, though the UL0 -> VUL9 routes were written.
  - VUL9's base, end and enable held, and its cursor (0x4f1c) stayed 0.
- k123 writes all 91 of Android's recording AFE registers (0x0000 first) and says which of them do not hold.

### k123 on the phone, and a second Android recording (2026-12-07)

- k123: all 91 of Android's AFE values held, and VUL9 now runs: its cursor moves and the whole ring is written, but every
  word is zero, in every phase, ul-tone included. The codec's monitors stay 0.
- Pin modes on Android while recording (debugfs pinctrl `pins`, first digit = mode):
  - 164, 165 and 167..171 are mode 1; 166 is mode 0.
  - At idle, 170/171 are mode 2 (VOW).
  - So the probe's pins are right.
- PMIC changes while recording:
  - MT6363 (SID 4): 0x189a vote 1, 0x1bd1 03->07, 0x1e1d 0->1, 0x1e21 0->3, 0x1e24/25 0->0x24, 0x1e26 0->0x38,
    0x1f8e 04->0c.
  - SID 9: 0x0096 07->01, 0x118c 01->02, 0x1190 0c->00. 0x079e stays 0xbc.
- **Never read `/sys/kernel/debug/clk/clk_summary` on Android: it rebooted the phone.**
- k124 compares the whole AFE 0x0000..0x3ffc with Android's recording, logs each difference, writes Android's values, and
  measures again ("afe-all").

### k124 on the phone (2026-12-07): the AFE path works; the codec sends nothing

- **ul-tone carries signal**: the UL0 source's own sine reached VUL9 (2048/2048 changing words per channel, peak24
  4377779). So on iOS 27 the whole AFE capture path works: UL0 -> interconnect -> VUL9 -> ring.
- The whole AFE 0x0000..0x3ffc differs from Android's recording in only 26 registers:
  - the DL/I2S speaker set-up;
  - read-only status registers that Android shows as receiving: 0x0be4 0xc10007c9, 0x0be8 0x60001302,
    0x1188 0x4000000, 0x12a0/0x12a8 0x400000. On iOS they read 0xc0000000, 0x60000000 and 0.
- So the MTKAIF receiver hears nothing, and the codec's monitors stay 0: the MT6369 does not transmit.
  - After the full replay, 7 codec registers still differ.
  - 0x00b6 bits 6/7 (Android 0xc2) never set: probably a status register showing the codec's clocks running.
- MT6363 0x1e1d..0x1e26, 0x1f8e and 0x1bd1 (which change while Android records) are not regulator enables in Linux's
  mt6363-regulator.h, so they are not written blindly.
- k125 compares the three PMICs with Android's recording, in the "full" state:
  - SID 5 (the codec) 0x0000..0x2fff;
  - SID 4 (MT6363) 0x1800..0x1fff;
  - SID 9 0x0000..0x12ff.

### k125 on the phone (2026-12-07): the PMICs against Android's recording

Full list in `artifacts/.xnu27-k125/pmic_diff.txt`. The ul-tone phase carried signal again.

- **SID 5 (MT6369): 97 differences.**
  - Two codec blocks are all reset values on iOS but full on Android:
    - 0x2589..0x25a1 (e.g. 0x258e 0xaa, 0x25a1 0x44);
    - 0x268a..0x26ce (e.g. 0x268e/0x2690 0xff, 0x2692 0xf0, 0x26a3/0x26a4, 0x26ce 0x38).
    These look like what Android's codec driver writes at its own start-up, which iOS never runs.
  - Operating-mode bytes in the MT6369's regulator area: 0x1ba3/0x1ba7/0x1c07/0x1c0b/0x1c43, 0x1d1d..0x1d26 and
    0x1d8f..0x1db5.
  - 0x1090..0x10c9 are probably AUXADC results.
- **SID 4: 54 differences, SID 9: 27.** These are regulator modes and voltages and the clock chip; none of them is
  written yet.
- k126 does two more things:
  - "codec2": writes the 0x2580..0x25ff and 0x2680..0x26ff blocks as Android's;
  - "ldo": writes the MT6369's eleven operating-mode bytes as Android's (the voltage-like bytes are left alone).

### k126 on the phone (2026-12-07)

- After "codec2" and "ldo", the codec's 0x2300..0x27ff matches Android's recording in all but 14 bytes. Those 14 are
  status or monitors (0x23b2/b6, 0x23d4..d6, 0x2437/0x243f) or bytes that do not hold (0x2432, 0x243a, 0x2442,
  0x2529/a, 0x241a, 0x2426).
- Still all zeros in every phase; ul-tone carried signal again.
- So the codec's audio registers are not the fault. What is left lies outside them:
  - the MT6369's top: 0x0023/24, 0x00ca, 0x038b, and 0x0395..0x039c. 0x0399 goes 0xdf -> 0x05, which looks like
    clock power-downs being cleared. 0x00b6 bits 6/7 never set.
  - SID 9 (the clock chip?) 0x079e bit 0.
- k127 adds two phases, "top" and "xo", reading each register back.

### k127 on the phone (2026-12-07): THE MICROPHONE IS HEARD ON iOS 27

- **"xo" woke the codec.** It writes SID 9 0x079e = 0xbc (iOS had 0xbd: bit 0 set). Right after it:
  - the codec's monitors move (0x23d4..d6);
  - the AFE's receive status counts (0x0be4 0xc0002563, 0x0be8 0x6000287d).
  VUL9 was still zero in that phase.
- **"afe-all" then carried the microphone.** It writes the rest of Android's recording AFE (24 registers). Result:
  2034/2047 changing words, every word nonzero, peak24 5031/5524. That is the room's level, with nobody speaking.
- Which of afe-all's writes is needed is not known yet. Candidates:
  - 0x2680 = 0x10000 and 0x26a0 = 0x20000 (they look like interconnect routes);
  - 0x1188, 0x12a0/0x12a8, 0x0108, 0x01f0/0x01f4, 0x0038, 0x0368.
- "top" was not needed: 0x0399/0x039a/0x039c did not even hold.
- The recipe so far:
  1. pins, vote, and the iOS 16 probe's AFE plus Android's reference AFE;
  2. the MTKAIF receiver, the codec steps and Android's codec blocks;
  3. **SID 9 0x079e bit 0 cleared**;
  4. the remaining Android AFE.

### k128 on the phone (2026-12-07): the recipe narrowed

- xo alone: the codec runs, but VUL9 still gets zeros.
- **g-route (AFE 0x2680 = 0x10000, 0x26a0 = 0x20000) brought the sound.** These are the UL0 -> VUL9 routes;
  0x2500/0x2520 are not.
- Every later phase stays live, at room level, peak24 ~4000..18000 in quiet.
- So the recipe is:
  1. the old set-up (pins, AFE, vote, MTKAIF receiver, codec steps with UL0, Android's added codec registers);
  2. SID 9 0x079e bit 0 cleared (bit 2 set);
  3. the routes 0x2680/0x26a0;
  4. VUL9 on.
- k129 turns it into /dev/hakios-mic (boot-arg lapismic=2), which HakiosAudio.driver's "Codec" input reads.
  - The path goes up on open and down on the last close.
  - VUL9's first slot is turned into 16-bit mono, gain << 2 by default (lapismic_gain=N).
  - AUDIO_ENGEN 0x14 is now OR-ed by both the speakers and the microphone.

### k129 on the phone (2026-12-07): THE MICROPHONE WORKS ON iOS 27

- User-confirmed: a Voice Memos recording plays back clear and loud.
- The log:
  - The path came up on open, and the codec monitor was moving (0x23d5).
  - VUL9 gives 48078..48197 frames a second, so it runs at 48 kHz.
  - The plug-in got 12.98 s of the 13.08 s it asked for. Its first samples came 0.06 s after the start, and only 2 reads
    were short.
  - The peak was 1329/32768 at gain << 2; iOS's own chain brings the level up.
  - The path went down and was put back on close.
- From now on: boot-arg lapismic=2 in every image.
