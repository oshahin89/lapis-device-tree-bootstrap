#!/usr/bin/env python3
"""Summarize an unmodified SWEETLOG capture without printing raw log lines."""
import argparse
import bisect
from collections import Counter, defaultdict
from pathlib import Path
import re
import struct

TARGET = re.compile(
    r"tl: K c (\d+) d (\d+) f ([01]) r (-?\d+) fail ([01]) ops (\d+) subs (\d+) omit ([01]) targets((?: \d+:[0-9a-f]+)*)"
)
FRAME = re.compile(
    r"tl: pixels (\d+) at (\d+) input ([0-9a-f]+) inputID \d+ src [0-9a-f]+ fbmem ([0-9a-f]+) "
    r"dim (\d+) surf0 (\d+) gen0 \d+ layers [0-9a-f]+ xr ([0-9a-f]+) expected ([0-9a-f]+)"
)


def ring(path):
    data = Path(path).read_bytes()
    magic, version, size, written, flushes = struct.unpack_from("<8sIIQQ", data)
    if (magic, version, size) != (b"SWEETLOG", 1, 4194304) or len(data) != 4096 + size:
        raise ValueError("invalid SWEETLOG header or length")
    body = data[4096:]
    if written < size:
        body = body[:written]
    else:
        cursor = written % size
        body = body[cursor:] + body[:cursor]
    return body.decode("utf8", errors="replace"), written >= size, flushes


def analyze(log, low, high):
    def inside(t):
        return low <= int(t) <= high

    events = Counter()
    ready = {
        int(frame): int(ts) for frame, ts in re.findall(r"tl: v (\d+) ready (\d+)", log)
    }
    touch = {t for t in re.findall(r"tl: p \d+ \d+ \d+ \d+ at (\d+)", log) if inside(t)}
    sends = set(re.findall(r"tl: i \d+ posted (\d+) read \d+ sent \d+", log))
    events["touch_posts"] = len(touch)
    events["touch_delivered_by_bridge"] = len(touch & sends)
    targets = defaultdict(list)
    for c, done, fence, result, fail, ops, subs, omit, ids in TARGET.findall(log):
        if inside(done):
            events["metal_batches"] += 1
            events["metal_batches_with_fence"] += int(fence)
            events["metal_batches_failed"] += int(result != "0" or fail == "1")
            events["metal_batches_target_list_truncated"] += int(omit)
            events["metal_batches_without_surface_id"] += int(not any(not p.startswith("0:") for p in ids.split()))
        if result == "0" and fail == "0":
            for p in ids.split():
                sid, flags = p.split(":")
                if sid != "0":
                    targets[int(sid)].append((int(done), int(fence), int(flags, 16)))
    times = {}
    for sid, history in targets.items():
        history.sort()
        times[sid] = [t for t, _, _ in history]
    tags = defaultdict(Counter)
    for frame, t, packed, fb, dim, sid, raw, expected in FRAME.findall(log):
        if not inside(t):
            continue
        events["paired_frames"] += 1
        if int(raw, 16) and int(expected, 16):
            events["valid_xr10_frames"] += 1
            events["xr10_conversion_mismatches"] += int(packed != expected)
        sid = int(sid)
        if not sid:
            continue
        tags[sid][(raw, expected, packed, fb, dim)] += 1
        boundary = ready.get(int(frame))
        if boundary is None:
            continue
        j = bisect.bisect_right(times.get(sid, []), boundary) - 1
        if j >= 0 and boundary - times[sid][j] <= 250000:
            _, fence, flags = targets[sid][j]
            events["frames_with_matching_target_within_250ms_before_ready"] += 1
            events["frames_with_matching_fenced_target_within_250ms_before_ready"] += fence
            events["frames_matching_a_target_with_fallback_storage"] += int(bool(flags & 8))
    return dict(events), {sid: {"frames": sum(c.values()), "unique_tuples": len(c), "dominant": c.most_common(1)[0][1]}
                          for sid, c in sorted(tags.items())}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture")
    p.add_argument("--start", type=float, default=0, help="first boot-monotonic second")
    p.add_argument("--end", type=float, default=1e12, help="last boot-monotonic second")
    a = p.parse_args()
    log, wrapped, flushes = ring(a.capture)
    events, surfaces = analyze(log, a.start * 1000000, a.end * 1000000)
    print(f"wrapped={wrapped} flushes={flushes} captured_lines={len(log.splitlines())}")
    for key, value in events.items():
        print(f"{key}={value}")
    for sid, counts in surfaces.items():
        print(f"surface={sid} {counts}")
    if not events.get("metal_batches"):
        print("No matching producer trace in this window. Do not infer no GPU work.")
    else:
        print("Same ID within a time window is a candidate association, not proof that a swap used that batch.")


if __name__ == "__main__":
    main()
