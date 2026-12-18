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
