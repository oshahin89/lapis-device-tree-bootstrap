/*
 * lapis: the settings kept within seconds, on top of hakios's var_store (k101).
 *
 * var_store keeps all of /private/var (~430 MB) in iosroot's store area, but lapis has no orderly way out of a run to
 * ask for a save, so it saves every 5 minutes: a setting changed less than 5 minutes before a restart was lost. This
 * keeps the few directories settings live in -- cfprefsd's plists, SystemConfiguration (the known Wi-Fi networks), the
 * keychain (the Wi-Fi password; only with var_store_keychain=1), the home screen layout, the accounts -- about 4 MB, in
 * a small store of its own, written a few seconds after any of them changes, and laid over what var_store restored.
 *
 * Installed as /hakios/bin/var_store, hakios's var_store renamed to var_store.real beside it:
 *   var_store load    the real load (init, at boot), then the settings store laid over it
 *   var_store watch   the settings watcher forked off, then the real watch (rc.jobs)
 *   anything else     the real var_store
 *
 * The store: /dev/rufs_darwin (iosroot, LUN 2) from block 2092544, two slots of 8 MiB written in turn, each a header
 * block (magic, generation, length, CRCs) and the archive after it; the header is zeroed first and written last, so a
 * torn save leaves the other slot as the newest good one. Between var_store's boot state (block 2091520) and its slots
 * (block 2097152), inside the range the lapis kernel lets /dev/rufs_darwin write (apply.py 22). Writes need the claim
 * var_store uses (kern.hakios.var_busy), held for the length of one save.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <time.h>
#include <unistd.h>

#define REAL            "/hakios/bin/var_store.real"
#define DEVICE          "/dev/rufs_darwin"
#define ROOT            "/private/var"
#define BLOCK           4096
#define STORE_AT        (2092544LL * BLOCK)
#define SLOT_BYTES      (8LL << 20)
#define MAGIC           "LPPREF1"
#define EVERY_S         2               /* how often the directories are looked at */
#define MIN_GAP_S       8               /* at most one save in this long */

struct head {
	char     magic[8];
	uint64_t generation;
	uint64_t bytes;
	uint64_t seconds;
	uint32_t entries;
	uint32_t crc;
	uint32_t head_crc;
	uint32_t pad;
};

struct ent {
	uint32_t kind;                  /* 1 directory, 2 file, 3 symbolic link */
	uint32_t mode, uid, gid;
	uint32_t pathlen, nxattr;
	int64_t  mtime_sec;
	int64_t  mtime_nsec;
	uint64_t size;
};

static const char *const DIRS[] = {
	"mobile/Library/Preferences",
	"root/Library/Preferences",
	"preferences",
	"mobile/Library/SpringBoard",
	"mobile/Library/Accounts",
	"mobile/Library/BulletinBoard", /* the notification settings (k102: each boot asked again for permission) */
	"Keychains",                    /* (only with var_store_keychain=1, as var_store) */
	NULL,
};

static int
boot_arg_is(const char *name, const char *value)
{
	static char args[1024];
	size_t len = sizeof(args) - 1, n = strlen(name), v = strlen(value);

	if (sysctlbyname("kern.bootargs", args, &len, NULL, 0) != 0) {
		return 0;
	}
	args[len < sizeof(args) ? len : sizeof(args) - 1] = 0;
	for (char *p = args; *p;) {
		while (*p == ' ') {
			p++;
		}
		if (strncmp(p, name, n) == 0 && p[n] == '=' && strncmp(p + n + 1, value, v) == 0 &&
		    (p[n + 1 + v] == 0 || p[n + 1 + v] == ' ')) {
			return 1;
		}
		while (*p && *p != ' ') {
			p++;
		}
	}
	return 0;
}

static int
dir_wanted(int i)
{
	return strcmp(DIRS[i], "Keychains") != 0 || boot_arg_is("var_store_keychain", "1");
}

static uint32_t
crc32_of(const uint8_t *p, uint64_t n)
{
	static uint32_t table[256];
	uint32_t c = 0xffffffffu;

	if (table[1] == 0) {
		for (uint32_t i = 0; i < 256; i++) {
			uint32_t k = i;
			for (int j = 0; j < 8; j++) {
				k = (k & 1) ? 0xedb88320u ^ (k >> 1) : k >> 1;
			}
			table[i] = k;
		}
	}
	while (n--) {
		c = table[(c ^ *p++) & 0xff] ^ (c >> 8);
	}
	return c ^ 0xffffffffu;
}

/* ---- the archive in memory ---- */

static uint8_t *arc;
static uint64_t arc_len, arc_cap;
static uint32_t arc_entries;
static int arc_overflow;

static void
put(const void *p, uint64_t n)
{
	if (arc_len + n > arc_cap) {
		arc_overflow = 1;
		return;
	}
	memcpy(arc + arc_len, p, n);
	arc_len += n;
}

static void
pack_path(const char *rel, const struct stat *st)
{
	char full[1024], names[8192], target[1024];
	static uint8_t value[64 << 10];
	struct ent e;
	ssize_t nl = 0;
	uint32_t nx = 0;
	int fd = -1;

	snprintf(full, sizeof(full), ROOT "/%s", rel);
	memset(&e, 0, sizeof(e));
	e.kind = S_ISDIR(st->st_mode) ? 1 : S_ISREG(st->st_mode) ? 2 : S_ISLNK(st->st_mode) ? 3 : 0;
	if (e.kind == 0) {
		return;                 /* sockets and the like */
	}
	e.mode = st->st_mode & 07777;
	e.uid = st->st_uid;
	e.gid = st->st_gid;
	e.pathlen = (uint32_t)strlen(rel);
	e.mtime_sec = st->st_mtimespec.tv_sec;
	e.mtime_nsec = st->st_mtimespec.tv_nsec;
	if (e.kind == 2) {
		fd = open(full, O_RDONLY | O_NOFOLLOW);
		if (fd < 0) {
			return;         /* gone in between: the next look sees it */
		}
		struct stat now;
		if (fstat(fd, &now) != 0 || !S_ISREG(now.st_mode)) {
			close(fd);
			return;
		}
		e.size = (uint64_t)now.st_size;
	} else if (e.kind == 3) {
		ssize_t n = readlink(full, target, sizeof(target) - 1);
		if (n < 0) {
			return;
		}
		e.size = (uint64_t)n;
	}
	if (e.kind != 3) {
		nl = listxattr(full, names, sizeof(names), XATTR_NOFOLLOW);
		if (nl < 0) {
			nl = 0;
		}
		for (ssize_t i = 0; i < nl; i += (ssize_t)strlen(names + i) + 1) {
			nx++;
		}
	}
	e.nxattr = nx;
	put(&e, sizeof(e));
	put(rel, e.pathlen);
	for (ssize_t i = 0; i < nl; i += (ssize_t)strlen(names + i) + 1) {
		ssize_t vl = getxattr(full, names + i, value, sizeof(value), 0, XATTR_NOFOLLOW);
		uint32_t a[2] = { (uint32_t)strlen(names + i), (uint32_t)(vl < 0 ? 0 : vl) };
		put(a, sizeof(a));
		put(names + i, a[0]);
		put(value, a[1]);
	}
	if (e.kind == 2) {
		uint64_t left = e.size;
		while (left > 0 && !arc_overflow) {
			if (arc_len + left > arc_cap) {
				arc_overflow = 1;
				break;
			}
			ssize_t n = read(fd, arc + arc_len, left);
			if (n <= 0) {
				memset(arc + arc_len, 0, left);  /* shrank under us: the size said stays, the next save fixes it */
				n = (ssize_t)left;
			}
			arc_len += (uint64_t)n;
			left -= (uint64_t)n;
		}
		close(fd);
	} else if (e.kind == 3) {
		put(target, e.size);
	}
	arc_entries++;
}

/*
 * Left out: the security framework's analytics databases beside the keychain (TransparencyAnalytics, trust_analytics,
 * ckks_analytics, networking_analytics). They are written every few seconds, were half of the 7.4 MB store and kept
 * it saving every 8 s (k101); nothing a setting needs is in them, and var_store's 5-minute save keeps them anyway.
 */
static int
skipped(const char *rel)
{
	const char *name = strrchr(rel, '/');

	name = name ? name + 1 : rel;
	return strncmp(rel, "Keychains/", 10) == 0 && (strcasestr(name, "analytic") != NULL);
}

/* what each look saw, path by path, to say which file a save is for (k102: saves every 8 s with nothing changed) */
#define SEEN_MOST 2048
struct seen { uint64_t path, h; };
static struct seen seen_now[SEEN_MOST], seen_saved[SEEN_MOST];
static unsigned seen_now_n, seen_saved_n;
static char seen_names[SEEN_MOST][96];

/* everything under ROOT/rel, the directory itself first; with sig, a signature of names, sizes, times, inodes only */
static void
walk(const char *rel, int depth, uint64_t *sig)
{
	char full[1024], child[1024];
	struct stat st;
	DIR *d;
	struct dirent *de;

	snprintf(full, sizeof(full), ROOT "/%s", rel);
	if (skipped(rel) || lstat(full, &st) != 0) {
		return;
	}
	if (sig != NULL) {
		uint64_t h = 1469598103934665603ULL;
		for (const char *c = rel; *c; c++) {
			h = (h ^ (uint8_t)*c) * 1099511628211ULL;
		}
		h ^= (uint64_t)st.st_size * 0x9e3779b97f4a7c15ULL;
		h ^= (uint64_t)st.st_mtimespec.tv_sec * 31 + (uint64_t)st.st_mtimespec.tv_nsec;
		h ^= (uint64_t)st.st_ino << 17;
		*sig += h * 0xff51afd7ed558ccdULL;
		if (seen_now_n < SEEN_MOST) {
			uint64_t ph = 1469598103934665603ULL;
			for (const char *c = rel; *c; c++) {
				ph = (ph ^ (uint8_t)*c) * 1099511628211ULL;
			}
			seen_now[seen_now_n].path = ph;
			seen_now[seen_now_n].h = h;
			strlcpy(seen_names[seen_now_n], rel, sizeof(seen_names[0]));
			seen_now_n++;
		}
	} else {
		pack_path(rel, &st);
	}
	if (!S_ISDIR(st.st_mode) || depth > 16 || (d = opendir(full)) == NULL) {
		return;
	}
	while ((de = readdir(d)) != NULL) {
		if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
			continue;
		}
		snprintf(child, sizeof(child), "%s/%s", rel, de->d_name);
		walk(child, depth + 1, sig);
	}
	closedir(d);
}

static uint64_t
signature(void)
{
	uint64_t sig = 0;
	seen_now_n = 0;
	for (int i = 0; DIRS[i] != NULL; i++) {
		if (dir_wanted(i)) {
			walk(DIRS[i], 0, &sig);
		}
	}
	return sig;
}

/* ---- the store ---- */

static int
head_ok(const struct head *h)
{
	struct head c = *h;

	c.head_crc = 0;
	return memcmp(h->magic, MAGIC, 8) == 0 && h->bytes <= SLOT_BYTES - BLOCK &&
	       crc32_of((const uint8_t *)&c, sizeof(c)) == h->head_crc;
}

/* the newest slot whose header checks out (-1: none), its header into *out */
static int
newest(int fd, struct head *out)
{
	static uint8_t block[BLOCK];
	int best = -1;

	for (int s = 0; s < 2; s++) {
		struct head h;
		if (pread(fd, block, BLOCK, STORE_AT + s * SLOT_BYTES) != BLOCK) {
			continue;
		}
		memcpy(&h, block, sizeof(h));
		if (head_ok(&h) && (best < 0 || h.generation > out->generation)) {
			*out = h;
			best = s;
		}
	}
	return best;
}

static int
save(void)
{
	static uint8_t block[BLOCK];
	struct head h, old;
	int fd, slot, best, ok = 0, claimed = 0;
	uint64_t padded;

	if (arc == NULL) {
		arc_cap = SLOT_BYTES - BLOCK;
		arc = malloc(arc_cap);
		if (arc == NULL) {
			return 0;
		}
	}
	arc_len = 0;
	arc_entries = 0;
	arc_overflow = 0;
	for (int i = 0; DIRS[i] != NULL; i++) {
		if (dir_wanted(i)) {
			walk(DIRS[i], 0, NULL);
		}
	}
	if (arc_overflow) {
		printf("prefsync: the settings are more than %lld bytes: not saved\n", SLOT_BYTES - BLOCK);
		return 0;
	}
	for (int tries = 0; tries < 50; tries++) {      /* var_store's own save may hold the claim for seconds */
		int one = 1;
		if (sysctlbyname("kern.hakios.var_busy", NULL, NULL, &one, sizeof(one)) == 0) {
			claimed = 1;
			break;
		}
		usleep(200000);
	}
	if (!claimed) {
		printf("prefsync: the store stayed claimed by var_store: this save is left to the next look\n");
		return 0;
	}
	fd = open(DEVICE, O_RDWR);
	if (fd < 0) {
		printf("prefsync: %s: %s\n", DEVICE, strerror(errno));
		goto out;
	}
	memset(&old, 0, sizeof(old));
	best = newest(fd, &old);
	slot = best == 0 ? 1 : 0;
	padded = (arc_len + BLOCK - 1) / BLOCK * BLOCK;
	memset(arc + arc_len, 0, padded - arc_len);
	memset(block, 0, BLOCK);
	if (pwrite(fd, block, BLOCK, STORE_AT + slot * SLOT_BYTES) != BLOCK ||
	    (padded != 0 && pwrite(fd, arc, padded, STORE_AT + slot * SLOT_BYTES + BLOCK) != (ssize_t)padded)) {
		printf("prefsync: writing slot %d: %s\n", slot, strerror(errno));
		goto out;
	}
	memset(&h, 0, sizeof(h));
	memcpy(h.magic, MAGIC, 8);
	h.generation = (best >= 0 ? old.generation : 0) + 1;
	h.bytes = arc_len;
	h.seconds = (uint64_t)time(NULL);
	h.entries = arc_entries;
	h.crc = crc32_of(arc, arc_len);
	h.head_crc = crc32_of((const uint8_t *)&h, sizeof(h));
	memcpy(block, &h, sizeof(h));
	if (pwrite(fd, block, BLOCK, STORE_AT + slot * SLOT_BYTES) != BLOCK) {
		printf("prefsync: writing slot %d's header: %s\n", slot, strerror(errno));
		goto out;
	}
	printf("prefsync: settings saved: slot %d, generation %llu, %u entries, %llu bytes\n", slot,
	    (unsigned long long)h.generation, arc_entries, (unsigned long long)arc_len);
	ok = 1;
out:
	if (fd >= 0) {
		close(fd);
	}
	{
		int zero = 0;
		(void)sysctlbyname("kern.hakios.var_busy", NULL, NULL, &zero, sizeof(zero));
	}
	return ok;
}

/* ---- laid over what var_store restored ---- */

static int
in_archive(char **names, uint32_t n, const char *rel)
{
	for (uint32_t i = 0; i < n; i++) {
		if (strcmp(names[i], rel) == 0) {
			return 1;
		}
	}
	return 0;
}

/* files under ROOT/rel the archive has not got: they were deleted after var_store's last save */
static void
prune(const char *rel, char **names, uint32_t n, int depth, unsigned *removed)
{
	char full[1024], child[1024];
	struct stat st;
	DIR *d;
	struct dirent *de;

	snprintf(full, sizeof(full), ROOT "/%s", rel);
	if (lstat(full, &st) != 0 || !S_ISDIR(st.st_mode) || depth > 16 || (d = opendir(full)) == NULL) {
		return;
	}
	while ((de = readdir(d)) != NULL) {
		if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
			continue;
		}
		snprintf(child, sizeof(child), "%s/%s", rel, de->d_name);
		char cf[1024];
		snprintf(cf, sizeof(cf), ROOT "/%s", child);
		if (lstat(cf, &st) != 0) {
			continue;
		}
		if (S_ISDIR(st.st_mode)) {
			prune(child, names, n, depth + 1, removed);
		} else if (!skipped(child) && !in_archive(names, n, child) && unlink(cf) == 0) {
			(*removed)++;
		}
	}
	closedir(d);
}

static void
load(void)
{
	struct head h;
	int fd, slot;
	uint8_t *a;
	char **names;
	uint64_t at = 0;
	unsigned files = 0, dirs = 0, removed = 0, failed = 0;

	if (!boot_arg_is("var_store", "1")) {
		return;                 /* var_store=new or none: nothing of the last boot comes back */
	}
	fd = open(DEVICE, O_RDONLY);
	if (fd < 0) {
		printf("prefsync: %s: %s\n", DEVICE, strerror(errno));
		return;
	}
	memset(&h, 0, sizeof(h));
	slot = newest(fd, &h);
	if (slot < 0) {
		printf("prefsync: no settings store yet\n");
		close(fd);
		return;
	}
	uint64_t padded = (h.bytes + BLOCK - 1) / BLOCK * BLOCK;
	a = malloc(padded + 1);
	names = calloc(h.entries + 1, sizeof(char *));
	if (a == NULL || names == NULL ||
	    (padded != 0 && pread(fd, a, padded, STORE_AT + slot * SLOT_BYTES + BLOCK) != (ssize_t)padded)) {
		printf("prefsync: the settings store could not be read\n");
		close(fd);
		return;
	}
	close(fd);
	if (crc32_of(a, h.bytes) != h.crc) {
		printf("prefsync: slot %d (generation %llu) does not check out: left alone\n", slot,
		    (unsigned long long)h.generation);
		return;
	}
	/* first the names, to know what was deleted since var_store's save */
	for (uint32_t i = 0; i < h.entries && at + sizeof(struct ent) <= h.bytes; i++) {
		struct ent e;
		memcpy(&e, a + at, sizeof(e));
		at += sizeof(e);
		names[i] = strndup((const char *)a + at, e.pathlen);
		at += e.pathlen;
		for (uint32_t x = 0; x < e.nxattr; x++) {
			uint32_t l[2];
			memcpy(l, a + at, sizeof(l));
			at += sizeof(l) + l[0] + l[1];
		}
		if (e.kind == 2 || e.kind == 3) {
			at += e.size;
		}
	}
	for (int i = 0; DIRS[i] != NULL; i++) {
		if (dir_wanted(i) && in_archive(names, h.entries, DIRS[i])) {
			prune(DIRS[i], names, h.entries, 0, &removed);
		}
	}
	at = 0;
	for (uint32_t i = 0; i < h.entries && at + sizeof(struct ent) <= h.bytes; i++) {
		struct ent e;
		char full[1024], name[1024];
		const uint8_t *xa;
		int fdo = -1;

		memcpy(&e, a + at, sizeof(e));
		at += sizeof(e) + e.pathlen;
		xa = a + at;
		for (uint32_t x = 0; x < e.nxattr; x++) {
			uint32_t l[2];
			memcpy(l, a + at, sizeof(l));
			at += sizeof(l) + l[0] + l[1];
		}
		snprintf(full, sizeof(full), ROOT "/%s", names[i]);
		if (strstr(names[i], "..") != NULL) {
			at += (e.kind == 2 || e.kind == 3) ? e.size : 0;
			continue;
		}
		if (e.kind == 1) {
			if (mkdir(full, (mode_t)e.mode) == 0) {
				dirs++;
			}
			(void)lchown(full, e.uid, e.gid);
		} else if (e.kind == 2) {
			struct stat st;
			if (lstat(full, &st) == 0 && !S_ISREG(st.st_mode)) {
				unlink(full);
			}
			fdo = open(full, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, (mode_t)e.mode);
			if (fdo < 0 || (e.size != 0 && write(fdo, a + at, e.size) != (ssize_t)e.size)) {
				failed++;
			} else {
				files++;
			}
			at += e.size;
		} else if (e.kind == 3) {
			char target[1024];
			uint64_t n = e.size < sizeof(target) - 1 ? e.size : sizeof(target) - 1;
			memcpy(target, a + at, n);
			target[n] = 0;
			unlink(full);
			(void)symlink(target, full);
			at += e.size;
		}
		if (e.kind != 3) {
			for (uint32_t x = 0; x < e.nxattr; x++) {
				uint32_t l[2];
				memcpy(l, xa, sizeof(l));
				xa += sizeof(l);
				uint32_t k = l[0] < sizeof(name) - 1 ? l[0] : sizeof(name) - 1;
				memcpy(name, xa, k);
				name[k] = 0;
				xa += l[0];
				(void)setxattr(full, name, xa, l[1], 0, XATTR_NOFOLLOW);
				xa += l[1];
			}
			(void)lchown(full, e.uid, e.gid);
			(void)chmod(full, (mode_t)e.mode);
			struct timeval tv[2] = { { (time_t)e.mtime_sec, (int)(e.mtime_nsec / 1000) },
				                 { (time_t)e.mtime_sec, (int)(e.mtime_nsec / 1000) } };
			(void)utimes(full, tv);
		}
		if (fdo >= 0) {
			close(fdo);
		}
	}
	printf("prefsync: settings of generation %llu (%llu s old) laid over: %u files, %u new directories, %u removed, "
	    "%u failed\n", (unsigned long long)h.generation, (unsigned long long)(time(NULL) - (time_t)h.seconds), files, dirs,
	    removed, failed);
}

static void
watch(void)
{
	uint64_t saved = signature(), seen = saved;
	memcpy(seen_saved, seen_now, seen_now_n * sizeof(seen_now[0]));
	seen_saved_n = seen_now_n;
	time_t last = 0;

	printf("prefsync: watching the settings: saved a few seconds after they change\n");
	for (;;) {
		sleep(EVERY_S);
		uint64_t now = signature();
		/* changed, and the same for one look (a writer done), and not too soon after the last save */
		if (now != saved && now == seen && time(NULL) - last >= MIN_GAP_S) {
			unsigned said = 0;
			for (unsigned i = 0; i < seen_now_n && said < 3; i++) {
				int same = 0;
				for (unsigned j = 0; j < seen_saved_n && !same; j++) {
					same = seen_saved[j].path == seen_now[i].path && seen_saved[j].h == seen_now[i].h;
				}
				if (!same) {
					printf("prefsync: changed: %s\n", seen_names[i]);
					said++;
				}
			}
			memcpy(seen_saved, seen_now, seen_now_n * sizeof(seen_now[0]));
			seen_saved_n = seen_now_n;
			if (save()) {
				saved = now;
			}
			last = time(NULL);
		}
		seen = now;
	}
}

int
main(int argc, char **argv)
{
	char *real[16];
	int n = 0;

	real[n++] = (char *)REAL;
	for (int i = 1; i < argc && n < 15; i++) {
		real[n++] = argv[i];
	}
	real[n] = NULL;
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc > 1 && strcmp(argv[1], "load") == 0) {
		pid_t pid = fork();
		int status = 0;
		if (pid == 0) {
			execv(REAL, real);
			_exit(127);
		}
		if (pid > 0) {
			(void)waitpid(pid, &status, 0);
		}
		load();
		return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
	}
	if (argc > 1 && strcmp(argv[1], "watch") == 0 &&
	    (boot_arg_is("var_store", "1") || boot_arg_is("var_store", "new"))) {
		if (fork() == 0) {
			watch();
			_exit(0);
		}
	}
	execv(REAL, real);
	printf("prefsync: %s: %s\n", REAL, strerror(errno));
	return 127;
}
