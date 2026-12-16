#!/usr/bin/env python3
"""Read-only audit of candidate Settings artwork resources in a local APFS image."""

import argparse
import os
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "reference/hakios-xnu-kernel/tools/apfs"))
import apfs

PREFS = "Applications/Preferences.app"
LIB = "System/Library"
SYMBOLS = f"{LIB}/PrivateFrameworks/SFSymbols.framework"
BATTERY = f"{LIB}/PreferenceBundles/BatteryUsageUI.bundle"
PATHS = (
    f"{PREFS}/Assets.car",
    f"{PREFS}/Sidebar124.plist",
    f"{BATTERY}/Assets.car",
    f"{LIB}/PreferenceBundles/BluetoothSettings.bundle/Info.plist",
    f"{SYMBOLS}/CoreGlyphs.bundle/Assets.car",
    f"{SYMBOLS}/CoreGlyphsPrivate.bundle/Assets.car",
    f"{LIB}/PrivateFrameworks/IconFoundation.framework/Assets.car",
    f"{LIB}/CoreServices/CoreGlyphs.bundle",
    f"{LIB}/CoreServices/CoreGlyphsPrivate.bundle",
)
ICON_IDS = ("battery", "bluetooth", "wifi")


def read(volume, path):
    entry = volume.lookup(path)
    return volume.inode(entry[0]) if entry else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("donor_tree", type=Path)
    args = parser.parse_args()
    container = apfs.Container(str(args.image))
    issues = 0
    try:
        volume = apfs.pick_volume(container, "System")
        for path in PATHS:
            inode = read(volume, path)
            donor = args.donor_tree / path
            if not inode or not donor.exists():
                print("MISSING", path)
                issues += 1
                continue
            expected = os.fsencode(os.readlink(donor)) if donor.is_symlink() else donor.read_bytes()
            equal = inode.is_link == donor.is_symlink() and inode.contents() == expected
            print("MATCH" if equal else "DIFF", path)
            issues += not equal
        settings = read(volume, f"{PREFS}/Preferences")
        data = settings.contents() if settings else b""
        for name in ICON_IDS:
            key = f"com.apple.graphic-icon.{name}"
            found = key.encode() + b"\0" in data
            print("REFERENCE" if found else "NO EXACT REFERENCE", key)
            issues += not found
    finally:
        container.close()
    return bool(issues)


if __name__ == "__main__":
    sys.exit(main())
