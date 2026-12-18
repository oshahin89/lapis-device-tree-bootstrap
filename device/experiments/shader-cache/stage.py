#!/usr/bin/env python3
"""Insert one synchronous pre-launchd cache transaction, in a fresh staged root."""
import argparse
from pathlib import Path
import re
import shutil


def stage(root, helper, mode, snapshot=None, pin=None):
    rc = root/"etc/rc"
    before = rc.read_text()
    assert before == "# Experiment: hand process 1 over to the real Darwin launchd.\nexec /sbin/launchd.darwin\n"
    assert mode in ("COLD", "WARM", "RESTORE")
    assert (mode == "RESTORE") == bool(snapshot)
    assert not (mode == "WARM" and pin)
    for value in (snapshot, pin):
        if value:
            assert re.fullmatch(r"snap-[0-9a-f]{32}", value)
    assert not (root/"share/hakios-metal-cache").exists()
    assert not (root/"bin/lapis_cache_init").exists()
    shutil.copyfile(helper, root/"bin/lapis_cache_init")
    (root/"bin/lapis_cache_init").chmod(0o755)
    arguments = " ".join(x for x in (mode, snapshot, pin) if x)
    rc.write_text(f"# Initialize the experimental shader cache after var_store load.\n"
                  f"/hakios/bin/lapis_cache_init {arguments}\n"+before)
    print("Installed synchronous cache hook", arguments)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("root", type=Path)
    p.add_argument("helper", type=Path)
    p.add_argument("--mode", choices=("COLD", "WARM", "RESTORE"), default="COLD")
    p.add_argument("--snapshot")
    p.add_argument("--pin")
    a = p.parse_args()
    stage(a.root, a.helper, a.mode, a.snapshot, a.pin)
