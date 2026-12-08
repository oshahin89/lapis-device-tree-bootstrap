#!/usr/bin/env python3
"""lapis27_root_patch.py OLD.apfs NEW.apfs OUT_PREFIX: the 4 KiB blocks where NEW differs from OLD, for the phone.

The iOS 27 system image is written once into iosroot (tools/lapis27_write_root.sh, 5.7 GB over adb). A small change
to it (a launchd job, one program) is sent instead as the blocks that changed: mkapfs.py is deterministic (fixed
timestamps, files in path order), so an image rebuilt from the same tree with one more file differs from the one on
the phone in its metadata and in what comes after the new file. Close runs are merged (gap < 64 blocks).

Writes OUT_PREFIX.blocks (the new blocks, run after run), OUT_PREFIX.runs (one line a run:
"START COUNT OFFSET OLD_SHA256 NEW_SHA256", START in iosroot blocks, OFFSET in blocks of .blocks) and prints a
summary. tools/lapis27_root_patch.sh applies it on the phone: every run checked against OLD before anything is
written, the old blocks kept for restore, every run read back.
If NEW is longer than OLD, its runs beyond OLD's end have the old hash "any": iosroot holds unknown bytes there
(never zeros for certain), which the phone keeps for restore all the same.
"""
import hashlib
import os
import sys

B = 4096
GAP = 64
CHUNK = 4096            # blocks read at a time (16 MB)


def main():
    old_p, new_p, out = sys.argv[1:4]
    osz, nsz = os.path.getsize(old_p), os.path.getsize(new_p)
    assert osz % B == 0 and nsz % B == 0
    n_old, n_new = osz // B, nsz // B
    total = max(n_old, n_new)
    diff = []           # block numbers that differ
    with open(old_p, 'rb') as fo, open(new_p, 'rb') as fn:
        for base in range(0, total, CHUNK):
            a = fo.read(CHUNK * B)
            b = fn.read(CHUNK * B)
            cnt = max(len(a), len(b)) // B
            a = a.ljust(cnt * B, b'\0')
            b = b.ljust(cnt * B, b'\0')
            if a == b and base + cnt <= n_old:
                continue
            for i in range(cnt):
                # (every block beyond OLD's end is written: on the phone it is not the zeros OLD is padded with)
                if base + i >= n_old or a[i * B:(i + 1) * B] != b[i * B:(i + 1) * B]:
                    diff.append(base + i)
    runs = []
    for blk in diff:
        # (a run never crosses OLD's end: what lies beyond it on the phone is not known, see below)
        if runs and blk - (runs[-1][0] + runs[-1][1]) < GAP and (runs[-1][0] < n_old) == (blk < n_old):
            runs[-1][1] = blk - runs[-1][0] + 1
        else:
            runs.append([blk, 1])

    def read(f, start, count, limit):
        f.seek(start * B)
        data = f.read(count * B)
        return data.ljust(count * B, b'\0')

    off = 0
    with open(old_p, 'rb') as fo, open(new_p, 'rb') as fn, open(out + '.blocks', 'wb') as fb, \
            open(out + '.runs', 'w') as fr:
        for start, count in runs:
            a = read(fo, start, count, n_old)
            b = read(fn, start, count, n_new)
            fb.write(b)
            # beyond OLD's end iosroot holds whatever was there before (not zeros): "any"
            old_sha = hashlib.sha256(a).hexdigest() if start < n_old else 'any'
            fr.write(f'{start} {count} {off} {old_sha} {hashlib.sha256(b).hexdigest()}\n')
            off += count
    print(f'{len(diff)} blocks differ ({len(diff) * B / 1e6:.1f} MB) in {len(runs)} runs; '
          f'{off} blocks ({off * B / 1e6:.1f} MB) in {out}.blocks; old image {n_old} blocks, new {n_new}')


if __name__ == '__main__':
    main()
