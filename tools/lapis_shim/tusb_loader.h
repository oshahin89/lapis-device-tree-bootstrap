/*
 * USB loader: a small fastboot-protocol server on the bulk pair the shim
 * already enumerates.  The host downloads a SWEETXNU payload into RAM with
 * "download:<size>" and starts it with "oem run"; the shim then hands the
 * payload to loader_boot_at() exactly as the appended-payload path does.
 *
 * This is the command channel of the HakiOS loader (arch/arm64/boot/src/
 * usb.c and commands.c), reduced to what booting iOS on lapis needs.  It
 * speaks the stock fastboot protocol, so `fastboot stage FILE` and
 * `fastboot oem run` work, and tools/lapis_usb_echo.py --stage/--run is a
 * host that needs no udev rule changes.
 */
#ifdef LAPIS_USB_LOADER
#include "loader.h"

/* System RAM below the kernel window (phys_base is 0x140000000): the LK
 * android ramdisk ends at 0x69b80000 and this 256 MiB bank is free. */
#define STAGE_BASE	0x90000000UL
#define STAGE_LIMIT	0x4000000UL	/* 64 MiB, also getvar:max-download-size */
#define LOAD_CHUNK	0x10000UL	/* one QMU GPD per 64 KiB of download */

static uint8_t load_cmd[512] __attribute__((aligned(64)));
static uint8_t load_reply[64] __attribute__((aligned(64)));

static int load_starts(const char *s, const char *prefix)
{
	while (*prefix)
		if (*s++ != *prefix++)
			return 0;
	return 1;
}

static int load_streq(const char *a, const char *b)
{
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return *a == *b;
}

static int load_hex(const char *s, uint64_t *value)
{
	uint64_t v = 0;
	unsigned digits = 0;
	for (; *s; s++) {
		unsigned d;
		if (*s >= '0' && *s <= '9')
			d = (unsigned)(*s - '0');
		else if (*s >= 'a' && *s <= 'f')
			d = (unsigned)(*s - 'a' + 10);
		else if (*s >= 'A' && *s <= 'F')
			d = (unsigned)(*s - 'A' + 10);
		else
			return 0;
		if (v > (UINT64_MAX >> 4))
			return 0;
		v = (v << 4) | d;
		digits++;
	}
	*value = v;
	return digits != 0;
}

static int load_tx(const uint8_t *data, uint32_t length, uint64_t deadline)
{
	write_control(QMU_EVENTS, TX_DONE_EVENT);
	if (!bulk_queue(TX_QUEUE, TX_QUEUE_HIGH, bulk_tx, (uintptr_t)data, 0, length))
		return 0;
	return bulk_wait(bulk_tx, TX_DONE_EVENT, TX_QUEUE_ERRORS, deadline);
}

static int load_reply_str(const char *code, const char *text, uint64_t deadline)
{
	uint32_t n = 0;
	while (*code && n < sizeof(load_reply) - 1)
		load_reply[n++] = (uint8_t)*code++;
	while (*text && n < sizeof(load_reply) - 1)
		load_reply[n++] = (uint8_t)*text++;
	return load_tx(load_reply, n, deadline);
}

static int load_reply_data(uint32_t total, uint64_t deadline)
{
	static const char hex[] = "0123456789abcdef";
	char msg[13] = "DATA00000000";
	for (unsigned i = 0; i < 8; i++)
		msg[4 + i] = hex[(total >> (28 - 4 * i)) & 0xf];
	return load_tx((const uint8_t *)msg, 12, deadline);
}

static int load_rx(uintptr_t buffer, uint32_t capacity, uint64_t deadline,
    uint32_t *length)
{
	write_control(QMU_EVENTS, RX_DONE_EVENT);
	if (!bulk_queue(RX_QUEUE, RX_QUEUE_HIGH, bulk_rx, buffer, capacity, 0))
		return 0;
	if (!bulk_wait(bulk_rx, RX_DONE_EVENT, RX_QUEUE_ERRORS, deadline))
		return 0;
	*length = bulk_rx[0].length & 0xfffffu;
	return 1;
}

/* 1 = keep serving, 2 = boot the staged payload, 3 = reboot, 0 = link lost */
static int load_command(char *cmd, uint64_t frequency, uint64_t *staged)
{
	if (load_starts(cmd, "getvar:")) {
		const char *var = cmd + 7;
		uint64_t deadline = ticks() + frequency * 5;
		if (load_streq(var, "product"))
			return load_reply_str("OKAY", "lapis", deadline);
		if (load_streq(var, "version"))
			return load_reply_str("OKAY", "0.5", deadline);
		if (load_streq(var, "max-download-size"))
			return load_reply_str("OKAY", "0x4000000", deadline);
		if (load_streq(var, "serialno"))
			return load_reply_str("OKAY", "LAPIS0001", deadline);
		return load_reply_str("OKAY", "", deadline);
	}
	if (load_starts(cmd, "download:")) {
		uint64_t total;
		*staged = 0;	/* a failed download must not leave a stale payload bootable */
		if (!load_hex(cmd + 9, &total) || !total || total > STAGE_LIMIT)
			return load_reply_str("FAIL", "bad size", ticks() + frequency * 5);
		if (!load_reply_data((uint32_t)total, ticks() + frequency * 5))
			return 0;
		uint64_t got = 0;
		uint64_t rx_deadline = ticks() + frequency * 120;
		while (got < total) {
			uint32_t want = total - got > LOAD_CHUNK ?
			    LOAD_CHUNK : (uint32_t)(total - got);
			uint32_t length;
			if (!load_rx(STAGE_BASE + got, want, rx_deadline, &length)) {
				load_reply_str("FAIL", "short download", ticks() + frequency * 5);
				return 0;
			}
			if (!length)
				break;
			got += length;
			rx_deadline = ticks() + frequency * 30;
		}
		if (got != total) {
			*staged = 0;
			return load_reply_str("FAIL", "short download", ticks() + frequency * 5);
		}
		*staged = total;
		con_hex("LAPIS USB staged bytes", total);
		return load_reply_str("OKAY", "", ticks() + frequency * 5);
	}
	if (load_starts(cmd, "oem run")) {
		if (!*staged)
			return load_reply_str("FAIL", "nothing staged", ticks() + frequency * 5);
		const char *bad = loader_check_at(STAGE_BASE, *staged);
		if (bad)
			return load_reply_str("FAIL", bad, ticks() + frequency * 5);
		if (!load_reply_str("OKAY", "", ticks() + frequency * 5))
			return 0;
		return 2;
	}
	if (load_starts(cmd, "reboot")) {
		if (!load_reply_str("OKAY", "", ticks() + frequency * 5))
			return 0;
		return 3;
	}
	if (load_starts(cmd, "flash:") || load_starts(cmd, "erase:"))
		return load_reply_str("FAIL", "read-only loader", ticks() + frequency * 5);
	return load_reply_str("FAIL", "unknown command", ticks() + frequency * 5);
}

static void usb_loader(uint64_t frequency, void (*prepare_boot)(void))
{
	if (!bulk_begin())
		return;
	uint64_t staged = 0;

	con_str("LAPIS USB", "fastboot loader ready: download:<size>, oem run");
	for (;;) {
		uint32_t length;
		uint64_t deadline = ticks() + frequency * 300;
		if (!load_rx((uintptr_t)load_cmd, sizeof(load_cmd), deadline, &length)) {
			con_str("LAPIS USB", "loader command wait ended");
			break;
		}
		if (!length)
			continue;
		if (length >= sizeof(load_cmd))
			length = sizeof(load_cmd) - 1;
		while (length && !load_cmd[length - 1])
			length--;	/* tolerate a host that NUL-terminates */
		if (!length)
			continue;
		load_cmd[length] = 0;
		con_hex("LAPIS USB command bytes", length);
		int status = load_command((char *)load_cmd, frequency, &staged);
		if (status == 0)
			break;
		if (status == 2) {
			/* Let usbfs return the OKAY IN transfer before disconnect,
			 * then leave USB as LK had it for the kernel. */
			uint64_t drained = ticks();
			while (ticks() - drained < frequency)
				;
			bulk_quiet(frequency);
			usb_restore_link();
			usb_restore_ippc();
			con_hex("LAPIS USB loader boots", staged);
			if (prepare_boot)
				prepare_boot();
			const char *why = loader_boot_at(STAGE_BASE, staged);
			con_str("LAPIS USB loader", why);
			return;
		}
		if (status == 3) {
			uint64_t drained = ticks();
			while (ticks() - drained < frequency)
				;
			bulk_quiet(frequency);
			usb_restore_ippc();
#ifdef LAPIS_DUAL_PROBE
			dual_reboot();
#else
			for (;;)
				__asm__ volatile("wfe");
#endif
		}
	}
	bulk_end(frequency, (uint32_t)staged, 0);
}
#endif
