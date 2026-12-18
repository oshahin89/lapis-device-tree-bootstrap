# K445 verified packaging

Both images are 67,108,864 bytes. Private files are retained in the original workspace. Each independently decompresses byte-for-byte and each four-part ZIP set reconstructs the exact gzip.

## Producer

| File | Bytes | SHA-256 |
|---|---:|---|
| `k445-producer-a.img` | 67108864 | `6f0c9ee56781ccdbfceecaa92bd1f386c7d517f76a842c219890bfe3c7b4794d` |
| `k445-producer-a.img.gz` | 26964196 | `0ce2dd8af15b59ec946edc88da72bf7063fffa8b69964f411293c2aa5d56d97e` |
| `k445-producer-part-01.zip` | 6741207 | `e80ba80197cabb6d857520248e6e3b537bed444477a6277275e3f180338fc0c7` |
| `k445-producer-part-02.zip` | 6741207 | `3258ad4da76daf6fcbc8ca5cbfd73df9fc01e98bd2b0bcb18feb258f7e6efff6` |
| `k445-producer-part-03.zip` | 6741207 | `ac8d0d0dc802685a6c4f14dfc480b96fa9c6987611323f2f2fce874dc5c05d58` |
| `k445-producer-part-04.zip` | 6741207 | `bf1adcb0a3d965510118b32462067f8566704e1d9e39d0c89b73c5441e3af200` |

## Readback

| File | Bytes | SHA-256 |
|---|---:|---|
| `k445-readback-a.img` | 67108864 | `4eb10246adf1ae4fd1bd94b9cd9eb76b62f1e149fe3e521d91da76986aeb8164` |
| `k445-readback-a.img.gz` | 26966536 | `80d3cc8eee31d92c42e7cd831a42fd6b9ac19e289e8b822b32d0e4362af20f5b` |
| `k445-readback-part-01.zip` | 6741792 | `1391a565db5ed7172af4c827fef7bc00fd9d82a3463c7f0084e5a2c7cb99a128` |
| `k445-readback-part-02.zip` | 6741792 | `4c98f50b2b0fe4b08719c940c900794779b2fc1e982599d1ac81c40cdffa1098` |
| `k445-readback-part-03.zip` | 6741792 | `9c15be6ca6bd52dffefc8f3bb3e2d03396e97ce36dc4d5324dc71bd4120789da` |
| `k445-readback-part-04.zip` | 6741792 | `7c6a3de12c54264fd4a8ccacbb65998af7e90f4f0de0c8f1435c501267d1f2b3` |
