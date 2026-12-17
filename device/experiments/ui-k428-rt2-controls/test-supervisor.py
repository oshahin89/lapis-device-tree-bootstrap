#!/usr/bin/env python3
"""Exercise the boot supervisor against real child exits and SIGSEGV on the host."""
from pathlib import Path
import resource
import subprocess
import sys
import tempfile

src = Path(sys.argv[1]).read_text()
supervisor = src[src.index("extern char **environ;"):src.index("\nint\nmain(")]
assert 'const char *path = "/hakios/bin/lapis_content_test";' in supervisor
with tempfile.TemporaryDirectory() as tmp:
    p = Path(tmp)
    child = p / "child.sh"
    child.write_text('''#!/bin/sh
case "$1" in
 --live-draw) kill -SEGV $$ ;;
 --rt2-bgra) exit 2 ;;
esac
exit 0
''')
    child.chmod(0o700)
    source = p / "test.c"
    source.write_text('''#define _DEFAULT_SOURCE
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
'''+supervisor.replace('"/hakios/bin/lapis_content_test"', '"'+str(child)+'"')
              .replace('unsigned left = 60;', 'unsigned left = 0;')
              + '\nint main(void) { return boot_isolated(); }\n')
    exe = p / "test"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(exe)], check=True)
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    r = subprocess.run([str(exe)], text=True, capture_output=True)
    assert r.returncode == 1, r
    assert "LAPIS ISOLATED EXIT --native-control 0" in r.stdout
    assert "LAPIS ISOLATED EXIT --rt2-bgra 2" in r.stdout
    assert "LAPIS ISOLATED EXIT --rt2-xr 0" in r.stdout
    assert "LAPIS ISOLATED EXIT --store-only 0" in r.stdout
    assert "LAPIS ISOLATED SIGNAL --live-draw 11" in r.stdout
    assert "LAPIS ISOLATED EXIT --live-blit 0" in r.stdout
    assert r.stdout.index("SIGNAL --live-draw") < r.stdout.index("EXIT --live-blit")
print("PASS independent child exits and SIGSEGV isolation")
