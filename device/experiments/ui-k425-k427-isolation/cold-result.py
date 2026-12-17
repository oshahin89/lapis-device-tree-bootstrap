#!/usr/bin/env python3
"""Summarize cache provenance, brightness, input, and content without raw logs."""
import argparse
from collections import Counter
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ui-k418-present-cache"))
from analyze import decode, summary


def analyze(log):
    out = {}
    out["loaded_generation"] = re.findall(r"var_store: slot \d+: generation (\d+) of ", log)[:1]
    nir = [tuple(map(int, m)) for m in re.findall(
        r"shader cache: (\d+) read from disk, (\d+) made \((\d+) saved\)", log)]
    out["nir_first_and_last_hits_made_saved"] = [nir[0], nir[-1]] if nir else []
    out["maximum_nir_made_observed"] = max((m for _, m, _ in nir), default=None)
    out["logged_shader_timeouts"] = sum(int(n) for n in re.findall(r"tl: J c \d+ us \d+ ready \d+ timeout (\d+)", log))
    sv = re.findall(r"exec: (SpringBoard|backboardd|lapis_content_test)\[\d+\] ends by signal (\d+)", log)
    out["selected_process_signal_exits"] = Counter(sv)
    raw = [int(n) for n in re.findall(r"backlight: lapis: raw (\d+)", log)]
    out["commanded_brightness_min_max_last"] = [min(raw), max(raw), raw[-1]] if raw else []
    out["brightness_power_values"] = re.findall(r"backlight: SpringBoard sets power to (\d+)", log)
    bgra = re.findall(r"BGRA surface \d+ frame (\d+): (\d+) of \d+ samples not black, \d+ opaque; middle (0x[0-9a-f]+)", log)
    out["late_bgra_nonblack_and_center"] = Counter((int(n), col) for f,n,col in bgra if int(f) >= 300)
    xr = re.findall(r"XR10 surface \d+ frame (\d+): (\d+) of \d+ samples not black; middle (0x[0-9a-f]+) -> (0x[0-9a-f]+)", log)
    out["late_xr_nonblack_before_after"] = Counter((int(n), src, dst) for f,n,src,dst in xr if int(f) >= 300)
    out["scoped_pairs"] = summary(log)[0]
    out["ui_home_hits"] = len(re.findall(r"tl: UIKit hit \d+ win .*?class SBHomeScreenWindow", log))
    ks = [(int(c),f,int(r),int(fail),int(o),int(sub),int(om)) for c,f,r,fail,o,sub,om in re.findall(
        r"tl: K c (\d+) d \d+ f (\d+) r (-?\d+) fail (\d+) ops (\d+) subs (\d+) omit (\d+)", log)]
    out["command_buffer_outcomes"] = Counter((f,r,b,m) for c,f,r,b,_,_,m in ks)
    out["last_command_seconds"] = ks[-1][0]/1e6 if ks else None
    out["store_read_matches"] = len(re.findall(r"MATCH consumer phase [0-3](?! \()", log))
    out["live_input_matches"] = Counter(re.findall(r"MATCH buffer input (draw|blit) (nonzero control|late CPU write)", log))
    out["native_control_results"] = Counter(re.findall(r"CONTROL native (XR10|BGRA8) (PASS|FAIL)", log))
    out["last_live_checkpoint"] = re.findall(r"CHECKPOINT live (?:draw|blit) [^\n]+", log)[-1:]
    out["standalone_exit"] = re.findall(r"LAPIS CONTENT TEST EXIT (\d+)", log)
    return out


def self_test():
    result = analyze("shader cache: 0 read from disk, 1 made (0 saved)\n"
                     "shader cache: 9 read from disk, 5 made (5 saved)\n"
                     "backlight: lapis: raw 3541 taken\n"
                     "BGRA surface 3 frame 300: 0 of 13104 samples not black, 13104 opaque; middle 0xff000000\n"
                     "MATCH consumer phase 0\nMATCH consumer phase 1 (contents undefined)\n"
                     "MATCH buffer input blit nonzero control\n"
                     "CHECKPOINT live draw phase 0 encoding\n"
                     "exec: lapis_content_test[46] ends by signal 11")
    assert result["nir_first_and_last_hits_made_saved"] == [(0,1,0), (9,5,5)]
    assert result["commanded_brightness_min_max_last"] == [3541]*3
    assert result["late_bgra_nonblack_and_center"] == {(0, "0xff000000"): 1}
    assert result["store_read_matches"] == 1 and result["standalone_exit"] == []
    assert result["selected_process_signal_exits"] == {("lapis_content_test", "11"): 1}
    assert result["live_input_matches"] == {("blit", "nonzero control"): 1}
    assert result["last_live_checkpoint"] == ["CHECKPOINT live draw phase 0 encoding"]


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--self-test", action="store_true")
    p.add_argument("logs", type=Path, nargs="*")
    args = p.parse_args()
    if args.self_test:
        self_test()
        print("PASS cold-log classifier")
    for f in args.logs:
        log, wrapped, flushes = decode(f)
        print(f.name, "wrapped", wrapped, "flushes", flushes)
        for k, v in analyze(log).items():
            print(k, dict(v) if isinstance(v, Counter) else v)
