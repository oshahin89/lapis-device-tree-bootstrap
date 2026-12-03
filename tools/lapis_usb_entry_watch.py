#!/usr/bin/env python3
"""Observe Lapis Entry on one Linux USB port, independently of phone pstore."""
import argparse
import re
import time
from pathlib import Path


def port_state(node: Path) -> str:
    try:
        vid = (node / "idVendor").read_text().strip()
        pid = (node / "idProduct").read_text().strip()
    except OSError:
        return "absent-or-enumerating"
    if (vid, pid) != ("1209", "0001"):
        return "other-usb-device"
    try:
        if (node / "product").read_text().strip() == "Lapis Entry":
            return "lapis-entry-seen"
    except OSError:
        pass
    return "shared-test-id-without-entry-product"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="Linux USB topology port, e.g. 1-4")
    parser.add_argument("--seconds", type=int, default=120)
    args = parser.parse_args()
    if not re.fullmatch(r"[1-9]\d*-[1-9]\d*(?:\.[1-9]\d*)*", args.port):
        parser.error("--port must be a physical USB topology port")
    if not 1 <= args.seconds <= 300:
        parser.error("--seconds must be 1–300")
    node = Path("/sys/bus/usb/devices") / args.port
    start = time.monotonic()
    last = None
    seen = False
    print("ready", flush=True)
    while (elapsed := time.monotonic() - start) < args.seconds:
        state = port_state(node)
        if state != last:
            print(f"{elapsed:.3f}s {state}", flush=True)
            last = state
        seen |= state == "lapis-entry-seen"
        time.sleep(min(0.05, max(0, args.seconds - elapsed)))
    print("entry-seen" if seen else "entry-not-observed", flush=True)
    return 0 if seen else 1


if __name__ == "__main__":
    raise SystemExit(main())
