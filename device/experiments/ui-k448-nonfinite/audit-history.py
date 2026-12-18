#!/usr/bin/env python3
"""Read historic boot images and compare actual embedded components, without rebuilding."""
import hashlib
from pathlib import Path
import struct
import sys
import tempfile

sys.path[:0] = ['tools', 'tools/ios-sweet', 'reference/hakios-xnu-kernel/tools/apfs']
import apfs
import lapis_boot_pack as boot
import lapis_lz4 as lz4
import mkpayload

ARTIFACTS = Path('artifacts')
# Select released/tested primary manifests. Exclude local draft packages.
DIRECTORIES = '''
k429-r32float-build.7BJzH0
k430-sustained-present.adjhlA
k431-charge-build.fuu2Dz
k432-mip-build.tlFLmZ
k433-mip-control.SizvHO
k434-valhall-fetch.deCwuM
k435-lod-controls
k436-centered-lods.RE4Nwu
k437-isolated-lods.T9OWbD
k438-sampler-matrix.jRejVi
k439-display.4V7UOy
k440-fetch.LmyPhf
k441-txf.jJJhyL
k442-live-views.7I17Ng
k443-native-views.5xxIxE
k444-spatial.6XiBiq
k445-producer.XnPhSq
k446-xr-producer.gRvPb3
k447-replay.HJIGoR
k448-nonfinite.ArHXxo
'''.split()


def sha(data):
    return hashlib.sha256(data).hexdigest()


def inventory(data):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / 'ramdisk.apfs'
        path.write_bytes(data)
        container = apfs.Container(str(path))
        try:
            volume = apfs.pick_volume(container, 'root')
            result = {}
            for name, _, file_id, kind in apfs.walk(volume, apfs.ROOT_DIR_INO_NUM):
                inode = volume.inode(file_id)
                result[name] = (kind, inode.mode, inode.owner, inode.group,
                                sha(inode.contents()) if inode.is_reg or inode.is_link else '')
            return result
        finally:
            container.close()


def inspect(path, expected, stock):
    image = path.read_bytes()
    assert len(image) == 67108864 and sha(image) == expected, path
    raw = lz4.decompress(boot.verify_layout(stock, image)['kernel'])
    offset = raw.index(b'SWEETXNU\x01\0\0\0')
    count, = struct.unpack_from('<I', raw, offset + 12)
    adt, size = struct.unpack_from('<2Q', raw, offset + 32)
    android, = struct.unpack_from('<Q', raw, 0x20)
    segments = [struct.unpack_from('<4Q', raw, offset + mkpayload.SEG_TABLE + 32*i)
                for i in range(count)]
    pieces = [raw[offset+off:offset+off+length] for _, _, off, length in segments]
    assert len(pieces) > 2 and all(len(part) == seg[3] for part, seg in zip(pieces, segments))
    components = {'kernel': sha(''.join(sha(p) for p in pieces[:-2]).encode()),
                  'md0': sha(pieces[-2]), 'md1': sha(pieces[-1]),
                  'adt': sha(raw[offset+adt:offset+adt+size]),
                  'shim': sha(raw[:offset]), 'android': sha(raw[android:]),
                  'args': sha(raw[offset+mkpayload.CMDLINE:offset+mkpayload.SEG_TABLE])}
    return components, inventory(pieces[-1])


def main():
    stock = Path('device/os4011_readback/boot.img').read_bytes()
    assert sha(stock) == '93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90'
    previous, prev_files = {}, {}
    for directory in DIRECTORIES:
        folder = ARTIFACTS / ('.gpu-' + directory)
        records = [line.split() for line in (folder/'SHA256SUMS').read_text().splitlines()
                   if line.split()[-1].endswith('.img')]
        assert len(records) == 1
        expected, name = records[0]
        components, files = inspect(folder/name, expected, stock)
        changed = [part for part in components if components[part] != previous.get(part)]
        changed_files = sorted(name for name in files.keys() | prev_files.keys()
                               if files.get(name) != prev_files.get(name))
        print(directory[:4], expected, 'components', ','.join(changed), 'APFS',
              ','.join(changed_files) if previous else f'{len(files)} entries', flush=True)
        previous, prev_files = components, files


if __name__ == '__main__':
    main()
