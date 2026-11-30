/*
 * G3 step 1's check on the phone: hakios's Metal core interface (hakios_metal.h) as lapis_hakios_metal.c serves it
 * over liblapis_gallium, called directly -- no Metal.framework, no metal=1, so iOS's own drawing is untouched.
 * Started from rc.jobs; its lines go to the console (the sweetlog).
 *
 *   fill        a 64 KiB buffer filled with 0x5a by the GPU, every byte checked
 *   copy        500 000 bytes of a pattern copied buffer to buffer at odd offsets, every byte checked
 *   kernel      hakios's fill_id (tools/lapis_metal/kernels/fill_id.ll, AIR) compiled here, its resources listed,
 *               dispatched over 64 x 16 threads with c = 0x1234 from a constant buffer: out[gid] = gid * 0x9E3779B1 + c
 *   order       40 command buffers, each a fill, committed back to back: callbacks in commit order, all completed
 *   refusal     a dispatch with its [[buffer(1)]] missing: refused by name, the command buffer in error
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "hakios-metal/hakios_metal.h"
#include "fill_id_bc.h"     /* fill_id.bc as fill_id_bc[] (xxd -i) */

static int failures;

#define SAY(...) do { printf("hmtest: " __VA_ARGS__); printf("\n"); fflush(stdout); } while (0)
#define CHECK(cond, ...) do { if (!(cond)) { failures++; SAY("FAIL " __VA_ARGS__); } } while (0)

static double
now_us(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

static unsigned order_seen[64], order_n;

static void
order_callback(hakios_metal_cb *cb, void *context)
{
	(void)cb;
	order_seen[order_n++] = (unsigned)(uintptr_t)context;
}

int
main(int argc, char **argv)
{
	unsigned settle = argc > 1 ? (unsigned)atoi(argv[1]) : 60;
	SAY("waiting %u s for iOS to settle", settle);
	sleep(settle);

	double t0 = now_us();
	hakios_metal_device *dev = hakios_metal_open();
	if (!dev) {
		SAY("FAIL no device: %s", hakios_metal_error());
		return 1;
	}
	SAY("device in %.0f us: gpu id %#llx, compiler %d", now_us() - t0, (unsigned long long)hakios_metal_gpu_id(dev),
	    hakios_metal_has_compiler());
	hakios_metal_queue *q = hakios_metal_queue_new(dev);

	/* fill */
	{
		hakios_metal_buffer *b = hakios_metal_buffer_new(dev, 65536);
		memset(hakios_metal_buffer_contents(b), 0, 65536);
		hakios_metal_cb *cb = hakios_metal_cb_new(q);
		hakios_metal_cb_fill(cb, b, 0, 65536, 0x5a);
		t0 = now_us();
		hakios_metal_cb_commit(cb, NULL, NULL);
		hakios_metal_cb_wait(cb);
		const uint8_t *p = hakios_metal_buffer_contents(b);
		unsigned bad = 0;
		for (unsigned i = 0; i < 65536; i++)
			bad += p[i] != 0x5a;
		SAY("fill: status %d in %.0f us, %u of 65536 bytes wrong", hakios_metal_cb_status(cb), now_us() - t0, bad);
		CHECK(hakios_metal_cb_status(cb) == HAKIOS_METAL_COMPLETED && bad == 0, "fill");
		hakios_metal_cb_free(cb);
		hakios_metal_buffer_free(b);
	}

	/* copy */
	{
		const unsigned n = 500000, from_off = 3, to_off = 17;
		hakios_metal_buffer *a = hakios_metal_buffer_new(dev, n + 64), *b = hakios_metal_buffer_new(dev, n + 64);
		uint8_t *pa = hakios_metal_buffer_contents(a), *pb = hakios_metal_buffer_contents(b);
		for (unsigned i = 0; i < n + 64; i++)
			pa[i] = (uint8_t)(i * 7 + (i >> 9));
		memset(pb, 0xee, n + 64);
		hakios_metal_cb *cb = hakios_metal_cb_new(q);
		hakios_metal_cb_copy(cb, a, from_off, b, to_off, n);
		t0 = now_us();
		hakios_metal_cb_commit(cb, NULL, NULL);
		hakios_metal_cb_wait(cb);
		unsigned bad = 0, outside = 0;
		for (unsigned i = 0; i < n; i++)
			bad += pb[to_off + i] != pa[from_off + i];
		for (unsigned i = 0; i < to_off; i++)
			outside += pb[i] != 0xee;
		for (unsigned i = to_off + n; i < n + 64; i++)
			outside += pb[i] != 0xee;
		SAY("copy: %u bytes, status %d in %.0f us, %u wrong, %u touched outside", n, hakios_metal_cb_status(cb), now_us() - t0,
		    bad, outside);
		CHECK(hakios_metal_cb_status(cb) == HAKIOS_METAL_COMPLETED && bad == 0 && outside == 0, "copy");
		hakios_metal_cb_free(cb);
		hakios_metal_buffer_free(a);
		hakios_metal_buffer_free(b);
	}

	/* kernel */
	hakios_metal_kernel *k = NULL;
	{
		t0 = now_us();
		k = hakios_metal_kernel_compile_bitcode(fill_id_bc, sizeof(fill_id_bc));
		if (!k) {
			SAY("FAIL fill_id did not compile: %s", hakios_metal_error());
			failures++;
		} else {
			SAY("kernel: %s compiled in %.0f us, %u resources, max %u threads, width %u", hakios_metal_kernel_name(k),
			    now_us() - t0, hakios_metal_kernel_resource_count(k), hakios_metal_kernel_max_threads(k),
			    hakios_metal_kernel_execution_width(k));
			for (unsigned i = 0; i < hakios_metal_kernel_resource_count(k); i++) {
				unsigned kind, index, size;
				hakios_metal_kernel_resource(k, i, &kind, &index, &size);
				SAY("kernel: resource %u: kind %u index %u", i, kind, index);
			}
			const unsigned n = 1024, c = 0x1234;
			hakios_metal_buffer *out = hakios_metal_buffer_new(dev, n * 4), *cbuf = hakios_metal_buffer_new(dev, 256);
			memset(hakios_metal_buffer_contents(out), 0xcd, n * 4);
			*(uint32_t *)hakios_metal_buffer_contents(cbuf) = c;
			hakios_metal_buffer *bufs[2] = { out, cbuf };
			uint64_t offs[2] = { 0, 0 };
			unsigned groups[3] = { 64, 1, 1 }, threads[3] = { 16, 1, 1 };
			hakios_metal_cb *cb = hakios_metal_cb_new(q);
			int r = hakios_metal_cb_dispatch(cb, k, groups, threads, bufs, offs, 2);
			t0 = now_us();
			hakios_metal_cb_commit(cb, NULL, NULL);
			hakios_metal_cb_wait(cb);
			const uint32_t *o = hakios_metal_buffer_contents(out);
			unsigned bad = 0, first_bad = ~0u;
			for (unsigned i = 0; i < n; i++) {
				if (o[i] != i * 0x9E3779B1u + c) {
					if (!bad)
						first_bad = i;
					bad++;
				}
			}
			SAY("kernel: dispatch %d, status %d (%s) in %.0f us: %u of %u words right; out[0..3] %08x %08x %08x %08x%s",
			    r, hakios_metal_cb_status(cb), hakios_metal_cb_error(cb), now_us() - t0, n - bad, n, o[0], o[1], o[2], o[3],
			    bad ? "" : " (want them)");
			if (bad)
				SAY("kernel: first wrong at %u: %08x, want %08x", first_bad, o[first_bad], first_bad * 0x9E3779B1u + c);
			CHECK(r == 0 && hakios_metal_cb_status(cb) == HAKIOS_METAL_COMPLETED && bad == 0, "kernel");
			hakios_metal_cb_free(cb);

			/* refusal: [[buffer(1)]] missing */
			cb = hakios_metal_cb_new(q);
			hakios_metal_buffer *only[1] = { out };
			r = hakios_metal_cb_dispatch(cb, k, groups, threads, only, offs, 1);
			hakios_metal_cb_commit(cb, NULL, NULL);
			hakios_metal_cb_wait(cb);
			SAY("refusal: dispatch %d, status %d: %s", r, hakios_metal_cb_status(cb), hakios_metal_cb_error(cb));
			CHECK(r == -1 && hakios_metal_cb_status(cb) == HAKIOS_METAL_ERROR, "refusal");
			hakios_metal_cb_free(cb);
			hakios_metal_buffer_free(out);
			hakios_metal_buffer_free(cbuf);
		}
	}

	/* order */
	{
		hakios_metal_buffer *b = hakios_metal_buffer_new(dev, 40 * 4096);
		hakios_metal_cb *cbs[40];
		t0 = now_us();
		for (unsigned i = 0; i < 40; i++) {
			cbs[i] = hakios_metal_cb_new(q);
			hakios_metal_cb_fill(cbs[i], b, i * 4096, 4096, (uint8_t)(i + 1));
			hakios_metal_cb_commit(cbs[i], order_callback, (void *)(uintptr_t)i);
		}
		hakios_metal_cb_wait(cbs[39]);
		for (unsigned i = 0; i < 40; i++)
			hakios_metal_cb_wait(cbs[i]);
		unsigned in_order = 0, completed = 0, bad = 0;
		for (unsigned i = 0; i < order_n; i++)
			in_order += order_seen[i] == i;
		for (unsigned i = 0; i < 40; i++)
			completed += hakios_metal_cb_status(cbs[i]) == HAKIOS_METAL_COMPLETED;
		const uint8_t *p = hakios_metal_buffer_contents(b);
		for (unsigned i = 0; i < 40 * 4096; i++)
			bad += p[i] != (uint8_t)(i / 4096 + 1);
		SAY("order: 40 command buffers in %.0f us: %u completed, %u callbacks, %u in commit order, %u bytes wrong",
		    now_us() - t0, completed, order_n, in_order, bad);
		CHECK(completed == 40 && order_n == 40 && in_order == 40 && bad == 0, "order");
		for (unsigned i = 0; i < 40; i++)
			hakios_metal_cb_free(cbs[i]);
		hakios_metal_buffer_free(b);
	}

	hakios_metal_kernel_free(k);
	hakios_metal_queue_free(q);
	SAY("done: %d failure(s), %llu bytes still allocated", failures,
	    (unsigned long long)hakios_metal_device_allocated_bytes(dev));
	return failures ? 1 : 0;
}
