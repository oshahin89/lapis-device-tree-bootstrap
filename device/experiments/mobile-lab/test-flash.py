#!/usr/bin/env python3
"""Host regression for the actual flash entry point and common helpers.

Use only temporary regular files. Substitute Android identity, confirmation,
paths and known boot constants; exercise real digest, staging, write/readback,
receipt and rollback control flow. No Android connection or block-device IO.
"""
import hashlib
import os
from pathlib import Path
import re
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
STOCK = b'S' * 4096
LATE = b'L' * 4096
ACTIVE = b'A' * 4096
OTHER = b'B' * 4096
UNKNOWN = b'U' * 4096

def sha(data):
    return hashlib.sha256(data).hexdigest()


def main():
    with tempfile.TemporaryDirectory(prefix='lapislab-test-') as temp:
        root = Path(temp)
        lab = root / 'LapisLab'
        (lab / 'stock').mkdir(parents=True)
        (lab / 'images').mkdir()
        kit = root / 'kit'
        kit.mkdir()
        boot = root / 'boot_a'
        other = root / 'boot_b'
        other.write_bytes(OTHER)
        stock = lab / 'stock/boot_a-stock-OS4.0.11.0.XPPMIXM.img'
        stock.write_bytes(STOCK)
        late = lab / 'images/late.img'
        active = lab / 'images/active.img'
        future = lab / 'images/future.img'
        late.write_bytes(LATE)
        active.write_bytes(ACTIVE)
        future.write_bytes(UNKNOWN)
        writes = root / 'writes'
        receipt = kit / '.verified-test-sha256'
        script = (HERE/'flash-test.sh').read_text().replace(
            '4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034', sha(LATE)).replace(
            '3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064', sha(ACTIVE))
        (kit/'flash-test.sh').write_text(script)
        common = (HERE/'common.sh').read_text()
        common = common.replace('export PATH=/system/bin:/system/xbin:/sbin', 'export PATH=/usr/bin:/bin')
        common = common.replace('BASE=/sdcard/Download/LapisLab', f'BASE={lab}')
        common = common.replace('/storage/emulated/0/Download/LapisLab', str(lab))
        common = common.replace('BOOT=/dev/block/by-name/boot_a', f'BOOT={boot}')
        common = common.replace('OTHER=/dev/block/by-name/boot_b', f'OTHER={other}')
        common = common.replace('BOOT_BYTES=67108864', 'BOOT_BYTES=4096')
        common = common.replace('93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90', sha(STOCK))
        common = common.replace('/data/local/tmp/lapislab-write.XXXXXX', str(root/'stage.XXXXXX'))
        # Identity and interactive TTY are Android-specific. Simulate their failure/success.
        common = re.sub(r'identity\(\) \{.*?\n\}', 'identity() { [ "${IDENTITY:-ok}" = ok ] || fail "Mock device identity rejected"; }', common, count=1, flags=re.S)
        common = re.sub(r'confirm\(\) \{.*?\n\}', '''confirm() {
  same "${CONFIRM:-}" "$1" "Confirmation did not match"
  if [ "${CHANGE_AFTER_CONFIRM:-0}" = 1 ]; then printf changed > "$BOOT"; fi
}''', common, count=1, flags=re.S)
        # Exercise common.sh's actual write_boot function. Only this fake dd
        # can write the temporary boot file; inject write and readback faults.
        common += f'''
 dd() {{
   [ "$2" = "of=$BOOT" ] || fail "Unexpected test write destination"
   printf 'write\\n' >> '{writes}'
   count=$(wc -l < '{writes}')
   case "${{DD_MODE:-ok}}:$count" in
     fail-write:1|rollback-fail:*) printf corrupt > "$BOOT"; return 1;;
     bad-readback:1) printf corrupt > "$BOOT"; return 0;;
   esac
   command dd "$@"
 }}
 '''
        (kit/'common.sh').write_text(common)

        def run(label, current, args, expected, result, nwrite=0, msg=None, **extra):
            boot.write_bytes(current)
            writes.write_bytes(b'')
            env = dict(os.environ, CONFIRM='FLASH-BOOT-A-WITH-RECOVERY')
            env.update(extra)
            proc = subprocess.run(['sh', str(kit/'flash-test.sh'), *map(str,args)], env=env, capture_output=True, text=True)
            assert (proc.returncode == 0) == result, (label, proc.stdout, proc.stderr)
            assert boot.read_bytes() == expected, label
            assert other.read_bytes() == OTHER, label
            assert len(writes.read_text().splitlines()) == nwrite, (label, writes.read_text())
            assert not list(root.glob('stage.*')), label
            if msg: assert msg in proc.stdout+proc.stderr, (label, proc.stdout, proc.stderr)
            print('PASS',label)

        target = [late,sha(LATE)]
        transition = ['--from-sha256',sha(LATE),active,sha(ACTIVE)]
        run('stock dry run',STOCK,['--dry-run',*target],STOCK,True,msg='NO WRITE')
        assert not receipt.exists()
        run('stock to test',STOCK,target,LATE,True,1)
        assert receipt.read_text()==sha(LATE)+'\n'
        run('default stock-only from test',LATE,[active,sha(ACTIVE)],LATE,False,msg='not verified stock')
        receipt.unlink()  # Simulate the original kit which flashed K449 Late.
        run('known direct dry run',LATE,['--dry-run',*transition],LATE,True,msg='NO WRITE')
        assert not receipt.exists()
        run('known direct flash',LATE,transition,ACTIVE,True,1)
        assert receipt.read_text()==sha(ACTIVE)+'\n'
        run('wrong known previous hash',ACTIVE,transition,ACTIVE,False,msg='specified previous image')
        run('unknown current hash even when exact',UNKNOWN,['--from-sha256',sha(UNKNOWN),active,sha(ACTIVE)],UNKNOWN,False,msg='not a known test')
        run('invalid previous hash',LATE,['--from-sha256','short',active,sha(ACTIVE)],LATE,False)
        run('invalid target hash',LATE,['--from-sha256',sha(LATE),active,sha(LATE)],LATE,False,msg='Wrong image SHA-256')
        run('wrong device preflight',LATE,transition,LATE,False,IDENTITY='bad')
        run('changed current after prompt',LATE,transition,b'changed',False,msg='changed since preflight',CHANGE_AFTER_CONFIRM='1')
        run('missing or wrong confirmation',LATE,transition,LATE,False,CONFIRM='')
        stock.write_bytes(UNKNOWN)
        run('bad stock backup',LATE,transition,LATE,False,msg='Wrong image SHA-256')
        stock.write_bytes(STOCK)
        run('failed write restores stock',LATE,transition,STOCK,False,2,'stock restored and verified',DD_MODE='fail-write')
        run('bad readback restores stock',LATE,transition,STOCK,False,2,'stock restored and verified',DD_MODE='bad-readback')
        run('failed rollback reports blocker',LATE,transition,b'corrupt',False,2,'Rollback not verified',DD_MODE='rollback-fail')
        assert receipt.read_text()==sha(ACTIVE)+'\n'
        run('future stock to test identity stored',STOCK,[future,sha(UNKNOWN)],UNKNOWN,True,1)
        assert receipt.read_text()==sha(UNKNOWN)+'\n'
        run('future direct from verified receipt',UNKNOWN,['--from-sha256',sha(UNKNOWN),late,sha(LATE)],LATE,True,1)
        run('stock-path write failure restores stock',STOCK,target,STOCK,False,2,'stock restored and verified',DD_MODE='bad-readback')


if __name__ == '__main__':
    main()
