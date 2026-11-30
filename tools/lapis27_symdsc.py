#!/usr/bin/env python3
"""symdsc.py CACHE_DIR SLIDE ADDR... : image and nearest local symbol for slid addresses in a dyld shared cache."""
import bisect, os, struct, sys

d, slide = sys.argv[1], int(sys.argv[2], 16)
addrs = [int(a, 16) for a in sys.argv[3:]]
main = open(os.path.join(d, 'dyld_shared_cache_arm64e'), 'rb').read()
img_off, img_cnt = struct.unpack_from('<II', main, 0x1c0)
images = []
for i in range(img_cnt):
    addr, _, _, path_off = struct.unpack_from('<QQQI', main, img_off + i * 32)
    images.append((addr, main[path_off:main.index(b'\0', path_off)].decode()))
images.sort()
bases = [a for a, _ in images]

sym = open(os.path.join(d, 'dyld_shared_cache_arm64e.symbols'), 'rb').read()
lso, lss = struct.unpack_from('<QQ', sym, 0x48)  # localSymbolsOffset, localSymbolsSize (old fields)
if lso == 0 or lso > len(sym):
    lso, lss = struct.unpack_from('<II', sym, 0x48)
nlo, nlc, so, ss, eo, ec = struct.unpack_from('<6I', sym, lso)
syms = []
for i in range(nlc):
    strx, ntype, nsect, ndesc, val = struct.unpack_from('<IBBHQ', sym, lso + nlo + i * 16)
    if ntype & 0xe0 or (ntype & 0x0e) != 0x0e or val == 0:
        continue
    s = lso + so + strx
    syms.append((val, sym[s:sym.index(b'\0', s)].decode(errors='replace')))
syms.sort()
vals = [v for v, _ in syms]
print(f'# {len(images)} images, {len(syms)} local symbols', file=sys.stderr)
for a in addrs:
    u = a - slide
    i = bisect.bisect_right(bases, u) - 1
    img = os.path.basename(images[i][1]) if i >= 0 else '?'
    j = bisect.bisect_right(vals, u) - 1
    name = f'{syms[j][1]}+{u - syms[j][0]:#x}' if j >= 0 and u - syms[j][0] < 0x100000 else '?'
    print(f'{a:#x} {u:#x} {img:28s} {name}')
