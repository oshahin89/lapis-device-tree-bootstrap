#!/usr/bin/env python3
"""lapis27_mkapfs_keep.py OLD.apfs TREE OUT.apfs [--drop REL]... [--old REL=FILE]...: mkapfs.py -z of TREE, laid out so
that it differs from OLD.apfs (what the phone's iosroot holds) in as few blocks as possible.

mkapfs.py puts the metadata first and then every file's data in inode order: one file more and every block of data
after it moves (5.7 GB to write again). Here the data of every file that OLD has too, with the same number of blocks,
stays where OLD has it; new or resized streams, the trees, the internal pool and its bitmaps go after OLD's end.
Blocks this image does not use keep OLD's bytes, so the difference (tools/lapis27_root_patch.py) is the metadata
plus the new data.

OLD's layout is computed again from TREE as it was: --drop REL leaves out what has been added since, --old REL=FILE
puts back a file's earlier content. It is checked against OLD.apfs (every placed file's first block compared) before
anything is written. The UUIDs come from OLD's name (mkapfs.py derives them from the output's base name).
"""
import argparse
import os
import stat
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MK = os.path.join(HERE, '..', 'reference', 'hakios-xnu-kernel', 'tools', 'apfs', 'mkapfs.py')
sys.path.insert(0, os.path.dirname(MK))     # (by name: the compressing processes unpickle mkapfs.compressed_fork)
import mkapfs as mk  # noqa: E402
BS = mk.BS


def stream_keys(v):
    """sid -> (path, 'rsrc' | 'file')"""
    keys = {}
    path_of = {node.oid: node.path for node, parent in v.items}
    for oid, (hdr, sid) in v.decmpfs.items():
        keys[sid] = (path_of[oid], 'rsrc')
    for sid in v.data:
        if sid not in keys:
            keys[sid] = (path_of[sid], 'file')
    return keys


def remove(root, rel):
    parts = rel.split('/')
    node = root
    for p in parts[:-1]:
        node = node.children[p]
    del node.children[parts[-1]]


def find(root, rel):
    node = root
    for p in rel.split('/'):
        node = node.children[p]
    return node


class Keep(mk.Container):
    """A container whose data stays where OLD (a laid-out Container) has it."""

    def __init__(self, vols, slack, seed, old):
        super().__init__(vols, slack, seed)
        self.old = old
        ov = old.vols[0]
        okeys = stream_keys(ov)
        self.old_ext = {okeys[sid]: ext for sid, ext in ov.extents.items()}
        self.tail0 = old.block_count            # everything new goes after OLD's last block

    def _layout(self, block_count):
        self.bc = block_count
        bpc = BS * 8
        self.chunks = mk.div_up(block_count, bpc)
        self.chunks_per_cib = (BS - 40) // 32
        self.cibs = mk.div_up(self.chunks, self.chunks_per_cib)
        self.cibs_per_cab = (BS - 40) // 8
        cabs = mk.div_up(self.cibs, self.cibs_per_cab)
        self.cabs = 0 if cabs == 1 else cabs
        self.ip_blocks = (self.chunks + self.cibs + self.cabs) * 3
        self.ip_bm_size = mk.div_up(self.ip_blocks, bpc)
        self.ip_bmap_blocks = 16 * self.ip_bm_size
        self.bm_addr_off = mk.SM_BITMAP_XID_OFF + 8 * self.ip_bm_size
        self.bm_free_next_off = self.bm_addr_off + mk.div_up(2 * self.ip_bm_size, 8) * 8
        self.cib_addr_off = self.bm_free_next_off + self.ip_bmap_blocks * 2
        entries = self.cabs if self.cabs > 1 else self.cibs
        self.sm_size = mk.div_up(entries * 8 + self.cib_addr_off, BS) * BS
        self.sm_blocks = self.sm_size // BS
        self.desc_base = 1
        self.desc_blocks = mk.cpoint_desc_blocks(block_count)
        self.data_base = self.desc_base + self.desc_blocks
        self.data_blocks = mk.cpoint_data_blocks(block_count)
        self.reaper_bno = self.data_base
        self.sm_bno = self.reaper_bno + 1
        self.ipfq_bno = self.sm_bno + self.sm_blocks
        self.mainfq_bno = self.ipfq_bno + 1
        self.eph_blocks = self.mainfq_bno - self.reaper_bno + 1
        at = self.data_base + self.data_blocks
        self.nx_omap_bno, self.nx_omap_root = at, at + 1
        at += 2
        oid = mk.OID_RESERVED
        self.sm_oid, self.reaper_oid, self.ipfq_oid, self.mainfq_oid = oid, oid + 1, oid + 2, oid + 3
        oid += 4
        assert len(self.vols) == 1
        v = self.vols[0]
        v.oid = oid
        oid += 1
        v.sb_bno = at
        v.omap_bno = at + 1
        at += 2
        # everything before must not reach OLD's first data block
        first_old = min(s for s, n in self.old_ext.values())
        assert at <= first_old, (at, first_old)
        v.place(0)
        v.fs_tree = mk.Tree(mk.T_FSTREE, mk.VIRTUAL, tree_flags=mk.BTREE_KV_NONALIGNED)
        n_fs = v.fs_tree.plan(v.fs_records())
        v.fs_oids = list(range(oid, oid + n_fs))
        oid += n_fs
        v.omap_tree = mk.Tree(mk.T_OMAP, mk.PHYSICAL, fixed=(16, 16), tree_flags=mk.BTREE_PHYSICAL)
        n_om = v.omap_tree.plan([(mk.struct.pack('<QQ', o, mk.XID), b'\0' * 16) for o in v.fs_oids])
        v.er_tree = mk.Tree(mk.T_BLOCKREF, mk.PHYSICAL, tree_flags=mk.BTREE_PHYSICAL | mk.BTREE_KV_NONALIGNED)
        n_er = v.er_tree.plan(v.extentref_records())
        tail = self.tail0
        v.omap_addrs = list(range(tail, tail + n_om))
        tail += n_om
        v.fs_addrs = list(range(tail, tail + n_fs))
        tail += n_fs
        v.er_addrs = list(range(tail, tail + n_er))
        tail += n_er
        v.snap_bno = tail
        tail += 1
        self.next_oid = oid
        self.ip_bm_base = tail
        tail += self.ip_bmap_blocks
        self.ip_base = tail
        tail += self.ip_blocks
        tail = self.place_keep(v, tail)
        v.fs_tree.plan(v.fs_records())
        v.er_tree.plan(v.extentref_records())
        self.used_end = tail
        return tail

    def place_keep(self, v, tail):
        keys = stream_keys(v)
        v.extents = {}
        kept = moved = 0
        total = 0
        for sid in sorted(v.data):
            n = mk.div_up(v.data[sid][2], BS)
            old = self.old_ext.get(keys[sid])
            if old is not None and old[1] == n:
                v.extents[sid] = old
                kept += 1
            else:
                v.extents[sid] = (tail, n)
                tail += n
                moved += 1
            total += n
        v.data_blocks = total
        self.kept_moved = (kept, moved)
        return tail


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('old_img')
    ap.add_argument('tree')
    ap.add_argument('out')
    ap.add_argument('--drop', action='append', default=[])
    ap.add_argument('--old', action='append', default=[])
    ap.add_argument('--time', type=int, default=1683900000)
    ap.add_argument('--slack', type=int, default=256)
    a = ap.parse_args()
    seed = os.path.basename(a.old_img)
    when = a.time * 1000000000

    # OLD's layout, again
    oroot = mk.read_tree(a.tree)
    for rel in a.drop:
        remove(oroot, rel)
    for spec_ in a.old:
        rel, _, src = spec_.partition('=')
        find(oroot, rel).source = src
    ospool = open(a.out + '.oldspool', 'w+b')
    ov = mk.Volume(0, 'System', oroot, True, when, ospool, [])
    oc = mk.Container([ov], a.slack, seed)
    oc.layout()
    assert oc.block_count * BS == os.path.getsize(a.old_img), (oc.block_count, os.path.getsize(a.old_img))
    # check: every stream's first block against OLD.apfs
    bad = 0
    with open(a.old_img, 'rb') as f:
        for sid, (start, n) in ov.extents.items():
            kind, where, size = ov.data[sid]
            if kind == 'file':
                with open(where, 'rb') as s:
                    want = s.read(min(size, BS))
            else:
                ospool.seek(where)
                want = ospool.read(min(size, BS))
            f.seek(start * BS)
            if f.read(len(want)) != want:
                bad += 1
    print(f'keep: OLD laid out again: {len(ov.extents)} streams, {bad} not where OLD.apfs has them')
    if bad:
        sys.exit('keep: the old layout does not match OLD.apfs: stop')
    ospool.close()
    os.unlink(a.out + '.oldspool')

    spool = open(a.out + '.spool', 'w+b')
    v = mk.Volume(0, 'System', mk.read_tree(a.tree), True, when, spool, [])
    c = Keep([v], a.slack, seed, oc)
    c.layout()
    partial = a.out + '.tmp'
    free = c.write(partial)
    spool.close()
    os.unlink(a.out + '.spool')
    # blocks this image leaves unused keep OLD's bytes
    used = set()
    for b in [0] + list(range(c.desc_base, c.desc_base + c.desc_blocks)) + \
            list(range(c.data_base, c.data_base + c.data_blocks)) + [c.nx_omap_bno, c.nx_omap_bno + 1, v.sb_bno, v.omap_bno]:
        used.add(b)
    used_ranges = [(s, n) for s, n in v.extents.values()]
    mask = bytearray(c.old.block_count)
    for b in used:
        if b < len(mask):
            mask[b] = 1
    for s, n in used_ranges:
        e = min(s + n, len(mask))
        if s < e:
            mask[s:e] = b'\1' * (e - s)
    filled = 0
    with open(a.old_img, 'rb') as fo, open(partial, 'r+b') as fn:
        b = 0
        while b < len(mask):
            if mask[b]:
                b += 1
                continue
            e = b
            while e < len(mask) and not mask[e] and e - b < 4096:
                e += 1
            fo.seek(b * BS)
            fn.seek(b * BS)
            fn.write(fo.read((e - b) * BS))
            filled += e - b
            b = e
    os.replace(partial, a.out)
    print(f'keep: {c.kept_moved[0]} streams kept in place, {c.kept_moved[1]} placed after OLD\'s end; '
          f'{filled} unused blocks keep OLD\'s bytes; {c.block_count} blocks, {free} free')


if __name__ == '__main__':
    main()
