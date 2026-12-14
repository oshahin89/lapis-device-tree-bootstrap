/*
 * usipdump: copies Android's speech-parameter shared memory (/dev/usip, the modem's "USIP" EMI, MD 0x4a500000 in
 * the CCCI runtime data) to a file, read only. Android's audio HAL (SpeechExtMemUSIP, audio.primary.mt6878.so)
 * writes the call's speech enhancement parameters there at each call start: header at 0..0x20 (0x0a) and
 * 0xc20/0xc24, parameters from 0x4000 (region 0xbfe0 bytes). Only speech tuning data, no call content.
 * Static aarch64 build: aarch64-linux-gnu-gcc -static -O2 -o usipdump usipdump.c
 * Use (root, Android, right after a call): usipdump /sdcard/Download/usip.bin
 */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	const char *out = argc > 1 ? argv[1] : "/sdcard/Download/usip.bin";
	uint64_t sz = 0;
	int fd = open("/dev/usip", O_RDWR);

	if (fd < 0) {
		perror("open /dev/usip");
		return 1;
	}
	if (ioctl(fd, 0xc00844f0u, &sz) < 0) {
		perror("ioctl (size)");
		sz = 0;
	}
	printf("usip: size from the driver %#llx\n", (unsigned long long)sz);
	size_t len = 0x30000;
	if (sz >= 0x30000 && sz <= 0x100000) {
		len = (size_t)sz;
	}
	uint8_t *p = mmap(NULL, len, PROT_READ, MAP_SHARED, fd, 0);
	if (p == MAP_FAILED) {
		perror("mmap");
		return 1;
	}
	FILE *f = fopen(out, "wb");
	if (f == NULL) {
		perror(out);
		return 1;
	}
	size_t n = fwrite(p, 1, len, f);
	fclose(f);
	printf("usip: %zu bytes to %s; head %02x %02x, 0xc20 %08x 0xc24 %08x, 0x4000: %02x %02x %02x %02x\n", n, out,
	    p[0], p[1], *(uint32_t *)(p + 0xc20), *(uint32_t *)(p + 0xc24), p[0x4000], p[0x4001], p[0x4002], p[0x4003]);
	return 0;
}
