"""Exercise K437's real supervisor under Linux and verify expected half bits."""
from pathlib import Path
import re
import signal
import struct
import subprocess
import sys
import tempfile

base, stage = map(Path, sys.argv[1:3])
old = (base / "lapis_content_test.m").read_text()
new = (stage / "lapis_content_test.m").read_text()
# The actual ordered tuples, including shader, slot, sampler, LOD, and uniform
# marker, must be exactly those of K436. Bitcode inputs also remain unchanged.
table = r'\{@"lod_[^\n]*?\}'
assert len(re.findall(table, old)) == 17
assert re.findall(table, new) == re.findall(table, old)
for path in base.glob("lod_*.ll"):
    assert path.read_bytes() == (stage/path.name).read_bytes(), path
f = new[new.index('static int\nlod_case_index'):new.index('\nstatic bool\nlod_controls')]
supervisor = new[new.index('extern char **environ;'):new.index('\nint\nmain(')]
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    stub=d/"child"
    stub.write_text("""#!/bin/sh
ulimit -c 0
case "$1" in
  --lod-12) kill -s TERM $$ ;;
  --lod-13) while :; do :; done ;;
esac
exit 0
""")
    stub.chmod(0o755)
    (d/"test.c").write_text('''#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <spawn.h>
#include <signal.h>
#include <sys/wait.h>
''' + f + supervisor.replace('"/hakios/bin/lapis_content_test"', f'"{stub}"').replace(
        'unsigned left = 60;', 'unsigned left = 0;').replace(
        'usleep(250000);', 'usleep(1000);') +
        '\nint main(void) { setvbuf(stdout, NULL, _IOLBF, 0); return boot_isolated(); }\n')
    subprocess.run(["cc","-Wall","-Wextra","-Werror",str(d/"test.c"),"-o",str(d/"test")],check=True)
    r=subprocess.run([d/"test"], cwd=d, capture_output=True, text=True, timeout=8)
    assert r.returncode == 1
    modes=re.findall(r"LAPIS ISOLATED BEGIN (\S+)",r.stdout)
    assert len(modes)==len(set(modes))==25
    assert modes[:5]==[f"--lod-{i:02d}" for i in range(12,17)]
    assert {m for m in modes if m.startswith("--lod-")}=={f"--lod-{i:02d}" for i in range(17)}
    assert f"LAPIS ISOLATED SIGNAL --lod-12 {int(signal.SIGTERM)}" in r.stdout, (r.stdout, r.stderr)
    assert "LAPIS ISOLATED TIMEOUT --lod-13" in r.stdout
    assert "LAPIS ISOLATED EXIT --lod-16 0" in r.stdout
    assert "LAPIS ISOLATED EXIT --lod-11 0" in r.stdout

def half_bits(f):
    return int.from_bytes(struct.pack("<e",f),"little")

for value, first in [(0.125,0x2800),(0.25,0x2c00),(0.5,0x3000),(0.375,0x2e00)]:
    assert half_bits(value/4)==first
    for x in range(16):
        for y in range(16):
            # For all 16..64 texel mips only the top/left angle sees border
            # with integer-position normalized coordinates and linear imagery.
            wx, wy = (1 if x else .5), (1 if y else .5)
            assert half_bits(value*wx*wy)==half_bits(value)-((x==0)+(y==0))*0x400
print("K437 verified unchanged shaders/fixtures, 25 distinct children, centered priority, signal and timeout isolation, continued execution, and all corner half-bit expectations.")
