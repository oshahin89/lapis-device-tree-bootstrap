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
 *   texture     (step 2) a 64x64 RGBA8 texture written and read back by the processor; a 16x16 region blitted into
 *               another texture by the GPU
 *   clear       a clear pass to red, read back
 *   draw        hakios's tri_flat (vertex: two triangles from vertex_id, no buffer; fragment: one colour, RGBA8
 *               20 40 80 ff) -- its first triangle over the red (the bottom-left half: inside and outside checked),
 *               then both triangles over a Clear to blue with a scissor on the left half
 *   refusal 2   a draw into a pass with a depth attachment: refused by name
 *   surface     (step 3) a 64x64 BGRA IOSurface filled green by the processor through the surface, wrapped as a
 *               texture (the GPU's read sees the green), tri_flat's first triangle drawn into it, read back through
 *               IOSurfaceLock: the colour inside, green outside
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurfaceRef.h>

#include "hakios-metal/hakios_metal.h"
#include "fill_id_bc.h"     /* fill_id.bc as fill_id_bc[] (xxd -i) */
#include "tri_flat_vs_bc.h"
#include "tri_flat_fs_bc.h"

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

	/* textures, clears, draws (step 2) */
	{
		const uint32_t red = 0xff0000ffu, blue = 0xffff0000u, flat = 0xff804020u;
		hakios_metal_texture *rt = hakios_metal_texture_new(dev, 2, 70, 64, 64, 1 | 4);
		hakios_metal_texture *a = hakios_metal_texture_new(dev, 2, 70, 64, 64, 1);
		hakios_metal_texture *b = hakios_metal_texture_new(dev, 2, 70, 64, 64, 1);
		struct hakios_metal_sampler_desc sd = { .normalized_coordinates = 1, .lod_max_clamp = 1000.0f, .max_anisotropy = 1 };
		hakios_metal_sampler *smp = hakios_metal_sampler_new(dev, &sd);
		SAY("texture: made %s %s %s, sampler %s%s%s", rt ? "rt" : "-", a ? "a" : "-", b ? "b" : "-", smp ? "yes" : "no",
		    (rt && a && b && smp) ? "" : ": ", (rt && a && b && smp) ? "" : hakios_metal_error());
		static uint32_t px[64 * 64], back[64 * 64];
		if (rt && a && b) {
			for (unsigned i = 0; i < 64 * 64; i++)
				px[i] = 0x01000000u * (i & 0xff) + i * 0x9E37u;
			int w = hakios_metal_texture_replace(a, 0, 0, 64, 64, px, 64 * 4);
			memset(back, 0, sizeof(back));
			int r = hakios_metal_texture_read(a, 0, 0, 64, 64, back, 64 * 4);
			unsigned bad = 0;
			for (unsigned i = 0; i < 64 * 64; i++)
				bad += back[i] != px[i];
			SAY("texture: replace %d, read %d, %u of 4096 pixels wrong", w, r, bad);
			CHECK(w == 0 && r == 0 && bad == 0, "texture round trip");

			uint32_t zero[64 * 64];
			memset(zero, 0, sizeof(zero));
			hakios_metal_texture_replace(b, 0, 0, 64, 64, zero, 64 * 4);
			hakios_metal_cb *cb = hakios_metal_cb_new(q);
			int bl = hakios_metal_cb_blit(cb, a, 0, 4, 4, 16, 16, b, 0, 20, 20, 16, 16, 0);
			hakios_metal_cb_commit(cb, NULL, NULL);
			hakios_metal_cb_wait(cb);
			hakios_metal_texture_read(b, 0, 0, 64, 64, back, 64 * 4);
			unsigned in = 0, out = 0;
			for (unsigned y = 0; y < 64; y++)
				for (unsigned x = 0; x < 64; x++) {
					bool inside = x >= 20 && x < 36 && y >= 20 && y < 36;
					uint32_t want = inside ? px[(y - 16) * 64 + (x - 16)] : 0;
					if (back[y * 64 + x] != want)
						*(inside ? &in : &out) += 1;
				}
			SAY("blit: %d, status %d (%s): %u of 256 inside wrong, %u outside touched", bl, hakios_metal_cb_status(cb),
			    hakios_metal_cb_error(cb), in, out);
			CHECK(bl == 0 && hakios_metal_cb_status(cb) == HAKIOS_METAL_COMPLETED && in == 0 && out == 0, "blit");
			hakios_metal_cb_free(cb);

			struct hakios_metal_render_pass pass;
			memset(&pass, 0, sizeof(pass));
			pass.color0 = rt;
			pass.load_action = 2;
			pass.store_action = 1;
			pass.clear_color[0] = 1;
			pass.clear_color[3] = 1;
			cb = hakios_metal_cb_new(q);
			int c = hakios_metal_cb_clear(cb, &pass);
			t0 = now_us();
			hakios_metal_cb_commit(cb, NULL, NULL);
			hakios_metal_cb_wait(cb);
			hakios_metal_texture_read(rt, 0, 0, 64, 64, back, 64 * 4);
			unsigned not_red = 0;
			for (unsigned i = 0; i < 64 * 64; i++)
				not_red += back[i] != red;
			SAY("clear: %d, status %d (%s) in %.0f us: %u of 4096 not red; (0,0) %08x", c, hakios_metal_cb_status(cb),
			    hakios_metal_cb_error(cb), now_us() - t0, not_red, back[0]);
			CHECK(c == 0 && hakios_metal_cb_status(cb) == HAKIOS_METAL_COMPLETED && not_red == 0, "clear");
			hakios_metal_cb_free(cb);

			t0 = now_us();
			hakios_metal_program *p = hakios_metal_program_new_bitcode(tri_flat_vs_bc, sizeof(tri_flat_vs_bc), tri_flat_fs_bc,
			    sizeof(tri_flat_fs_bc), 70);
			if (!p) {
				SAY("FAIL tri_flat did not compile: %s", hakios_metal_error());
				failures++;
			} else {
				SAY("draw: program %s made in %.0f us", hakios_metal_program_name(p), now_us() - t0);
				pass.load_action = 1;
				cb = hakios_metal_cb_new(q);
				int d = hakios_metal_cb_draw(cb, p, &pass, NULL, NULL, 3, 0, 3, 1, NULL, NULL, 0, NULL, NULL, 0);
				t0 = now_us();
				hakios_metal_cb_commit(cb, NULL, NULL);
				hakios_metal_cb_wait(cb);
				hakios_metal_texture_read(rt, 0, 0, 64, 64, back, 64 * 4);
				SAY("draw: triangle %d, status %d (%s) in %.0f us: inside (2,61) %08x (want %08x), outside (61,2) %08x (want %08x)",
				    d, hakios_metal_cb_status(cb), hakios_metal_cb_error(cb), now_us() - t0, back[61 * 64 + 2], flat,
				    back[2 * 64 + 61], red);
				CHECK(d == 0 && hakios_metal_cb_status(cb) == HAKIOS_METAL_COMPLETED && back[61 * 64 + 2] == flat &&
				    back[2 * 64 + 61] == red, "triangle");
				hakios_metal_cb_free(cb);

				pass.load_action = 2;
				pass.clear_color[0] = 0;
				pass.clear_color[2] = 1;
				struct hakios_metal_scissor sc = { 0, 0, 32, 64 };
				cb = hakios_metal_cb_new(q);
				d = hakios_metal_cb_draw(cb, p, &pass, NULL, &sc, 3, 0, 6, 1, NULL, NULL, 0, NULL, NULL, 0);
				hakios_metal_cb_commit(cb, NULL, NULL);
				hakios_metal_cb_wait(cb);
				hakios_metal_texture_read(rt, 0, 0, 64, 64, back, 64 * 4);
				unsigned left = 0, right = 0;
				for (unsigned y = 0; y < 64; y++)
					for (unsigned x = 0; x < 64; x++) {
						if (x < 32)
							left += back[y * 64 + x] != flat;
						else
							right += back[y * 64 + x] != blue;
					}
				SAY("draw: scissored square %d, status %d (%s): %u of 2048 left not the colour, %u of 2048 right not blue; "
				    "(8,32) %08x (56,32) %08x", d, hakios_metal_cb_status(cb), hakios_metal_cb_error(cb), left, right,
				    back[32 * 64 + 8], back[32 * 64 + 56]);
				CHECK(d == 0 && hakios_metal_cb_status(cb) == HAKIOS_METAL_COMPLETED && left == 0 && right == 0, "scissor");
				hakios_metal_cb_free(cb);

				pass.depth = a;
				cb = hakios_metal_cb_new(q);
				d = hakios_metal_cb_draw(cb, p, &pass, NULL, NULL, 3, 0, 3, 1, NULL, NULL, 0, NULL, NULL, 0);
				hakios_metal_cb_commit(cb, NULL, NULL);
				hakios_metal_cb_wait(cb);
				SAY("refusal 2: draw %d, status %d: %s", d, hakios_metal_cb_status(cb), hakios_metal_cb_error(cb));
				CHECK(d == -1 && hakios_metal_cb_status(cb) == HAKIOS_METAL_ERROR, "refusal 2");
				hakios_metal_cb_free(cb);
				hakios_metal_program_free(p);
			}
		}
		hakios_metal_sampler_free(smp);
		hakios_metal_texture_free(rt);
		hakios_metal_texture_free(a);
		hakios_metal_texture_free(b);
	}

	/* IOSurface (step 3) */
	{
		const unsigned w = 64, h = 64;
		int iw = (int)w, ih = (int)h, bpe = 4, bpr = (int)w * 4;
		unsigned fourcc = 'BGRA';
		CFNumberRef nw = CFNumberCreate(NULL, kCFNumberIntType, &iw), nh = CFNumberCreate(NULL, kCFNumberIntType, &ih);
		CFNumberRef nb = CFNumberCreate(NULL, kCFNumberIntType, &bpe), nr = CFNumberCreate(NULL, kCFNumberIntType, &bpr);
		CFNumberRef nf = CFNumberCreate(NULL, kCFNumberIntType, &fourcc);
		const void *keys[] = { kIOSurfaceWidth, kIOSurfaceHeight, kIOSurfaceBytesPerElement, kIOSurfaceBytesPerRow,
			kIOSurfacePixelFormat };
		const void *vals[] = { nw, nh, nb, nr, nf };
		CFDictionaryRef props = CFDictionaryCreate(NULL, keys, vals, 5, &kCFTypeDictionaryKeyCallBacks,
		    &kCFTypeDictionaryValueCallBacks);
		IOSurfaceRef sf = IOSurfaceCreate(props);
		CFRelease(props);
		CFRelease(nw); CFRelease(nh); CFRelease(nb); CFRelease(nr); CFRelease(nf);
		if (!sf) {
			SAY("FAIL surface: IOSurfaceCreate gave nothing");
			failures++;
		} else {
			unsigned id = IOSurfaceGetID(sf);
			size_t row = IOSurfaceGetBytesPerRow(sf);
			const uint32_t green = 0xff00ff00u, flat_bgra = 0xff204080u;
			IOSurfaceLock(sf, 0, NULL);
			uint8_t *base = IOSurfaceGetBaseAddress(sf);
			for (unsigned y = 0; y < h; y++)
				for (unsigned x = 0; x < w; x++)
					((uint32_t *)(base + y * row))[x] = green;
			IOSurfaceUnlock(sf, 0, NULL);
			hakios_metal_texture *st = hakios_metal_texture_new_iosurface(dev, id, 0, 80, w, h, 1 | 2 | 4);
			SAY("surface: IOSurface %u, %zu a row: texture %s%s", id, row, st ? "made" : "FAILED: ", st ? "" : hakios_metal_error());
			CHECK(st != NULL, "surface texture");
			if (st) {
				static uint32_t px[64 * 64];
				memset(px, 0, sizeof(px));
				int r = hakios_metal_texture_read(st, 0, 0, w, h, px, w * 4);
				unsigned not_green = 0;
				for (unsigned i = 0; i < w * h; i++)
					not_green += px[i] != green;
				SAY("surface: the GPU side reads %d, %u of 4096 not the processor's green; (0,0) %08x", r, not_green, px[0]);
				CHECK(r == 0 && not_green == 0, "surface read");
				SAY("surface: (checkpoint) making the program for BGRA8");
				hakios_metal_program *p = hakios_metal_program_new_bitcode(tri_flat_vs_bc, sizeof(tri_flat_vs_bc),
				    tri_flat_fs_bc, sizeof(tri_flat_fs_bc), 80);
				SAY("surface: (checkpoint) program %s%s", p ? "made" : "FAILED: ", p ? "" : hakios_metal_error());
				struct hakios_metal_render_pass pass;
				memset(&pass, 0, sizeof(pass));
				pass.color0 = st;
				pass.load_action = 1;
				pass.store_action = 1;
				hakios_metal_cb *cb = hakios_metal_cb_new(q);
				int d = p ? hakios_metal_cb_draw(cb, p, &pass, NULL, NULL, 3, 0, 3, 1, NULL, NULL, 0, NULL, NULL, 0) : -1;
				SAY("surface: (checkpoint) draw recorded %d, committing", d);
				t0 = now_us();
				hakios_metal_cb_commit(cb, NULL, NULL);
				SAY("surface: (checkpoint) committed, waiting");
				hakios_metal_cb_wait(cb);
				SAY("surface: (checkpoint) done, status %d (%s); locking the surface", hakios_metal_cb_status(cb),
				    hakios_metal_cb_error(cb));
				IOSurfaceLock(sf, kIOSurfaceLockReadOnly, NULL);
				base = IOSurfaceGetBaseAddress(sf);
				uint32_t in = ((uint32_t *)(base + 61 * row))[2], out = ((uint32_t *)(base + 2 * row))[61];
				unsigned inside_ok = 0, outside_ok = 0, inside_n = 0, outside_n = 0;
				for (unsigned y = 0; y < h; y++)
					for (unsigned x = 0; x < w; x++) {
						uint32_t v = ((uint32_t *)(base + y * row))[x];
						/* pixel centres strictly inside or outside the first triangle (x + y < 63 at row-flipped NDC) */
						float nx = (x + 0.5f) / 32 - 1, ny = 1 - (y + 0.5f) / 32;
						if (nx + ny < -0.05f) {
							inside_n++;
							inside_ok += v == flat_bgra;
						} else if (nx + ny > 0.05f) {
							outside_n++;
							outside_ok += v == green;
						}
					}
				IOSurfaceUnlock(sf, kIOSurfaceLockReadOnly, NULL);
				SAY("surface: draw %d, status %d (%s) in %.0f us; read through the surface: (2,61) %08x (want %08x), "
				    "(61,2) %08x (want %08x); %u of %u inside right, %u of %u outside green", d,
				    hakios_metal_cb_status(cb), hakios_metal_cb_error(cb), now_us() - t0, in, flat_bgra, out, green,
				    inside_ok, inside_n, outside_ok, outside_n);
				CHECK(d == 0 && hakios_metal_cb_status(cb) == HAKIOS_METAL_COMPLETED && inside_ok == inside_n &&
				    outside_ok == outside_n, "surface draw");
				hakios_metal_cb_free(cb);
				hakios_metal_program_free(p);
				hakios_metal_texture_free(st);
			}
			CFRelease(sf);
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
