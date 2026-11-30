/*
 * hakios's Metal core interface (reference/hakios-xnu-kernel/components/metal/plugin/include/hakios-metal/hakios_metal.h)
 * on the lapis phone's Mali-G615: the same C calls hakios's CoreAnimation plug-in (HakiosMetalCA.m) makes of its
 * Adreno driver, answered here over liblapis_gallium's lapis_gpu_* interface (Mesa 26 panfrost over LapisGPU, with
 * hakios's AIR front end inside: AIR -> NIR -> panfrost). device_lapis_ios27_gpu_plan.md, stage G3.
 *
 * What is served, step 1: the device, buffers, .metallib libraries, compute kernels (with function constants) and
 * their resources, queues and command buffers with copy, fill and buffer-only dispatches, commit with a callback in
 * commit order, wait, status, error. Everything else answers as hakios's core answers what it does not serve: NULL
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
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

#define EXPORT __attribute__((visibility("default")))

/* --- errors --- */
static __thread char last_error[512];

static void
fail(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(last_error, sizeof(last_error), fmt, ap);
	va_end(ap);
}

#define NOT_SERVED(what) fail("%s is not served on the Mali yet (lapis G3 step 1: buffers, copy, fill, compute)", what)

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

EXPORT int
hakios_metal_library_type(hakios_metal_library *library, unsigned i)
{
	(void)library;
	(void)i;
	/* liblapis_gallium does not say a function's stage without compiling it yet (G3 step 2) */
	NOT_SERVED("a library function's type");
	return -1;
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
enum op_kind { OP_COPY, OP_FILL, OP_DISPATCH };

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
};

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
		for (unsigned i = 0; i < cb->num_ops && !cb->failed; i++) {
			struct op *o = &cb->ops[i];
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
			}
		}
		cb->fence = lapis_gpu_flush(gpu);
		pthread_mutex_unlock(&submit_lock);
	}
	pthread_mutex_lock(&cb->lock);
	cb->status = HAKIOS_METAL_SCHEDULED;
	pthread_mutex_unlock(&cb->lock);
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
	unsigned d = 0, c = 0;
	for (unsigned i = 0; cb && i < cb->num_ops; i++) {
		if (cb->ops[i].kind == OP_DISPATCH)
			d++;
		else
			c++;
	}
	if (passes)
		*passes = 0;
	if (draws)
		*draws = 0;
	if (dispatches)
		*dispatches = d;
	if (copies)
		*copies = c;
	if (clears)
		*clears = 0;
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

/* --- what step 1 does not serve: the answers hakios's core gives for what it does not serve --- */

EXPORT hakios_metal_texture *hakios_metal_texture_new(hakios_metal_device *d, unsigned t, unsigned f, unsigned w, unsigned h, unsigned u)
{ (void)d; (void)t; (void)f; (void)w; (void)h; (void)u; NOT_SERVED("a texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_compressed(hakios_metal_device *d, unsigned f, unsigned w, unsigned h, unsigned u)
{ (void)d; (void)f; (void)w; (void)h; (void)u; NOT_SERVED("a compressed texture"); return NULL; }
EXPORT unsigned hakios_metal_texture_origin(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_levels(hakios_metal_device *d, unsigned t, unsigned f, unsigned w, unsigned h,
    unsigned l, unsigned u)
{ (void)d; (void)t; (void)f; (void)w; (void)h; (void)l; (void)u; NOT_SERVED("a mipmapped texture"); return NULL; }
EXPORT unsigned hakios_metal_texture_levels(hakios_metal_texture *t) { (void)t; return 1; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_multisample(hakios_metal_device *d, unsigned f, unsigned w, unsigned h,
    unsigned s, unsigned u)
{ (void)d; (void)f; (void)w; (void)h; (void)s; (void)u; NOT_SERVED("a multisample texture"); return NULL; }
EXPORT unsigned hakios_metal_texture_samples(hakios_metal_texture *t) { (void)t; return 1; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_iosurface(hakios_metal_device *d, unsigned id, unsigned p, unsigned f,
    unsigned w, unsigned h, unsigned u)
{ (void)d; (void)id; (void)p; (void)f; (void)w; (void)h; (void)u; NOT_SERVED("an IOSurface texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_iosurface2(hakios_metal_device *d, unsigned id, unsigned p, unsigned f,
    unsigned w, unsigned h, unsigned u, uint64_t co, unsigned crb)
{ (void)d; (void)id; (void)p; (void)f; (void)w; (void)h; (void)u; (void)co; (void)crb; NOT_SERVED("a two-plane IOSurface texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_buffer(hakios_metal_buffer *b, unsigned t, unsigned f, unsigned w,
    unsigned h, unsigned u, uint64_t o, uint64_t bpr)
{ (void)b; (void)t; (void)f; (void)w; (void)h; (void)u; (void)o; (void)bpr; NOT_SERVED("a texture over a buffer"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_swizzled(hakios_metal_texture *t, unsigned r, unsigned g, unsigned b, unsigned a)
{ (void)t; (void)r; (void)g; (void)b; (void)a; NOT_SERVED("a swizzled texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_view(hakios_metal_texture *t, unsigned f, unsigned ty, unsigned bl,
    unsigned l, unsigned bs, unsigned s)
{ (void)t; (void)f; (void)ty; (void)bl; (void)l; (void)bs; (void)s; NOT_SERVED("a texture view"); return NULL; }
EXPORT int hakios_metal_texture_plan_bytes(unsigned t, unsigned f, unsigned w, unsigned h, unsigned d, unsigned l, unsigned s,
    unsigned u, uint64_t *bytes)
{ (void)t; (void)f; (void)w; (void)h; (void)d; (void)l; (void)s; (void)u; (void)bytes; NOT_SERVED("a texture's size"); return -1; }
EXPORT uint64_t hakios_metal_texture_allocated_bytes(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT unsigned hakios_metal_texture_iosurface(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT uint64_t hakios_metal_texture_resource_id(hakios_metal_texture *t) { return (uint64_t)(uintptr_t)t; }
EXPORT uint64_t hakios_metal_sampler_resource_id(hakios_metal_sampler *s) { return (uint64_t)(uintptr_t)s; }
EXPORT void hakios_metal_texture_free(hakios_metal_texture *t) { (void)t; }
EXPORT void *hakios_metal_texture_contents(hakios_metal_texture *t) { (void)t; return NULL; }
EXPORT uint64_t hakios_metal_texture_bytes_per_row(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT uint64_t hakios_metal_texture_gpu_address(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT unsigned hakios_metal_texture_width(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT unsigned hakios_metal_texture_height(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT unsigned hakios_metal_texture_format(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT unsigned hakios_metal_texture_type(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT unsigned hakios_metal_texture_usage(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT unsigned hakios_metal_texture_bytes_per_pixel(hakios_metal_texture *t) { (void)t; return 0; }
EXPORT int hakios_metal_format_block(unsigned f, unsigned *bw, unsigned *bh, unsigned *bytes)
{ (void)f; (void)bw; (void)bh; (void)bytes; NOT_SERVED("a pixel format"); return 0; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_3d(hakios_metal_device *d, unsigned f, unsigned w, unsigned h, unsigned dp, unsigned u)
{ (void)d; (void)f; (void)w; (void)h; (void)dp; (void)u; NOT_SERVED("a 3D texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_array(hakios_metal_device *d, unsigned f, unsigned w, unsigned h, unsigned l, unsigned u)
{ (void)d; (void)f; (void)w; (void)h; (void)l; (void)u; NOT_SERVED("a texture array"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_layers(hakios_metal_device *d, unsigned t, unsigned f, unsigned w, unsigned h,
    unsigned l, unsigned u)
{ (void)d; (void)t; (void)f; (void)w; (void)h; (void)l; (void)u; NOT_SERVED("a layered texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_cube(hakios_metal_device *d, unsigned f, unsigned s, unsigned u)
{ (void)d; (void)f; (void)s; (void)u; NOT_SERVED("a cube texture"); return NULL; }
EXPORT hakios_metal_texture *hakios_metal_texture_new_layered(hakios_metal_device *d, unsigned t, unsigned f, unsigned w, unsigned h,
    unsigned l, unsigned lv, unsigned u)
{ (void)d; (void)t; (void)f; (void)w; (void)h; (void)l; (void)lv; (void)u; NOT_SERVED("a layered mipmapped texture"); return NULL; }
EXPORT unsigned hakios_metal_texture_depth(hakios_metal_texture *t) { (void)t; return 1; }
EXPORT int hakios_metal_texture_replace_3d(hakios_metal_texture *t, unsigned l, unsigned x, unsigned y, unsigned z, unsigned w,
    unsigned h, unsigned d, const void *b, uint64_t bpr, uint64_t bpi)
{ (void)t; (void)l; (void)x; (void)y; (void)z; (void)w; (void)h; (void)d; (void)b; (void)bpr; (void)bpi; NOT_SERVED("texture writes"); return -1; }
EXPORT int hakios_metal_texture_read_3d(hakios_metal_texture *t, unsigned l, unsigned x, unsigned y, unsigned z, unsigned w,
    unsigned h, unsigned d, void *b, uint64_t bpr, uint64_t bpi)
{ (void)t; (void)l; (void)x; (void)y; (void)z; (void)w; (void)h; (void)d; (void)b; (void)bpr; (void)bpi; NOT_SERVED("texture reads"); return -1; }
EXPORT int hakios_metal_texture_replace(hakios_metal_texture *t, unsigned x, unsigned y, unsigned w, unsigned h, const void *b, uint64_t bpr)
{ (void)t; (void)x; (void)y; (void)w; (void)h; (void)b; (void)bpr; NOT_SERVED("texture writes"); return -1; }
EXPORT int hakios_metal_texture_read(hakios_metal_texture *t, unsigned x, unsigned y, unsigned w, unsigned h, void *b, uint64_t bpr)
{ (void)t; (void)x; (void)y; (void)w; (void)h; (void)b; (void)bpr; NOT_SERVED("texture reads"); return -1; }
EXPORT int hakios_metal_texture_replace_level(hakios_metal_texture *t, unsigned l, unsigned x, unsigned y, unsigned w, unsigned h,
    const void *b, uint64_t bpr)
{ (void)t; (void)l; (void)x; (void)y; (void)w; (void)h; (void)b; (void)bpr; NOT_SERVED("texture writes"); return -1; }
EXPORT int hakios_metal_texture_read_level(hakios_metal_texture *t, unsigned l, unsigned x, unsigned y, unsigned w, unsigned h,
    void *b, uint64_t bpr)
{ (void)t; (void)l; (void)x; (void)y; (void)w; (void)h; (void)b; (void)bpr; NOT_SERVED("texture reads"); return -1; }
EXPORT int hakios_metal_buffer_holds_region(hakios_metal_buffer *b, uint64_t o, hakios_metal_texture *t, unsigned w, unsigned h,
    unsigned d, uint64_t bpr, uint64_t bpi)
{ (void)b; (void)o; (void)t; (void)w; (void)h; (void)d; (void)bpr; (void)bpi; NOT_SERVED("texture regions"); return -1; }
EXPORT hakios_metal_sampler *hakios_metal_sampler_new(hakios_metal_device *d, const struct hakios_metal_sampler_desc *desc)
{ (void)d; (void)desc; NOT_SERVED("a sampler"); return NULL; }
EXPORT void hakios_metal_sampler_free(hakios_metal_sampler *s) { (void)s; }
EXPORT const uint32_t *hakios_metal_sampler_words(hakios_metal_sampler *s) { (void)s; return NULL; }

EXPORT hakios_metal_program *hakios_metal_program_new(hakios_metal_library *vl, const char *vs, hakios_metal_library *fl,
    const char *fs, unsigned f)
{ (void)vl; (void)vs; (void)fl; (void)fs; (void)f; NOT_SERVED("a render program"); return NULL; }
EXPORT hakios_metal_program *hakios_metal_program_new_bitcode(const void *v, size_t vn, const void *fb, size_t fn, unsigned f)
{ (void)v; (void)vn; (void)fb; (void)fn; (void)f; NOT_SERVED("a render program"); return NULL; }
EXPORT hakios_metal_program *hakios_metal_program_new_bitcode_constants(const void *v, size_t vn, const hakios_metal_constant *vc,
    unsigned vcn, const void *fb, size_t fn, const hakios_metal_constant *fc, unsigned fcn, unsigned f)
{ (void)v; (void)vn; (void)vc; (void)vcn; (void)fb; (void)fn; (void)fc; (void)fcn; (void)f; NOT_SERVED("a render program"); return NULL; }
EXPORT hakios_metal_program *hakios_metal_program_new_bitcode_linked(const void *v, size_t vn, const hakios_metal_constant *vc,
    unsigned vcn, const void *fb, size_t fn, const hakios_metal_constant *fc, unsigned fcn, const hakios_metal_linked *l,
    unsigned ln, unsigned f)
{ (void)v; (void)vn; (void)vc; (void)vcn; (void)fb; (void)fn; (void)fc; (void)fcn; (void)l; (void)ln; (void)f;
  NOT_SERVED("a render program"); return NULL; }
EXPORT hakios_metal_program *hakios_metal_program_specialize(hakios_metal_program *b, const void *fb, size_t fn,
    const hakios_metal_constant *fc, unsigned fcn, unsigned bi, const void *bytes, size_t len)
{ (void)b; (void)fb; (void)fn; (void)fc; (void)fcn; (void)bi; (void)bytes; (void)len; NOT_SERVED("a specialized program"); return NULL; }
EXPORT hakios_metal_program *hakios_metal_program_specialize_part(hakios_metal_program *b, const void *fb, size_t fn,
    const hakios_metal_constant *fc, unsigned fcn, unsigned bi, const void *bytes, const uint8_t *fold, size_t len)
{ (void)b; (void)fb; (void)fn; (void)fc; (void)fcn; (void)bi; (void)bytes; (void)fold; (void)len; NOT_SERVED("a specialized program"); return NULL; }
EXPORT int hakios_metal_function_control_bytes(const void *fb, size_t fn, const hakios_metal_constant *fc, unsigned fcn,
    unsigned bi, size_t len, uint8_t *mask)
{ (void)fb; (void)fn; (void)fc; (void)fcn; (void)bi; (void)len; (void)mask; NOT_SERVED("control bytes"); return -1; }
EXPORT unsigned hakios_metal_program_stage_words(hakios_metal_program *p, unsigned s) { (void)p; (void)s; return 0; }
EXPORT void hakios_metal_program_free(hakios_metal_program *p) { (void)p; }
EXPORT const char *hakios_metal_program_name(hakios_metal_program *p) { (void)p; return ""; }
EXPORT unsigned hakios_metal_program_resource_count(hakios_metal_program *p, unsigned s) { (void)p; (void)s; return 0; }
EXPORT int hakios_metal_program_resource(hakios_metal_program *p, unsigned s, unsigned i, unsigned *k, unsigned *x, unsigned *b)
{ (void)p; (void)s; (void)i; (void)k; (void)x; (void)b; return -1; }
EXPORT int hakios_metal_program_set_vertex_attribute(hakios_metal_program *p, unsigned i, unsigned f, unsigned o, unsigned b)
{ (void)p; (void)i; (void)f; (void)o; (void)b; NOT_SERVED("a vertex descriptor"); return -1; }
EXPORT int hakios_metal_program_set_vertex_layout(hakios_metal_program *p, unsigned b, unsigned s, unsigned f, unsigned r)
{ (void)p; (void)b; (void)s; (void)f; (void)r; NOT_SERVED("a vertex descriptor"); return -1; }
EXPORT void hakios_metal_program_set_blend(hakios_metal_program *p, int e, unsigned ro, unsigned ao, unsigned sr, unsigned dr,
    unsigned sa, unsigned da, unsigned m)
{ (void)p; (void)e; (void)ro; (void)ao; (void)sr; (void)dr; (void)sa; (void)da; (void)m; }
EXPORT int hakios_metal_program_set_samples(hakios_metal_program *p, unsigned s) { (void)p; return s == 1 ? 0 : -1; }
EXPORT int hakios_metal_program_set_blend_at(hakios_metal_program *p, unsigned i, int e, unsigned ro, unsigned ao, unsigned sr,
    unsigned dr, unsigned sa, unsigned da, unsigned m)
{ (void)p; (void)i; (void)e; (void)ro; (void)ao; (void)sr; (void)dr; (void)sa; (void)da; (void)m; return -1; }
EXPORT unsigned hakios_metal_program_color_writes(hakios_metal_program *p) { (void)p; return 0; }

EXPORT int hakios_metal_cb_draw(hakios_metal_cb *cb, hakios_metal_program *p, const struct hakios_metal_render_pass *pass,
    const struct hakios_metal_viewport *v, const struct hakios_metal_scissor *s, unsigned prim, unsigned vs, unsigned vc,
    unsigned ic, hakios_metal_buffer *const *vb, const uint64_t *vo, unsigned vn, hakios_metal_buffer *const *fb,
    const uint64_t *fo, unsigned fn)
{ (void)p; (void)pass; (void)v; (void)s; (void)prim; (void)vs; (void)vc; (void)ic; (void)vb; (void)vo; (void)vn; (void)fb;
  (void)fo; (void)fn; return cb ? refuse(cb, "a draw is not served on the Mali yet") : -1; }
EXPORT int hakios_metal_cb_draw2(hakios_metal_cb *cb, hakios_metal_program *p, const struct hakios_metal_render_pass *pass,
    const struct hakios_metal_viewport *v, const struct hakios_metal_scissor *s, unsigned prim, unsigned vs, unsigned vc,
    unsigned ic, hakios_metal_buffer *const *vb, const uint64_t *vo, unsigned vn, hakios_metal_buffer *const *fb,
    const uint64_t *fo, unsigned fn, hakios_metal_texture *const *ft, unsigned ftn, hakios_metal_sampler *const *fsm, unsigned fsn)
{ (void)p; (void)pass; (void)v; (void)s; (void)prim; (void)vs; (void)vc; (void)ic; (void)vb; (void)vo; (void)vn; (void)fb;
  (void)fo; (void)fn; (void)ft; (void)ftn; (void)fsm; (void)fsn; return cb ? refuse(cb, "a draw is not served on the Mali yet") : -1; }
EXPORT int hakios_metal_cb_draw3(hakios_metal_cb *cb, hakios_metal_program *p, const struct hakios_metal_render_pass *pass,
    const struct hakios_metal_viewport *v, const struct hakios_metal_scissor *s, unsigned prim, unsigned vs, unsigned vc,
    unsigned ic, unsigned bi, hakios_metal_buffer *const *vb, const uint64_t *vo, unsigned vn, hakios_metal_buffer *const *fb,
    const uint64_t *fo, unsigned fn, hakios_metal_texture *const *ft, unsigned ftn, hakios_metal_sampler *const *fsm, unsigned fsn)
{ (void)p; (void)pass; (void)v; (void)s; (void)prim; (void)vs; (void)vc; (void)ic; (void)bi; (void)vb; (void)vo; (void)vn; (void)fb;
  (void)fo; (void)fn; (void)ft; (void)ftn; (void)fsm; (void)fsn; return cb ? refuse(cb, "a draw is not served on the Mali yet") : -1; }
EXPORT int hakios_metal_cb_draw_indexed(hakios_metal_cb *cb, hakios_metal_program *p, const struct hakios_metal_render_pass *pass,
    const struct hakios_metal_viewport *v, const struct hakios_metal_scissor *s, unsigned prim, unsigned icount, unsigned itype,
    hakios_metal_buffer *ib, uint64_t io, unsigned ic, int bv, unsigned bi, hakios_metal_buffer *const *vb, const uint64_t *vo,
    unsigned vn, hakios_metal_buffer *const *fb, const uint64_t *fo, unsigned fn, hakios_metal_texture *const *ft, unsigned ftn,
    hakios_metal_sampler *const *fsm, unsigned fsn)
{ (void)p; (void)pass; (void)v; (void)s; (void)prim; (void)icount; (void)itype; (void)ib; (void)io; (void)ic; (void)bv; (void)bi;
  (void)vb; (void)vo; (void)vn; (void)fb; (void)fo; (void)fn; (void)ft; (void)ftn; (void)fsm; (void)fsn;
  return cb ? refuse(cb, "a draw is not served on the Mali yet") : -1; }
EXPORT void hakios_metal_cb_set_vertex_textures(hakios_metal_cb *cb, hakios_metal_texture *const *t, unsigned tn,
    hakios_metal_sampler *const *s, unsigned sn)
{ (void)cb; (void)t; (void)tn; (void)s; (void)sn; }
EXPORT int hakios_metal_cb_clear(hakios_metal_cb *cb, const struct hakios_metal_render_pass *pass)
{ (void)pass; return cb ? refuse(cb, "a clear pass is not served on the Mali yet") : -1; }
EXPORT int hakios_metal_cb_blit(hakios_metal_cb *cb, hakios_metal_texture *f, unsigned fl, unsigned sx, unsigned sy, unsigned sw,
    unsigned sh, hakios_metal_texture *t, unsigned tl, unsigned dx, unsigned dy, unsigned dw, unsigned dh, int lin)
{ (void)f; (void)fl; (void)sx; (void)sy; (void)sw; (void)sh; (void)t; (void)tl; (void)dx; (void)dy; (void)dw; (void)dh; (void)lin;
  return cb ? refuse(cb, "a texture blit is not served on the Mali yet") : -1; }
EXPORT int hakios_metal_cb_blit_rotated(hakios_metal_cb *cb, hakios_metal_texture *f, hakios_metal_texture *t, unsigned r)
{ (void)f; (void)t; (void)r; return cb ? refuse(cb, "a rotated blit is not served on the Mali yet") : -1; }
EXPORT int hakios_metal_cb_generate_mipmaps(hakios_metal_cb *cb, hakios_metal_texture *t)
{ (void)t; return cb ? refuse(cb, "mipmap generation is not served on the Mali yet") : -1; }
EXPORT int hakios_metal_cb_dispatch_indirect(hakios_metal_cb *cb, hakios_metal_kernel *k, hakios_metal_buffer *a, uint64_t ao,
    const unsigned th[3], hakios_metal_buffer *const *b, const uint64_t *o, unsigned n, hakios_metal_texture *const *t,
    unsigned tn, hakios_metal_sampler *const *s, unsigned sn)
{ (void)k; (void)a; (void)ao; (void)th; (void)b; (void)o; (void)n; (void)t; (void)tn; (void)s; (void)sn;
  return cb ? refuse(cb, "an indirect dispatch is not served on the Mali yet") : -1; }
EXPORT void hakios_metal_cb_set_indirect(hakios_metal_cb *cb, hakios_metal_buffer *a, uint64_t o) { (void)cb; (void)a; (void)o; }
EXPORT void hakios_metal_cb_set_threadgroup_length(hakios_metal_cb *cb, unsigned l) { (void)cb; (void)l; }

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
