#!/usr/bin/env python3
"""Stage measurement-only K439 changes on the exact K438 inputs."""
from pathlib import Path
import sys

out = Path(sys.argv[1])
repo = Path.cwd()
d = Path(__file__).resolve().parent
base = repo / "artifacts/.gpu-k438-sampler-matrix.jRejVi"
kernel = repo / "artifacts/.gpu-content-audit/xnu-build-src"
fb = repo / "artifacts/.gpu-k431-charge-build.fuu2Dz"


def patch(source, edits):
    text = source.read_text()
    for old, new in edits:
        if text.count(old) != 1:
            raise ValueError(f"Unverified context in {source.name}: {old!r}")
        text = text.replace(old, new)
    (out / source.name).write_text(text)


patch(kernel / "bsd/dev/board/ufs.c", [
    ('static void\nlapis_log_writer(', (d / "retained.h").read_text() +
     '\nstatic struct k439_retention k439_results;\n'
     '_Static_assert(K439_HEADER_OFFSET + sizeof(k439_results.rows) <= 4096, "K439 header capacity");\n\n'
     'static void\nlapis_log_writer('),
    ('uint64_t done = 0, seq = 0;', 'uint64_t done = 0, seq = 0, k439_scanned = 0;'),
    ('\t\t\tif (e == 0) {\n\t\t\t\tbzero(buf, 4096);',
     '''			if (e == 0) {
				if (from > k439_scanned) {
					k439_results.length = 0;
					k439_results.discard = 1;
					k439_scanned = from;
				}
				for (; k439_scanned < total; ++k439_scanned)
					k439_feed(&k439_results, lapis_log_ring[k439_scanned % size]);
				bzero(buf, 4096);'''),
    ('*(uint64_t *)(buf + 24) = ++seq;',
     '''*(uint64_t *)(buf + 24) = ++seq;
				memcpy(buf + 32, "K439REC1", 8);
				memcpy(buf + K439_HEADER_OFFSET, k439_results.rows, sizeof(k439_results.rows));'''),
])
patch(kernel / "bsd/dev/board/lapis_gpu.c", [
    ('static uint64_t lg_free_list;', 'static unsigned k439_free_pages, k439_created, k439_destroyed, k439_retired;\n'
     'static uint64_t lg_free_list;'),
    ('lg_free_list = q[0];', 'lg_free_list = q[0];\n\t\tk439_free_pages--;'),
    ('lg_free(uint64_t pa, uint32_t pages)\n{',
     'lg_free(uint64_t pa, uint32_t pages)\n{\n\tk439_free_pages += pages;'),
    ('\t\tlg_group_free_locked(n);\n\t\tr = -4;', '''		unsigned missing = (!gr->ring_pa) | ((!gr->uin_pa) << 1) |
		    ((!gr->uout_pa) << 2) | ((!gr->sync_pa) << 3) |
		    ((gr->susp_pages && !gr->susp_pa) << 4) |
		    ((gr->psusp_pages && !gr->psusp_pa) << 5);
		printf("K439R 28 fail vm=%d group=%d missing=%02x ring=%u susp=%u prot=%u tail=%llu free=%u\\n",
		    vm, n, missing, ring_size >> 12, gr->susp_pages, gr->psusp_pages,
		    (unsigned long long)((LG_POOL_PA + LG_POOL_SIZE - lg_pool_next) >> 12), k439_free_pages);
		lg_group_free_locked(n);
		r = -4;'''),
    ('\tsl->active = 1;\n\tr = n;', '\tsl->active = 1;\n\tk439_created++;\n\tr = n;'),
    ('\t\t\tlg_groups[n].vm = -1;\n\t\t} else {\n\t\t\tlg_group_free_locked(n);\n\t\t}',
     '''			lg_groups[n].vm = -1;
			k439_retired++;
		} else {
			lg_group_free_locked(n);
			k439_destroyed++;
		}
		printf("K439R 27 groups create=%u destroy=%u retired=%u tail=%llu recycled=%u\\n",
		    k439_created, k439_destroyed, k439_retired,
		    (unsigned long long)((LG_POOL_PA + LG_POOL_SIZE - lg_pool_next) >> 12), k439_free_pages);'''),
])
patch(fb / "MiniIOMobileFramebuffer.cpp", [
    ('\t\t    panel, (unsigned)fGraphics, fScanLate);',
     '''		    panel, (unsigned)fGraphics, fScanLate);
		printf("K439 PRESENT swap=%u sid=%u at=%llu base=%p staging=%p pitch=%u late=%u\\n",
		    diagnosticSwap, diagnosticLayer, micros(mach_absolute_time()), fBase, fBackBuffer,
		    fRowBytes, fScanLate);'''),
])
patch(base / "lapis_content_test.m", [
    ('\t\tint status = 0;\n\t\tprintf("LAPIS ISOLATED BEGIN',
     '''		int status = 0, timed_out = 0;
		if (i < 8)
			printf("K439R %02u mip=%u tex=%u samp=0 clamp=0/%u near=%u lod=1 pixels=pending\\n",
			    i, 17 + i, i / 4, (i & 2) ? 2 : 0, i & 1);
		printf("LAPIS ISOLATED BEGIN'''),
    ('\t\t\t\tprintf("LAPIS ISOLATED TIMEOUT',
     '\t\t\t\ttimed_out = 1;\n\t\t\t\tprintf("LAPIS ISOLATED TIMEOUT'),
    ('\t\tlod_mark(i, 26, "validation-return");',
     '''		if (i >= 17 && i <= 24) {
			unsigned variant = i - 17;
			printf("K439R %02u mip=%u tex=%u samp=0 clamp=0/%u near=%u lod=1 px=%04x/%04x/%04x bad=%u/%u\\n",
			    variant, i, variant / 4, (variant & 2) ? 2 : 0, variant & 1,
			    pixels[0], pixels[(8*16+8)*4], pixels[16*16*4-4], mismatches, legacy);
		}
		lod_mark(i, 26, "validation-return");'''),
    ('\t\tif (error || got != pid) {',
     '''		struct timespec now = {0};
		clock_gettime(CLOCK_MONOTONIC, &now);
		printf("K439R %02u mode=%s spawn=%d wait=%d status=%d timeout=%d sec=%lld\\n",
		    8 + i, modes[i], error, got == pid, status, timed_out, (long long)now.tv_sec);
		if (error || got != pid) {'''),
    ('\t\t\t\tfor (unsigned j = i + 1; modes[j]; ++j)\n\t\t\t\t\tprintf("K438 SKIP %s after GPU initialization failure\\n", modes[j]);',
     '''				for (unsigned j = i + 1; modes[j]; ++j) {
					printf("K438 SKIP %s after GPU initialization failure\\n", modes[j]);
					printf("K439R %02u mode=%s skipped=gpu-init sec=%lld\\n",
					    8 + j, modes[j], (long long)now.tv_sec);
				}'''),
])
