#!/usr/bin/env python3
"""Build the Apple device tree the hakios xnu-12377 kernel expects, for lapis (iOS 27 track).

  lapis27_mkadt.py OUT.adt --identity DeviceTree.d431ap.im4p [--cpus N] [--seed HEX16] [--qemu]
  lapis27_mkadt.py --dump FILE.adt

hakios-xnu-kernel's UEFI loader builds this tree at boot (arch/arm64/boot/src/run.c, run_kernel). Lapis
boots through LK, the dual image and our shim (tools/lapis_shim/loader.c), which copy a prebuilt tree
from the SWEETXNU payload. This writes that tree offline with the same nodes and properties:

  /                 the iPhone's identity (root props of its own device tree), platform-name, serials
  /chosen           random-seed (256 bytes), dram-base/size, display-scale/size, psci-method,
                    darwin-board = "lapis", unit identity, NVRAM proxy image, memory-map (RAMDisk
                    entries are added by mkpayload.py --ramdisk)
  /defaults /product (+haptics) /buttons /options /pram
  /cpus             cpu0..N-1 (boot core first), small-core on the A55s
  /arm-io           ranges = <0 io-base io-size>, gic (arm,gic-v3)

Values come from device/xnu27/lapis/{board.dts,soc.dtsi}. The identity is read with hakios's
arch/arm64/boot/mkidentity.py (HAKIOS, default reference/hakios-xnu-kernel). The random seed and unit
identity are fixed per image (one --seed), not per boot as the hakios loader does: fine for bring-up.
"""
import argparse
import importlib.util
import json
import os
import struct
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
with open(os.path.join(REPO, 'device/lapis_modem_map.json'), encoding='utf-8') as f:
    MODEM_MAP = json.load(f)
sys.path.insert(0, os.path.join(REPO, 'tools'))
from lapis_mkadt import Node, serialize, parse, dump, u32, u64, cstr  # noqa: E402

# --- lapis (device/xnu27/lapis) ------------------------------------------------------------------
BOARD = 'lapis'
IO_BASE, IO_SIZE = 0x0C000000, 0x14000000
GIC_DIST, GIC_REDIST, GIC_REDIST_SIZE = 0x0C000000, 0x0C040000, 0x200000
CORES, CORE_SHIFT, SMALL_CORES = 8, 8, 0x0F
PSCI = 'smc'
TIMEBASE = 13000000                      # arm,armv8-timer clock-frequency (CNTFRQ_EL0)
# Kernel window inside the shim's safe RAM (0x140000000-0x32df00000): 6 GiB as the hakios loader caps it,
# the panic log in its last MB kept out of the kernel's memory.
PHYS_BASE, WINDOW = 0x140000000, 0x180000000
PANIC_LOG_RESERVE, PANIC_LOG_SIZE = 0x100000, 0x80000
PANIC_LOG_BASE = PHYS_BASE + WINDOW - PANIC_LOG_RESERVE
DRAM_SIZE = WINDOW - PANIC_LOG_RESERVE
NVRAM_BANK_SIZE = 0x2000


def use_qemu():
    """QEMU virt (gic-version=3, no EL3: PSCI by hvc) for tools/lapis_shim/qemu_shim.py: the shim and this
    tree tested together before the phone. Everything else (window, board name) stays lapis's."""
    global IO_BASE, IO_SIZE, GIC_DIST, GIC_REDIST, GIC_REDIST_SIZE, PSCI, TIMEBASE
    IO_BASE, IO_SIZE = 0x08000000, 0x08000000
    GIC_DIST, GIC_REDIST, GIC_REDIST_SIZE = 0x08000000, 0x080A0000, 0x100000
    PSCI, TIMEBASE = 'hvc', 62500000


def hakios_identity_module():
    path = os.path.join(os.environ.get('HAKIOS', os.path.join(REPO, 'reference/hakios-xnu-kernel')),
                        'arch/arm64/boot/mkidentity.py')
    spec = importlib.util.spec_from_file_location('mkidentity', path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def splitmix(state):
    """hakios src/unit.c unit_next, as a generator over a 64-bit seed"""
    mask = (1 << 64) - 1
    while True:
        state = (state + 0x9E3779B97F4A7C15) & mask
        z = state
        z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & mask
        z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & mask
        yield z ^ (z >> 31)


def unit_from_seed(seed):
    """hakios src/unit.c unit_from_seed: serial, MLB, ECID, MAC addresses, manifest hash"""
    alphabet = '0123456789ABCDEFGHJKLMNPQRSTUVWXYZ'
    r = splitmix(seed)
    serial = ''.join(alphabet[next(r) % len(alphabet)] for _ in range(10))
    mlb = ''.join(alphabet[next(r) % len(alphabet)] for _ in range(17))
    ecid = (next(r) & 0x000FFFFFFFFFFFFF) | 0x0001000000000000

    def address():
        a = bytearray(next(r).to_bytes(8, 'little')[:6])
        a[0] = (a[0] & ~3) | 2
        return a
    wifi, bluetooth = address(), address()
    if bluetooth[5] == wifi[5]:
        bluetooth[5] ^= 1
    manifest = b''.join(next(r).to_bytes(8, 'little') for _ in range(6))
    return serial, mlb, ecid, bytes(wifi), bytes(bluetooth), manifest


def nvram_image():
    """hakios src/nvram.c build_nvram_image: a CHRP image, Apple header and one empty common partition"""
    image = bytearray(NVRAM_BANK_SIZE)

    def header(at, sig, size, name):
        blocks = size // 16
        h = bytearray(16)
        h[0], h[2], h[3] = sig, blocks & 0xFF, blocks >> 8
        h[4:4 + len(name)] = name.encode()
        s = h[0] + sum(h[2:16])
        while s > 0xFF:
            s = (s & 0xFF) + (s >> 8)
        h[1] = s
        image[at:at + 16] = h
    header(0, 0x5A, 0x20, 'nvram')
    header(0x20, 0x70, NVRAM_BANK_SIZE - 0x20, 'common')
    image[20:24] = struct.pack('<I', 1)                        # generation
    lo, hi = 1, 0
    for b in image[20:]:
        lo = (lo + b) % 65521
        hi = (hi + lo) % 65521
    image[16:20] = struct.pack('<I', (hi << 16) | lo)          # Adler-32 after the checksum field
    return bytes(image)


def padded(text, size):
    return text.encode().ljust(size, b'\0')


def raw(props):
    """identity (name, value) pairs as Node props"""
    return [(n, v if isinstance(v, bytes) else bytes(v)) for n, v in props]


KEEP_P3 = True     # (G4, g4zk-g4zo: with sRGB and metal=1 the boot screen never goes; --srgb for the test)


def build(identity_path, cpus, seed, qemu=False):
    mi = hakios_identity_module()
    with open(identity_path, 'rb') as f:
        platform, (width, height, scale), sections = mi.identity(f.read())
    sec = dict(sections)
    serial, mlb, ecid, wifi, bluetooth, manifest = unit_from_seed(seed)
    rnd = splitmix(seed ^ 0xA5A5A5A5A5A5A5A5)
    random_seed = b''.join(next(rnd).to_bytes(8, 'little') for _ in range(32))

    chosen = Node('chosen', [
        ('random-seed', random_seed),
        ('dram-base', u64(PHYS_BASE)),
        ('dram-size', u64(DRAM_SIZE)),
        ('debug-enabled', u32(1)),
        ('display-scale', u32(scale)),
        ('display-size', u32(width, height)),
        ('display-rotation', u32(0)),
        ('psci-method', cstr(PSCI)),
        ('darwin-board', cstr(BOARD)),
        ('unique-chip-id', u64(ecid)),
        ('chip-id', u32(0x8015)),
        ('board-id', u32(0x06)),
        ('mac-address-wifi0', wifi),
        ('mac-address-bluetooth0', bluetooth),
        ('boot-manifest-hash', manifest),
        ('software-behavior', bytes(16)),
        ('firmware-version', cstr('iBoot-8422.100.650')),
        ('certificate-production-status', u32(1)),
        ('certificate-security-mode', u32(1)),
        ('effective-production-status-ap', u32(1)),
        ('effective-security-mode-ap', u32(1)),
        ('secure-boot', u32(1)),
        ('production-cert', u32(1)),
        ('development-cert', u32(0)),
        ('embedded-panic-log-size', u32(PANIC_LOG_SIZE)),
        ('nvram-bank-size', u32(NVRAM_BANK_SIZE)),
        ('nvram-bank-count', u32(1)),
        ('nvram-current-bank', u32(0)),
        ('nvram-proxy-data', nvram_image()),
    ], [Node('memory-map')])

    # the iPhone's "artwork-display-gamut" P3 made sRGB, as hakios' loader does (dt_identity, unless gamut=p3): with P3
    # Darwin takes the screen for an extended-colour one, and with metal=1 the window server draws every frame into
    # 8-byte BGRA10_XR ('&w4a') surfaces -- twice the GPU's memory traffic of BGRA, plus an 11 ms conversion a frame for
    # the panel (G4, g4zj: frames held the GPU 0.3-1.3 s). --srgb writes it; P3 stays the default for now.
    product_props = [(n, b'sRGB\0' if n == 'artwork-display-gamut' and not KEEP_P3 else v)
                     for n, v in raw(sec['identity_product'])]
    product = Node('product', product_props, [Node('haptics', raw(sec['identity_haptics']))])

    # boot core first, then the nearest ones: on lapis the shim enters on cpu0 (an A55)
    order = [0] + [c for d in range(1, CORES) for c in (d, -d) if 0 <= c < CORES][:CORES - 1]
    cpu_nodes = []
    for i, core in enumerate(order[:cpus]):
        props = [
            ('device_type', cstr('cpu')),
            ('state', cstr('running' if i == 0 else 'waiting')),
            ('reg', u32(core << CORE_SHIFT)),
            ('cpu-id', u32(i)),
            ('timebase-frequency', u64(TIMEBASE)),
            ('fixed-frequency', u64(TIMEBASE)),
            ('clock-frequency', u64(1800000000)),
            ('bus-frequency', u64(100000000)),
            ('memory-frequency', u64(100000000)),
            ('peripheral-frequency', u64(24000000)),
        ]
        if SMALL_CORES & (1 << core):
            props.append(('small-core', u32(1)))
        cpu_nodes.append(Node(f'cpu{i}', props))

    arm_io_children = [Node('gic', [
        ('device_type', cstr('interrupt-controller')),
        ('compatible', cstr('arm,gic-v3')),
        ('reg', u64(GIC_DIST - IO_BASE, 0x10000, GIC_REDIST - IO_BASE, GIC_REDIST_SIZE)),
    ])]
    modem_inventory = None
    if not qemu:
        ccif = MODEM_MAP['ccif']
        dpmaif = MODEM_MAP['dpmaif']
        md_control = MODEM_MAP['md_control']
        smem = MODEM_MAP['shared_memory']
        number = lambda value: int(value, 0)
        # Runtime Android FDT inventory only. Keep this outside /arm-io so it
        # cannot be mistaken for an enabled device or grant hardware ownership.
        modem_inventory = Node('lapis-modem-inventory', [
            ('compatible', cstr('lapis,mt6878-modem-inventory')),
            ('source', cstr('android-runtime-fdt')),
            ('ccif-ap-reg', u64(number(ccif['ap_base']), number(ccif['size']))),
            ('ccif-md-reg', u64(number(ccif['md_base']), number(ccif['size']))),
            ('ccif-interrupts', u32(*ccif['irqs'])),
            ('dpmaif-reg', u64(number(dpmaif['base']), number(dpmaif['size']))),
            ('dpmaif-interrupts', u32(*dpmaif['irqs'])),
            ('md-control-reg', u64(number(md_control['base']), number(md_control['size']))),
            ('md-control-interrupt', u32(md_control['irq'])),
            ('md-c-smem-reg', u64(number(smem['cache_base']), number(smem['cache_size']))),
            ('md-nc-smem-reg', u64(number(smem['nocache_base']), number(smem['nocache_size']))),
            ('dpmaif-cache-size', u64(number(dpmaif['cache_size']))),
            ('dpmaif-nocache-size', u64(number(dpmaif['nocache_size']))),
            ('dpmaif-pool-alloc-range', u64(number(dpmaif['pool_alloc_base']), number(dpmaif['pool_alloc_size']))),
            ('access-policy', cstr('inventory-only-no-mmio-no-dma')),
        ])

    arm_io = Node('arm-io', [
        ('device_type', cstr(BOARD)),
        ('ranges', u64(0, IO_BASE, IO_SIZE)),
        ('#address-cells', u32(2)),
        ('#size-cells', u32(2)),
    ], arm_io_children)

    root_children = [
        chosen,
        Node('defaults', [('kern.vm_compressor', u32(2))]),
        product,
        Node('buttons', [('home-button-type', u32(2)), ('opposed-power-vol-buttons', u32(1))]),
        Node('options'),
        Node('pram', [('reg', u64(PANIC_LOG_BASE, PANIC_LOG_SIZE))]),
        Node('cpus', [], cpu_nodes),
        arm_io,
    ]
    if modem_inventory is not None:
        root_children.append(modem_inventory)

    root = Node('device-tree', raw(sec['identity_root']) + [
        ('platform-name', cstr(platform)),
        ('serial-number', padded(serial, 32)),
        ('mlb-serial-number', padded(mlb, 32)),
        ('model-number', padded('MQAC2', 32)),
        ('region-info', padded('LL/A', 32)),
        ('regulatory-model-number', padded('A1865', 32)),
        ('#address-cells', u32(2)),
        ('#size-cells', u32(2)),
    ], root_children)
    # the root node is called "device-tree"; Node() put that name first already
    return root, (platform, width, height, scale, serial)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('out', nargs='?')
    ap.add_argument('--identity', help='the iPhone DeviceTree .im4p (or decoded .bin) of the IPSW')
    ap.add_argument('--cpus', type=int, default=1)
    ap.add_argument('--seed', default='6c61706973323701', help='16 hex digits: random-seed and unit identity')
    ap.add_argument('--qemu', action='store_true', help='QEMU virt GIC/PSCI/timer, for qemu_shim.py')
    ap.add_argument('--dump')
    ap.add_argument('--gpufw', help="the Mali CSF firmware (build/gpu/mali_csffw.bin, not in git): /chosen's lapis-gpufw")
    ap.add_argument('--srgb', action='store_true', help="artwork-display-gamut sRGB as hakios' loader writes it (default: the iPhone's P3)")
    a = ap.parse_args()
    global KEEP_P3
    KEEP_P3 = not a.srgb
    if a.dump:
        with open(a.dump, 'rb') as f:
            node, _ = parse(f.read())
        dump(node)
        return
    if not a.out or not a.identity:
        ap.error('OUT and --identity are needed')
    if not 1 <= a.cpus <= CORES:
        ap.error(f'--cpus 1..{CORES}')
    if a.qemu:
        use_qemu()
    root, (platform, width, height, scale, serial) = build(a.identity, a.cpus, int(a.seed, 16), qemu=a.qemu)
    if a.gpufw:
        # the GPU's firmware for lapis_gpu.c (device/lapis_ios27_gpu_plan.md, G1), padded to whole words
        with open(a.gpufw, 'rb') as f:
            fw = f.read()
        fw += bytes(-len(fw) % 4)
        chosen = next(n for n in root.children if n.props[0][2] == cstr('chosen'))
        chosen.props.append(('lapis-gpufw', 0, fw))
        print(f'{a.out}: /chosen lapis-gpufw, {len(fw)} bytes from {a.gpufw}')
    blob = serialize(root)
    with open(a.out, 'wb') as f:
        f.write(blob)
    print(f'{a.out}: {len(blob)} bytes; identity {platform} {width}x{height}@{scale}x, board {BOARD}, '
          f'{a.cpus} cpu(s), dram {PHYS_BASE:#x}+{DRAM_SIZE:#x}, pram {PANIC_LOG_BASE:#x}, serial {serial}')


if __name__ == '__main__':
    main()
