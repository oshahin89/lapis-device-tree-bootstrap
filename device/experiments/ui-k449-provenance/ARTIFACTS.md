# K449 private artifact checksums

All three uncompressed 64 MiB images verified against the exact K448 base; final source recipe is the K449 commit. All archives and ZIP entries reconstruct the exact original image. No binary in Git.

## late

| File | Bytes | SHA-256 |
|---|---:|---|
| `k449-late-a.img` | 67108864 | `4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034` |
| `k449-late-a.img.gz` | 26955425 | `6f42618a7c6b74a45b1702b0963b88a3358a7a491e905f70c907d4e04de88b9f` |
| `k449-late-part-01.zip` | 6739007 | `8ca1d1b9dd598bb7d0a4b2d7228abef1ccb2c310e69ddc0886ae5ad5dc64269a` |
| `k449-late-part-02.zip` | 6739007 | `585a972eb142297584a2e8b942b89abb4639794e3dd5be28ae894d45319231fa` |
| `k449-late-part-03.zip` | 6739007 | `98422acd143716a520d4bb4ced362a0fd15886cff5d9ce694935fb89850f3b50` |
| `k449-late-part-04.zip` | 6739004 | `e9d9e976d7f441ae5183e36f023e2c6b106656bac06c4f0b45655c8dfb5f53a8` |

## active

| File | Bytes | SHA-256 |
|---|---:|---|
| `k449-active-a.img` | 67108864 | `3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064` |
| `k449-active-a.img.gz` | 26957115 | `2d6f6f8c669b8def09799f9b06deb72308f40bf29ac7476fe357316d1766f0fd` |
| `k449-active-part-01.zip` | 6739433 | `f0361b7b4f370f59d78c49632a1b45111ca2a5a74a998b97357debff0deda818` |
| `k449-active-part-02.zip` | 6739433 | `5c84fff3a04fa48eb84400470bf5ceb23c80dc2e8997ee11f9168440a0c1a8af` |
| `k449-active-part-03.zip` | 6739433 | `06ca838fa1bc03e577d9c3c8ed0e3cf8bc2d8767499617d52faa9460b1e7958c` |
| `k449-active-part-04.zip` | 6739432 | `b16277506dd565bafbff67edebf62360f0267cf0371f28595de3537877a7d675` |

## allocator

| File | Bytes | SHA-256 |
|---|---:|---|
| `k449-allocator-a.img` | 67108864 | `851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934` |
| `k449-allocator-a.img.gz` | 26955351 | `c4b0f8f87c7e4842a23e9c981015cd43682bbb85f72968cbdb1e51083745e00c` |
| `k449-allocator-part-01.zip` | 6738998 | `3738a0aaf4962ef5147873a92a4b264c9cc2e5f9c7de373d437160c8e83ed96b` |
| `k449-allocator-part-02.zip` | 6738998 | `fcce3c036c1acf3b51c26bcf020d10161e81c47a7fb792a28e56034aea79e3e5` |
| `k449-allocator-part-03.zip` | 6738998 | `5bcf0bc838816745df21457001bf2b96f8b1c1cf40c2e52ab15ad99f31faf83b` |
| `k449-allocator-part-04.zip` | 6738997 | `63108364ec1751b58342c06b05215a23b3e48abf0c2042a5fe36bf1ca2400068` |

## Completed tests

All three images physically tested. Direct transitions Late→Active and Active→Allocator and independent complete readbacks verified by owner. Allocator remains installed (expected hash in table). Capture integrity and result provenance in [consolidated result](K449-consolidated-result.md). No new image, archive or part generated for K450 planning.
