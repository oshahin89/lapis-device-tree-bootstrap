#!/usr/bin/env python3
"""Give a lapis27.adt the iPhone's /arm-io/isp with camera-rear = 1 (k195): MobileGestalt looks there for the cameras
(still-camera, rear-facing-camera), and SpringBoard shows Camera.app (SBAppTags still-camera) only with them. hakios's
loader does the same with cam=5 (arch/arm64/boot/src/run.c): an "isp" node of that one property, neither a compatible
nor a device_type, so no driver matches it. (The MobileGestalt cache is made again at every boot: var_store skips it.)

  lapis27_adt_camera.py IN.adt OUT.adt
"""
import struct
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lapis_mkadt import parse, serialize, Node  # noqa: E402


def main():
    src, dst = sys.argv[1], sys.argv[2]
    data = open(src, 'rb').read()
    root, _ = parse(data)
    arm_io = next(c for c in root.children if c.props[0][2] == b'arm-io\0')
    if any(c.props[0][2] == b'isp\0' for c in arm_io.children):
        sys.exit('lapis27_adt_camera: /arm-io/isp is there already')
    arm_io.children.append(Node('isp', [('camera-rear', struct.pack('<I', 1))]))
    out = serialize(root)
    check, _ = parse(out)
    open(dst, 'wb').write(out)
    print(f'lapis27_adt_camera: {src} -> {dst}: /arm-io/isp camera-rear = 1 ({len(data)} -> {len(out)} bytes)')


if __name__ == '__main__':
    main()
