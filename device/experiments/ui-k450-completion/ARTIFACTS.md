# K450 private artifact manifest

Source baseline K449 a5add0cb58330c82f00eb6730a6d8c883f83b51b,
approved investigation bf4f6b44818310723ec9908a31049ff344a2a19c.
Cache milestone 59b8813538dac3bd946e20df5f129140e87ba933.
Exact shared Gallium reproduced K448 raw baseline and archived CSF object
before replacing only target cache/map witness, Panfrost shader-cache
witness and CSF FBD witness. Shared signed Gallium:
313b9f47a45cd662490835ed797518a6bb770777931a503f91066fa5105929f0.
Private workspace binaries remain outside Git.

## Isolated — COLD requested

Directory artifacts/.gpu-k450-isolated.XIK2LJ. Source variant exact K449
Allocator; original pool correction preserved.

| File | Size (bytes) | SHA-256 |
|---|---:|---|
| k450-isolated-a.img | 67108864 | 1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee |
| k450-isolated-a.img.gz | 26969172 | 66c000f85660d1a5f35ce6348ce22c6da13e441daadd199a040b8e974afed657 |
| k450-isolated-part-01.zip | 6742451 | 7da683ebc2bef8c68a3f38398408cdbe95a297f87f9f2efccac88d076768302a |
| k450-isolated-part-02.zip | 6742451 | 4ed372eea0fec0fc3bcabafe16cbddc5302efeab7152c97efb2d0471e17af1a6 |
| k450-isolated-part-03.zip | 6742451 | 9872cd7e89e97ba67ca444cbd706c0965b1ea3a6db060a1373a2ab44ad06f0e9 |
| k450-isolated-part-04.zip | 6742451 | 67c1ca1f432ef2d7218ef15b0c0b74ad654d611663c7e98f379e2b4cbba716a2 |

Components: kernel
061ddb2d04bba7bf0031890ace30a76f0cd32565fa35d5d2e69b731d496918c2;
ramdisk1 6ee62dbf7b2ae508653d92ff17f7feafda97252f63a6c60c1c70a11b9a0c881b;
cache-init 4c7093d0d9f73d5a0deb5cf4e367dc141c63ced772e3e64acd39d7869468dce8;
test be73d7cc78d9cf1490206f66e05cf1bc7b8043ace4476e4cebb82483202fb98b;
Metal bundle 88cbc7e1befe56b6c105d013a291c3314d38ad317593c546aeb9a48bba1c4352.
All APFS subtree entries identical except test, rc, Metal, Gallium and
the new helper. Exact original K449 payload reproduced before replacement;
same Android tail/boot arguments, ADT input, md0, modem, CPU fallback.
Archive and four ZIPs reconstructed and decompressed byte-for-byte.
[Mobile procedure](ISOLATED-MOBILE.md). Cold and hardware results pending.

## Passive — COLD requested

Directory artifacts/.gpu-k450-passive.Pbikll; source exact K449 Late, old
allocator. Same common Gallium and cache mechanism as Isolated. No
automatic fixture sweep or extra GPU readback.

| File | Bytes | SHA-256 |
|---|---:|---|
| k450-passive-a.img | 67108864 | aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675 |
| k450-passive-a.img.gz | 26968640 | 4572c640dce4d68e5a01a05d598cc8d667d52e2d403c8c440efee2c70315e07c |
| k450-passive-part-01.zip | 6742316 | 2f3e47be1eed8e4b63ac884660a3b4d6dec11d4b8c586a809bf9da3e090325ae |
| k450-passive-part-02.zip | 6742316 | c86fb547fdba33ebcaac75b7456c14960d2dce723c0940fe9303384e95fc318c |
| k450-passive-part-03.zip | 6742316 | 52b7744c409730263f9fdd2e077c3a67d5649b6285ee762a456f23dbb628549f |
| k450-passive-part-04.zip | 6742316 | 75b274ad368957f95b4fdb10777fa1a69427d552b615e4123d4aa70adbecee4e |

Kernel 91082297c25f0011d6ce4ab0761f527c1ecebcc95147ac5c1851160840376ee5,
ramdisk1 30deb79f458de8746d56700a4d7d5988e5914c61059fb319a9b7f8c3068aeb25,
helper 58ac927816fb3e9596e12edeea809d96b877d868c76d69ab884982b226ab5319,
Metal 39fcf53188ef2f773f6b99b538d24f3c9b0938cbc32c9a32c863c4708bbe59f3,
test 1601b99d9ad97e23f3d8c09934fdff7b0a7610c03f16d770389418b9ad45a7e9
identical to K449 Late. Exact K449 kernel baseline relink verified; only
GPU object changed. Package inventory changed only rc, Metal, Gallium,
plus new helper. First packaging assertion incorrectly expected the
unchanged test to have a different hash; corrected the exact changed
path comparison and resumed from already validated ramdisk, with no
unnecessary rebuild. Image/archives verified. [Mobile](PASSIVE-MOBILE.md).

## Active — COLD requested

Directory artifacts/.gpu-k450-active.iIendI. Exact K449 Active baseline,
old allocator. Same live kernel as Passive and same common Gallium
as both other variants.

| File | Bytes | SHA-256 |
|---|---:|---|
| k450-active-a.img | 67108864 | 95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16 |
| k450-active-a.img.gz | 26974107 | df3eed49fafdd1bad208a1e34d78c3c4ab29fb7e3ad43285df2299c7d9ed7ee3 |
| k450-active-part-01.zip | 6743681 | 19ba43b5fb093f8822176d0e104afccde75f0590e170d1d2de67217028091d3f |
| k450-active-part-02.zip | 6743681 | d6dab26fa01f949261da458121ef2f23bd30fe668153e318bd3bfa076f1effd7 |
| k450-active-part-03.zip | 6743681 | 4efa1cd1af2f17d591960308f7201e3a71cde67ab0e4bfdefa70cfe4318c493d |
| k450-active-part-04.zip | 6743680 | 1acd88a2b83cbcab241c7093d809c2baa468b0433e88ab1b28f314ac0c71e81f |

Kernel 91082297c25f0011d6ce4ab0761f527c1ecebcc95147ac5c1851160840376ee5,
ramdisk1 8bcd7df63c7c591e78055539ab59137e5b67dcb4971674d0bd3382bc909f4384,
helper 7b77f1798905dc2e3ef3164dff97f21a2e94592bafbe510f27cbae31a9b54714,
Metal c30a48a7a2c7f3c3e68118dcf84d9496e5164f8f3e5b94409b8b5ab807c9a3de,
test a2a258ab75bd0207aa017d77faab11ae2010e7f3ba300c3e1281515cbe7d9c51
identical to K449 Active. Exact K449 payload, Android tail, boot args,
unchanged modem and original md0 verified. [Mobile](ACTIVE-MOBILE.md).
All three exact Termux ZIP and gzip reconstruction blocks executed
in temporary Linux directories and reconstructed each image exactly.

## Staged source identities

Source recipe milestone commits:
- Isolated: 3dc9e827add223d39f94306bc677b91781ca22b7.
- Passive: 08b7218448aae85e7871e6da4c0be68581465d4a.
- Active: the final commit adding the Active mobile manifest and tests
  (retrieve with git log -1 --format=%H -- device/experiments/ui-k450-completion/ACTIVE-MOBILE.md).

| Exact staged source | SHA-256 |
|---|---|
| common lapis_target.c | 9fb346cfe9d448198d807e893e49bdc7ff5ca2ec8045f3925196b0ea2c0f959c |
| common pan_shader.c | 68546840e3a4c278d6faa0634a2d67f9c620265d20e4f7729c9e099e36883a9f |
| common pan_csf.c | 6954f894a34cca10eb5000cc5e5864a4c439b1da3fabf99dba94d7e7e0dbfc95 |
| isolated lapis_gpu.c | aea3ac29e52968c9a7bdeee7f2b8c99bffac036bc1c82a005a582414c12bd841 |
| live lapis_gpu.c | 74f147a1d4f4c36ba2a003bc4d14d09dacd3213106738dde0dee2349e9817961 |
| all HakiosMetalCA.m | 50779c34b422e72f7891eae53dce0614556c5a06e9bef19c86b5adc7dba87ac6 |
| isolated lapis_content_test.m | 246720b3045509cd51e0a0fdf3bbff20e2867c35a871bda9caddad2e201b54c3 |
| isolated lapis_hakios_metal.c | 35cc83c8153ab20cb04e2b910557e14719bc95a037473e41fa130ecf7f54f8dc |
| passive lapis_content_test.m | ac9e2ae59427dbecc15763bf5ecf92ccc070d634f72bdf0a902c9ad923cc9905 |
| passive lapis_hakios_metal.c | 1dbf2f56a43a7dc1ce8179e37438dc3b4bc5dedc55f8439ae253c15d1276f6a1 |
| active lapis_content_test.m | 64dc7961985f809ebad256923b2089bdfa982866f5a2ef6b47d6e3ed5a52724d |
| active lapis_hakios_metal.c | de6b2d837cbcd81ec3559bf60b1cec7800898690718706971b54e6e46027e182 |

Shared verified Mesa 26.3.1/compiler archive identities from K449 report.
Artifacts contain private stage copies, exact build logs, filelists,
signed component hashes and validation records. No binaries in Git.
