/*
 * lapis_rmdirs (k207): /private/var/dirs_cleaner emptied at boot, from etc/rc.jobs before var_store's first save.
 *
 * iOS moves each boot's temporary folders there to be deleted later; on lapis nothing deletes them, and var_store
 * (which keeps /private/var, a RAM file system, between boots) saved and loaded them again every boot: 819 MB of
 * the 1.7 GB of /private/var by k206 (the same audiomxd tuning cache over and over). Those files' pages filled the
 * kernel's shared data range, and the GPU's full-screen buffers then found no room (k205/k206 freezes).
 */
#include <removefile.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mount.h>
#include <unistd.h>

static void
say(const char *what)
{
	struct statfs s;

	if (statfs("/private/var", &s) == 0) {
		printf("lapis_rmdirs: %s: /private/var holds %llu MB\n", what,
		    (unsigned long long)((s.f_blocks - s.f_bfree) * s.f_bsize >> 20));
	}
}

int
main(int argc, char **argv)
{
	const char *path = argc > 1 ? argv[1] : "/private/var/dirs_cleaner";
	removefile_state_t st = removefile_state_alloc();
	int r;

	say("before");
	r = removefile(path, st, REMOVEFILE_RECURSIVE | REMOVEFILE_KEEP_PARENT);
	removefile_state_free(st);
	printf("lapis_rmdirs: %s emptied: %s\n", path, r == 0 ? "yes" : "no");
	say("after");
	return r == 0 ? 0 : 1;
}
