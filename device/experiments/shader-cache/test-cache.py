#!/usr/bin/env python3
"""Host filesystem transaction tests using the real cache-init C source."""
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent


def main():
    with tempfile.TemporaryDirectory(prefix="lapis-cache-test-") as tmp:
        temp = Path(tmp)
        exe = temp / "cache-init"
        subprocess.run(["cc", "-DCACHE_HOST_TEST", "-Wall", "-Wextra", "-Werror",
                        "-Wno-deprecated-declarations", "-std=c11", str(HERE/"cache-init.c"),
                        "-lcrypto", "-o", str(exe)], check=True)

        def fixture(label):
            root = temp / label
            for path in ("mobile/Library", "db", "tmp", "run"):
                (root/path).mkdir(parents=True)
            return root

        def run(root, mode, *args, expect=0, extra=None, reboot=True):
            marker = root/"run/lapis-cache-init"
            if reboot:
                marker.unlink(missing_ok=True)
            result = subprocess.run([exe, root, mode, *args], capture_output=True,
                                    text=True, env=os.environ | (extra or {}))
            assert result.returncode == expect, result.stderr
            if expect != 77 and reboot:
                assert marker.exists() and ("NOT_VERIFIED_COLD" in marker.read_text()) == bool(expect)
            return result.stderr

        r = fixture("normal")
        cache = r/"mobile/Library/LapisShaders"
        db = r/"db/hakios-metal-cache"
        cache.mkdir(mode=0o750)
        cache.chmod(0o750)  # explicit fixture metadata under private build umask
        db.mkdir(mode=0o700)
        (cache/"initial.nir").write_bytes(b"old")
        (db/"stage").write_bytes(b"legacy")
        os.chmod(cache/"initial.nir", 0o640)
        os.setxattr(cache/"initial.nir", "user.lapis", b"metadata")
        ino = (cache/"initial.nir").stat().st_ino
        unrelated = r/"mobile/Library/Preferences"
        unrelated.mkdir()
        (unrelated/"keep").write_bytes(b"untouched")
        run(r, "WARM")
        assert (cache/"initial.nir").stat().st_ino == ino
        assert not (r/"db/lapis-shader-snapshots").exists()
        run(r, "COLD")
        archive = r/"db/lapis-shader-snapshots"
        first = next(archive.glob("snap-*"))
        assert not list(cache.iterdir()) and not list(db.iterdir())
        assert (first/"lapis/initial.nir").stat().st_ino == ino
        assert (cache.stat().st_mode & 0o777) == 0o750
        assert (first/"lapis/initial.nir").stat().st_mode & 0o777 == 0o640
        assert os.getxattr(first/"lapis/initial.nir", "user.lapis") == b"metadata"
        run(r, "COLD", expect=2, reboot=False)
        (cache/"new.nir").write_bytes(b"new")
        os.setxattr(cache/"new.nir", "user.lapis", b"new-metadata")
        run(r, "COLD")
        second = next(p for p in archive.glob("snap-*") if p != first)
        (cache/"current.nir").write_bytes(b"current")
        run(r, "RESTORE", first.name, expect=1)  # pre-K450 unknown ABI
        assert (cache/"current.nir").read_bytes() == b"current"
        run(r, "RESTORE", second.name)
        assert (cache/"new.nir").read_bytes() == b"new"
        assert os.getxattr(cache/"new.nir", "user.lapis") == b"new-metadata"
        assert (archive/"reference").read_text() == second.name
        assert second.exists() and not first.exists()
        assert any((p/"lapis/current.nir").exists() for p in archive.glob("snap-*"))
        run(r, "COLD")
        assert second.exists() and len(list(archive.glob("snap-*"))) == 2
        assert not list(cache.iterdir())
        assert (unrelated/"keep").read_bytes() == b"untouched"
        print("PASS warm, repeated cold, once per boot, ABI rejection, restore, reference retention, metadata")

        r = fixture("missing")
        run(r, "COLD")
        assert not (r/"mobile/Library/LapisShaders").exists()
        run(r, "COLD")
        print("PASS missing and empty cache locations")

        for name, setup in (
            ("symlink-leaf", lambda c: c.symlink_to(temp, target_is_directory=True)),
            ("symlink-child", lambda c: (c.mkdir(), (c/"link").symlink_to(temp))),
            ("hardlink", lambda c: (c.mkdir(), (c/"file").write_bytes(b"x"), os.link(c/"file", c/"second"))),
        ):
            r = fixture(name)
            setup(r/"mobile/Library/LapisShaders")
            run(r, "COLD", expect=1)
            assert not (r/"db/lapis-shader-snapshots").exists()
        print("PASS unexpected symlinks and hardlink rejection")

        r = fixture("bad-archive")
        (r/"db/lapis-shader-snapshots").mkdir(mode=0o777)
        os.chmod(r/"db/lapis-shader-snapshots",0o777)
        run(r, "COLD", expect=1)
        r = fixture("low")
        c = r/"mobile/Library/LapisShaders"
        c.mkdir();(c/"file").write_bytes(b"preserve")
        failure=run(r, "COLD", expect=1, extra={"CACHE_TEST_LOW":"1"})
        assert "K451 RAM blocks=196608 bfree=1 bavail=1 bsize=16384" in failure
        assert "K451 BUDGET active=8 extra=0" in failure and "flags=24" in failure
        assert "K439R 21 cache NOT_VERIFIED_COLD end=" in failure
        assert not list((r/"db/lapis-shader-snapshots").glob("snap-*"))
        assert (c/"file").read_bytes() == b"preserve"
        print("PASS archive permission and low-storage failure")

        r = fixture("interrupted")
        c = r/"mobile/Library/LapisShaders"
        c.mkdir();(c/"file").write_bytes(b"preserve")
        run(r, "COLD", expect=77, extra={"CACHE_TEST_INTERRUPT":"1"})
        assert not c.exists()
        run(r, "COLD", expect=1)
        assert next((r/"db/lapis-shader-snapshots").glob("pending-*/lapis/file")).read_bytes() == b"preserve"
        print("PASS interrupted transaction preserves pending original and rejects retry")

        r = fixture("tampered")
        c = r/"mobile/Library/LapisShaders";c.mkdir();(c/"file").write_bytes(b"old")
        run(r,"COLD");(c/"file").write_bytes(b"new");run(r,"COLD")
        archive = r/"db/lapis-shader-snapshots"
        selected = next(p for p in archive.glob("snap-*") if (p/"lapis/file").read_bytes() == b"new")
        (selected/"lapis/file").write_bytes(b"tampered")
        run(r, "RESTORE", selected.name, expect=1)
        assert (selected/"lapis/file").read_bytes() == b"tampered"
        print("PASS manifest identity and digest failure")


if __name__ == "__main__":
    main()
