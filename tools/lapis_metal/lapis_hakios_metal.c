/*
 * hakios's Metal core interface (reference/hakios-xnu-kernel/components/metal/plugin/include/hakios-metal/hakios_metal.h)
 * on the lapis phone's Mali-G615: the same C calls hakios's CoreAnimation plug-in (HakiosMetalCA.m) makes of its
 * Adreno driver, answered here over liblapis_gallium's lapis_gpu_* interface (Mesa 26 panfrost over LapisGPU, with
 * hakios's AIR front end inside: AIR -> NIR -> panfrost). device_lapis_ios27_gpu_plan.md, stage G3.
 *
 * What is served -- step 1: the device, buffers, .metallib libraries, compute kernels (with function constants) and
 * their resources, queues and command buffers with copy, fill and buffer-only dispatches, commit with a callback in
 * commit order, wait, status, error; step 2: 1D and 2D textures of the process's own (levels; replace and read of
 * level 0), samplers, programs (a vertex and a fragment function, constants, blending, a vertex descriptor), draws
 * (plain, instanced, indexed) into colour attachment 0 with viewport, scissor and blend colour, clear passes,
 * same-size texture blits, mipmaps. Everything else answers as hakios's core answers what it does not serve: NULL
 * or -1, with the reason in hakios_metal_error().
 *
 * The model: liblapis_gallium has one gallium context per process; a command buffer records its work and, at commit,
 * runs it on that context in order (under submit_lock, so two command buffers' work does not interleave) and flushes:
 * the fence is the command buffer's. The queue's thread waits for its command buffers' fences in commit order, marks
 * them completed and runs their callbacks. Buffers and kernels are counted references: a command buffer holds what it
 * uses until it completes, whatever the caller frees meanwhile.
 */
#include <errno.h>
#include <pthread.h>
#include <sys/sysctl.h>
#include <stdarg.h>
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

/* --- liblapis_gallium (lapis_target.c) --- */
struct lapis_gpu;
struct lapis_gpu_buf;
struct lapis_gpu_compute;
struct lapis_gpu_constant {
	int32_t index;
	const char *name;
	uint64_t bits;
};
extern struct lapis_gpu *lapis_gpu_open(void);
extern struct lapis_gpu_buf *lapis_gpu_buf_new(struct lapis_gpu *gpu, uint64_t size);
extern void *lapis_gpu_buf_map(struct lapis_gpu_buf *buf);
extern void lapis_gpu_buf_free(struct lapis_gpu *gpu, struct lapis_gpu_buf *buf);
extern void lapis_gpu_copy(struct lapis_gpu *gpu, struct lapis_gpu_buf *dst, uint64_t dst_offset, struct lapis_gpu_buf *src,
    uint64_t src_offset, uint64_t size);
extern void lapis_gpu_fill(struct lapis_gpu *gpu, struct lapis_gpu_buf *buf, uint64_t offset, uint64_t size, uint8_t value);
extern void *lapis_gpu_flush(struct lapis_gpu *gpu);
extern int lapis_gpu_fence_wait(struct lapis_gpu *gpu, void *fence, uint64_t timeout_ns);
extern void lapis_gpu_fence_free(struct lapis_gpu *gpu, void *fence);
extern int lapis_gpu_metallib_names(const void *data, size_t size, char *out, size_t out_size);
extern int lapis_gpu_metallib_function(const void *data, size_t size, const char *name, const void **bitcode,
    size_t *bitcode_size);
extern struct lapis_gpu_compute *lapis_gpu_compute_new2(struct lapis_gpu *gpu, const void *bitcode, size_t size,
    const char *entry, const struct lapis_gpu_constant *consts, unsigned num_consts, char *error, size_t error_size);
extern unsigned lapis_gpu_compute_resources(struct lapis_gpu_compute *c, int *kinds, unsigned *indexes, unsigned max);
extern void lapis_gpu_compute_free(struct lapis_gpu *gpu, struct lapis_gpu_compute *c);
extern int lapis_gpu_dispatch(struct lapis_gpu *gpu, struct lapis_gpu_compute *c, struct lapis_gpu_buf *const *bufs,
    const uint64_t *offsets, unsigned num_bufs, const uint32_t grid[3], const uint32_t block[3]);

struct lapis_gpu_tex;
extern void lapis_gpu_gen_mipmaps(struct lapis_gpu *gpu, struct lapis_gpu_tex *tex);
extern int lapis_gpu_tex_copy(struct lapis_gpu *gpu, struct lapis_gpu_tex *dst, unsigned dst_level, unsigned dx, unsigned dy,
    struct lapis_gpu_tex *src, unsigned src_level, unsigned sx, unsigned sy, unsigned w, unsigned h);

#define EXPORT __attribute__((visibility("default")))

/* --- errors --- */
static __thread char last_error[512];

/*
 * Each different refusal once, to stderr (a launchd job's stderr is the log, so the window server's are read there):
 * in G4 what CoreAnimation asks of the core and the core does not serve yet is the list of work. At most 80 a process.
 */
static void
say_refusal(const char *why)
{
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static uint32_t seen[80];
	static unsigned n;
	uint32_t h = 2166136261u;
	for (const char *c = why; *c; c++) {
		if (*c >= '0' && *c <= '9')
			continue;      /* (sizes and ids aside: one line per kind of refusal) */
		h = (h ^ (uint8_t)*c) * 16777619u;
	}
	pthread_mutex_lock(&lock);
	bool known = false;
	for (unsigned i = 0; i < n && !known; i++)
		known = seen[i] == h;
	if (!known && n < 80) {
		seen[n++] = h;
		char line[640];
		int len = snprintf(line, sizeof(line), "lapis-metal[%s %d]: refused: %s\n", getprogname(), getpid(), why);
		if (len > 0)
			(void)!write(2, line, (size_t)(len < (int)sizeof(line) ? len : (int)sizeof(line) - 1));
	}
	pthread_mutex_unlock(&lock);
}

static void
fail(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(last_error, sizeof(last_error), fmt, ap);
	va_end(ap);
	say_refusal(last_error);
}

#define NOT_SERVED(what) fail("%s is not served on the Mali yet (lapis G3)", what)

EXPORT const char *
hakios_metal_error(void)
{
	return last_error;
}

static int64_t
now_ns(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

/* --- the device --- */
struct hakios_metal_device {
	struct lapis_gpu *gpu;
	uint64_t allocated;          /* bytes of buffers alive (atomic) */
};

static pthread_mutex_t submit_lock = PTHREAD_MUTEX_INITIALIZER;

EXPORT hakios_metal_device *
hakios_metal_open(void)
{
	static hakios_metal_device *device;
	static pthread_mutex_t once = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_lock(&once);
	if (!device) {
		struct lapis_gpu *gpu = lapis_gpu_open();
		if (gpu) {
			device = calloc(1, sizeof(*device));
			device->gpu = gpu;
		}
	}
	pthread_mutex_unlock(&once);
	if (!device)
		fail("no GPU: liblapis_gallium made no panfrost screen (boot-arg lapisgpu=1? the LapisGPU service?)");
	return device;
}

EXPORT bool
hakios_metal_chip_known(uint32_t chip)
{
	return chip == 0xb8a31030u;   /* Mali-G615 MC2's GPU_ID */
}

EXPORT hakios_metal_device *
hakios_metal_open_fake(void)
{
	fail("there is no fake GPU in the lapis core");
	return NULL;
}

EXPORT void
hakios_metal_close(hakios_metal_device *device)
{
	(void)device;   /* one per process, as liblapis_gallium's context */
}

EXPORT uint64_t
hakios_metal_gpu_id(hakios_metal_device *device)
{
	(void)device;
	return 0xb8a31030u;
}

EXPORT int
hakios_metal_has_compiler(void)
{
	return 1;
}

EXPORT uint64_t
hakios_metal_device_allocated_bytes(hakios_metal_device *device)
{
	return device ? __atomic_load_n(&device->allocated, __ATOMIC_RELAXED) : 0;
}

/* --- buffers --- */
struct hakios_metal_buffer {
	int refs;                    /* the caller's, and one per command buffer using it */
	hakios_metal_device *device;
	struct lapis_gpu_buf *buf;
	void *map;
	uint64_t length;
};

static unsigned buffers_made;
static unsigned long long buffer_bytes_made;

static hakios_metal_buffer *
buffer_ref(hakios_metal_buffer *b)
{
	__atomic_add_fetch(&b->refs, 1, __ATOMIC_RELAXED);
	return b;
}

static void
buffer_unref(hakios_metal_buffer *b)
{
	if (b && __atomic_sub_fetch(&b->refs, 1, __ATOMIC_ACQ_REL) == 0) {
		lapis_gpu_buf_free(b->device->gpu, b->buf);
		__atomic_sub_fetch(&b->device->allocated, b->length, __ATOMIC_RELAXED);
		free(b);
	}
}

EXPORT hakios_metal_buffer *
hakios_metal_buffer_new(hakios_metal_device *device, uint64_t length)
{
	if (!device) {
		fail("no device");
		return NULL;
	}
	if (length == 0 || length > (1ull << 31)) {
		fail("a buffer of %llu bytes: 1 byte to 2 GiB are served", (unsigned long long)length);
		return NULL;
	}
	struct lapis_gpu_buf *buf = lapis_gpu_buf_new(device->gpu, length);
	if (!buf) {
		fail("panfrost made no buffer of %llu bytes", (unsigned long long)length);
		return NULL;
	}
	hakios_metal_buffer *b = calloc(1, sizeof(*b));
	b->refs = 1;
	b->device = device;
	b->buf = buf;
	b->map = lapis_gpu_buf_map(buf);
	b->length = length;
	__atomic_add_fetch(&device->allocated, length, __ATOMIC_RELAXED);
	__atomic_add_fetch(&buffers_made, 1, __ATOMIC_RELAXED);
	__atomic_add_fetch(&buffer_bytes_made, length, __ATOMIC_RELAXED);
	return b;
}

EXPORT void
hakios_metal_buffer_free(hakios_metal_buffer *buffer)
{
	buffer_unref(buffer);
}

EXPORT void *
hakios_metal_buffer_contents(hakios_metal_buffer *buffer)
{
	return buffer ? buffer->map : NULL;
}

EXPORT uint64_t
hakios_metal_buffer_length(hakios_metal_buffer *buffer)
{
	return buffer ? buffer->length : 0;
}

EXPORT uint64_t
hakios_metal_buffer_gpu_address(hakios_metal_buffer *buffer)
{
	/* liblapis_gallium does not hand out the GPU's address; the CPU's is unique per buffer, as LapisMetal answers */
	return buffer ? (uint64_t)(uintptr_t)buffer->map : 0;
}

EXPORT void
hakios_metal_buffer_counts(unsigned *made, unsigned *reused, unsigned long long *bytes)
{
	if (made)
		*made = __atomic_load_n(&buffers_made, __ATOMIC_RELAXED);
	if (reused)
		*reused = 0;
	if (bytes)
		*bytes = __atomic_load_n(&buffer_bytes_made, __ATOMIC_RELAXED);
}

/* --- libraries --- */
#define MAX_FUNCTIONS 512

struct hakios_metal_library {
	void *data;
	size_t size;
	unsigned count;
	char *names_blob;
	const char *names[MAX_FUNCTIONS];
};

EXPORT hakios_metal_library *
hakios_metal_library_open(const void *data, size_t size)
{
	if (!data || size == 0) {
		fail("an empty .metallib");
		return NULL;
	}
	size_t blob_size = 64 * 1024;
	char *blob = malloc(blob_size);
	int n = lapis_gpu_metallib_names(data, size, blob, blob_size);
	if (n < 0) {
		free(blob);
		fail("not a .metallib the front end takes apart");
		return NULL;
	}
	hakios_metal_library *l = calloc(1, sizeof(*l));
	l->data = malloc(size);
	memcpy(l->data, data, size);
	l->size = size;
	l->names_blob = blob;
	const char *p = blob;
	for (int i = 0; i < n && i < MAX_FUNCTIONS; i++) {
		l->names[i] = p;
		p += strlen(p) + 1;
	}
	l->count = (unsigned)(n < MAX_FUNCTIONS ? n : MAX_FUNCTIONS);
	return l;
}

EXPORT void
hakios_metal_library_free(hakios_metal_library *library)
{
	if (library) {
		free(library->data);
		free(library->names_blob);
		free(library);
	}
}

EXPORT unsigned
hakios_metal_library_count(hakios_metal_library *library)
{
	return library ? library->count : 0;
}

EXPORT const char *
hakios_metal_library_name(hakios_metal_library *library, unsigned i)
{
	return library && i < library->count ? library->names[i] : NULL;
}

/*
 * A function's TYPE tag, read off the .metallib's function list (hakios's metallib.cpp, docs/metal.md 9): the list at
 * the header's offset 0x18 is a count, then per function a 4-byte length and tags (4-byte name, 2-byte length, value)
 * up to ENDT; NAME is the function's name and TYPE one byte (0 vertex, 1 fragment, 2 kernel, ...). A universal file
 * is read at its AIR64 slice. -1 when the list does not hold together.
 */
static int
metallib_type(const uint8_t *b, size_t size, const char *name)
{
	if (size >= 8 && b[0] == 0xca && b[1] == 0xfe && b[2] == 0xba && b[3] == 0xbe) {
		uint32_t n = (uint32_t)b[4] << 24 | b[5] << 16 | b[6] << 8 | b[7];
		for (uint32_t i = 0; i < n && 8 + 20 * (size_t)(i + 1) <= size; i++) {
			const uint8_t *e = b + 8 + 20 * i;
			uint32_t cpu = (uint32_t)e[0] << 24 | e[1] << 16 | e[2] << 8 | e[3];
			uint32_t off = (uint32_t)e[8] << 24 | e[9] << 16 | e[10] << 8 | e[11];
			uint32_t len = (uint32_t)e[12] << 24 | e[13] << 16 | e[14] << 8 | e[15];
			if (cpu == 0x01000017 && off <= size && len <= size - off)
				return metallib_type(b + off, len, name);
		}
		return -1;
	}
	if (size < 0x58 || memcmp(b, "MTLB", 4) != 0)
		return -1;
	uint64_t list;
	memcpy(&list, b + 0x18, 8);
	if (list + 4 > size)
		return -1;
	uint32_t count;
	memcpy(&count, b + list, 4);
	size_t at = (size_t)list + 4;
	for (uint32_t f = 0; f < count; f++) {
		uint32_t len;
		if (at + 4 > size)
			return -1;
		memcpy(&len, b + at, 4);
		if (len < 4 || len > size - at)
			return -1;
		size_t t = at + 4, end = at + len;
		const char *fname = NULL;
		int type = -1;
		while (t + 4 <= end && memcmp(b + t, "ENDT", 4) != 0) {
			if (t + 6 > end)
				return -1;
			uint16_t vlen = (uint16_t)(b[t + 4] | b[t + 5] << 8);
			if (t + 6 + vlen > end)
				return -1;
			if (memcmp(b + t, "NAME", 4) == 0 && vlen > 0 && b[t + 6 + vlen - 1] == 0)
				fname = (const char *)(b + t + 6);
			else if (memcmp(b + t, "TYPE", 4) == 0 && vlen >= 1)
				type = b[t + 6];
			t += 6 + vlen;
		}
		if (fname && strcmp(fname, name) == 0)
			return type;
		at = end;
	}
	return -1;
}

EXPORT int
hakios_metal_library_type(hakios_metal_library *library, unsigned i)
{
	if (!library || i >= library->count) {
		fail("no function %u in the library", i);
		return -1;
	}
	int type = metallib_type(library->data, library->size, library->names[i]);
	if (type < 0)
		fail("the library's list says no type for %s", library->names[i]);
	return type;
}

/* --- kernels --- */
#define MAX_RES 64

struct hakios_metal_kernel {
	int refs;
	hakios_metal_device *device;
	struct lapis_gpu_compute *c;
	char *name;
	unsigned num_res;
	int kinds[MAX_RES];
	unsigned indexes[MAX_RES];
};

static hakios_metal_kernel *
kernel_ref(hakios_metal_kernel *k)
{
	__atomic_add_fetch(&k->refs, 1, __ATOMIC_RELAXED);
	return k;
}

static void
kernel_unref(hakios_metal_kernel *k)
{
	if (k && __atomic_sub_fetch(&k->refs, 1, __ATOMIC_ACQ_REL) == 0) {
		lapis_gpu_compute_free(k->device->gpu, k->c);
		free(k->name);
		free(k);
	}
}

static hakios_metal_kernel *
kernel_new(const void *bitcode, size_t size, const char *entry, const hakios_metal_constant *constants, unsigned count)
{
	hakios_metal_device *device = hakios_metal_open();
	if (!device)
		return NULL;
	struct lapis_gpu_constant *c = count ? calloc(count, sizeof(*c)) : NULL;
	for (unsigned i = 0; i < count; i++) {
		c[i].index = (int32_t)constants[i].index;
		c[i].bits = constants[i].bits;
	}
	char why[400] = "";
	struct lapis_gpu_compute *compute = lapis_gpu_compute_new2(device->gpu, bitcode, size, entry, c, count, why, sizeof(why));
	free(c);
	if (!compute) {
		fail("%s", why[0] ? why : "the kernel did not compile");
		return NULL;
	}
	hakios_metal_kernel *k = calloc(1, sizeof(*k));
	k->refs = 1;
	k->device = device;
	k->c = compute;
	k->name = strdup(entry ? entry : "kernel");
	unsigned n = lapis_gpu_compute_resources(compute, k->kinds, k->indexes, MAX_RES);
	k->num_res = n < MAX_RES ? n : MAX_RES;
	return k;
}

EXPORT hakios_metal_kernel *
hakios_metal_kernel_compile(hakios_metal_library *library, const char *function)
{
	if (!library || !function) {
		fail("no library or no function name");
		return NULL;
	}
	const void *bc;
	size_t bc_size;
	if (lapis_gpu_metallib_function(library->data, library->size, function, &bc, &bc_size) != 0) {
		fail("the library has no function %s", function);
		return NULL;
	}
	return kernel_new(bc, bc_size, function, NULL, 0);
}

EXPORT hakios_metal_kernel *
hakios_metal_kernel_compile_bitcode(const void *bitcode, size_t size)
{
	return kernel_new(bitcode, size, NULL, NULL, 0);
}

EXPORT hakios_metal_kernel *
hakios_metal_kernel_compile_bitcode_constants(const void *bitcode, size_t size, const hakios_metal_constant *constants,
    unsigned count)
{
	return kernel_new(bitcode, size, NULL, constants, count);
}

EXPORT void
hakios_metal_kernel_free(hakios_metal_kernel *kernel)
{
	kernel_unref(kernel);
}

EXPORT const char *
hakios_metal_kernel_name(hakios_metal_kernel *kernel)
{
	return kernel ? kernel->name : "";
}

EXPORT unsigned
hakios_metal_kernel_resource_count(hakios_metal_kernel *kernel)
{
	return kernel ? kernel->num_res : 0;
}

EXPORT int
hakios_metal_kernel_resource(hakios_metal_kernel *kernel, unsigned i, unsigned *kind, unsigned *index, unsigned *size_bytes)
{
	if (!kernel || i >= kernel->num_res)
		return -1;
	/* the front end's enum air_resource_kind numbers them as hakios_metal_resource_kind does */
	if (kind)
		*kind = (unsigned)kernel->kinds[i];
	if (index)
		*index = kernel->indexes[i];
	if (size_bytes)
		*size_bytes = 0;
	return 0;
}

EXPORT int
hakios_metal_kernel_resource_texture(hakios_metal_kernel *kernel, unsigned i, unsigned *texture_type, unsigned *element,
    unsigned *access)
{
	(void)texture_type;
	(void)element;
	(void)access;
	if (!kernel || i >= kernel->num_res || kernel->kinds[i] < HAKIOS_METAL_RESOURCE_TEXTURE)
		return -1;
	NOT_SERVED("a kernel texture's reflection");
	return -1;
}

EXPORT void
hakios_metal_kernel_threadgroup_size(hakios_metal_kernel *kernel, unsigned size[3])
{
	(void)kernel;
	size[0] = size[1] = size[2] = 0;
}

EXPORT unsigned
hakios_metal_kernel_max_threads(hakios_metal_kernel *kernel)
{
	(void)kernel;
	return 256;    /* what panfrost takes from a Valhall core for any kernel */
}

EXPORT unsigned
hakios_metal_kernel_execution_width(hakios_metal_kernel *kernel)
{
	(void)kernel;
	return 16;     /* a Valhall warp */
}

EXPORT unsigned
hakios_metal_kernel_threadgroup_memory(hakios_metal_kernel *kernel)
{
	(void)kernel;
	return 0;
}

EXPORT int
hakios_metal_argument_buffer_layout(const void *bitcode, size_t size, unsigned set, unsigned *ids, unsigned *offsets, unsigned max)
{
	(void)bitcode; (void)size; (void)set; (void)ids; (void)offsets; (void)max;
	NOT_SERVED("an argument buffer's layout");
	return -1;
}

/* --- queues and command buffers --- */
enum op_kind { OP_COPY, OP_FILL, OP_DISPATCH, OP_DRAW, OP_CLEAR, OP_BLIT, OP_MIPMAPS };

/* (step 2's objects, defined with their calls below) */
struct draw;
static void draw_release(struct draw *d);
static void texture_unref(hakios_metal_texture *t);
static struct lapis_gpu_tex *tex_of(hakios_metal_texture *t);
static int run_draw(struct lapis_gpu *gpu, enum op_kind kind, struct draw *d, char *error, size_t error_size);

struct op {
	enum op_kind kind;
	hakios_metal_buffer *a, *b;          /* copy: from, to; fill: buffer */
	uint64_t a_off, b_off, length;
	uint8_t value;
	hakios_metal_kernel *kernel;
	unsigned groups[3], threads[3];
	unsigned count;
	hakios_metal_buffer **bufs;
	uint64_t *offsets;
	struct draw *draw;                   /* draw, clear */
	hakios_metal_texture *ta, *tb;       /* blit: from, to; mipmaps: ta */
	unsigned rect[8];                    /* blit: from level, x, y, w, h, to level, x, y */
};

struct hakios_metal_queue {
	hakios_metal_device *device;
	pthread_mutex_t lock;
	pthread_cond_t more;
	hakios_metal_cb *head, *tail;        /* committed, not yet completed, in commit order */
	pthread_t thread;
	bool stop;
};

struct hakios_metal_cb {
	hakios_metal_queue *queue;
	struct op *ops;
	unsigned num_ops, cap_ops;
	enum hakios_metal_status status;
	char error[400];
	bool failed, skip_refused;
	unsigned skipped;
	char skipped_why[400];
	void *fence;
	int64_t commit_ns, done_ns;
	void (*callback)(hakios_metal_cb *, void *);
	void *context;
	hakios_metal_cb *next;
	pthread_mutex_t lock;
	pthread_cond_t done;
	bool freed_by_owner, callback_done;
	hakios_metal_texture *vtex[31];      /* the vertex stage's textures and samplers for the draws that follow */
	hakios_metal_sampler *vsamp[16];
	bool indirect;                       /* the next draw was made indirect */
};

static void say_slow(hakios_metal_cb *cb, int64_t gpu_ns);
extern uint32_t lapis_gpu_submits(void);
extern void lapis_gpu_discard(struct lapis_gpu *gpu, struct lapis_gpu_tex *t);
static struct draw *pass_first_draw(struct draw *last, struct draw *d);
static void say_flushes(hakios_metal_cb *cb, const uint16_t *flushed, uint32_t total);

static void
ops_release(hakios_metal_cb *cb)
{
	for (unsigned i = 0; i < cb->num_ops; i++) {
		struct op *o = &cb->ops[i];
		buffer_unref(o->a);
		buffer_unref(o->b);
		if (o->kernel)
			kernel_unref(o->kernel);
		for (unsigned j = 0; j < o->count; j++)
			buffer_unref(o->bufs[j]);
		free(o->bufs);
		free(o->offsets);
		draw_release(o->draw);
		texture_unref(o->ta);
		texture_unref(o->tb);
	}
	free(cb->ops);
	cb->ops = NULL;
	cb->num_ops = cb->cap_ops = 0;
}

static void
cb_destroy(hakios_metal_cb *cb)
{
	ops_release(cb);
	pthread_mutex_destroy(&cb->lock);
	pthread_cond_destroy(&cb->done);
	free(cb);
}

static void
cb_finish(hakios_metal_cb *cb, enum hakios_metal_status status)
{
	pthread_mutex_lock(&cb->lock);
	cb->status = status;
	cb->done_ns = now_ns();
	pthread_cond_broadcast(&cb->done);
	pthread_mutex_unlock(&cb->lock);
	if (cb->callback)
		cb->callback(cb, cb->context);   /* it may free CB: the last use of the pointer is ours below */
	pthread_mutex_lock(&cb->lock);
	cb->callback_done = true;
	bool destroy = cb->freed_by_owner;
	pthread_cond_broadcast(&cb->done);
	pthread_mutex_unlock(&cb->lock);
	if (destroy)
		cb_destroy(cb);
}

static void *
queue_thread(void *arg)
{
	hakios_metal_queue *q = arg;
	for (;;) {
		pthread_mutex_lock(&q->lock);
		while (!q->head && !q->stop)
			pthread_cond_wait(&q->more, &q->lock);
		if (!q->head) {
			pthread_mutex_unlock(&q->lock);
			return NULL;
		}
		hakios_metal_cb *cb = q->head;
		q->head = cb->next;
		if (!q->head)
			q->tail = NULL;
		pthread_mutex_unlock(&q->lock);

		enum hakios_metal_status status = HAKIOS_METAL_ERROR;
		/* (a command buffer that failed part way still waits for what it did submit before its buffers go) */
		int r = cb->fence ? lapis_gpu_fence_wait(q->device->gpu, cb->fence, 10ull * 1000000000ull) : 0;
		if (cb->fence)
			lapis_gpu_fence_free(q->device->gpu, cb->fence);
		cb->fence = NULL;
		say_slow(cb, now_ns() - cb->commit_ns);
		if (!cb->failed) {
			if (r == 0) {     /* (0: done; also when there was nothing to fence) */
				status = HAKIOS_METAL_COMPLETED;
			} else {
				snprintf(cb->error, sizeof(cb->error), "the GPU did not finish in 10 s");
			}
		}
		ops_release(cb);
		cb_finish(cb, status);
	}
}

EXPORT hakios_metal_queue *
hakios_metal_queue_new(hakios_metal_device *device)
{
	if (!device) {
		fail("no device");
		return NULL;
	}
	hakios_metal_queue *q = calloc(1, sizeof(*q));
	q->device = device;
	pthread_mutex_init(&q->lock, NULL);
	pthread_cond_init(&q->more, NULL);
	if (pthread_create(&q->thread, NULL, queue_thread, q) != 0) {
		free(q);
		fail("no thread for the queue");
		return NULL;
	}
	return q;
}

EXPORT void
hakios_metal_queue_free(hakios_metal_queue *queue)
{
	if (!queue)
		return;
	pthread_mutex_lock(&queue->lock);
	queue->stop = true;
	pthread_cond_broadcast(&queue->more);
	pthread_mutex_unlock(&queue->lock);
	pthread_join(queue->thread, NULL);
	pthread_mutex_destroy(&queue->lock);
	pthread_cond_destroy(&queue->more);
	free(queue);
}

EXPORT void
hakios_metal_queue_set_deferred(hakios_metal_queue *queue, int on)
{
	(void)queue;
	(void)on;   /* recording is immediate here; deferral changes nothing a caller sees */
}

EXPORT hakios_metal_cb *
hakios_metal_cb_new(hakios_metal_queue *queue)
{
	if (!queue) {
		fail("no queue");
		return NULL;
	}
	hakios_metal_cb *cb = calloc(1, sizeof(*cb));
	cb->queue = queue;
	cb->status = HAKIOS_METAL_NOT_ENQUEUED;
	pthread_mutex_init(&cb->lock, NULL);
	pthread_cond_init(&cb->done, NULL);
	return cb;
}

EXPORT void
hakios_metal_cb_free(hakios_metal_cb *cb)
{
	if (!cb)
		return;
	pthread_mutex_lock(&cb->lock);
	if (cb->status == HAKIOS_METAL_NOT_ENQUEUED) {
		pthread_mutex_unlock(&cb->lock);
		cb_destroy(cb);
		return;
	}
	if (cb->callback_done) {
		pthread_mutex_unlock(&cb->lock);
		cb_destroy(cb);
		return;
	}
	if (cb->status >= HAKIOS_METAL_COMPLETED) {
		/* inside its own callback, or between its completion and the callback's end: the queue thread frees it */
		cb->freed_by_owner = true;
		pthread_mutex_unlock(&cb->lock);
		return;
	}
	while (!cb->callback_done)
		pthread_cond_wait(&cb->done, &cb->lock);
	pthread_mutex_unlock(&cb->lock);
	cb_destroy(cb);
}

/* a refusal of a piece of work: CB ends in error, or (skip_refused) the piece is left out */
static int
refuse(hakios_metal_cb *cb, const char *fmt, ...)
{
	char why[400];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(why, sizeof(why), fmt, ap);
	va_end(ap);
	snprintf(last_error, sizeof(last_error), "%s", why);
	say_refusal(why);
	if (cb->skip_refused) {
		cb->skipped++;
		snprintf(cb->skipped_why, sizeof(cb->skipped_why), "%s", why);
	} else if (!cb->failed) {
		cb->failed = true;
		snprintf(cb->error, sizeof(cb->error), "%s", why);
	}
	return -1;
}

static struct op *
op_add(hakios_metal_cb *cb, enum op_kind kind)
{
	if (cb->num_ops == cb->cap_ops) {
		cb->cap_ops = cb->cap_ops ? cb->cap_ops * 2 : 8;
		cb->ops = realloc(cb->ops, cb->cap_ops * sizeof(*cb->ops));
	}
	struct op *o = &cb->ops[cb->num_ops++];
	memset(o, 0, sizeof(*o));
	o->kind = kind;
	return o;
}

static bool
recording(hakios_metal_cb *cb)
{
	if (cb->status != HAKIOS_METAL_NOT_ENQUEUED) {
		fail("the command buffer was committed: nothing more can be recorded");
		return false;
	}
	return true;
}

EXPORT int
hakios_metal_cb_copy(hakios_metal_cb *cb, hakios_metal_buffer *from, uint64_t from_offset, hakios_metal_buffer *to,
    uint64_t to_offset, uint64_t length)
{
	if (!cb || !recording(cb))
		return -1;
	if (!from || !to)
		return refuse(cb, "a copy without a buffer");
	if (from_offset > from->length || length > from->length - from_offset || to_offset > to->length ||
	    length > to->length - to_offset)
		return refuse(cb, "a copy of %llu bytes from %llu of %llu into %llu of %llu: past a buffer's end",
		    (unsigned long long)length, (unsigned long long)from_offset, (unsigned long long)from->length,
		    (unsigned long long)to_offset, (unsigned long long)to->length);
	if (length == 0)
		return 0;
	struct op *o = op_add(cb, OP_COPY);
	o->a = buffer_ref(from);
	o->b = buffer_ref(to);
	o->a_off = from_offset;
	o->b_off = to_offset;
	o->length = length;
	return 0;
}

EXPORT int
hakios_metal_cb_fill(hakios_metal_cb *cb, hakios_metal_buffer *buffer, uint64_t offset, uint64_t length, uint8_t value)
{
	if (!cb || !recording(cb))
		return -1;
	if (!buffer)
		return refuse(cb, "a fill without a buffer");
	if (offset > buffer->length || length > buffer->length - offset)
		return refuse(cb, "a fill of %llu bytes at %llu of %llu: past the buffer's end", (unsigned long long)length,
		    (unsigned long long)offset, (unsigned long long)buffer->length);
	if (length == 0)
		return 0;
	struct op *o = op_add(cb, OP_FILL);
	o->a = buffer_ref(buffer);
	o->a_off = offset;
	o->length = length;
	o->value = value;
	return 0;
}

EXPORT int
hakios_metal_cb_dispatch2(hakios_metal_cb *cb, hakios_metal_kernel *kernel, const unsigned groups[3], const unsigned threads[3],
    hakios_metal_buffer *const *buffers, const uint64_t *offsets, unsigned count, hakios_metal_texture *const *textures,
    unsigned texture_count, hakios_metal_sampler *const *samplers, unsigned sampler_count)
{
	(void)textures;
	(void)samplers;
	if (!cb || !recording(cb))
		return -1;
	if (!kernel)
		return refuse(cb, "a dispatch without a kernel");
	for (unsigned i = 0; i < kernel->num_res; i++) {
		unsigned kind = (unsigned)kernel->kinds[i], index = kernel->indexes[i];
		if (kind == HAKIOS_METAL_RESOURCE_CONSTANT_BUFFER || kind == HAKIOS_METAL_RESOURCE_DEVICE_BUFFER) {
			if (index >= count || !buffers[index])
				return refuse(cb, "%s reads [[buffer(%u)]] and nothing is bound there", kernel->name, index);
			uint64_t off = offsets ? offsets[index] : 0;
			if (off >= buffers[index]->length)
				return refuse(cb, "%s's [[buffer(%u)]] at offset %llu of a %llu-byte buffer", kernel->name, index,
				    (unsigned long long)off, (unsigned long long)buffers[index]->length);
		} else if (kind == HAKIOS_METAL_RESOURCE_THREADGROUP_BUFFER) {
			return refuse(cb, "%s takes threadgroup memory at dispatch, not served on the Mali yet", kernel->name);
		} else {
			return refuse(cb, "%s binds a texture or sampler (resource %u), not served in a dispatch on the Mali yet",
			    kernel->name, index);
		}
	}
	(void)texture_count;
	(void)sampler_count;
	for (unsigned k = 0; k < 3; k++) {
		if (!groups[k] || !threads[k])
			return 0;   /* an empty grid: nothing to run */
	}
	if ((uint64_t)threads[0] * threads[1] * threads[2] > hakios_metal_kernel_max_threads(kernel))
		return refuse(cb, "%s: %u x %u x %u threads a group, more than %u", kernel->name, threads[0], threads[1],
		    threads[2], hakios_metal_kernel_max_threads(kernel));
	struct op *o = op_add(cb, OP_DISPATCH);
	o->kernel = kernel_ref(kernel);
	memcpy(o->groups, groups, sizeof(o->groups));
	memcpy(o->threads, threads, sizeof(o->threads));
	o->count = count;
	o->bufs = count ? calloc(count, sizeof(*o->bufs)) : NULL;
	o->offsets = count ? calloc(count, sizeof(*o->offsets)) : NULL;
	for (unsigned i = 0; i < count; i++) {
		o->bufs[i] = buffers[i] ? buffer_ref(buffers[i]) : NULL;
		o->offsets[i] = offsets ? offsets[i] : 0;
	}
	return 0;
}

EXPORT int
hakios_metal_cb_dispatch(hakios_metal_cb *cb, hakios_metal_kernel *kernel, const unsigned groups[3], const unsigned threads[3],
    hakios_metal_buffer *const *buffers, const uint64_t *offsets, unsigned count)
{
	return hakios_metal_cb_dispatch2(cb, kernel, groups, threads, buffers, offsets, count, NULL, 0, NULL, 0);
}

EXPORT void
hakios_metal_cb_fail(hakios_metal_cb *cb, const char *why)
{
	if (cb && !cb->failed) {
		cb->failed = true;
		snprintf(cb->error, sizeof(cb->error), "%s", why ? why : "failed by the caller");
	}
}

EXPORT int
hakios_metal_cb_refuse(hakios_metal_cb *cb, const char *why)
{
	return cb ? refuse(cb, "%s", why ? why : "refused by the caller") : -1;
}

EXPORT void
hakios_metal_cb_skip_refused(hakios_metal_cb *cb, int on)
{
	if (cb)
		cb->skip_refused = on != 0;
}

EXPORT unsigned
hakios_metal_cb_skipped(hakios_metal_cb *cb, const char **last)
{
	if (last)
		*last = cb ? cb->skipped_why : "";
	return cb ? cb->skipped : 0;
}

EXPORT void
hakios_metal_cb_commit(hakios_metal_cb *cb, void (*callback)(hakios_metal_cb *cb, void *context), void *context)
{
	if (!cb)
		return;
	if (cb->status != HAKIOS_METAL_NOT_ENQUEUED) {
		fail("committed twice");
		return;
	}
	hakios_metal_queue *q = cb->queue;
	struct lapis_gpu *gpu = q->device->gpu;
	cb->callback = callback;
	cb->context = context;
	cb->commit_ns = now_ns();
	pthread_mutex_lock(&cb->lock);
	cb->status = HAKIOS_METAL_COMMITTED;
	pthread_mutex_unlock(&cb->lock);

	/* the work, in order, on the process's one context; then its fence. The queue's lock is held across, so the
	 * queue's command buffers enter its list in the order their work went to the GPU. */
	pthread_mutex_lock(&q->lock);
	if (!cb->failed) {
		pthread_mutex_lock(&submit_lock);
		/* the GPU submissions each piece set off before the command buffer's own flush (G4, g4zp: one command buffer
		 * became 120-160 submissions, each a whole pass of the 8-byte screen loaded and stored) */
		uint16_t *flushed = cb->num_ops ? calloc(cb->num_ops, sizeof(*flushed)) : NULL;
		uint32_t subs0 = lapis_gpu_submits();
		struct draw *last_pass = NULL;
		for (unsigned i = 0; i < cb->num_ops && !cb->failed; i++) {
			struct op *o = &cb->ops[i];
			uint32_t before = lapis_gpu_submits();
			switch (o->kind) {
			case OP_COPY:
				lapis_gpu_copy(gpu, o->b->buf, o->b_off, o->a->buf, o->a_off, o->length);
				break;
			case OP_FILL:
				lapis_gpu_fill(gpu, o->a->buf, o->a_off, o->length, o->value);
				break;
			case OP_DISPATCH: {
				struct lapis_gpu_buf *bufs[32] = { 0 };
				uint64_t offs[32] = { 0 };
				unsigned n = o->count < 32 ? o->count : 32;
				for (unsigned j = 0; j < n; j++) {
					bufs[j] = o->bufs[j] ? o->bufs[j]->buf : NULL;
					offs[j] = o->offsets[j];
				}
				uint32_t grid[3] = { o->groups[0], o->groups[1], o->groups[2] };
				uint32_t block[3] = { o->threads[0], o->threads[1], o->threads[2] };
				if (lapis_gpu_dispatch(gpu, o->kernel->c, bufs, offs, n, grid, block) != 0) {
					cb->failed = true;
					snprintf(cb->error, sizeof(cb->error), "%s: a buffer it uses is missing", o->kernel->name);
				}
				break;
			}
			case OP_DRAW:
			case OP_CLEAR:
				last_pass = pass_first_draw(last_pass, o->draw);
				if (run_draw(gpu, o->kind, o->draw, cb->error, sizeof(cb->error)) != 0)
					cb->failed = true;
				break;
			case OP_BLIT:
				if (lapis_gpu_tex_copy(gpu, tex_of(o->tb), o->rect[5], o->rect[6], o->rect[7], tex_of(o->ta), o->rect[0], o->rect[1],
				    o->rect[2], o->rect[3], o->rect[4]) != 0) {
					cb->failed = true;
					snprintf(cb->error, sizeof(cb->error), "panfrost refused the blit");
				}
				break;
			case OP_MIPMAPS:
				lapis_gpu_gen_mipmaps(gpu, tex_of(o->ta));
				break;
			}
			if (flushed) {
				uint32_t d = lapis_gpu_submits() - before;
				flushed[i] = (uint16_t)(d > 65535 ? 65535 : d);
			}
		}
		say_flushes(cb, flushed, lapis_gpu_submits() - subs0);
		free(flushed);
		cb->fence = lapis_gpu_flush(gpu);
		pthread_mutex_unlock(&submit_lock);
	}
	pthread_mutex_lock(&cb->lock);
	cb->status = HAKIOS_METAL_SCHEDULED;
	pthread_mutex_unlock(&cb->lock);
	{	/* what the GPU is given, every 300 command buffers (G4: what the window server's frames hold) */
		static unsigned long long commits, kinds[7], failed, skipped;
		static pthread_mutex_t say_lock = PTHREAD_MUTEX_INITIALIZER;
		pthread_mutex_lock(&say_lock);
		commits++;
		failed += cb->failed;
		skipped += cb->skipped;
		for (unsigned i = 0; i < cb->num_ops; i++)
			kinds[cb->ops[i].kind]++;
		if (commits % 300 == 0) {
			char line[300];
			int n = snprintf(line, sizeof(line), "lapis-metal[%s %d]: %llu command buffers: %llu copies, %llu fills, %llu "
			    "dispatches, %llu draws, %llu clears, %llu blits, %llu mipmaps; %llu ended in error (%s), %llu pieces left out\n",
			    getprogname(), getpid(), commits, kinds[OP_COPY], kinds[OP_FILL], kinds[OP_DISPATCH], kinds[OP_DRAW],
			    kinds[OP_CLEAR], kinds[OP_BLIT], kinds[OP_MIPMAPS], failed, cb->failed ? cb->error : "", skipped);
			if (n > 0)
				(void)!write(2, line, (size_t)(n < (int)sizeof(line) ? n : (int)sizeof(line) - 1));
		}
		pthread_mutex_unlock(&say_lock);
	}
	cb->next = NULL;
	if (q->tail)
		q->tail->next = cb;
	else
		q->head = cb;
	q->tail = cb;
	pthread_cond_signal(&q->more);
	pthread_mutex_unlock(&q->lock);
}

EXPORT void
hakios_metal_cb_wait(hakios_metal_cb *cb)
{
	if (!cb)
		return;
	pthread_mutex_lock(&cb->lock);
	if (cb->status == HAKIOS_METAL_NOT_ENQUEUED) {
		pthread_mutex_unlock(&cb->lock);
		return;     /* Metal: waiting on an uncommitted command buffer is the caller's error; do not hang */
	}
	while (cb->status < HAKIOS_METAL_COMPLETED)
		pthread_cond_wait(&cb->done, &cb->lock);
	pthread_mutex_unlock(&cb->lock);
}

EXPORT enum hakios_metal_status
hakios_metal_cb_status(hakios_metal_cb *cb)
{
	if (!cb)
		return HAKIOS_METAL_ERROR;
	pthread_mutex_lock(&cb->lock);
	enum hakios_metal_status s = cb->status;
	pthread_mutex_unlock(&cb->lock);
	return s;
}

EXPORT const char *
hakios_metal_cb_error(hakios_metal_cb *cb)
{
	return cb && cb->status == HAKIOS_METAL_ERROR ? cb->error : "";
}

EXPORT int64_t
hakios_metal_cb_gpu_nanoseconds(hakios_metal_cb *cb)
{
	return cb && cb->status == HAKIOS_METAL_COMPLETED ? cb->done_ns - cb->commit_ns : 0;
}

EXPORT void
hakios_metal_cb_counts(hakios_metal_cb *cb, unsigned *passes, unsigned *draws, unsigned *dispatches, unsigned *copies,
    unsigned *clears)
{
	unsigned d = 0, c = 0, dr = 0, cl = 0;
	for (unsigned i = 0; cb && i < cb->num_ops; i++) {
		switch (cb->ops[i].kind) {
		case OP_DISPATCH: d++; break;
		case OP_DRAW: dr++; break;
		case OP_CLEAR: cl++; break;
		default: c++; break;
		}
	}
	if (passes)
		*passes = dr + cl;
	if (draws)
		*draws = dr;
	if (dispatches)
		*dispatches = d;
	if (copies)
		*copies = c;
	if (clears)
		*clears = cl;
}

EXPORT int
hakios_metal_cb_append(hakios_metal_cb *cb, hakios_metal_cb *other)
{
	if (!cb || !other || !recording(cb) || !recording(other))
		return -1;
	for (unsigned i = 0; i < other->num_ops; i++) {
		struct op *o = op_add(cb, other->ops[i].kind);
		*o = other->ops[i];          /* the references move with the work */
	}
	other->num_ops = 0;
	if (other->failed && !cb->failed) {
		cb->failed = true;
		snprintf(cb->error, sizeof(cb->error), "%s", other->error);
	}
	return cb->failed ? -1 : 0;
}

/* --- textures (G3 step 2): liblapis_gallium's, linear, 1D or 2D, in Metal's own pixel formats --- */
struct lapis_gpu_tex;
extern struct lapis_gpu_tex *lapis_gpu_tex_new3(struct lapis_gpu *gpu, unsigned width, unsigned height, unsigned format,
    unsigned levels, unsigned mtl_type);
extern void lapis_gpu_tex_free(struct lapis_gpu *gpu, struct lapis_gpu_tex *tex);
extern int lapis_gpu_tex_read(struct lapis_gpu *gpu, struct lapis_gpu_tex *tex, unsigned x, unsigned y, unsigned w, unsigned h,
    void *dst, size_t dst_stride);
extern int lapis_gpu_tex_write(struct lapis_gpu *gpu, struct lapis_gpu_tex *tex, unsigned x, unsigned y, unsigned w, unsigned h,
    const void *src, size_t src_stride);
extern void lapis_gpu_gen_mipmaps(struct lapis_gpu *gpu, struct lapis_gpu_tex *tex);
extern int lapis_gpu_tex_copy(struct lapis_gpu *gpu, struct lapis_gpu_tex *dst, unsigned dst_level, unsigned dx, unsigned dy,
    struct lapis_gpu_tex *src, unsigned src_level, unsigned sx, unsigned sy, unsigned w, unsigned h);

struct hakios_metal_texture {
	int refs;
	hakios_metal_device *device;
	struct lapis_gpu_tex *t;
	unsigned type, format, width, height, levels, usage, bpp;
	uint64_t bytes;
	unsigned surface;            /* the IOSurface whose pixels these are (0: memory of its own) */
	unsigned pitch;              /* a surface's row bytes */
	unsigned depth;              /* a 3D texture's slices, an array's layers (6 for a cube), else 1 */
	/* a texture whose pixels are someone else's memory the GPU cannot take as they are -- a buffer's bytes
	 * (newTextureWithDescriptor:offset:bytesPerRow:), or an IOSurface panfrost will not import (rows not 64-aligned) --
	 * is a texture of its own, filled from that memory when it is bound to a draw (G4: nil for these crashed the
	 * window server) */
	hakios_metal_buffer *backing;
	uint64_t backing_offset, backing_row;
	IOSurfaceRef backing_surface;
	uint32_t backing_seed;
	uint8_t *backing_copy;       /* the buffer's bytes as last uploaded: uploaded again only when they differ */
	size_t backing_size;
};

/* bytes a pixel of MTLPixelFormat F as liblapis_gallium stores it (its mtl_format table), 0 when it does not take F */
static unsigned
format_bpp(unsigned f)
{
	switch (f) {
	case 1: case 10: case 12: case 13: case 14:
		return 1;
	case 20: case 22: case 23: case 24: case 25: case 30: case 32: case 33: case 34: case 40: case 43:
		return 2;
	case 53: case 54: case 55: case 60: case 62: case 63: case 64: case 65: case 70: case 71: case 72: case 73: case 74:
	case 80: case 81: case 90: case 91: case 92: case 93: case 94:
		return 4;
	case 103: case 104: case 105: case 110: case 112: case 113: case 114: case 115:
	case 550: case 552: case 553: case 554: case 555:
		return 8;
	case 123: case 124: case 125:
		return 16;
	case 186: case 204:          /* ASTC 4x4 (sRGB, LDR): bytes of a 4x4 block */
		return 16;
	default:
		return 0;
	}
}

static struct lapis_gpu_tex *
tex_of(hakios_metal_texture *t)
{
	return t->t;
}

/* a format's block: 4 x 4 for ASTC 4x4, else one pixel */
static unsigned
format_block_side(unsigned f)
{
	return f == 186 || f == 204 ? 4 : 1;
}

static hakios_metal_texture *
texture_ref(hakios_metal_texture *t)
{
	if (t)
		__atomic_add_fetch(&t->refs, 1, __ATOMIC_RELAXED);
	return t;
}

static void
texture_unref(hakios_metal_texture *t)
{
	if (t && __atomic_sub_fetch(&t->refs, 1, __ATOMIC_ACQ_REL) == 0) {
		lapis_gpu_tex_free(t->device->gpu, t->t);
		if (t->backing)
			buffer_unref(t->backing);
		if (t->backing_surface)
			CFRelease(t->backing_surface);
		free(t->backing_copy);
		__atomic_sub_fetch(&t->device->allocated, t->bytes, __ATOMIC_RELAXED);
		free(t);
	}
}

static uint64_t
plan(unsigned bpp, unsigned w, unsigned h, unsigned levels)
{
	uint64_t total = 0;
	for (unsigned l = 0; l < levels; l++) {
		unsigned lw = w >> l ? w >> l : 1, lh = h >> l ? h >> l : 1;
		total += (uint64_t)lw * lh * bpp;
	}
	return total;
}

EXPORT hakios_metal_texture *
hakios_metal_texture_new_levels(hakios_metal_device *device, unsigned type, unsigned pixel_format, unsigned width,
    unsigned height, unsigned levels, unsigned usage)
{
	if (!device) {
		fail("no device");
		return NULL;
	}
	if (type != 0 && type != 2) {
		fail("texture type %u: 1D (0) and 2D (2) are served on the Mali so far", type);
		return NULL;
	}
	unsigned bpp = format_bpp(pixel_format);
	if (!bpp) {
		fail("pixel format %u is not served on the Mali", pixel_format);
		return NULL;
	}
	if (!width || !height || width > 16384 || height > 16384) {
		fail("a %u x %u texture: 1 to 16384 a side", width, height);
		return NULL;
	}
	unsigned max_levels = 1;
	for (unsigned s = width > height ? width : height; s > 1; s >>= 1)
		max_levels++;
	if (!levels || levels > max_levels) {
		fail("%u levels for a %u x %u texture: 1 to %u", levels, width, height, max_levels);
		return NULL;
	}
	struct lapis_gpu_tex *lt = lapis_gpu_tex_new3(device->gpu, width, height, pixel_format, levels, type);
	if (!lt) {
		fail("panfrost made no %u x %u texture of format %u", width, height, pixel_format);
		return NULL;
	}
	hakios_metal_texture *t = calloc(1, sizeof(*t));
	t->refs = 1;
	t->device = device;
	t->t = lt;
	t->type = type;
	t->format = pixel_format;
	t->width = width;
	t->height = type == 0 ? 1 : height;
	t->levels = levels;
	t->usage = usage;
	t->bpp = bpp;
	t->bytes = plan(bpp, width, t->height, levels);
	__atomic_add_fetch(&device->allocated, t->bytes, __ATOMIC_RELAXED);
	return t;
}

EXPORT hakios_metal_texture *
hakios_metal_texture_new(hakios_metal_device *device, unsigned type, unsigned pixel_format, unsigned width, unsigned height,
    unsigned usage)
{
	return hakios_metal_texture_new_levels(device, type, pixel_format, width, height, 1, usage);
}

EXPORT void hakios_metal_texture_free(hakios_metal_texture *t) { texture_unref(t); }

extern struct lapis_gpu_tex *lapis_gpu_tex_new4(struct lapis_gpu *gpu, unsigned width, unsigned height, unsigned depth,
    unsigned format, unsigned levels, unsigned mtl_type);
extern int lapis_gpu_tex_write3(struct lapis_gpu *gpu, struct lapis_gpu_tex *tex, unsigned level, unsigned x, unsigned y,
    unsigned z, unsigned w, unsigned h, unsigned d, const void *src, size_t stride, size_t image_stride);

/* a 2D array (3), cube (5) or 3D (7) texture of DEPTH layers / slices (a cube's are its six faces) and LEVELS levels */
static hakios_metal_texture *
texture_layered(hakios_metal_device *device, unsigned type, unsigned pixel_format, unsigned width, unsigned height,
    unsigned depth, unsigned levels, unsigned usage)
{
	if (!device) {
		fail("no device");
		return NULL;
	}
	if (type != 3 && type != 5 && type != 7) {
		fail("texture type %u with layers: 2D array (3), cube (5) and 3D (7) are served on the Mali so far", type);
		return NULL;
	}
	unsigned bpp = format_bpp(pixel_format);
	if (!bpp || format_block_side(pixel_format) != 1) {
		fail("pixel format %u in a layered texture is not served on the Mali", pixel_format);
		return NULL;
	}
	if (type == 5)
		depth = 6;
	struct lapis_gpu_tex *lt = lapis_gpu_tex_new4(device->gpu, width, height, depth, pixel_format, levels ? levels : 1, type);
	if (!lt) {
		fail("panfrost made no %ux%ux%u texture of type %u, format %u", width, height, depth, type, pixel_format);
		return NULL;
	}
	hakios_metal_texture *t = calloc(1, sizeof(*t));
	t->refs = 1;
	t->device = device;
	t->t = lt;
	t->type = type;
	t->format = pixel_format;
	t->width = width;
	t->height = height;
	t->depth = depth;
	t->levels = levels ? levels : 1;
	t->usage = usage;
	t->bpp = bpp;
	t->bytes = plan(bpp, width, height, t->levels) * depth;
	__atomic_add_fetch(&device->allocated, t->bytes, __ATOMIC_RELAXED);
	return t;
}

EXPORT hakios_metal_texture *
hakios_metal_texture_new_3d(hakios_metal_device *d, unsigned f, unsigned w, unsigned h, unsigned depth, unsigned u)
{
	return texture_layered(d, 7, f, w, h, depth, 1, u);
}

EXPORT hakios_metal_texture *
hakios_metal_texture_new_array(hakios_metal_device *d, unsigned f, unsigned w, unsigned h, unsigned layers, unsigned u)
{
	return texture_layered(d, 3, f, w, h, layers, 1, u);
}

EXPORT hakios_metal_texture *
hakios_metal_texture_new_layers(hakios_metal_device *d, unsigned type, unsigned f, unsigned w, unsigned h, unsigned layers,
    unsigned u)
{
	return texture_layered(d, type, f, w, h, layers, 1, u);
}

EXPORT hakios_metal_texture *
hakios_metal_texture_new_cube(hakios_metal_device *d, unsigned f, unsigned size, unsigned u)
{
	return texture_layered(d, 5, f, size, size, 6, 1, u);
}

EXPORT hakios_metal_texture *
hakios_metal_texture_new_layered(hakios_metal_device *d, unsigned type, unsigned f, unsigned w, unsigned h, unsigned layers,
    unsigned levels, unsigned u)
{
	return texture_layered(d, type, f, w, h, layers, levels, u);
}

/* a texture with backing memory brought up to date with it (at a draw that binds it) */
static unsigned long long refreshes, refresh_skips, refresh_ns;

static void
texture_refresh(hakios_metal_texture *t)
{
	if (!t || (!t->backing && !t->backing_surface))
		return;
	int64_t t0 = now_ns();
	if (t->backing) {
		/* a write into a texture the GPU may still read makes the driver wait for the GPU: only when the bytes moved */
		const uint8_t *src = (const uint8_t *)t->backing->map + t->backing_offset;
		size_t n = (size_t)(t->height - 1) * t->backing_row + (size_t)t->width * t->bpp;
		if (t->backing_copy && t->backing_size == n && memcmp(t->backing_copy, src, n) == 0) {
			__atomic_add_fetch(&refresh_skips, 1, __ATOMIC_RELAXED);
			return;
		}
		(void)lapis_gpu_tex_write(t->device->gpu, t->t, 0, 0, t->width, t->height, src, (size_t)t->backing_row);
		if (t->backing_size != n) {
			free(t->backing_copy);
			t->backing_copy = malloc(n);
			t->backing_size = t->backing_copy ? n : 0;
		}
		if (t->backing_copy)
			memcpy(t->backing_copy, src, n);
	} else if (t->backing_surface) {
		uint32_t seed = IOSurfaceGetSeed(t->backing_surface);
		if (seed == t->backing_seed)
			return;
		if (IOSurfaceLock(t->backing_surface, kIOSurfaceLockReadOnly, NULL) == 0) {
			const void *base = IOSurfaceGetBaseAddress(t->backing_surface);
			if (base)
				(void)lapis_gpu_tex_write(t->device->gpu, t->t, 0, 0, t->width, t->height, base,
				    IOSurfaceGetBytesPerRow(t->backing_surface));
			IOSurfaceUnlock(t->backing_surface, kIOSurfaceLockReadOnly, NULL);
			t->backing_seed = seed;
		}
	}
	unsigned long long n = __atomic_add_fetch(&refreshes, 1, __ATOMIC_RELAXED);
	unsigned long long ns = __atomic_add_fetch(&refresh_ns, (unsigned long long)(now_ns() - t0), __ATOMIC_RELAXED);
	if (n % 200 == 0) {
		char line[200];
		int k = snprintf(line, sizeof(line), "lapis-metal[%s %d]: textures over other memory: %llu uploads, %llu unchanged "
		    "skipped, %.2f ms an upload\n", getprogname(), getpid(), n, refresh_skips, ns / 1e6 / n);
		if (k > 0)
			(void)!write(2, line, (size_t)k);
	}
}

/* -[MTLBuffer newTextureWithDescriptor:offset:bytesPerRow:]: a texture of its own filled from the buffer's bytes */
EXPORT hakios_metal_texture *
hakios_metal_texture_new_buffer(hakios_metal_buffer *buffer, unsigned type, unsigned pixel_format, unsigned width,
    unsigned height, unsigned usage, uint64_t offset, uint64_t bytes_per_row)
{
	if (!buffer) {
		fail("a texture over no buffer");
		return NULL;
	}
	unsigned bpp = format_bpp(pixel_format);
	if (!bpp || format_block_side(pixel_format) != 1 || (type != 2 && type != 0)) {
		fail("a texture over a buffer of type %u, format %u is not served on the Mali", type, pixel_format);
		return NULL;
	}
	if (!width || !height || bytes_per_row < (uint64_t)width * bpp || offset > buffer->length ||
	    (uint64_t)(height - 1) * bytes_per_row + (uint64_t)width * bpp > buffer->length - offset) {
		fail("a %ux%u texture of %u-byte pixels, rows of %llu from %llu, does not fit a %llu-byte buffer", width, height,
		    bpp, (unsigned long long)bytes_per_row, (unsigned long long)offset, (unsigned long long)buffer->length);
		return NULL;
	}
	hakios_metal_texture *t = hakios_metal_texture_new_levels(buffer->device, type, pixel_format, width, height, 1, usage);
	if (!t)
		return NULL;
	t->backing = buffer_ref(buffer);
	t->backing_offset = offset;
	t->backing_row = bytes_per_row;
	texture_refresh(t);
	return t;
}
EXPORT unsigned hakios_metal_texture_origin(hakios_metal_texture *t) { return t && t->surface ? 1 : 0; }
EXPORT unsigned hakios_metal_texture_levels(hakios_metal_texture *t) { return t ? t->levels : 0; }
EXPORT unsigned hakios_metal_texture_samples(hakios_metal_texture *t) { (void)t; return 1; }
EXPORT unsigned hakios_metal_texture_depth(hakios_metal_texture *t) { return t && t->depth ? t->depth : 1; }
EXPORT unsigned hakios_metal_texture_width(hakios_metal_texture *t) { return t ? t->width : 0; }
EXPORT unsigned hakios_metal_texture_height(hakios_metal_texture *t) { return t ? t->height : 0; }
EXPORT unsigned hakios_metal_texture_format(hakios_metal_texture *t) { return t ? t->format : 0; }
EXPORT unsigned hakios_metal_texture_type(hakios_metal_texture *t) { return t ? t->type : 0; }
EXPORT unsigned hakios_metal_texture_usage(hakios_metal_texture *t) { return t ? t->usage : 0; }
EXPORT unsigned hakios_metal_texture_bytes_per_pixel(hakios_metal_texture *t) { return t ? t->bpp : 0; }
EXPORT uint64_t hakios_metal_texture_allocated_bytes(hakios_metal_texture *t) { return t ? t->bytes : 0; }
EXPORT unsigned hakios_metal_texture_iosurface(hakios_metal_texture *t) { return t ? t->surface : 0; }
/* the GPU's rows are panfrost's, not mapped into the process: replace and read copy them */
EXPORT void *hakios_metal_texture_contents(hakios_metal_texture *t) { (void)t; return NULL; }
EXPORT uint64_t hakios_metal_texture_bytes_per_row(hakios_metal_texture *t)
{ return t ? (t->surface ? t->pitch : (uint64_t)t->width * t->bpp) : 0; }
EXPORT uint64_t hakios_metal_texture_gpu_address(hakios_metal_texture *t) { return (uint64_t)(uintptr_t)t; }
EXPORT uint64_t hakios_metal_texture_resource_id(hakios_metal_texture *t) { return (uint64_t)(uintptr_t)t; }

EXPORT int
hakios_metal_format_block(unsigned pixel_format, unsigned *block_w, unsigned *block_h, unsigned *bytes)
{
	unsigned bpp = format_bpp(pixel_format);
	if (!bpp) {
		fail("pixel format %u is not served on the Mali", pixel_format);
		return 0;
	}
	if (block_w)
		*block_w = format_block_side(pixel_format);
	if (block_h)
		*block_h = format_block_side(pixel_format);
	if (bytes)
		*bytes = bpp;
	return 1;
}

EXPORT int
hakios_metal_texture_plan_bytes(unsigned type, unsigned pixel_format, unsigned width, unsigned height, unsigned depth,
    unsigned levels, unsigned samples, unsigned usage, uint64_t *bytes)
{
	(void)usage;
	unsigned bpp = format_bpp(pixel_format);
	if ((type != 0 && type != 2) || !bpp || depth > 1 || samples > 1 || !width || !height) {
		fail("a texture of type %u, format %u, depth %u, %u samples is not served on the Mali", type, pixel_format, depth,
		    samples);
		return -1;
	}
	*bytes = plan(bpp, width, type == 0 ? 1 : height, levels ? levels : 1);
	return 0;
}

static int
region_ok(hakios_metal_texture *t, unsigned level, unsigned x, unsigned y, unsigned w, unsigned h, uint64_t bytes_per_row)
{
	if (!t) {
		fail("no texture");
		return 0;
	}
	if (level != 0) {
		fail("mip level %u from the processor: level 0 is served on the Mali so far", level);
		return 0;
	}
	if (!w || !h || x > t->width || w > t->width - x || y > t->height || h > t->height - y) {
		fail("region %u,%u %ux%u outside the %ux%u texture", x, y, w, h, t->width, t->height);
		return 0;
	}
	unsigned side = format_block_side(t->format);
	if (bytes_per_row < (uint64_t)((w + side - 1) / side) * t->bpp) {
		fail("%llu bytes a row for %u pixels of %u bytes", (unsigned long long)bytes_per_row, w, t->bpp);
		return 0;
	}
	return 1;
}

EXPORT int
hakios_metal_texture_replace_level(hakios_metal_texture *t, unsigned level, unsigned x, unsigned y, unsigned w, unsigned h,
    const void *bytes, uint64_t bytes_per_row)
{
	if (!region_ok(t, level, x, y, w, h, bytes_per_row))
		return -1;
	if (lapis_gpu_tex_write(t->device->gpu, t->t, x, y, w, h, bytes, (size_t)bytes_per_row) != 0) {
		fail("panfrost refused the write");
		return -1;
	}
	return 0;
}

EXPORT int
hakios_metal_texture_read_level(hakios_metal_texture *t, unsigned level, unsigned x, unsigned y, unsigned w, unsigned h,
    void *bytes, uint64_t bytes_per_row)
{
	if (!region_ok(t, level, x, y, w, h, bytes_per_row))
		return -1;
	if (lapis_gpu_tex_read(t->device->gpu, t->t, x, y, w, h, bytes, (size_t)bytes_per_row) != 0) {
		fail("panfrost could not map the texture");
		return -1;
	}
	return 0;
}

EXPORT int
hakios_metal_texture_replace(hakios_metal_texture *t, unsigned x, unsigned y, unsigned w, unsigned h, const void *bytes,
    uint64_t bytes_per_row)
{
	return hakios_metal_texture_replace_level(t, 0, x, y, w, h, bytes, bytes_per_row);
}

EXPORT int
hakios_metal_texture_read(hakios_metal_texture *t, unsigned x, unsigned y, unsigned w, unsigned h, void *bytes,
    uint64_t bytes_per_row)
{
	return hakios_metal_texture_read_level(t, 0, x, y, w, h, bytes, bytes_per_row);
}

EXPORT int
hakios_metal_texture_replace_3d(hakios_metal_texture *t, unsigned level, unsigned x, unsigned y, unsigned z, unsigned w,
    unsigned h, unsigned d, const void *bytes, uint64_t bytes_per_row, uint64_t bytes_per_image)
{
	if (t && t->depth > 1) {
		if (z + d > t->depth || !w || !h || level >= t->levels) {
			fail("slices %u..%u of a texture of %u", z, z + d - 1, t->depth);
			return -1;
		}
		return lapis_gpu_tex_write3(t->device->gpu, t->t, level, x, y, z, w, h, d, bytes, (size_t)bytes_per_row,
		    (size_t)bytes_per_image) == 0 ? 0 : -1;
	}
	if (z != 0 || d != 1) {
		fail("slices %u..%u of a texture of one", z, z + d - 1);
		return -1;
	}
	return hakios_metal_texture_replace_level(t, level, x, y, w, h, bytes, bytes_per_row);
}

EXPORT int
hakios_metal_texture_read_3d(hakios_metal_texture *t, unsigned level, unsigned x, unsigned y, unsigned z, unsigned w,
    unsigned h, unsigned d, void *bytes, uint64_t bytes_per_row, uint64_t bytes_per_image)
{
	(void)bytes_per_image;
	if (z != 0 || d != 1) {
		fail("slices %u..%u: one slice is served on the Mali so far", z, z + d - 1);
		return -1;
	}
	return hakios_metal_texture_read_level(t, level, x, y, w, h, bytes, bytes_per_row);
}

EXPORT int
hakios_metal_buffer_holds_region(hakios_metal_buffer *buffer, uint64_t offset, hakios_metal_texture *texture, unsigned w,
    unsigned h, unsigned d, uint64_t bytes_per_row, uint64_t bytes_per_image)
{
	if (!buffer || !texture || !w || !h) {
		fail("no buffer, no texture or an empty region");
		return -1;
	}
	uint64_t need = (uint64_t)(h - 1) * bytes_per_row + (uint64_t)w * texture->bpp;
	if (d > 1)
		need += (uint64_t)(d - 1) * bytes_per_image;
	if (offset > buffer->length || need > buffer->length - offset) {
		fail("the region needs %llu bytes from %llu of a %llu-byte buffer", (unsigned long long)need,
		    (unsigned long long)offset, (unsigned long long)buffer->length);
		return -1;
	}
	return 0;
}

/* what is not served yet: IOSurface (step 3, the kernel must map a surface for the GPU), compression, multisampling,
 * views, swizzles, textures over buffers, 3D, arrays, cubes */
EXPORT hakios_metal_texture *hakios_metal_texture_new_compressed(hakios_metal_device *d, unsigned f, unsigned w, unsigned h, unsigned u)
{ (void)d; (void)f; (void)w; (void)h; (void)u; NOT_SERVED("a compressed texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_multisample(hakios_metal_device *d, unsigned f, unsigned w, unsigned h,
    unsigned s, unsigned u)
{ (void)d; (void)f; (void)w; (void)h; (void)s; (void)u; NOT_SERVED("a multisample texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_iosurface2(hakios_metal_device *d, unsigned id, unsigned p, unsigned f,
    unsigned w, unsigned h, unsigned u, uint64_t co, unsigned crb)
{ (void)d; (void)id; (void)p; (void)f; (void)w; (void)h; (void)u; (void)co; (void)crb; NOT_SERVED("a two-plane IOSurface texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_swizzled(hakios_metal_texture *t, unsigned r, unsigned g, unsigned b, unsigned a)
{ (void)t; (void)r; (void)g; (void)b; (void)a; NOT_SERVED("a swizzled texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_view(hakios_metal_texture *t, unsigned f, unsigned ty, unsigned bl,
    unsigned l, unsigned bs, unsigned s)
{ (void)t; (void)f; (void)ty; (void)bl; (void)l; (void)bs; (void)s; NOT_SERVED("a texture view"); return NULL; }

/* -newTextureWithDescriptor:iosurface:plane: (step 3): the GPU draws into and samples the surface's own pixels */
extern struct lapis_gpu_tex *lapis_gpu_tex_from_surface(struct lapis_gpu *gpu, uint32_t surface_id, unsigned format,
    unsigned width, unsigned height, uint32_t info[10], char *error, size_t error_size);

EXPORT hakios_metal_texture *
hakios_metal_texture_new_iosurface(hakios_metal_device *device, unsigned surface_id, unsigned plane, unsigned pixel_format,
    unsigned width, unsigned height, unsigned usage)
{
	if (!device) {
		fail("no device");
		return NULL;
	}
	if (plane != 0) {
		fail("plane %u of IOSurface %u: a single-plane surface (plane 0) is what is served", plane, surface_id);
		return NULL;
	}
	unsigned bpp = format_bpp(pixel_format);
	if (!bpp) {
		fail("pixel format %u is not served on the Mali", pixel_format);
		return NULL;
	}
	char why[400] = "";
	uint32_t info[10];
	struct lapis_gpu_tex *lt = lapis_gpu_tex_from_surface(device->gpu, surface_id, pixel_format, width, height, info, why,
	    sizeof(why));
	if (!lt) {
		/* rows the GPU will not take as they are: a texture of its own, filled from the surface when it changes */
		IOSurfaceRef sref = IOSurfaceLookup(surface_id);
		if (sref) {
			unsigned sw = (unsigned)IOSurfaceGetWidth(sref), sh = (unsigned)IOSurfaceGetHeight(sref);
			hakios_metal_texture *c = hakios_metal_texture_new_levels(device, 2, pixel_format, width ? width : sw,
			    height ? height : sh, 1, usage);
			if (c && c->width <= sw && c->height <= sh &&
			    IOSurfaceGetBytesPerRow(sref) >= (size_t)c->width * c->bpp) {
				c->backing_surface = sref;
				c->backing_seed = IOSurfaceGetSeed(sref) - 1;
				c->surface = surface_id;
				texture_refresh(c);
				return c;
			}
			hakios_metal_texture_free(c);
			CFRelease(sref);
		}
		fail("%s", why[0] ? why : "no texture over the surface");
		return NULL;
	}
	hakios_metal_texture *t = calloc(1, sizeof(*t));
	t->refs = 1;
	t->device = device;
	t->t = lt;
	t->type = 2;
	t->format = pixel_format;
	t->width = width ? width : info[6];
	t->height = height ? height : info[7];
	t->levels = 1;
	t->usage = usage;
	t->bpp = bpp;
	t->bytes = 0;        /* (the surface's memory is its owner's) */
	t->surface = surface_id;
	t->pitch = info[5];
	return t;
}

/* --- samplers --- */
struct lapis_gpu_sampler_desc {
	unsigned min_filter, mag_filter, mip_filter, s, t, r, normalized, border, compare, max_aniso;
	float lod_min, lod_max;
};
extern void *lapis_gpu_sampler_new(struct lapis_gpu *gpu, const struct lapis_gpu_sampler_desc *d);
extern void lapis_gpu_sampler_free(struct lapis_gpu *gpu, void *sampler);

struct hakios_metal_sampler {
	int refs;
	hakios_metal_device *device;
	void *cso;
};

static hakios_metal_sampler *
sampler_ref(hakios_metal_sampler *s)
{
	if (s)
		__atomic_add_fetch(&s->refs, 1, __ATOMIC_RELAXED);
	return s;
}

static void
sampler_unref(hakios_metal_sampler *s)
{
	if (s && __atomic_sub_fetch(&s->refs, 1, __ATOMIC_ACQ_REL) == 0) {
		lapis_gpu_sampler_free(s->device->gpu, s->cso);
		free(s);
	}
}

EXPORT hakios_metal_sampler *
hakios_metal_sampler_new(hakios_metal_device *device, const struct hakios_metal_sampler_desc *desc)
{
	if (!device || !desc) {
		fail("no device or no descriptor");
		return NULL;
	}
	if (desc->s_address > 5 || desc->t_address > 5 || desc->r_address > 5 || desc->min_filter > 1 || desc->mag_filter > 1 ||
	    desc->mip_filter > 2 || desc->compare_function > 7 || desc->border_color > 2) {
		fail("a sampler mode past Metal's numbers");
		return NULL;
	}
	struct lapis_gpu_sampler_desc d = {
		.min_filter = desc->min_filter, .mag_filter = desc->mag_filter, .mip_filter = desc->mip_filter,
		.s = desc->s_address, .t = desc->t_address, .r = desc->r_address, .normalized = desc->normalized_coordinates != 0,
		.border = desc->border_color, .compare = desc->compare_function, .max_aniso = desc->max_anisotropy,
		.lod_min = desc->lod_min_clamp, .lod_max = desc->lod_max_clamp,
	};
	void *cso = lapis_gpu_sampler_new(device->gpu, &d);
	if (!cso) {
		fail("panfrost made no sampler");
		return NULL;
	}
	hakios_metal_sampler *s = calloc(1, sizeof(*s));
	s->refs = 1;
	s->device = device;
	s->cso = cso;
	return s;
}

EXPORT void hakios_metal_sampler_free(hakios_metal_sampler *s) { sampler_unref(s); }
EXPORT const uint32_t *hakios_metal_sampler_words(hakios_metal_sampler *s) { (void)s; return NULL; }
EXPORT uint64_t hakios_metal_sampler_resource_id(hakios_metal_sampler *s) { return (uint64_t)(uintptr_t)s; }

/* --- programs: a vertex and a fragment function made into panfrost shaders by liblapis_gallium (render_new2) --- */
struct lapis_gpu_render;
struct lapis_gpu_render_desc {
	unsigned blend_enabled, rgb_op, alpha_op, src_rgb, dst_rgb, src_alpha, dst_alpha, write_mask;
	struct { unsigned format, offset, buffer; } attribs[31];
	struct { unsigned stride, step_function, step_rate; } layouts[31];
	const struct lapis_gpu_constant *vs_consts, *fs_consts;
	unsigned num_vs_consts, num_fs_consts;
	struct { unsigned blend_enabled, rgb_op, alpha_op, src_rgb, dst_rgb, src_alpha, dst_alpha, write_mask; } rt[8];
	unsigned num_rt;
	unsigned rt_format[8];
};
extern unsigned lapis_gpu_render_color_writes(struct lapis_gpu_render *r);
extern int lapis_gpu_render_describe(struct lapis_gpu_render *r, char *out, size_t size);

extern struct lapis_gpu_render *lapis_gpu_render_new2(struct lapis_gpu *gpu, const void *vs, size_t vs_size,
    const char *vs_entry, const void *fs, size_t fs_size, const char *fs_entry, const struct lapis_gpu_render_desc *desc,
    char *error, size_t error_size);
extern void lapis_gpu_render_free(struct lapis_gpu *gpu, struct lapis_gpu_render *r);
extern struct lapis_gpu_render *lapis_gpu_render_new3(struct lapis_gpu *gpu, const void *vs, size_t vs_size,
    const void *fs, size_t fs_size, const struct lapis_gpu_render_desc *desc, unsigned binding, const void *bytes,
    const uint8_t *mask, size_t len, char *error, size_t error_size);
extern int lapis_gpu_fs_probe(const void *fs, size_t fs_size, const struct lapis_gpu_constant *consts,
    unsigned num_consts, unsigned *instrs, unsigned *color_writes, int *binding, unsigned *len, uint8_t mask[256]);

/* an uber shader: a fragment function of at least this many NIR instructions (after the cheap clean-ups) that reads a
 * small constant buffer. CoreAnimation's are 31 314 instructions after panfrost's optimisations and each pipeline took
 * the Bifrost compiler 15 to 130 s, the GPU lock held all along (g4s-g4x: the lock screen frozen, swipes unanswered). */
#define LAPIS_UBER_INSTRS 2048
#define LAPIS_MAX_SPECS 64

#define MAX_RENDERS 16

struct hakios_metal_program {
	int refs;
	hakios_metal_device *device;
	void *vs, *fs;
	size_t vs_size, fs_size;
	struct lapis_gpu_constant *vs_consts, *fs_consts;
	struct lapis_gpu_render_desc desc;
	pthread_mutex_t lock;
	struct lapis_gpu_render *render;       /* for desc as it is now; NULL when desc changed since */
	struct lapis_gpu_render *old[MAX_RENDERS];   /* earlier ones, which recorded draws may still name */
	unsigned num_old;
	char name[8];
	/* an uber shader (G4): never compiled whole; one program for each content of the bytes of [[buffer(spec_binding)]]
	 * (spec_len of them) its branches depend on (spec_mask), compiled at the first draw that has it */
	int spec_binding;
	unsigned spec_len, fs_instrs, fs_color_writes;
	uint8_t spec_mask[256];
	struct { uint8_t key[256]; struct lapis_gpu_render *render; } *specs;   /* render NULL: being compiled */
	unsigned num_specs;
	unsigned gen;                        /* bumped when the state changes: a compile started before is retired */
	struct lapis_gpu_render **retired;   /* specialisations of a state since changed, which recorded draws may name */
	unsigned num_retired;
};

static hakios_metal_program *
program_ref(hakios_metal_program *p)
{
	__atomic_add_fetch(&p->refs, 1, __ATOMIC_RELAXED);
	return p;
}

static void
program_unref(hakios_metal_program *p)
{
	if (p && __atomic_sub_fetch(&p->refs, 1, __ATOMIC_ACQ_REL) == 0) {
		struct lapis_gpu *gpu = p->device->gpu;
		lapis_gpu_render_free(gpu, p->render);
		for (unsigned i = 0; i < p->num_old; i++)
			lapis_gpu_render_free(gpu, p->old[i]);
		for (unsigned i = 0; i < p->num_specs; i++)
			lapis_gpu_render_free(gpu, p->specs[i].render);
		for (unsigned i = 0; i < p->num_retired; i++)
			lapis_gpu_render_free(gpu, p->retired[i]);
		free(p->specs);
		free(p->retired);
		free(p->vs);
		free(p->fs);
		free(p->vs_consts);
		free(p->fs_consts);
		pthread_mutex_destroy(&p->lock);
		free(p);
	}
}

/* the panfrost shaders for the program's state as it is now; NULL with the reason */
static struct lapis_gpu_render *
program_render(hakios_metal_program *p)
{
	pthread_mutex_lock(&p->lock);
	if (!p->render) {
		char why[400] = "";
		int64_t t0 = now_ns();
		p->render = lapis_gpu_render_new2(p->device->gpu, p->vs, p->vs_size, NULL, p->fs, p->fs_size, NULL, &p->desc, why,
		    sizeof(why));
		if (!p->render)
			fail("%s", why[0] ? why : "the program did not compile");
		/* (what a pipeline's compiling costs the frame it is first drawn in: the slow ones, and every 50th) */
		static unsigned long long made, total_ns;
		int64_t ns = now_ns() - t0;
		unsigned long long n = __atomic_add_fetch(&made, 1, __ATOMIC_RELAXED);
		unsigned long long all = __atomic_add_fetch(&total_ns, (unsigned long long)ns, __ATOMIC_RELAXED);
		if (ns > 30000000 || n % 50 == 0) {
			char line[200];
			int k = snprintf(line, sizeof(line), "lapis-metal[%s %d]: program %llu compiled in %.1f ms (%.1f ms on average)\n",
			    getprogname(), getpid(), n, ns / 1e6, all / 1e6 / n);
			if (k > 0)
				(void)!write(2, line, (size_t)k);
		}
	}
	struct lapis_gpu_render *r = p->render;
	pthread_mutex_unlock(&p->lock);
	return r;
}

/* the state changed: the next draw compiles again (the old shaders stay for draws already recorded) */
static void
program_dirty(hakios_metal_program *p)
{
	pthread_mutex_lock(&p->lock);
	if (p->render) {
		if (p->num_old == MAX_RENDERS) {
			/* (a program re-described this often keeps only the latest; the oldest go with the program) */
			lapis_gpu_render_free(p->device->gpu, p->old[0]);
			memmove(p->old, p->old + 1, (MAX_RENDERS - 1) * sizeof(p->old[0]));
			p->num_old--;
		}
		p->old[p->num_old++] = p->render;
		p->render = NULL;
	}
	p->gen++;
	if (p->num_specs) {
		struct lapis_gpu_render **r = realloc(p->retired, (p->num_retired + p->num_specs) * sizeof(*r));
		if (r) {
			p->retired = r;
			for (unsigned i = 0; i < p->num_specs; i++)
				if (p->specs[i].render)
					p->retired[p->num_retired++] = p->specs[i].render;
			p->num_specs = 0;
		}
	}
	pthread_mutex_unlock(&p->lock);
}

/*
 * The specialisations are compiled off the render thread (G4, g4zh: the unlock's first frames waited 0.1-1.3 s for
 * them, the window server's display thread with them, and SpringBoard's transitions stalled): two workers, one queue.
 * A draw whose specialisation is not made yet is left out of its frame; CoreAnimation draws the next frame with it.
 */
struct spec_job {
	struct spec_job *next;
	hakios_metal_program *p;
	unsigned gen;
	uint8_t key[256];
};
static pthread_mutex_t spec_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t spec_more = PTHREAD_COND_INITIALIZER;
static struct spec_job *spec_head, *spec_tail;
static unsigned long long specs_skipped;

static void
spec_say(hakios_metal_program *p, unsigned n, struct lapis_gpu_render *r, const char *why, int64_t ns)
{
	static unsigned long long made, total_ns;
	unsigned long long m = __atomic_add_fetch(&made, 1, __ATOMIC_RELAXED);
	unsigned long long all = __atomic_add_fetch(&total_ns, (unsigned long long)ns, __ATOMIC_RELAXED);
	if (!r || ns > 100000000 || m <= 20 || m % 50 == 0) {
		char line[600];
		int k = snprintf(line, sizeof(line), "lapis-metal[%s %d]: uber program %p specialisation %u%s%s in %.1f ms "
		    "(%llu made, %.1f ms on average; %llu draws left out meanwhile)\n", getprogname(), getpid(), (void *)p, n,
		    r ? "" : " refused: ", r ? "" : why, ns / 1e6, m, all / 1e6 / m,
		    __atomic_load_n(&specs_skipped, __ATOMIC_RELAXED));
		if (k > 0)
			(void)!write(2, line, (size_t)(k < (int)sizeof(line) ? k : (int)sizeof(line) - 1));
	}
}

static void *
spec_worker(void *arg)
{
	(void)arg;
	for (;;) {
		pthread_mutex_lock(&spec_lock);
		while (!spec_head)
			pthread_cond_wait(&spec_more, &spec_lock);
		struct spec_job *j = spec_head;
		spec_head = j->next;
		if (!spec_head)
			spec_tail = NULL;
		pthread_mutex_unlock(&spec_lock);

		hakios_metal_program *p = j->p;
		struct lapis_gpu_render_desc desc;
		pthread_mutex_lock(&p->lock);
		desc = p->desc;
		bool current = p->gen == j->gen;
		pthread_mutex_unlock(&p->lock);
		struct lapis_gpu_render *r = NULL;
		char why[400] = "";
		int64_t t0 = now_ns();
		if (current)
			r = lapis_gpu_render_new3(p->device->gpu, p->vs, p->vs_size, p->fs, p->fs_size, &desc,
			    (unsigned)p->spec_binding, j->key, p->spec_mask, p->spec_len, why, sizeof(why));
		int64_t ns = now_ns() - t0;
		unsigned n = 0;
		pthread_mutex_lock(&p->lock);
		bool placed = false;
		if (p->gen == j->gen) {
			for (unsigned i = 0; i < p->num_specs; i++)
				if (!p->specs[i].render && memcmp(p->specs[i].key, j->key, p->spec_len) == 0) {
					if (r) {
						p->specs[i].render = r;
						placed = true;
					} else {    /* (refused: the entry goes, and a later draw asks again) */
						p->specs[i] = p->specs[--p->num_specs];
					}
					break;
				}
		}
		if (r && !placed) {
			struct lapis_gpu_render **rr = realloc(p->retired, (p->num_retired + 1) * sizeof(*rr));
			if (rr) {
				p->retired = rr;
				p->retired[p->num_retired++] = r;
			}
		}
		n = p->num_specs;
		pthread_mutex_unlock(&p->lock);
		if (current)
			spec_say(p, n, r, why, ns);
		program_unref(p);
		free(j);
	}
	return NULL;
}

static void
spec_start(hakios_metal_program *p, const uint8_t key[256])
{
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	static void (*start)(void);
	(void)start;
	struct spec_job *j = calloc(1, sizeof(*j));
	j->p = program_ref(p);
	j->gen = p->gen;
	memcpy(j->key, key, sizeof(j->key));
	pthread_mutex_lock(&spec_lock);
	static bool started;
	if (!started) {
		started = true;
		for (int i = 0; i < 2; i++) {
			pthread_t t;
			pthread_attr_t a;
			pthread_attr_init(&a);
			pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
			pthread_create(&t, &a, spec_worker, NULL);
			pthread_attr_destroy(&a);
		}
	}
	if (spec_tail)
		spec_tail->next = j;
	else
		spec_head = j;
	spec_tail = j;
	pthread_cond_signal(&spec_more);
	pthread_mutex_unlock(&spec_lock);
	(void)once;
}

/* the shaders for a draw whose fragment buffers are BUFFERS: an uber shader's specialisation for what its deciding
 * buffer holds (compiled now, the first time: a few hundred ms, not panfrost's 15 s and more for the whole); any other
 * program's own */
static struct lapis_gpu_render *
program_render_for(hakios_metal_program *p, hakios_metal_buffer *const *buffers, const uint64_t *offsets, unsigned count,
    bool *skip)
{
	*skip = false;
	if (p->spec_binding < 0)
		return program_render(p);
	unsigned b = (unsigned)p->spec_binding;
	const uint8_t *bytes = b < count && buffers[b] ? hakios_metal_buffer_contents(buffers[b]) : NULL;
	uint64_t length = b < count && buffers[b] ? hakios_metal_buffer_length(buffers[b]) : 0, at = offsets ? offsets[b] : 0;
	if (!bytes || at > length || length - at < p->spec_len)
		return program_render(p);   /* (no buffer there: the whole, as Metal would) */
	uint8_t key[256];
	memset(key, 0, sizeof(key));
	for (unsigned i = 0; i < p->spec_len; i++)
		key[i] = p->spec_mask[i] ? bytes[at + i] : 0;
	pthread_mutex_lock(&p->lock);
	for (unsigned i = 0; i < p->num_specs; i++)
		if (memcmp(p->specs[i].key, key, p->spec_len) == 0) {
			struct lapis_gpu_render *r = p->specs[i].render;
			pthread_mutex_unlock(&p->lock);
			if (!r) {
				*skip = true;   /* (being compiled) */
				__atomic_add_fetch(&specs_skipped, 1, __ATOMIC_RELAXED);
			}
			return r;
		}
	if (p->num_specs >= LAPIS_MAX_SPECS) {
		pthread_mutex_unlock(&p->lock);
		*skip = true;           /* (64 contents of the buffer: past them, left out rather than the whole compiled) */
		__atomic_add_fetch(&specs_skipped, 1, __ATOMIC_RELAXED);
		return NULL;
	}
	if (!p->specs)
		p->specs = calloc(LAPIS_MAX_SPECS, sizeof(*p->specs));
	memcpy(p->specs[p->num_specs].key, key, sizeof(key));
	p->specs[p->num_specs++].render = NULL;
	spec_start(p, key);
	pthread_mutex_unlock(&p->lock);
	*skip = true;
	__atomic_add_fetch(&specs_skipped, 1, __ATOMIC_RELAXED);
	return NULL;
}

static struct lapis_gpu_constant *
consts_copy(const hakios_metal_constant *c, unsigned n)
{
	struct lapis_gpu_constant *out = n ? calloc(n, sizeof(*out)) : NULL;
	for (unsigned i = 0; i < n; i++) {
		out[i].index = (int32_t)c[i].index;
		out[i].bits = c[i].bits;
	}
	return out;
}

EXPORT hakios_metal_program *
hakios_metal_program_new_bitcode_linked(const void *vs_bitcode, size_t vs_size, const hakios_metal_constant *vs_constants,
    unsigned vs_count, const void *fs_bitcode, size_t fs_size, const hakios_metal_constant *fs_constants, unsigned fs_count,
    const hakios_metal_linked *linked, unsigned count, unsigned color_pixel_format)
{
	(void)linked;
	hakios_metal_device *device = hakios_metal_open();
	if (!device)
		return NULL;
	if (count) {
		NOT_SERVED("a pipeline with linked functions");
		return NULL;
	}
	if (!vs_bitcode || !vs_size) {
		fail("a program without a vertex function");
		return NULL;
	}
	if (!fs_bitcode || !fs_size) {
		NOT_SERVED("a pipeline without a fragment function");
		return NULL;
	}
	if (color_pixel_format && !format_bpp(color_pixel_format)) {
		fail("colour attachment format %u is not served on the Mali", color_pixel_format);
		return NULL;
	}
	hakios_metal_program *p = calloc(1, sizeof(*p));
	p->refs = 1;
	p->device = device;
	pthread_mutex_init(&p->lock, NULL);
	p->vs = malloc(vs_size);
	memcpy(p->vs, vs_bitcode, vs_size);
	p->vs_size = vs_size;
	p->fs = malloc(fs_size);
	memcpy(p->fs, fs_bitcode, fs_size);
	p->fs_size = fs_size;
	p->vs_consts = consts_copy(vs_constants, vs_count);
	p->fs_consts = consts_copy(fs_constants, fs_count);
	p->desc.write_mask = 0xf;
	p->desc.num_rt = 8;          /* every attachment its own blending (G4: CoreAnimation draws into up to three) */
	for (unsigned i = 0; i < 8; i++)
		p->desc.rt[i].write_mask = 0xf;
	p->desc.rt_format[0] = color_pixel_format;   /* (552/553, XR: liblapis_gallium writes it encoded) */
	p->desc.vs_consts = p->vs_consts;
	p->desc.num_vs_consts = vs_count;
	p->desc.fs_consts = p->fs_consts;
	p->desc.num_fs_consts = fs_count;
	snprintf(p->name, sizeof(p->name), "vs+fs");
	p->spec_binding = -1;
	{
		/* an uber shader is not compiled whole now (G4): its draws are each given the program for their buffer */
		static int nospec = -1;
		if (nospec < 0) {
			char args[1024] = "";
			size_t size = sizeof(args) - 1;
			nospec = sysctlbyname("kern.bootargs", args, &size, NULL, 0) == 0 && strstr(args, "metal_nospec") != NULL;
		}
		int binding = -1;
		unsigned len = 0, control = 0;
		int64_t t0 = now_ns();
		/* (once for each fragment function, whatever its constants: g4zh's new pipelines took 200-450 ms each to probe on
		 * the render thread. A mask found under one set of constants is safe under another: the bytes it leaves out are
		 * read from the buffer as before, only the specialisation is less.) */
		static struct { uint64_t key; size_t size; int ok, binding; unsigned instrs, writes, len; uint8_t mask[256]; } probed[96];
		static unsigned num_probed;
		static pthread_mutex_t probed_lock = PTHREAD_MUTEX_INITIALIZER;
		uint64_t fkey = 0xcbf29ce484222325ull;
		for (size_t i = 0; i < fs_size; i++)
			fkey = (fkey ^ ((const uint8_t *)fs_bitcode)[i]) * 0x100000001b3ull;
		int ok = -1;
		bool cached = false;
		pthread_mutex_lock(&probed_lock);
		for (unsigned i = 0; i < num_probed; i++)
			if (probed[i].key == fkey && probed[i].size == fs_size) {
				ok = probed[i].ok;
				binding = probed[i].binding;
				p->fs_instrs = probed[i].instrs;
				p->fs_color_writes = probed[i].writes;
				len = probed[i].len;
				memcpy(p->spec_mask, probed[i].mask, sizeof(p->spec_mask));
				cached = true;
				break;
			}
		pthread_mutex_unlock(&probed_lock);
		if (!cached && !nospec) {
			ok = lapis_gpu_fs_probe(p->fs, p->fs_size, p->fs_consts, fs_count, &p->fs_instrs, &p->fs_color_writes, &binding,
			    &len, p->spec_mask);
			pthread_mutex_lock(&probed_lock);
			unsigned at = num_probed < 96 ? num_probed++ : (unsigned)(fkey % 96);
			probed[at].key = fkey;
			probed[at].size = fs_size;
			probed[at].ok = ok;
			probed[at].binding = binding;
			probed[at].instrs = p->fs_instrs;
			probed[at].writes = p->fs_color_writes;
			probed[at].len = len;
			memcpy(probed[at].mask, p->spec_mask, sizeof(p->spec_mask));
			pthread_mutex_unlock(&probed_lock);
		}
		if (!nospec && ok == 0 && binding >= 0 && p->fs_instrs >= LAPIS_UBER_INSTRS) {
			for (unsigned i = 0; i < len; i++)
				control += p->spec_mask[i] != 0;
			p->spec_binding = binding;
			p->spec_len = len;
		}
		if (p->fs_instrs >= LAPIS_UBER_INSTRS) {
			char line[300];
			int k = snprintf(line, sizeof(line), "lapis-metal[%s %d]: program %p fragment %u NIR instructions, buffer %d "
			    "of %u bytes, %u of them control: %s (%s in %.1f ms; AIR %zu bytes)\n", getprogname(), getpid(), (void *)p,
			    p->fs_instrs, binding, len, control, p->spec_binding >= 0 ? "specialised per draw" : "compiled whole",
			    cached ? "known" : "probed", (now_ns() - t0) / 1e6, fs_size);
			if (k > 0)
				(void)!write(2, line, (size_t)(k < (int)sizeof(line) ? k : (int)sizeof(line) - 1));
		}
	}
	if (p->spec_binding < 0 && !program_render(p)) {     /* compiled now, so a refusal is the pipeline's */
		char why[512];
		snprintf(why, sizeof(why), "%s", last_error);
		program_unref(p);
		fail("%s", why);
		return NULL;
	}
	return p;
}

EXPORT hakios_metal_program *
hakios_metal_program_new_bitcode_constants(const void *vs_bitcode, size_t vs_size, const hakios_metal_constant *vs_constants,
    unsigned vs_count, const void *fs_bitcode, size_t fs_size, const hakios_metal_constant *fs_constants, unsigned fs_count,
    unsigned color_pixel_format)
{
	return hakios_metal_program_new_bitcode_linked(vs_bitcode, vs_size, vs_constants, vs_count, fs_bitcode, fs_size,
	    fs_constants, fs_count, NULL, 0, color_pixel_format);
}

EXPORT hakios_metal_program *
hakios_metal_program_new_bitcode(const void *vs_bitcode, size_t vs_size, const void *fs_bitcode, size_t fs_size,
    unsigned color_pixel_format)
{
	return hakios_metal_program_new_bitcode_linked(vs_bitcode, vs_size, NULL, 0, fs_bitcode, fs_size, NULL, 0, NULL, 0,
	    color_pixel_format);
}

EXPORT hakios_metal_program *
hakios_metal_program_new(hakios_metal_library *vs_library, const char *vs, hakios_metal_library *fs_library, const char *fs,
    unsigned color_pixel_format)
{
	const void *vbc, *fbc;
	size_t vn, fn;
	if (!vs_library || !fs_library || !vs || !fs) {
		fail("no library or no function name");
		return NULL;
	}
	if (lapis_gpu_metallib_function(vs_library->data, vs_library->size, vs, &vbc, &vn) != 0) {
		fail("the library has no function %s", vs);
		return NULL;
	}
	if (lapis_gpu_metallib_function(fs_library->data, fs_library->size, fs, &fbc, &fn) != 0) {
		fail("the library has no function %s", fs);
		return NULL;
	}
	return hakios_metal_program_new_bitcode(vbc, vn, fbc, fn, color_pixel_format);
}

EXPORT hakios_metal_program *hakios_metal_program_specialize(hakios_metal_program *b, const void *fb, size_t fn,
    const hakios_metal_constant *fc, unsigned fcn, unsigned bi, const void *bytes, size_t len)
{ (void)b; (void)fb; (void)fn; (void)fc; (void)fcn; (void)bi; (void)bytes; (void)len; NOT_SERVED("a specialized program"); return NULL; }
EXPORT hakios_metal_program *hakios_metal_program_specialize_part(hakios_metal_program *b, const void *fb, size_t fn,
    const hakios_metal_constant *fc, unsigned fcn, unsigned bi, const void *bytes, const uint8_t *fold, size_t len)
{ (void)b; (void)fb; (void)fn; (void)fc; (void)fcn; (void)bi; (void)bytes; (void)fold; (void)len; NOT_SERVED("a specialized program"); return NULL; }
EXPORT int hakios_metal_function_control_bytes(const void *fb, size_t fn, const hakios_metal_constant *fc, unsigned fcn,
    unsigned bi, size_t len, uint8_t *mask)
{ (void)fb; (void)fn; (void)fc; (void)fcn; (void)bi; (void)len; (void)mask; NOT_SERVED("control bytes"); return -1; }

EXPORT void hakios_metal_program_free(hakios_metal_program *p) { program_unref(p); }
EXPORT const char *hakios_metal_program_name(hakios_metal_program *p) { return p ? p->name : ""; }
EXPORT unsigned hakios_metal_program_stage_words(hakios_metal_program *p, unsigned s) { (void)p; (void)s; return 0; }
/* (liblapis_gallium checks a draw's bindings itself and does not hand a program's resources out) */
EXPORT unsigned hakios_metal_program_resource_count(hakios_metal_program *p, unsigned s) { (void)p; (void)s; return 0; }
EXPORT int hakios_metal_program_resource(hakios_metal_program *p, unsigned s, unsigned i, unsigned *k, unsigned *x, unsigned *b)
{ (void)p; (void)s; (void)i; (void)k; (void)x; (void)b; return -1; }

EXPORT int
hakios_metal_program_set_vertex_attribute(hakios_metal_program *p, unsigned index, unsigned format, unsigned offset,
    unsigned buffer_index)
{
	if (!p || index > 30 || buffer_index > 30) {
		fail("attribute %u of buffer %u: 0 to 30", index, buffer_index);
		return -1;
	}
	p->desc.attribs[index].format = format;
	p->desc.attribs[index].offset = offset;
	p->desc.attribs[index].buffer = buffer_index;
	program_dirty(p);
	return 0;
}

EXPORT int
hakios_metal_program_set_vertex_layout(hakios_metal_program *p, unsigned buffer_index, unsigned stride, unsigned step_function,
    unsigned step_rate)
{
	if (!p || buffer_index > 30) {
		fail("layout of buffer %u: 0 to 30", buffer_index);
		return -1;
	}
	p->desc.layouts[buffer_index].stride = stride;
	p->desc.layouts[buffer_index].step_function = step_function;
	p->desc.layouts[buffer_index].step_rate = step_rate;
	program_dirty(p);
	return 0;
}

EXPORT void
hakios_metal_program_set_blend(hakios_metal_program *p, int enabled, unsigned rgb_op, unsigned alpha_op, unsigned src_rgb,
    unsigned dst_rgb, unsigned src_alpha, unsigned dst_alpha, unsigned write_mask)
{
	if (!p)
		return;
	p->desc.blend_enabled = enabled != 0;
	p->desc.rgb_op = rgb_op;
	p->desc.alpha_op = alpha_op;
	p->desc.src_rgb = src_rgb;
	p->desc.dst_rgb = dst_rgb;
	p->desc.src_alpha = src_alpha;
	p->desc.dst_alpha = dst_alpha;
	p->desc.write_mask = write_mask;
	hakios_metal_program_set_blend_at(p, 0, enabled, rgb_op, alpha_op, src_rgb, dst_rgb, src_alpha, dst_alpha, write_mask);
}

EXPORT int
hakios_metal_program_set_blend_at(hakios_metal_program *p, unsigned index, int enabled, unsigned rgb_op, unsigned alpha_op,
    unsigned src_rgb, unsigned dst_rgb, unsigned src_alpha, unsigned dst_alpha, unsigned write_mask)
{
	if (!p || index > 7)
		return -1;
	p->desc.rt[index].blend_enabled = enabled != 0;
	p->desc.rt[index].rgb_op = rgb_op;
	p->desc.rt[index].alpha_op = alpha_op;
	p->desc.rt[index].src_rgb = src_rgb;
	p->desc.rt[index].dst_rgb = dst_rgb;
	p->desc.rt[index].src_alpha = src_alpha;
	p->desc.rt[index].dst_alpha = dst_alpha;
	p->desc.rt[index].write_mask = write_mask;
	program_dirty(p);
	return 0;
}

EXPORT int hakios_metal_program_set_samples(hakios_metal_program *p, unsigned s) { (void)p; return s == 1 ? 0 : -1; }
EXPORT unsigned
hakios_metal_program_color_writes(hakios_metal_program *p)
{
	if (!p)
		return 0;
	struct lapis_gpu_render *r = p->spec_binding >= 0 ? NULL : program_render(p);
	unsigned writes = p->spec_binding >= 0 ? p->fs_color_writes : r ? lapis_gpu_render_color_writes(r) : 1, mask = 0;
	for (unsigned i = 0; i < 8; i++)
		if ((writes & (1u << i)) && p->desc.rt[i].write_mask)
			mask |= 1u << i;
	return mask;
}

/* --- draws, clears, blits, mipmaps: recorded as ops, run at commit --- */
struct lapis_gpu_draw_args {
	struct lapis_gpu_buf *vbufs[31], *fbufs[31];
	uint64_t voffs[31], foffs[31];
	struct lapis_gpu_tex *vtex[31], *ftex[31];
	void *vsamp[16], *fsamp[16];
	unsigned mtl_prim, start, count, instances, base_instance;
	struct lapis_gpu_buf *ibuf;
	uint64_t ioff;
	unsigned index_size;
	int base_vertex;
};
extern int lapis_gpu_pass_begin3(struct lapis_gpu *gpu, struct lapis_gpu_tex *const targets[8], const unsigned levels[8],
    unsigned clear, const double colors[8][4]);
extern void lapis_gpu_viewport(struct lapis_gpu *gpu, const double v[6]);
extern void lapis_gpu_scissor(struct lapis_gpu *gpu, unsigned x, unsigned y, unsigned w, unsigned h);
extern void lapis_gpu_blend_color(struct lapis_gpu *gpu, const float rgba[4]);
extern int lapis_gpu_draw2(struct lapis_gpu *gpu, struct lapis_gpu_render *r, const struct lapis_gpu_draw_args *a);

struct draw {
	hakios_metal_program *program;
	struct lapis_gpu_render *render;
	hakios_metal_texture *target;     /* colour attachment 0 */
	hakios_metal_texture *more[7];    /* 1..7 */
	unsigned levels[8];               /* each one's mip level drawn into */
	unsigned clear;                   /* the attachments a Clear load fills, one bit each */
	unsigned dontcare_load;           /* the attachments loaded DontCare: cleared instead at the pass's first draw */
	unsigned dontcare_store;          /* the attachments stored DontCare: left out of the pass's write-back */
	double clear_color[4];
	double more_clear[7][4];
	float blend_color[4];
	int has_viewport, has_scissor;
	double viewport[6];
	unsigned scissor[4];
	struct lapis_gpu_draw_args args;
	/* the references the draw holds */
	hakios_metal_buffer *bufs[63];        /* 31 vertex, 31 fragment, the index buffer */
	hakios_metal_texture *texs[62];
	hakios_metal_sampler *samps[32];
};

/* a command buffer the GPU took over 300 ms for, its draws said (G4: the unlock's frames held the GPU 1-1.7 s each);
 * the first 16 such */
static void
say_slow(hakios_metal_cb *cb, int64_t gpu_ns)
{
	static unsigned said;
	if (gpu_ns < 300000000 || said >= 16)
		return;
	said++;
	char line[400];
	int k = snprintf(line, sizeof(line), "lapis-metal[%s %d]: slow command buffer: %.0f ms from commit to done, %u ops\n",
	    getprogname(), getpid(), gpu_ns / 1e6, cb->num_ops);
	if (k > 0)
		(void)!write(2, line, (size_t)(k < (int)sizeof(line) ? k : (int)sizeof(line) - 1));
	for (unsigned i = 0, n = 0; i < cb->num_ops && n < 24; i++) {
		struct op *o = &cb->ops[i];
		if (o->kind != OP_DRAW && o->kind != OP_CLEAR) {
			k = snprintf(line, sizeof(line), "lapis-metal:   op %u kind %d\n", i, (int)o->kind);
		} else {
			struct draw *d = o->draw;
			char what[160] = "clear";
			if (o->kind == OP_DRAW && d)
				lapis_gpu_render_describe(d->render, what, sizeof(what));
			k = snprintf(line, sizeof(line), "lapis-metal:   op %u %s into %ux%u fmt %u: %u vertices x %u, scissor %u,%u %ux%u%s\n",
			    i, what, d && d->target ? d->target->width : 0, d && d->target ? d->target->height : 0,
			    d && d->target ? d->target->format : 0, d ? d->args.count : 0, d ? d->args.instances : 0,
			    d ? d->scissor[0] : 0, d ? d->scissor[1] : 0, d ? d->scissor[2] : 0, d ? d->scissor[3] : 0,
			    d && d->program && d->program->spec_binding >= 0 ? " (uber, specialised)" : "");
		}
		n++;
		if (k > 0)
			(void)!write(2, line, (size_t)(k < (int)sizeof(line) ? k : (int)sizeof(line) - 1));
	}
}

/* a command buffer whose pieces set off submissions of their own: which, the first 24 such */
static void
say_flushes(hakios_metal_cb *cb, const uint16_t *flushed, uint32_t total)
{
	static unsigned said;
	if (!flushed || total < 2 || said >= 24)
		return;
	said++;
	char line[400];
	int k = snprintf(line, sizeof(line), "lapis-metal[%s %d]: command buffer of %u ops made %u submissions before its own:\n",
	    getprogname(), getpid(), cb->num_ops, total);
	if (k > 0)
		(void)!write(2, line, (size_t)(k < (int)sizeof(line) ? k : (int)sizeof(line) - 1));
	for (unsigned i = 0, n = 0; i < cb->num_ops && n < 16; i++) {
		if (!flushed[i])
			continue;
		n++;
		struct op *o = &cb->ops[i];
		struct draw *d = o->draw;
		char what[160] = "";
		if (o->kind == OP_DRAW && d)
			lapis_gpu_render_describe(d->render, what, sizeof(what));
		k = snprintf(line, sizeof(line), "lapis-metal:   op %u kind %d %s: %u submissions; into %ux%u fmt %u, %u fs textures bound%s\n", i,
		    (int)o->kind, what, flushed[i], d && d->target ? d->target->width : 0, d && d->target ? d->target->height : 0,
		    d && d->target ? d->target->format : 0, d ? ({ unsigned t = 0; for (unsigned j = 0; j < 31; j++) t += d->args.ftex[j] != NULL; t; }) : 0,
		    d && d->target && ({ bool own = false; for (unsigned j = 0; j < 31; j++) own |= d->args.ftex[j] && d->args.ftex[j] == d->target->t; own; }) ?
		    ", one of them its own target" : "");
		if (k > 0)
			(void)!write(2, line, (size_t)(k < (int)sizeof(line) ? k : (int)sizeof(line) - 1));
	}
}

static void
draw_release(struct draw *d)
{
	if (!d)
		return;
	program_unref(d->program);
	texture_unref(d->target);
	for (unsigned i = 0; i < 7; i++)
		texture_unref(d->more[i]);
	for (unsigned i = 0; i < 63; i++)
		buffer_unref(d->bufs[i]);
	for (unsigned i = 0; i < 62; i++)
		texture_unref(d->texs[i]);
	for (unsigned i = 0; i < 32; i++)
		sampler_unref(d->samps[i]);
	free(d);
}

/* what a pass descriptor asks that the Mali path does not do yet; NULL when it is all served */
static const char *
pass_refusal(const struct hakios_metal_render_pass *pass)
{
	if (!pass || !pass->color0)
		return "a pass without colour attachment 0";
	if (pass->depth || pass->stencil)
		return "a depth or stencil attachment is not served on the Mali yet";
	for (unsigned i = 0; i < 7; i++)
		if (pass->more[i].texture && (pass->more[i].slice || pass->more[i].level >= pass->more[i].texture->levels))
			return "drawing into a slice past 0, or a level past a texture's, is not served on the Mali yet";
	if (pass->color0_slice || pass->color0_level >= pass->color0->levels)
		return "drawing into a level or slice past 0 is not served on the Mali yet";
	if (pass->visibility_mode)
		return "visibility results are not served on the Mali yet";
	if (pass->cull_mode)
		return "culling is not served on the Mali yet";
	if (pass->depth_state_set || pass->stencil_state_set)
		return "depth and stencil tests are not served on the Mali yet";
	return NULL;
}

/* the pass's attachments and their Clears into D, with references */
static void
draw_pass(struct draw *d, const struct hakios_metal_render_pass *pass)
{
	d->target = texture_ref(pass->color0);
	d->levels[0] = pass->color0_level;
	d->clear = pass->load_action == 2 ? 1u : 0u;
	d->dontcare_load = pass->load_action == 0 ? 1u : 0u;
	d->dontcare_store = pass->store_action == 0 ? 1u : 0u;
	memcpy(d->clear_color, pass->clear_color, sizeof(d->clear_color));
	for (unsigned i = 0; i < 7; i++) {
		if (!pass->more[i].texture)
			continue;
		d->more[i] = texture_ref(pass->more[i].texture);
		d->levels[i + 1] = pass->more[i].level;
		if (pass->more[i].load_action == 2)
			d->clear |= 2u << i;
		if (pass->more[i].load_action == 0)
			d->dontcare_load |= 2u << i;
		if (pass->more[i].store_action == 0)
			d->dontcare_store |= 2u << i;
		memcpy(d->more_clear[i], pass->more[i].clear_color, sizeof(d->more_clear[i]));
	}
}

static int
record_draw(hakios_metal_cb *cb, hakios_metal_program *program, const struct hakios_metal_render_pass *pass,
    const struct hakios_metal_viewport *viewport, const struct hakios_metal_scissor *scissor, unsigned primitive,
    unsigned start, unsigned count, unsigned instance_count, unsigned base_instance, hakios_metal_buffer *index_buffer,
    uint64_t index_offset, unsigned index_type, int base_vertex,
    hakios_metal_buffer *const *vs_buffers, const uint64_t *vs_offsets, unsigned vs_count,
    hakios_metal_buffer *const *fs_buffers, const uint64_t *fs_offsets, unsigned fs_count,
    hakios_metal_texture *const *fs_textures, unsigned fs_texture_count,
    hakios_metal_sampler *const *fs_samplers, unsigned fs_sampler_count);

EXPORT int
hakios_metal_cb_draw_indexed(hakios_metal_cb *cb, hakios_metal_program *program, const struct hakios_metal_render_pass *pass,
    const struct hakios_metal_viewport *viewport, const struct hakios_metal_scissor *scissor, unsigned primitive,
    unsigned index_count, unsigned index_type, hakios_metal_buffer *index_buffer, uint64_t index_offset,
    unsigned instance_count, int base_vertex, unsigned base_instance,
    hakios_metal_buffer *const *vs_buffers, const uint64_t *vs_offsets, unsigned vs_count,
    hakios_metal_buffer *const *fs_buffers, const uint64_t *fs_offsets, unsigned fs_count,
    hakios_metal_texture *const *fs_textures, unsigned fs_texture_count,
    hakios_metal_sampler *const *fs_samplers, unsigned fs_sampler_count)
{
	if (!cb || !recording(cb))
		return -1;
	if (!index_buffer)
		return refuse(cb, "an indexed draw without an index buffer");
	if (index_type > 1)
		return refuse(cb, "index type %u: UInt16 (0) and UInt32 (1)", index_type);
	if (base_vertex < 0)
		return refuse(cb, "a negative base vertex");
	uint64_t isize = index_type ? 4 : 2;
	if (index_offset % isize || index_offset > index_buffer->length ||
	    (uint64_t)index_count * isize > index_buffer->length - index_offset)
		return refuse(cb, "%u indices at %llu of a %llu-byte index buffer", index_count, (unsigned long long)index_offset,
		    (unsigned long long)index_buffer->length);
	return record_draw(cb, program, pass, viewport, scissor, primitive, 0, index_count, instance_count, base_instance,
	    index_buffer, index_offset, index_type, base_vertex, vs_buffers, vs_offsets, vs_count, fs_buffers, fs_offsets,
	    fs_count, fs_textures, fs_texture_count, fs_samplers, fs_sampler_count);
}

EXPORT int
hakios_metal_cb_draw3(hakios_metal_cb *cb, hakios_metal_program *program, const struct hakios_metal_render_pass *pass,
    const struct hakios_metal_viewport *viewport, const struct hakios_metal_scissor *scissor, unsigned primitive,
    unsigned vertex_start, unsigned vertex_count, unsigned instance_count, unsigned base_instance,
    hakios_metal_buffer *const *vs_buffers, const uint64_t *vs_offsets, unsigned vs_count,
    hakios_metal_buffer *const *fs_buffers, const uint64_t *fs_offsets, unsigned fs_count,
    hakios_metal_texture *const *fs_textures, unsigned fs_texture_count,
    hakios_metal_sampler *const *fs_samplers, unsigned fs_sampler_count)
{
	if (!cb || !recording(cb))
		return -1;
	return record_draw(cb, program, pass, viewport, scissor, primitive, vertex_start, vertex_count, instance_count,
	    base_instance, NULL, 0, 0, 0, vs_buffers, vs_offsets, vs_count, fs_buffers, fs_offsets, fs_count, fs_textures,
	    fs_texture_count, fs_samplers, fs_sampler_count);
}

EXPORT int
hakios_metal_cb_draw2(hakios_metal_cb *cb, hakios_metal_program *program, const struct hakios_metal_render_pass *pass,
    const struct hakios_metal_viewport *viewport, const struct hakios_metal_scissor *scissor, unsigned primitive,
    unsigned vertex_start, unsigned vertex_count, unsigned instance_count,
    hakios_metal_buffer *const *vs_buffers, const uint64_t *vs_offsets, unsigned vs_count,
    hakios_metal_buffer *const *fs_buffers, const uint64_t *fs_offsets, unsigned fs_count,
    hakios_metal_texture *const *fs_textures, unsigned fs_texture_count,
    hakios_metal_sampler *const *fs_samplers, unsigned fs_sampler_count)
{
	return hakios_metal_cb_draw3(cb, program, pass, viewport, scissor, primitive, vertex_start, vertex_count, instance_count,
	    0, vs_buffers, vs_offsets, vs_count, fs_buffers, fs_offsets, fs_count, fs_textures, fs_texture_count, fs_samplers,
	    fs_sampler_count);
}

EXPORT int
hakios_metal_cb_draw(hakios_metal_cb *cb, hakios_metal_program *program, const struct hakios_metal_render_pass *pass,
    const struct hakios_metal_viewport *viewport, const struct hakios_metal_scissor *scissor, unsigned primitive,
    unsigned vertex_start, unsigned vertex_count, unsigned instance_count,
    hakios_metal_buffer *const *vs_buffers, const uint64_t *vs_offsets, unsigned vs_count,
    hakios_metal_buffer *const *fs_buffers, const uint64_t *fs_offsets, unsigned fs_count)
{
	return hakios_metal_cb_draw3(cb, program, pass, viewport, scissor, primitive, vertex_start, vertex_count, instance_count,
	    0, vs_buffers, vs_offsets, vs_count, fs_buffers, fs_offsets, fs_count, NULL, 0, NULL, 0);
}

EXPORT int
hakios_metal_cb_clear(hakios_metal_cb *cb, const struct hakios_metal_render_pass *pass)
{
	if (!cb || !recording(cb))
		return -1;
	const char *why = pass_refusal(pass);
	if (why)
		return refuse(cb, "%s", why);
	struct draw *d = calloc(1, sizeof(*d));
	draw_pass(d, pass);
	if (!d->clear) {
		draw_release(d);
		return 0;    /* a pass with no draw and no Clear writes nothing */
	}
	op_add(cb, OP_CLEAR)->draw = d;
	return 0;
}

EXPORT int
hakios_metal_cb_blit(hakios_metal_cb *cb, hakios_metal_texture *from, unsigned from_level, unsigned sx, unsigned sy,
    unsigned sw, unsigned sh, hakios_metal_texture *to, unsigned to_level, unsigned dx, unsigned dy, unsigned dw,
    unsigned dh, int linear)
{
	(void)linear;
	if (!cb || !recording(cb))
		return -1;
	if (!from || !to)
		return refuse(cb, "a blit without a texture");
	if (sw != dw || sh != dh)
		return refuse(cb, "a scaling blit (%ux%u to %ux%u) is not served on the Mali yet", sw, sh, dw, dh);
	if (from->format != to->format)
		return refuse(cb, "a blit from format %u to %u", from->format, to->format);
	if (from_level >= from->levels || to_level >= to->levels)
		return refuse(cb, "a blit of level %u to %u", from_level, to_level);
	unsigned fw = from->width >> from_level ? from->width >> from_level : 1;
	unsigned fh = from->height >> from_level ? from->height >> from_level : 1;
	unsigned tw = to->width >> to_level ? to->width >> to_level : 1;
	unsigned th = to->height >> to_level ? to->height >> to_level : 1;
	if (!sw || !sh || sx > fw || sw > fw - sx || sy > fh || sh > fh - sy || dx > tw || dw > tw - dx || dy > th ||
	    dh > th - dy)
		return refuse(cb, "a blit outside a texture");
	texture_refresh(from);
	struct op *o = op_add(cb, OP_BLIT);
	o->ta = texture_ref(from);
	o->tb = texture_ref(to);
	o->rect[0] = from_level; o->rect[1] = sx; o->rect[2] = sy; o->rect[3] = sw; o->rect[4] = sh;
	o->rect[5] = to_level; o->rect[6] = dx; o->rect[7] = dy;
	return 0;
}

EXPORT int
hakios_metal_cb_generate_mipmaps(hakios_metal_cb *cb, hakios_metal_texture *t)
{
	if (!cb || !recording(cb))
		return -1;
	if (!t)
		return refuse(cb, "mipmaps of no texture");
	if (t->levels > 1)
		op_add(cb, OP_MIPMAPS)->ta = texture_ref(t);
	return 0;
}

EXPORT void
hakios_metal_cb_set_vertex_textures(hakios_metal_cb *cb, hakios_metal_texture *const *textures, unsigned texture_count,
    hakios_metal_sampler *const *samplers, unsigned sampler_count)
{
	if (!cb)
		return;
	memset(cb->vtex, 0, sizeof(cb->vtex));
	memset(cb->vsamp, 0, sizeof(cb->vsamp));
	for (unsigned i = 0; i < texture_count && i < 31; i++)
		cb->vtex[i] = textures[i];
	for (unsigned i = 0; i < sampler_count && i < 16; i++)
		cb->vsamp[i] = samplers[i];
}

EXPORT int hakios_metal_cb_blit_rotated(hakios_metal_cb *cb, hakios_metal_texture *f, hakios_metal_texture *t, unsigned r)
{ (void)f; (void)t; (void)r; return cb ? refuse(cb, "a rotated blit is not served on the Mali yet") : -1; }
EXPORT int hakios_metal_cb_dispatch_indirect(hakios_metal_cb *cb, hakios_metal_kernel *k, hakios_metal_buffer *a, uint64_t ao,
    const unsigned th[3], hakios_metal_buffer *const *b, const uint64_t *o, unsigned n, hakios_metal_texture *const *t,
    unsigned tn, hakios_metal_sampler *const *s, unsigned sn)
{ (void)k; (void)a; (void)ao; (void)th; (void)b; (void)o; (void)n; (void)t; (void)tn; (void)s; (void)sn;
  return cb ? refuse(cb, "an indirect dispatch is not served on the Mali yet") : -1; }
EXPORT void hakios_metal_cb_set_indirect(hakios_metal_cb *cb, hakios_metal_buffer *a, uint64_t o)
{ if (cb) { cb->indirect = a != NULL; (void)o; } }
EXPORT void hakios_metal_cb_set_threadgroup_length(hakios_metal_cb *cb, unsigned l) { (void)cb; (void)l; }

static int
record_draw(hakios_metal_cb *cb, hakios_metal_program *program, const struct hakios_metal_render_pass *pass,
    const struct hakios_metal_viewport *viewport, const struct hakios_metal_scissor *scissor, unsigned primitive,
    unsigned start, unsigned count, unsigned instance_count, unsigned base_instance, hakios_metal_buffer *index_buffer,
    uint64_t index_offset, unsigned index_type, int base_vertex,
    hakios_metal_buffer *const *vs_buffers, const uint64_t *vs_offsets, unsigned vs_count,
    hakios_metal_buffer *const *fs_buffers, const uint64_t *fs_offsets, unsigned fs_count,
    hakios_metal_texture *const *fs_textures, unsigned fs_texture_count,
    hakios_metal_sampler *const *fs_samplers, unsigned fs_sampler_count)
{
	if (!program)
		return refuse(cb, "a draw without a program");
	const char *why = pass_refusal(pass);
	if (why)
		return refuse(cb, "%s", why);
	if (cb->indirect) {
		cb->indirect = false;
		return refuse(cb, "an indirect draw is not served on the Mali yet");
	}
	if (primitive > 4)
		return refuse(cb, "primitive type %u", primitive);
	if (vs_count > 31 || fs_count > 31 || fs_texture_count > 31 || fs_sampler_count > 16)
		return refuse(cb, "more than 31 buffers or textures, or 16 samplers, in a stage");
	if (!count || !instance_count)
		return hakios_metal_cb_clear(cb, pass);   /* nothing drawn: what the pass's Clear does, if it has one */
	bool skip;
	struct lapis_gpu_render *render = program_render_for(program, fs_buffers, fs_offsets, fs_count, &skip);
	if (!render && skip)
		return hakios_metal_cb_clear(cb, pass);   /* (its shaders are being compiled: left out, the pass's Clear kept) */
	if (!render)
		return refuse(cb, "%s", last_error);
	struct draw *d = calloc(1, sizeof(*d));
	d->program = program_ref(program);
	d->render = render;
	draw_pass(d, pass);
	memcpy(d->blend_color, pass->blend_color, sizeof(d->blend_color));
	if (viewport) {
		d->has_viewport = 1;
		d->viewport[0] = viewport->x;
		d->viewport[1] = viewport->y;
		d->viewport[2] = viewport->width;
		d->viewport[3] = viewport->height;
		d->viewport[4] = viewport->znear;
		d->viewport[5] = viewport->zfar;
	}
	if (scissor) {
		d->has_scissor = 1;
		d->scissor[0] = scissor->x;
		d->scissor[1] = scissor->y;
		d->scissor[2] = scissor->width;
		d->scissor[3] = scissor->height;
	}
	struct lapis_gpu_draw_args *a = &d->args;
	for (unsigned i = 0; i < vs_count; i++) {
		if (vs_buffers[i]) {
			d->bufs[i] = buffer_ref(vs_buffers[i]);
			a->vbufs[i] = vs_buffers[i]->buf;
			a->voffs[i] = vs_offsets ? vs_offsets[i] : 0;
		}
	}
	for (unsigned i = 0; i < fs_count; i++) {
		if (fs_buffers[i]) {
			d->bufs[31 + i] = buffer_ref(fs_buffers[i]);
			a->fbufs[i] = fs_buffers[i]->buf;
			a->foffs[i] = fs_offsets ? fs_offsets[i] : 0;
		}
	}
	for (unsigned i = 0; i < 31; i++) {
		if (cb->vtex[i]) {
			texture_refresh(cb->vtex[i]);
			d->texs[i] = texture_ref(cb->vtex[i]);
			a->vtex[i] = cb->vtex[i]->t;
		}
	}
	for (unsigned i = 0; i < fs_texture_count; i++) {
		if (fs_textures[i]) {
			texture_refresh(fs_textures[i]);
			d->texs[31 + i] = texture_ref(fs_textures[i]);
			a->ftex[i] = fs_textures[i]->t;
		}
	}
	for (unsigned i = 0; i < 16; i++) {
		if (cb->vsamp[i]) {
			d->samps[i] = sampler_ref(cb->vsamp[i]);
			a->vsamp[i] = cb->vsamp[i]->cso;
		}
	}
	for (unsigned i = 0; i < fs_sampler_count; i++) {
		if (fs_samplers[i]) {
			d->samps[16 + i] = sampler_ref(fs_samplers[i]);
			a->fsamp[i] = fs_samplers[i]->cso;
		}
	}
	a->mtl_prim = primitive;
	a->start = start;
	a->count = count;
	a->instances = instance_count;
	a->base_instance = base_instance;
	if (index_buffer) {
		d->bufs[62] = buffer_ref(index_buffer);
		a->ibuf = index_buffer->buf;
		a->ioff = index_offset;
		a->index_size = index_type ? 4 : 2;
		a->base_vertex = base_vertex;
	}
	op_add(cb, OP_DRAW)->draw = d;
	{	/* the first draws into an XR target (the window server's screen), said (G4) */
		static unsigned said;
		if ((pass->color0->format == 552 || pass->color0->format == 553) && said < 24) {
			said++;
			char line[400];
			int n = snprintf(line, sizeof(line), "lapis-metal[%s %d]: draw %u into XR %ux%u: prim %u, %u vertices x %u, load %u, "
			    "viewport %s%.0f,%.0f %.0fx%.0f, scissor %s%u,%u %ux%u, writes %#x, blend %u (src %u dst %u), %u vs %u fs buffers, "
			    "%u fs textures, more %s%s%s\n", getprogname(), getpid(), said, pass->color0->width, pass->color0->height,
			    primitive, count, instance_count, pass->load_action, viewport ? "" : "(none) ",
			    viewport ? viewport->x : 0, viewport ? viewport->y : 0, viewport ? viewport->width : 0,
			    viewport ? viewport->height : 0, scissor ? "" : "(none) ", scissor ? scissor->x : 0, scissor ? scissor->y : 0,
			    scissor ? scissor->width : 0, scissor ? scissor->height : 0, hakios_metal_program_color_writes(program),
			    program->desc.rt[0].blend_enabled, program->desc.rt[0].src_rgb, program->desc.rt[0].dst_rgb, vs_count, fs_count,
			    fs_texture_count, pass->more[0].texture ? "1" : "", pass->more[1].texture ? "2" : "",
			    pass->more[2].texture ? "3" : "");
			if (n > 0)
				(void)!write(2, line, (size_t)(n < (int)sizeof(line) ? n : (int)sizeof(line) - 1));
		}
	}
	return 0;
}


/* a recorded draw or clear on the context, at commit (submit_lock held): each is a whole pass, as hakios's are */
/* a pass's first draw (its attachments not the last draw's): what it loads DontCare is cleared, which on the Mali costs
 * nothing, rather than read from memory (G4: three full-screen attachments loaded every pass). D, for the next. */
static bool keep_all(void);
static struct draw *
pass_first_draw(struct draw *last, struct draw *d)
{
	if (!d)
		return last;
	bool first = !last || last->target != d->target || memcmp(last->more, d->more, sizeof(d->more)) != 0 ||
	    memcmp(last->levels, d->levels, sizeof(d->levels)) != 0;
	if (first && d->dontcare_load && !keep_all()) {
		d->clear |= d->dontcare_load;
		if (d->dontcare_load & 1)
			memset(d->clear_color, 0, sizeof(d->clear_color));
		for (unsigned k = 0; k < 7; k++)
			if (d->dontcare_load >> (k + 1) & 1)
				memset(d->more_clear[k], 0, sizeof(d->more_clear[k]));
	}
	return d;
}

static bool
keep_all(void)
{
	static int on = -1;
	if (on < 0) {
		char args[1024] = "";
		size_t size = sizeof(args) - 1;
		on = sysctlbyname("kern.bootargs", args, &size, NULL, 0) == 0 && strstr(args, "metal_keep_all=1") != NULL;
	}
	return on != 0;
}

static int
run_draw(struct lapis_gpu *gpu, enum op_kind kind, struct draw *d, char *error, size_t error_size)
{
	struct lapis_gpu_tex *targets[8] = { d->target->t };
	double colors[8][4];
	memcpy(colors[0], d->clear_color, sizeof(colors[0]));
	for (unsigned i = 0; i < 7; i++) {
		targets[i + 1] = d->more[i] ? d->more[i]->t : NULL;
		memcpy(colors[i + 1], d->more_clear[i], sizeof(colors[i + 1]));
	}
	if (lapis_gpu_pass_begin3(gpu, targets, d->levels, d->clear, colors) != 0) {
		snprintf(error, error_size, "the pass did not begin");
		return -1;
	}
	if (kind == OP_CLEAR)
		return 0;
	if (d->has_viewport)
		lapis_gpu_viewport(gpu, d->viewport);
	if (d->has_scissor)
		lapis_gpu_scissor(gpu, d->scissor[0], d->scissor[1], d->scissor[2], d->scissor[3]);
	lapis_gpu_blend_color(gpu, d->blend_color);
	int r = lapis_gpu_draw2(gpu, d->render, &d->args);
	/* (G4: what CoreAnimation stores DontCare -- the path renderer's mask -- is not written back at the pass's end;
	 * boot-arg metal_keep_all=1 stores everything as before) */
	for (unsigned i = 0; r == 0 && !keep_all() && i < 8; i++)
		if ((d->dontcare_store >> i & 1) && targets[i])
			lapis_gpu_discard(gpu, targets[i]);
	if (r != 0) {
		/* liblapis_gallium's codes: -(1000+i) a vertex buffer, -(2000+i) a texture, -(3000+i) a sampler, -(4000+i) a
		 * constant buffer; 10000 more for the fragment stage's; -1 a vertex descriptor's buffer */
		int m = -r, stage = m >= 10000;
		m %= 10000;
		const char *what = m >= 4000 ? "constant buffer" : m >= 3000 ? "sampler" : m >= 2000 ? "texture" : m >= 1000 ?
		    "buffer" : "vertex descriptor buffer";
		snprintf(error, error_size, "the %s function uses %s %d and nothing is bound there", stage ? "fragment" : "vertex",
		    what, m >= 1000 ? m % 1000 : -1);
		return -1;
	}
	return 0;
}
/* profiling and tiling knobs of the Adreno core: nothing to measure or tile here */
EXPORT void hakios_metal_cb_set_profile(hakios_metal_cb *cb, int on) { (void)cb; (void)on; }
EXPORT int hakios_metal_cb_pass_time(hakios_metal_cb *cb, unsigned i, unsigned *k, unsigned *w, unsigned *h, unsigned *d, double *us)
{ (void)cb; (void)i; (void)k; (void)w; (void)h; (void)d; (void)us; return -1; }
EXPORT void hakios_metal_cb_set_gmem(hakios_metal_cb *cb, int on) { (void)cb; (void)on; }
EXPORT void hakios_metal_cb_set_gmem_off(hakios_metal_cb *cb, unsigned bits) { (void)cb; (void)bits; }
EXPORT void hakios_metal_cb_set_gmem_tuned(hakios_metal_cb *cb, int on) { (void)cb; (void)on; }
EXPORT void hakios_metal_cb_set_gmem_min_draws(hakios_metal_cb *cb, unsigned d) { (void)cb; (void)d; }
EXPORT void hakios_metal_cb_set_gmem_binning(hakios_metal_cb *cb, int on) { (void)cb; (void)on; }
EXPORT void hakios_metal_cb_set_null_fs_textures(hakios_metal_cb *cb, int on) { (void)cb; (void)on; }
EXPORT void hakios_metal_cb_set_profile_draws(hakios_metal_cb *cb, int on) { (void)cb; (void)on; }
EXPORT int hakios_metal_cb_draw_time(hakios_metal_cb *cb, unsigned i, const char **n, double *us)
{ (void)cb; (void)i; (void)n; (void)us; return -1; }
EXPORT int hakios_metal_cb_draw_place(hakios_metal_cb *cb, unsigned i, unsigned *p, unsigned a[4])
{ (void)cb; (void)i; (void)p; (void)a; return -1; }
EXPORT void hakios_metal_cb_gmem_counts(hakios_metal_cb *cb, unsigned *p, unsigned *t)
{ (void)cb; if (p) *p = 0; if (t) *t = 0; }
EXPORT int hakios_metal_cb_pass_attachments(hakios_metal_cb *cb, unsigned i, unsigned *a, unsigned *t)
{ (void)cb; (void)i; (void)a; (void)t; return -1; }
EXPORT int hakios_metal_cb_pass_tiles(hakios_metal_cb *cb, unsigned i) { (void)cb; (void)i; return -1; }
EXPORT const char *hakios_metal_cb_gmem_refusal(hakios_metal_cb *cb) { (void)cb; return ""; }
EXPORT const char *hakios_metal_cb_pass_sysmem_why(hakios_metal_cb *cb, unsigned i) { (void)cb; (void)i; return ""; }
