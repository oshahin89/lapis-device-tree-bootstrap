# K448 private artifact checksums

Both images are 67,108,864 bytes. Each gzip and ZIP part set reconstructs the corresponding exact image.

## nonfinite

| File | Bytes | SHA-256 |
|---|---:|---|
| `k448-nonfinite-a.img` | 67108864 | `8e7c3b5cc5de655e5a7f1359fcc514578112e3f3312c6a8d8c114c021e35363b` |
| `k448-nonfinite-a.img.gz` | 26954107 | `57c0a3da2afe5b765fb793ab997880c797014a5822842471b1960d64d458b5d0` |
| `k448-nonfinite-part-01.zip` | 6738687 | `117ae5e121507c97581d2d800de2f9ba40e374855d2677bb5b7d3c9a9dd611d9` |
| `k448-nonfinite-part-02.zip` | 6738687 | `b2eaf88da043bb527f7822cffadfd0063938bf68cccf331c298d37b344e90d36` |
| `k448-nonfinite-part-03.zip` | 6738687 | `72d122b158de5136e706bada4ce4a6e3cec6433cf7a00d1492a31341c6336b5f` |
| `k448-nonfinite-part-04.zip` | 6738686 | `76715873e025a27ecf46948c3dc1c03cdbc2ca1b807b2e02f014be2965110dc0` |

## early-readback

| File | Bytes | SHA-256 |
|---|---:|---|
| `k448-early-readback-a.img` | 67108864 | `b2447f64334c0802f2e3e4387b36b4364addf25ad79137e294854f231e6ce3cd` |
| `k448-early-readback-a.img.gz` | 26954464 | `ef1630afe97b249b3e71c004a1a6270a37c2dc9379de9008aea3ebf11bb8926c` |
| `k448-early-readback-part-01.zip` | 6738786 | `7db04e4bf7b022f6e6c0bc140239be98ee26a0f9b33f374f37486be493da4cdb` |
| `k448-early-readback-part-02.zip` | 6738786 | `72674628779707358b7b684069174e71a5cd195eddcb68c8dda4e86db3e2d6bd` |
| `k448-early-readback-part-03.zip` | 6738786 | `f8478d329007cbed0289007046736b08091afe4d242b8ee9557bb94e7d902116` |
| `k448-early-readback-part-04.zip` | 6738786 | `20fcc8f1b35190b775be4c06d0ad7e66351ff2ebbde26c4984742897f5c0f166` |

## K429 original historical comparison

Exact archived image associated with `043e2d03ebf89cea3177e8b1ddd6a9b3e8cce6a5`. Repacked for delivery only, with identical uncompressed bytes.

| File | Bytes | SHA-256 |
|---|---:|---|
| `k429-r32floata.img` | 67108864 | `a99a16a8a2f7f2e0e018766adeb19235311592c2adea9d714ae73b66b080ec0e` |
| `k429-r32floata.img.gz` | 26934985 | `dc6e376654833d4465c46854737028f4bcaa3434c60e30f99e8bcb7b63ec1eb9` |
| `k429-baseline-part-01.zip` | 6733903 | `ee5fb4e503fe5dd130325e674949aa808a47e0d33beb007808a0638cc8f21b4e` |
| `k429-baseline-part-02.zip` | 6733903 | `8bebdbc178ef2b9d8566cf85228deaee34b486d51a25d08da8202a54be53562c` |
| `k429-baseline-part-03.zip` | 6733903 | `f7154a4ed357fd9a75ed947bb73464acad09793ebf368a11814e21f034747fb7` |
| `k429-baseline-part-04.zip` | 6733900 | `36fad528754f83594fb1dc642aa8e68b66b03dab165ad6dcc470079439200927` |

See [historical mobile instructions](historical-mobile.md). K448 primary and active image source is `adf8938144fb0c2965739f1614846d6cca7aa923` (staged from exact K447 baseline `95c5c76714b440d7ccab5f7170a3351033f01c72`).
