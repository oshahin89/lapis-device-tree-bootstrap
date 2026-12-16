/*
 * lapis_nvfs.h -- k225: the modem's NVRAM file system (what Android's md_fsd in ccci_mdinit serves), from the
 * phone's own ext4 partitions on UFS, READ ONLY.
 *
 * Included by lapis_modem_state.c (and by a PC test, with NVFS_READ/NVFS_SAY/NVFS_ALLOC defined to stand-ins).
 *
 * Drives (md_fsd's table): Z = nvdata/md, X = protect_f/md (protect1), Y = protect_s/md (protect2),
 * W = nvdata/md_cmn. The partitions are on UFS LUN 2; sysfs starts (512-byte sectors): nvdata 347200, protect1
 * 983040, protect2 999424. All three: ext4, 4 KiB blocks, one block group, 512-byte inodes, extents, no 64bit,
 * no inline data, no metadata checksums. At iOS boot they were unmounted cleanly by Android.
 *
 * Nothing is written to storage: the modem's writes are kept in RAM (per file, an overlay of the whole file),
 * lost at reboot; files it creates exist only in RAM.
 */

#define NVFS_BS         4096u
#define NVFS_VOLS       3
#define NVFS_HANDLES    64
#define NVFS_OVERLAYS   512
#define NVFS_OVL_MAX    (4u * 1024u * 1024u)

/* MTK FS error codes */
#define FS_NO_ERROR             0
#define FS_PARAM_ERROR          (-2)
#define FS_INVALID_FILENAME     (-3)
#define FS_DRIVE_NOT_FOUND      (-4)
#define FS_TOO_MANY_FILES       (-5)
#define FS_NO_MORE_FILES        (-6)
#define FS_FILE_NOT_FOUND       (-9)
#define FS_INVALID_FILE_HANDLE  (-10)
#define FS_INVALID_FILE_POS     (-15)
#define FS_ACCESS_DENIED        (-16)
#define FS_GENERAL_FAILURE      (-18)
#define FS_PATH_NOT_FOUND       (-19)

/* MTK FS open flags */
#define FS_READ_ONLY            0x00000100u
#define FS_OPEN_NO_DIR          0x00000400u
#define FS_OPEN_DIR             0x00000800u
#define FS_CREATE               0x00010000u
#define FS_CREATE_ALWAYS        0x00020000u

#define FS_ATTR_DIR             0x10
#define FS_ATTR_ARCHIVE         0x20

struct nvfs_vol {
	uint64_t base;          /* byte offset of the partition in LUN 2 */
	uint32_t itab;          /* inode table block */
	uint32_t blocks;
	int ok;
};

struct nvfs_handle {
	int used, isdir, vol, find;
	uint32_t ino, size, pos;
	int ovl;                /* overlay index, -1 none */
	char pattern[64];       /* find: the name pattern */
	uint32_t find_idx;      /* find: next directory entry index */
	int mem;                /* k341: lapis_mdota index + 1 (drives T:/S:, read only), 0 none */
};

struct nvfs_overlay {
	int used, vol;
	uint32_t ino;           /* 0 for a file created in RAM */
	char path[128];         /* the path as asked (for created files) */
	uint8_t *data;
	uint32_t size, cap;
};

static struct nvfs_vol nvfs_v[NVFS_VOLS];
static struct nvfs_handle nvfs_h[NVFS_HANDLES];
static struct nvfs_overlay nvfs_o[NVFS_OVERLAYS];
static uint8_t nvfs_blk[NVFS_BS], nvfs_blk2[NVFS_BS];
static uint32_t nvfs_root[4];   /* md dir inode for Z, X, Y and md_cmn for W */
static int nvfs_inited;

/* a 16-block cache (the volumes are only read, so it never goes stale) */
#define NVFS_CACHE      16
static uint8_t nvfs_cdata[NVFS_CACHE][NVFS_BS];
static uint32_t nvfs_ckey[NVFS_CACHE], nvfs_cage[NVFS_CACHE], nvfs_clock;
static int nvfs_cvalid[NVFS_CACHE];

static int
nvfs_rd(int v, uint32_t block, uint8_t *dst)
{
	uint32_t key = (uint32_t)v << 28 | block;
	int victim = 0;

	if (block >= nvfs_v[v].blocks) {
		return -1;
	}
	for (int i = 0; i < NVFS_CACHE; i++) {
		if (nvfs_cvalid[i] && nvfs_ckey[i] == key) {
			nvfs_cage[i] = ++nvfs_clock;
			memcpy(dst, nvfs_cdata[i], NVFS_BS);
			return 0;
		}
		if (!nvfs_cvalid[i] || nvfs_cage[i] < nvfs_cage[victim]) {
			victim = i;
		}
		if (!nvfs_cvalid[victim]) {
			continue;
		}
	}
	if (NVFS_READ(nvfs_v[v].base + (uint64_t)block * NVFS_BS, nvfs_cdata[victim], NVFS_BS) != 0) {
		nvfs_cvalid[victim] = 0;
		return -1;
	}
	nvfs_cvalid[victim] = 1;
	nvfs_ckey[victim] = key;
	nvfs_cage[victim] = ++nvfs_clock;
	memcpy(dst, nvfs_cdata[victim], NVFS_BS);
	return 0;
}

struct nvfs_inode {
	uint16_t mode;
	uint32_t size, flags;
	uint8_t blk[60];
};

static int
nvfs_inode(int v, uint32_t ino, struct nvfs_inode *in)
{
	uint32_t off = (ino - 1) * 512u;
	const uint8_t *p;

	if (ino == 0 || nvfs_rd(v, nvfs_v[v].itab + off / NVFS_BS, nvfs_blk2) != 0) {
		return -1;
	}
	p = nvfs_blk2 + off % NVFS_BS;
	in->mode = (uint16_t)(p[0] | p[1] << 8);
	in->size = (uint32_t)p[4] | (uint32_t)p[5] << 8 | (uint32_t)p[6] << 16 | (uint32_t)p[7] << 24;
	in->flags = (uint32_t)p[0x20] | (uint32_t)p[0x21] << 8 | (uint32_t)p[0x22] << 16 | (uint32_t)p[0x23] << 24;
	memcpy(in->blk, p + 0x28, 60);
	return 0;
}

static uint32_t
nvfs_le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint16_t
nvfs_le16(const uint8_t *p)
{
	return (uint16_t)(p[0] | p[1] << 8);
}

/* the physical block of logical block lb, 0 if a hole or an error */
static uint32_t
nvfs_bmap(int v, const struct nvfs_inode *in, uint32_t lb)
{
	static uint8_t node[NVFS_BS];
	const uint8_t *h = in->blk;
	int depth;

	if (!(in->flags & 0x80000)) {   /* not extents: direct blocks only (small files) */
		return lb < 12 ? nvfs_le32(in->blk + lb * 4) : 0;
	}
	for (int guard = 0; guard < 5; guard++) {
		uint16_t n = nvfs_le16(h + 2);

		if (nvfs_le16(h) != 0xf30a) {
			return 0;
		}
		depth = nvfs_le16(h + 6);
		if (depth == 0) {
			for (uint16_t i = 0; i < n; i++) {
				const uint8_t *e = h + 12 + i * 12;
				uint32_t first = nvfs_le32(e), len = nvfs_le16(e + 4);

				if (len > 32768) {
					len -= 32768;   /* uninitialized extent: reads as zeros */
					if (lb >= first && lb < first + len) {
						return 0;
					}
					continue;
				}
				if (lb >= first && lb < first + len) {
					return nvfs_le32(e + 8) + (lb - first);
				}
			}
			return 0;
		} else {
			uint32_t next = 0;

			for (uint16_t i = 0; i < n; i++) {
				const uint8_t *e = h + 12 + i * 12;

				if (nvfs_le32(e) <= lb) {
					next = nvfs_le32(e + 4);
				}
			}
			if (next == 0 || nvfs_rd(v, next, node) != 0) {
				return 0;
			}
			h = node;
		}
	}
	return 0;
}

static int
nvfs_fread(int v, uint32_t ino, uint32_t off, uint8_t *dst, uint32_t len)
{
	struct nvfs_inode in;

	if (nvfs_inode(v, ino, &in) != 0) {
		return -1;
	}
	while (len > 0) {
		uint32_t lb = off / NVFS_BS, o = off % NVFS_BS, take = NVFS_BS - o, pb;

		if (take > len) {
			take = len;
		}
		pb = nvfs_bmap(v, &in, lb);
		if (pb == 0) {
			memset(dst, 0, take);
		} else {
			if (nvfs_rd(v, pb, nvfs_blk) != 0) {
				return -1;
			}
			memcpy(dst, nvfs_blk + o, take);
		}
		dst += take;
		off += take;
		len -= take;
	}
	return 0;
}

static int
nvfs_lc(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

/* the idx-th entry of a directory (skipping ".", ".." and deleted ones): name, inode, type; 1 found, 0 end */
static int
nvfs_dirent(int v, uint32_t dir, uint32_t idx, char *name, uint32_t nmax, uint32_t *ino, int *isdir)
{
	struct nvfs_inode in;
	uint32_t k = 0;

	if (nvfs_inode(v, dir, &in) != 0 || (in.mode & 0xf000) != 0x4000) {
		return 0;
	}
	for (uint32_t lb = 0; lb < (in.size + NVFS_BS - 1) / NVFS_BS; lb++) {
		uint32_t pb = nvfs_bmap(v, &in, lb), o = 0;

		if (pb == 0 || nvfs_rd(v, pb, nvfs_blk) != 0) {
			continue;
		}
		while (o + 8 <= NVFS_BS) {
			uint32_t di = nvfs_le32(nvfs_blk + o);
			uint16_t rl = nvfs_le16(nvfs_blk + o + 4);
			uint8_t nl = nvfs_blk[o + 6], ft = nvfs_blk[o + 7];

			if (rl < 8 || o + rl > NVFS_BS) {
				break;
			}
			if (di != 0 && nl > 0 && !(nl == 1 && nvfs_blk[o + 8] == '.') &&
			    !(nl == 2 && nvfs_blk[o + 8] == '.' && nvfs_blk[o + 9] == '.')) {
				if (k == idx) {
					uint32_t c = nl < nmax - 1 ? nl : nmax - 1;

					memcpy(name, nvfs_blk + o + 8, c);
					name[c] = 0;
					*ino = di;
					*isdir = ft == 2;
					return 1;
				}
				k++;
			}
			o += rl;
		}
	}
	return 0;
}

static uint32_t
nvfs_lookup(int v, uint32_t dir, const char *comp, int *isdir)
{
	char name[256];
	uint32_t ino, ci = 0;
	int d, cd = 0;

	for (uint32_t i = 0; nvfs_dirent(v, dir, i, name, sizeof(name), &ino, &d); i++) {
		uint32_t j = 0;

		if (strcmp(name, comp) == 0) {
			*isdir = d;
			return ino;
		}
		while (name[j] && comp[j] && nvfs_lc(name[j]) == nvfs_lc(comp[j])) {
			j++;
		}
		if (name[j] == 0 && comp[j] == 0 && ci == 0) {
			ci = ino;
			cd = d;
		}
	}
	*isdir = cd;
	return ci;
}

static int
nvfs_init(void)
{
	static const uint64_t start[NVFS_VOLS] = { 347200, 983040, 999424 };   /* 512-byte sectors */
	static const char *const want[4] = { "md", "md", "md", "md_cmn" };
	int ok = 0;

	if (nvfs_inited) {
		return nvfs_inited > 0 ? 0 : -1;
	}
	for (int v = 0; v < NVFS_VOLS; v++) {
		nvfs_v[v].base = start[v] * 512;
		nvfs_v[v].blocks = 1;
		if (NVFS_READ(nvfs_v[v].base, nvfs_blk, NVFS_BS) != 0) {
			continue;
		}
		if (nvfs_le16(nvfs_blk + 1024 + 0x38) != 0xef53 || nvfs_le32(nvfs_blk + 1024 + 0x18) != 2) {
			NVFS_SAY("LAPIS NVFS: volume %d: not ext4 with 4 KiB blocks\n", v);
			continue;
		}
		nvfs_v[v].blocks = nvfs_le32(nvfs_blk + 1024 + 4);
		if (nvfs_le32(nvfs_blk + 1024 + 0x60) & ~0x46u) {
			NVFS_SAY("LAPIS NVFS: volume %d: incompat features %#x not handled\n", v, nvfs_le32(nvfs_blk + 1024 + 0x60));
			continue;
		}
		if (nvfs_le32(nvfs_blk + 1024 + 0x60) & 0x4) {
			NVFS_SAY("LAPIS NVFS: volume %d: journal needs recovery (Android did not unmount it); reading anyway\n", v);
		}
		if (nvfs_rd(v, 1, nvfs_blk) != 0) {
			continue;
		}
		nvfs_v[v].itab = nvfs_le32(nvfs_blk + 8);
		nvfs_v[v].ok = 1;
		ok++;
	}
	for (int d = 0; d < 4; d++) {
		int v = d == 3 ? 0 : d, isdir = 0;

		nvfs_root[d] = nvfs_v[v].ok ? nvfs_lookup(v, 2, want[d], &isdir) : 0;
		if (!isdir) {
			nvfs_root[d] = 0;
		}
		NVFS_SAY("LAPIS NVFS: drive %c: volume %d, %s inode %u\n", "ZXYW"[d], v, want[d], nvfs_root[d]);
	}
	nvfs_inited = ok ? 1 : -1;
	return ok ? 0 : -1;
}

/* UTF-16LE path from the modem to ASCII ("Z:\NVRAM\..."); 0 or -1 */
static int
nvfs_path(const uint8_t *u, uint32_t len, char *out, uint32_t max)
{
	uint32_t k = 0;

	for (uint32_t i = 0; i + 1 < len; i += 2) {
		uint16_t c = (uint16_t)(u[i] | u[i + 1] << 8);

		if (c == 0) {
			break;
		}
		if (c >= 0x80 || k + 1 >= max) {
			return -1;
		}
		out[k++] = (char)c;
	}
	out[k] = 0;
	return k >= 2 ? 0 : -1;
}

/* resolve "D:\a\b": volume, inode, isdir; FS error if not */
static int
nvfs_resolve(const char *path, int *vol, uint32_t *ino, int *isdir)
{
	const char *drives = "ZXYW", *p;
	int d = -1;
	char comp[256];
	uint32_t cur;

	for (int i = 0; i < 4; i++) {
		if (nvfs_lc(path[0]) == nvfs_lc(drives[i]) && path[1] == ':') {
			d = i;
		}
	}
	if (d < 0) {
		return FS_DRIVE_NOT_FOUND;
	}
	*vol = d == 3 ? 0 : d;
	cur = nvfs_root[d];
	if (cur == 0) {
		return FS_DRIVE_NOT_FOUND;
	}
	*isdir = 1;
	p = path + 2;
	while (*p) {
		uint32_t k = 0;

		while (*p == '\\' || *p == '/') {
			p++;
		}
		if (*p == 0) {
			break;
		}
		while (*p && *p != '\\' && *p != '/' && k < sizeof(comp) - 1) {
			comp[k++] = *p++;
		}
		comp[k] = 0;
		if ((k == 1 && comp[0] == '.') || (k == 2 && comp[0] == '.' && comp[1] == '.')) {
			return FS_ACCESS_DENIED;
		}
		if (!*isdir) {
			return FS_PATH_NOT_FOUND;
		}
		cur = nvfs_lookup(*vol, cur, comp, isdir);
		if (cur == 0) {
			while (*p == '\\' || *p == '/') {
				p++;
			}
			return *p ? FS_PATH_NOT_FOUND : FS_FILE_NOT_FOUND;
		}
	}
	*ino = cur;
	return 0;
}

static int
nvfs_glob(const char *pat, const char *name)
{
	if (*pat == 0) {
		return *name == 0;
	}
	if (*pat == '*') {
		for (;;) {
			if (nvfs_glob(pat + 1, name)) {
				return 1;
			}
			if (*name == 0) {
				return 0;
			}
			name++;
		}
	}
	if (*name == 0) {
		return 0;
	}
	if (*pat == '?' || nvfs_lc(*pat) == nvfs_lc(*name)) {
		return nvfs_glob(pat + 1, name + 1);
	}
	return 0;
}

static int
nvfs_ovl_find(int vol, uint32_t ino, const char *path)
{
	for (int i = 0; i < NVFS_OVERLAYS; i++) {
		if (nvfs_o[i].used && nvfs_o[i].vol == vol && ((ino && nvfs_o[i].ino == ino) ||
		    (!ino && !nvfs_o[i].ino && strcmp(nvfs_o[i].path, path) == 0))) {
			return i;
		}
	}
	return -1;
}

static uint32_t nvfs_hage[NVFS_HANDLES], nvfs_hclock;

/* a free handle; when none, the one opened longest ago is taken (the modem leaves some open) */
static int
nvfs_free_handle(void)
{
	int old = 0;

	for (int i = 0; i < NVFS_HANDLES; i++) {
		if (!nvfs_h[i].used) {
			old = i;
			goto take;
		}
		if (nvfs_hage[i] < nvfs_hage[old]) {
			old = i;
		}
	}
	if (nvfs_hclock < 200 || (nvfs_hclock % 500) == 0) {
		NVFS_SAY("LAPIS NVFS: out of handles: handle %d taken back\n", old + 1);
	}
take:
	memset(&nvfs_h[old], 0, sizeof(nvfs_h[old]));
	nvfs_h[old].ovl = -1;
	nvfs_hage[old] = ++nvfs_hclock;
	return old;
}

/*
 * k341: drives T: (Android's /vendor/etc/mdota: the modem's MCF OTA configuration, mtk_default/ custom/ misc_data/)
 * and S: (/mnt/vendor/nvcfg/mdota, empty on this phone), served read only from lapis_mdota.h (made by
 * tools/lapis_usip/mk_mdota_header.py, build tree only). Up to k340 the modem got "drive not found" for all of its
 * MTK_OTA / OPOTA_SBPID_N / NWOTA_SBPID_N files and ran on its built-in defaults. lapismodem_mdota=0: as before.
 */
#if __has_include("lapis_mdota.h")
#include "lapis_mdota.h"
#define NVFS_MDOTA_N    (sizeof(lapis_mdota) / sizeof(lapis_mdota[0]))
#define NVFS_MDOTA_DN   (sizeof(lapis_mdota_dirs) / sizeof(lapis_mdota_dirs[0]))
#else
static const struct { const char *path; const uint8_t *data; uint32_t size; } lapis_mdota[1];
static const char *const lapis_mdota_dirs[1];
#define NVFS_MDOTA_N    0
#define NVFS_MDOTA_DN   0
#endif
static int nvfs_mdota_on = 1;

static int
nvfs_ieq(const char *a, const char *b)
{
	while (*a && *b && (nvfs_lc(*a) == nvfs_lc(*b) || ((*a == '/' || *a == '\\') && (*b == '/' || *b == '\\')))) {
		a++;
		b++;
	}
	while (*a == '\\' || *a == '/') {
		a++;
	}
	return *a == 0 && *b == 0;
}

/* T:/S: path: 1 + file index, -1 a directory, -2 not there; 0 not one of these drives */
static int
nvfs_mdota(const char *path)
{
	if (!nvfs_mdota_on || !(nvfs_lc(path[0]) == 't' || nvfs_lc(path[0]) == 's') || path[1] != ':') {
		return 0;
	}
	for (uint32_t i = 0; i < NVFS_MDOTA_N; i++) {
		if (nvfs_ieq(path, lapis_mdota[i].path)) {
			return (int)i + 1;
		}
	}
	for (uint32_t i = 0; i < NVFS_MDOTA_DN; i++) {
		if (nvfs_ieq(path, lapis_mdota_dirs[i])) {
			return -1;
		}
	}
	return -2;
}

/* OPEN: a handle (>= 1) or an FS error */
static int
nvfs_open(const char *path, uint32_t flags)
{
	int vol = 0, isdir = 0, h, e, ov;
	uint32_t ino = 0;
	struct nvfs_inode in;
	int md = nvfs_mdota(path);

	if (md != 0) {
		if (md == -2) {
			return FS_FILE_NOT_FOUND;
		}
		if ((md == -1 && (flags & FS_OPEN_NO_DIR)) || (md > 0 && (flags & FS_OPEN_DIR))) {
			return FS_ACCESS_DENIED;
		}
		h = nvfs_free_handle();
		nvfs_h[h].used = 1;
		nvfs_h[h].isdir = md == -1;
		nvfs_h[h].vol = -1;
		nvfs_h[h].mem = md > 0 ? md : 0;
		nvfs_h[h].size = md > 0 ? lapis_mdota[md - 1].size : 0;
		NVFS_SAY("LAPIS NVFS: k341: %s served (%s, %u bytes)\n", path, md > 0 ? "file" : "dir", nvfs_h[h].size);
		return h + 1;
	}
	e = nvfs_resolve(path, &vol, &ino, &isdir);
	ov = e == 0 ? nvfs_ovl_find(vol, ino, path) : (e == FS_FILE_NOT_FOUND ? nvfs_ovl_find(vol, 0, path) : -1);
	if (e != 0 && ov < 0) {
		if (e == FS_FILE_NOT_FOUND && (flags & (FS_CREATE | FS_CREATE_ALWAYS)) && !(flags & FS_READ_ONLY)) {
			for (ov = 0; ov < NVFS_OVERLAYS && nvfs_o[ov].used; ov++) {
			}
			if (ov == NVFS_OVERLAYS) {
				return FS_TOO_MANY_FILES;
			}
			memset(&nvfs_o[ov], 0, sizeof(nvfs_o[ov]));
			nvfs_o[ov].used = 1;
			nvfs_o[ov].vol = vol;
			strlcpy(nvfs_o[ov].path, path, sizeof(nvfs_o[ov].path));
			NVFS_SAY("LAPIS NVFS: created in RAM: %s\n", path);
		} else {
			return e;
		}
	}
	if (ov < 0 && isdir && (flags & FS_OPEN_NO_DIR)) {
		return FS_ACCESS_DENIED;
	}
	if (ov < 0 && !isdir && (flags & FS_OPEN_DIR)) {
		return FS_ACCESS_DENIED;
	}
	h = nvfs_free_handle();
	if (h < 0) {
		return FS_TOO_MANY_FILES;
	}
	nvfs_h[h].used = 1;
	nvfs_h[h].vol = vol;
	nvfs_h[h].ino = ino;
	nvfs_h[h].isdir = ov < 0 && isdir;
	nvfs_h[h].ovl = ov;
	if (ov >= 0) {
		nvfs_h[h].size = nvfs_o[ov].size;
	} else if (!isdir && nvfs_inode(vol, ino, &in) == 0) {
		nvfs_h[h].size = in.size;
	}
	if ((flags & FS_CREATE_ALWAYS) && !(flags & FS_READ_ONLY) && !isdir) {
		nvfs_h[h].size = 0;     /* truncated: in RAM only (on the first write) */
	}
	return h + 1;
}

static struct nvfs_handle *
nvfs_get(int handle)
{
	if (handle < 1 || handle > NVFS_HANDLES || !nvfs_h[handle - 1].used) {
		return NULL;
	}
	return &nvfs_h[handle - 1];
}

static int
nvfs_close(int handle)
{
	struct nvfs_handle *h = nvfs_get(handle);

	if (h == NULL) {
		return FS_INVALID_FILE_HANDLE;
	}
	h->used = 0;
	return 0;
}

static int
nvfs_seek(int handle, int32_t off, int whence)
{
	struct nvfs_handle *h = nvfs_get(handle);
	int64_t np;

	if (h == NULL || h->isdir) {
		return FS_INVALID_FILE_HANDLE;
	}
	np = whence == 0 ? off : whence == 1 ? (int64_t)h->pos + off : (int64_t)h->size + off;
	if (np < 0) {
		return FS_INVALID_FILE_POS;
	}
	h->pos = (uint32_t)np;
	return (int)h->pos;
}

/* READ: bytes read into dst (<= len), or an FS error */
static int
nvfs_read(int handle, uint8_t *dst, uint32_t len)
{
	struct nvfs_handle *h = nvfs_get(handle);
	uint32_t n;

	if (h == NULL || h->isdir) {
		return FS_INVALID_FILE_HANDLE;
	}
	n = h->pos >= h->size ? 0 : h->size - h->pos;
	if (n > len) {
		n = len;
	}
	if (n == 0) {
		return 0;
	}
	if (h->mem > 0) {
		memcpy(dst, lapis_mdota[h->mem - 1].data + h->pos, n);
	} else if (h->ovl >= 0) {
		memcpy(dst, nvfs_o[h->ovl].data + h->pos, n);
	} else if (nvfs_fread(h->vol, h->ino, h->pos, dst, n) != 0) {
		return FS_GENERAL_FAILURE;
	}
	h->pos += n;
	return (int)n;
}

/* WRITE: kept in RAM (the whole file copied into an overlay first, which grows as needed); bytes or an FS error */
static int
nvfs_ovl_grow(struct nvfs_overlay *o, uint32_t need)
{
	uint32_t cap = o->cap ? o->cap : 0x10000;
	uint8_t *nd;

	if (need <= o->cap) {
		return 0;
	}
	while (cap < need) {
		cap *= 2;
	}
	if (cap > NVFS_OVL_MAX) {
		NVFS_SAY("LAPIS NVFS: overlay of %u bytes is past the %u limit\n", need, NVFS_OVL_MAX);
		return -1;
	}
	nd = NVFS_ALLOC(cap);
	if (nd == NULL) {
		NVFS_SAY("LAPIS NVFS: no memory for an overlay of %u bytes\n", cap);
		return -1;
	}
	memset(nd, 0, cap);
	if (o->data) {
		memcpy(nd, o->data, o->size);
		NVFS_FREE(o->data, o->cap);
	}
	o->data = nd;
	o->cap = cap;
	return 0;
}

static int
nvfs_write(int handle, const uint8_t *src, uint32_t len)
{
	struct nvfs_handle *h = nvfs_get(handle);
	struct nvfs_overlay *o;
	uint32_t end;

	if (h == NULL || h->isdir) {
		return FS_INVALID_FILE_HANDLE;
	}
	if (h->mem > 0 || h->vol < 0) {
		return FS_ACCESS_DENIED;        /* k341: T:/S: are read only */
	}
	end = h->pos + len;
	if (h->ovl < 0 && h->ino && (h->ovl = nvfs_ovl_find(h->vol, h->ino, "")) >= 0) {
		/* k241: another handle already made this file's overlay */
	}
	if (h->ovl < 0) {
		int ov, n = 0;

		for (ov = 0; ov < NVFS_OVERLAYS && nvfs_o[ov].used; ov++) {
		}
		if (ov == NVFS_OVERLAYS) {
			NVFS_SAY("LAPIS NVFS: no free overlay (%d in use)\n", NVFS_OVERLAYS);
			return FS_TOO_MANY_FILES;
		}
		for (int k = 0; k < NVFS_OVERLAYS; k++) {
			n += nvfs_o[k].used;
		}
		NVFS_SAY("LAPIS NVFS: overlay %d (%d in use) for vol %d inode %u, %u bytes\n", ov, n + 1, h->vol, h->ino, h->size);
		memset(&nvfs_o[ov], 0, sizeof(nvfs_o[ov]));
		o = &nvfs_o[ov];
		o->vol = h->vol;
		o->ino = h->ino;
		if (nvfs_ovl_grow(o, h->size + 1) != 0) {
			return FS_GENERAL_FAILURE;
		}
		if (h->size > 0 && nvfs_fread(h->vol, h->ino, 0, o->data, h->size) != 0) {
			NVFS_SAY("LAPIS NVFS: could not read %u bytes of inode %u for its overlay\n", h->size, h->ino);
			NVFS_FREE(o->data, o->cap);
			return FS_GENERAL_FAILURE;
		}
		o->size = h->size;
		o->used = 1;
		h->ovl = ov;
	}
	o = &nvfs_o[h->ovl];
	if (h->size < o->size) {
		o->size = h->size;      /* a CREATE_ALWAYS truncate */
	}
	if (nvfs_ovl_grow(o, end) != 0) {
		return FS_GENERAL_FAILURE;
	}
	memcpy(o->data + h->pos, src, len);
	h->pos = end;
	if (end > o->size) {
		o->size = end;
	}
	h->size = o->size;
	return (int)len;
}

static int
nvfs_size(int handle, uint32_t *size)
{
	struct nvfs_handle *h = nvfs_get(handle);

	if (h == NULL) {
		return FS_INVALID_FILE_HANDLE;
	}
	*size = h->size;
	return 0;
}

/* attributes of a path, or an FS error */
static int
nvfs_attr(const char *path)
{
	int vol, isdir;
	uint32_t ino;
	int md = nvfs_mdota(path);
	int e;

	if (md != 0) {
		return md == -2 ? FS_FILE_NOT_FOUND : md == -1 ? FS_ATTR_DIR : FS_ATTR_ARCHIVE;
	}
	e = nvfs_resolve(path, &vol, &ino, &isdir);
	if (e != 0) {
		return nvfs_ovl_find(vol, 0, path) >= 0 ? FS_ATTR_ARCHIVE : e;
	}
	return isdir ? FS_ATTR_DIR : FS_ATTR_ARCHIVE;
}

/* the 52-byte FS_DOSDirEntry for a name */
static void
nvfs_dosent(uint8_t *e, const char *name, int isdir, uint32_t size)
{
	const char *dot = NULL;
	uint32_t k = 0;

	memset(e, 0, 52);
	memset(e, ' ', 11);
	for (const char *p = name; *p; p++) {
		if (*p == '.') {
			dot = p;
		}
	}
	for (const char *p = name; *p && p != dot && k < 8; p++) {
		e[k++] = (uint8_t)(*p >= 'a' && *p <= 'z' ? *p - 32 : *p);
	}
	k = 0;
	for (const char *p = dot ? dot + 1 : ""; *p && k < 3; p++) {
		e[8 + k++] = (uint8_t)(*p >= 'a' && *p <= 'z' ? *p - 32 : *p);
	}
	e[11] = isdir ? FS_ATTR_DIR : FS_ATTR_ARCHIVE;
	e[28] = (uint8_t)size;
	e[29] = (uint8_t)(size >> 8);
	e[30] = (uint8_t)(size >> 16);
	e[31] = (uint8_t)(size >> 24);
}

/* FINDNEXT on h: the next matching entry; FS_NO_MORE_FILES at the end */
static int
nvfs_find_next(struct nvfs_handle *h, uint8_t *ent, char *name, uint32_t nmax)
{
	uint32_t ino;
	int isdir;

	while (nvfs_dirent(h->vol, h->ino, h->find_idx++, name, nmax, &ino, &isdir)) {
		if (nvfs_glob(h->pattern, name)) {
			struct nvfs_inode in;
			uint32_t size = 0;
			int ov = nvfs_ovl_find(h->vol, ino, "");

			if (ov >= 0) {
				size = nvfs_o[ov].size;
			} else if (!isdir && nvfs_inode(h->vol, ino, &in) == 0) {
				size = in.size;
			}
			nvfs_dosent(ent, name, isdir, size);
			return 0;
		}
	}
	return FS_NO_MORE_FILES;
}

/* FINDFIRST "D:\dir\pattern": a find handle (>= 1) with the first entry, or an FS error */
static int
nvfs_find_first(const char *path, uint8_t *ent, char *name, uint32_t nmax)
{
	char dir[256];
	const char *slash = NULL;
	int vol, isdir, h, e;
	uint32_t ino;

	for (const char *p = path; *p; p++) {
		if (*p == '\\' || *p == '/') {
			slash = p;
		}
	}
	if (slash == NULL || (uint32_t)(slash - path) >= sizeof(dir)) {
		return FS_INVALID_FILENAME;
	}
	memcpy(dir, path, (size_t)(slash - path));
	dir[slash - path] = 0;
	e = nvfs_mdota(dir);
	if (e != 0) {
		return e == -1 ? FS_NO_MORE_FILES : FS_PATH_NOT_FOUND;   /* k341: T:/S: directories are not listed */
	}
	e = nvfs_resolve(dir, &vol, &ino, &isdir);
	if (e != 0) {
		return e == FS_FILE_NOT_FOUND ? FS_PATH_NOT_FOUND : e;
	}
	if (!isdir) {
		return FS_PATH_NOT_FOUND;
	}
	h = nvfs_free_handle();
	if (h < 0) {
		return FS_TOO_MANY_FILES;
	}
	nvfs_h[h].used = 1;
	nvfs_h[h].find = 1;
	nvfs_h[h].isdir = 1;
	nvfs_h[h].vol = vol;
	nvfs_h[h].ino = ino;
	strlcpy(nvfs_h[h].pattern, slash + 1, sizeof(nvfs_h[h].pattern));
	e = nvfs_find_next(&nvfs_h[h], ent, name, nmax);
	if (e != 0) {
		nvfs_h[h].used = 0;
		return e;
	}
	return h + 1;
}
