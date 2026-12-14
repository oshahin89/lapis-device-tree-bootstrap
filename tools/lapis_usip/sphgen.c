/*
 * sphgen: runs Android's own speech parameter parser (/vendor/lib64/libspeechparser_vendor.so, getParamBuffer, as
 * audio.primary.mt6878.so's SpeechParserGen95 does) and saves the parameter blob the modem expects for a call, for
 * the earpiece and the speaker at each volume step. Read only: it reads /vendor/etc/audio_param XML through the
 * library and the modem version from /dev/ccci_raw_audio (u16 at +0x78). Writes sph_<out>_v<N>.bin to the given dir.
 * Built for bionic without the NDK (own _start + __libc_init, stub libc/libdl): see build_sphgen.sh.
 */
#include <stddef.h>
#include <stdint.h>

typedef struct { void *b, *e, *c; } vec_t;                     /* libc++ std::vector<audio_devices_t> */
struct attr {                                                   /* SpeechParserAttribute (getParamBuffer's log) */
	vec_t in, out;                                          /* 0x00, 0x18 */
	uint32_t idx_volume, scenario, feature_on;              /* 0x30, 0x34, 0x38 */
	uint16_t tty;                                           /* 0x3c */
	uint8_t cust_type, ipc_path, extra_mode, memory_idx;    /* 0x3e..0x41 */
	uint8_t pad[0x1000];        /* room: the library's layout is only known to 0x41 */
};
struct databuf { uint32_t memory_size, data_size; void *addr; };

extern int dprintf(int, const char *, ...);
#define printf(...) dprintf(1, __VA_ARGS__)      /* unbuffered: seen even if the library crashes */
extern int snprintf(char *, size_t, const char *, ...);
extern void *fopen(const char *, const char *);
extern size_t fwrite(const void *, size_t, size_t, void *);
extern int fclose(void *);
extern void *malloc(size_t);
extern void *memset(void *, int, size_t);
extern int open(const char *, int, ...);
extern void *mmap(void *, size_t, int, int, int, long);
extern int atoi(const char *);
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern char *dlerror(void);
extern void __libc_init(void *, void (*)(void), int (*)(int, char **, char **), const void *) __attribute__((noreturn));

static int
mdver(void)
{
	int fd = open("/dev/ccci_raw_audio", 2);
	uint8_t *p;

	if (fd < 0) {
		printf("sphgen: no /dev/ccci_raw_audio\n");
		return -1;
	}
	p = mmap(0, 0xd000, 1, 1, fd, 0);
	if (p == (void *)-1) {
		printf("sphgen: mmap ccci_raw_audio failed\n");
		return -1;
	}
	return *(uint16_t *)(p + 0x78);
}

int
main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : "/sdcard/Download";
	int ver = argc > 2 ? atoi(argv[2]) : mdver();
	void *h = dlopen("/vendor/lib64/libspeechparser_vendor.so", 2);
	int (*get)(void *, struct attr *, struct databuf *);
	int (*setkv)(void *, const struct databuf *);       /* the first argument is not used (as getParamBuffer) */
	static uint32_t in_dev = 0x80000004u, out_dev;
	char kv[96], name[200];

	printf("sphgen: modem speech version %#x\n", ver);
	if (h == 0) {
		printf("sphgen: dlopen: %s\n", dlerror());
		return 1;
	}
	get = dlsym(h, "getParamBuffer");
	setkv = dlsym(h, "setKeyValuePair");
	if (get == 0 || setkv == 0) {
		printf("sphgen: dlsym failed\n");
		return 1;
	}
	if (ver >= 0) {
		struct databuf s;
		int n = snprintf(kv, sizeof(kv), "SPEECH_PARSER_SET_PARAM,MDVERSION=%d", ver);
		s.memory_size = sizeof(kv);
		s.data_size = (uint32_t)n;
		s.addr = kv;
		printf("sphgen: setKeyValuePair(%s) -> %d\n", kv, setkv(0, &s));
	}
	for (int o = 0; o < 2; o++) {
		out_dev = o ? 2u : 1u;          /* AUDIO_DEVICE_OUT_EARPIECE, _SPEAKER */
		for (int v = 0; v <= 6; v++) {
			struct attr a;
			struct databuf b;

			memset(&a, 0, sizeof(a));
			a.in.b = &in_dev; a.in.e = a.in.c = &in_dev + 1;
			a.out.b = &out_dev; a.out.e = a.out.c = &out_dev + 1;
			a.idx_volume = (uint32_t)v;
			b.memory_size = 0x10000;
			b.data_size = 0;
			b.addr = malloc(0x10000);
			memset(b.addr, 0, 0x10000);
			int r = get(0, &a, &b);
			snprintf(name, sizeof(name), "%s/sph_%s_v%d.bin", dir, o ? "spk" : "rcv", v);
			void *f = fopen(name, "wb");
			if (f) {
				fwrite(b.addr, 1, b.data_size, f);
				fclose(f);
			}
			printf("sphgen: %s volume %d: ret %d, %u bytes -> %s\n", o ? "speaker" : "earpiece", v, r,
			    b.data_size, name);
		}
	}
	return 0;
}

__attribute__((used)) const void *structors[6];

__attribute__((naked, used)) void
_start(void)
{
	__asm__ volatile("mov x0, sp\n mov x1, xzr\n adrp x2, main\n add x2, x2, :lo12:main\n"
	    "adrp x3, structors\n add x3, x3, :lo12:structors\n b __libc_init\n");
}
