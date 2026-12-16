#!/usr/bin/env python3
"""Give a lapis27.adt the iPhone's /product/camera "flash" (k130): MobileGestalt's camera-flash, without which Control
Center has no flashlight button. hakios's loader does the same with torch=N (arch/arm64/boot/src/run.c: the identity's
camera "flash" alone). The value is the identity's (DeviceTree.im4p of the IPSW: u32 1).

  lapis27_adt_flash.py IN.adt OUT.adt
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
    product = next(c for c in root.children if c.props[0][2] == b'product\0')
    if any(c.props[0][2] == b'camera\0' for c in product.children):
        sys.exit('lapis27_adt_flash: /product/camera is there already')
    product.children.append(Node('camera', [('flash', struct.pack('<I', 1))]))
    out = serialize(root)
    check, _ = parse(out)
    open(dst, 'wb').write(out)
    print(f'lapis27_adt_flash: {src} -> {dst}: /product/camera flash = 1 ({len(data)} -> {len(out)} bytes)')


if __name__ == '__main__':
    main()
