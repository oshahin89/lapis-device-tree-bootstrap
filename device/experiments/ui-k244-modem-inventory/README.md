# K244 modem inventory diagnostic build

Built locally from the K243 CPU-renderer base with the opt-in XNU modem
inventory log. The kernel reports static Android runtime FDT resources when
booted with `lapismodem_inventory=1`; it does not access modem MMIO, DMA,
clocks, interrupts, or shared memory.

## Build outputs

- 64 MiB dual-boot image: `artifacts/.xnu27-k244-modem/k244a-modem-inventory.img`
- Image SHA-256: `52d3a7900891e3adc6d69d169474afcd4b7ecda185eec1f1f44181aa4a848d27`
- Payload SHA-256: `9a7901f9c74c132deaf4c1a1a1091391fa953110b72eba8aa0ba00849deefe87`
- Kernel SHA-256: `aad5bf08fa0f957f43b80c83674ecc04417d85cfe1d30356931d262017aad37e`
- Source tree started from `reference/xnu-12377-hakios` at `cb208ed`, including
  its pre-existing local edits. The project patch helper was applied in an
  isolated copy under `/tmp`.
- `lapis27_mkadt.py` generated an eight-CPU phone ADT with the inventory node;
  the K243 serial and MLB identity were preserved by its default seed.
- The SWEETXNU payload was packed with K243's CPU-renderer arguments plus
  `lapismodem_inventory=1`, and `root26-darwin.apfs` as RAMDisk1.
- The image packer verified the decompressed image layout and the Android
  kernel placement. **This image has not been flashed or tested on the phone.**

The local Linux build used the project's Theos toolchain and
`reference/sdks/iPhoneOS16.5.sdk`. `apply.py` was adjusted to handle an
assembled tree that already has line marks but lacks the status-band/log-ring
helpers; those helpers are now added without duplicating line marks.

## Next step

The K243 installer is intentionally checksum-pinned to the K242 base and
K243 image, so it will reject this image. A separate install package would
need its own preflight for this K244 image before any phone test. Until then,
the build is a host artifact only. Keep the radio transmit path disabled; the
unresolved DPMAIF pool addresses and DMA ownership still block modem transport
work.
