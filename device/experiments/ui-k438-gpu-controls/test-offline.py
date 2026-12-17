#!/usr/bin/env python3
"""Check K438 fixture parity and execute its actual supervisor on the host."""

from pathlib import Path
import re
import subprocess
import sys
import tempfile

base, stage = map(Path, sys.argv[1:])
old = (base / "lapis_content_test.m").read_text()
new = (stage / "lapis_content_test.m").read_text()
rows = r'\{@"lod_[^\n]*?\}'
assert re.findall(rows, new)[:17] == re.findall(rows, old)
assert re.findall(rows, new)[17:] == [
    f'{{@"{shader}",{slot},true,true,true,1,0x3400}}'
    for slot, shader in enumerate(("lod_fetch0", "lod_matrix_fetch1")) for _ in range(4)
]
for file in base.glob("*.ll"):
    assert file.read_bytes() == (stage / file.name).read_bytes()
matrix = (stage / "lod_matrix_fetch1.ll").read_text()
assert matrix.replace("lod_matrix_fetch1", "lod_fetch0").replace(
    '!"air.texture", !"air.location_index", i32 1',
    '!"air.texture", !"air.location_index", i32 0',
) == (base / "lod_fetch0.ll").read_text()
supervisor = new[new.index("extern char **environ;"):new.index("\nint\nmain(")]
mode_parser = new[new.index("static int\nlod_case_index"):new.index("\nstatic bool\nlod_controls")]
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    child = root / "child"
    child.write_text(
        '#!/bin/sh\ncase "$TEST:$1" in\n'
        'fault:--lod-17) kill -s TERM "$$" ;;\n'
        'init:--lod-17) exit 3 ;;\n'
        'wrong:--lod-17) exit 1 ;;\nesac\nexit 0\n'
    )
    child.chmod(0o700)
    host = root / "host.c"
    host.write_text(
        '#include <errno.h>\n#include <signal.h>\n#include <spawn.h>\n#include <stdio.h>\n'
        '#include <string.h>\n#include <unistd.h>\n#include <sys/wait.h>\n'
        'enum { GPU_INIT_FAILED = 3 };\n' + mode_parser + supervisor
        .replace('/hakios/bin/lapis_content_test', str(child))
        .replace('unsigned left = 60;', 'unsigned left = 0;')
        .replace('usleep(250000);', 'usleep(1000);') +
        '\nint main(void) { return boot_isolated(); }\n'
    )
    binary = root / "host"
    subprocess.run(["cc", "-Wall", "-Wextra", "-Werror", str(host), "-o", str(binary)], check=True)
    for scenario in ("ok", "fault", "wrong", "init"):
        run = subprocess.run([binary], env={"TEST": scenario}, capture_output=True, text=True, timeout=10)
        starts = re.findall(r"LAPIS ISOLATED BEGIN (\S+)", run.stdout)
        assert run.returncode == (scenario != "ok"), run.stdout
        if scenario == "init":
            assert starts == ["--lod-17"], run.stdout
            assert run.stdout.count("K438 SKIP ") == 18
            continue
        assert len(starts) == len(set(starts)) == 19, run.stdout
        assert starts[:8] == [f"--lod-{i:02d}" for i in range(17, 25)]
        assert "LAPIS ISOLATED EXIT --mip-chain 0" in run.stdout
        if scenario == "fault":
            assert "LAPIS ISOLATED SIGNAL --lod-17 15" in run.stdout
print("K438 fixture parity and 19-child schedule verified; faults and pixel failures continue, GPU init failures mark all skipped cases")
