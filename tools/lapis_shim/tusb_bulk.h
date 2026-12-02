/* One bounded USB2 bulk echo or the bulk transport of the USB loader, using
 * MTU3's extended QMU descriptors. Register and descriptor layouts are
 * documented by the Linux MTU3 driver. */
#define TX_EP1_CSR	(MTU3_MAC + 0x110)
#define RX_EP1_CSR	(MTU3_MAC + 0x210)
#define TX_QUEUE	(MTU3_MAC + 0x510)
#define RX_QUEUE	(MTU3_MAC + 0x610)
#define TX_QUEUE_HIGH	(MTU3_MAC + 0x484)
#define RX_QUEUE_HIGH	(MTU3_MAC + 0x4c4)
#define QMU_FORMAT	(MTU3_MAC + 0x428)
#define QMU_EVENTS	(MTU3_MAC + 0x700)
#define QMU_EVENT_SET	(MTU3_MAC + 0x708)
#define TX_QUEUE_ERRORS	(MTU3_MAC + 0x780)
#define RX_QUEUE_ERRORS	(MTU3_MAC + 0x7c0)
#define EP1_QUEUE_ERRORS	0x00020002u
#define QMU_ACTIVE	(1u << 15)
#define QMU_STOP	(1u << 2)
#define QMU_START	1u
#define GPD_OWN		1u
#define GPD_INTERRUPT	(1u << 7)
#define BULK_PACKET	512u
#define RX_DONE_EVENT	(1u << 17)
#define TX_DONE_EVENT	(1u << 1)

struct bulk_descriptor {
	uint32_t flags;
	uint32_t next;
	uint32_t buffer;
	uint32_t length;
};
_Static_assert(sizeof(struct bulk_descriptor) == 16, "MTU3 GPD layout");
static volatile struct bulk_descriptor bulk_rx[2] __attribute__((aligned(64)));
static volatile struct bulk_descriptor bulk_tx[2] __attribute__((aligned(64)));
static volatile uint8_t bulk_buffer[BULK_PACKET] __attribute__((aligned(64)));
extern char _bss_start[], _bss_end[];

static int bulk_region_valid(uintptr_t address, unsigned size)
{
	return address >= (uintptr_t)_bss_start && address + size <= (uintptr_t)_bss_end &&
	    address + size - 1 <= UINT32_MAX;
}

static int bulk_queue(uintptr_t queue, uintptr_t high,
    volatile struct bulk_descriptor *gpd, uintptr_t buffer,
    uint32_t receive_limit, uint32_t length)
{
	/* Restart at gpd[0] for every transfer: START is ignored while the
	 * queue is active, and after a completed transfer the hardware points
	 * at the software-owned sentinel. Stop first so the start address
	 * below takes effect (the Linux driver stops an active queue before
	 * re-arming it). */
	if (read_status(queue) & QMU_ACTIVE) {
		write_control(queue, QMU_STOP);
		for (unsigned i = 0; i < 100000 && (read_status(queue) & QMU_ACTIVE); i++)
			;
		if (read_status(queue) & QMU_ACTIVE) {
			con_str("LAPIS USB", "QMU stop timed out");
			return 0;
		}
	}
	gpd[1].flags = 0; /* Software-owned sentinel stops the queue. */
	gpd[0].flags = receive_limit << 12;
	gpd[0].next = (uint32_t)(uintptr_t)&gpd[1];
	gpd[0].buffer = (uint32_t)buffer;
	gpd[0].length = length;
	__asm__ volatile("dsb sy" ::: "memory");
	gpd[0].flags |= GPD_INTERRUPT | GPD_OWN;
	__asm__ volatile("dsb sy" ::: "memory");
	write_control(high, read_status(high) & ~0xfu);
	write_control(queue + 4, (uint32_t)(uintptr_t)gpd);
	/* Linux re-enables the endpoint DMA request on every QMU start; do the
	 * same so a completed one-shot ring cannot leave it clear. */
	write_control(gpd == bulk_tx ? TX_EP1_CSR : RX_EP1_CSR,
	    read_status(gpd == bulk_tx ? TX_EP1_CSR : RX_EP1_CSR) | (1u << 29));
	write_control(queue, QMU_START);
	return 1;
}

static int bulk_wait(volatile struct bulk_descriptor *gpd,
    uint32_t event, uintptr_t errors, uint64_t deadline)
{
	while (ticks() < deadline) {
		if ((read_status(USB2_EVENTS) & USB_BUS_RESET) ||
		    (read_status(errors) & EP1_QUEUE_ERRORS))
			return 0;
		if ((read_status(QMU_EVENTS) & event) && !(gpd->flags & GPD_OWN)) {
			__asm__ volatile("dsb sy" ::: "memory");
			return 1;
		}
	}
	return 0;
}

#ifdef LAPIS_USB_GETVAR
static uint32_t bulk_response(uint32_t length)
{
	static const char request[] = "getvar:product";
	static const char product[] = "OKAYlapis";
	static const char unsupported[] = "FAILunsupported command";
	unsigned matched = 0;
	if (length == sizeof(request) - 1) {
		while (matched < length && bulk_buffer[matched] == (uint8_t)request[matched])
			matched++;
	}
	int accepted = matched == sizeof(request) - 1;
	const char *reply = accepted ? product : unsupported;
	uint32_t size = accepted ? sizeof(product) - 1 : sizeof(unsupported) - 1;
	for (uint32_t i = 0; i < size; i++)
		bulk_buffer[i] = (uint8_t)reply[i];
	con_str("LAPIS USB", accepted ? "getvar product accepted" : "unsupported command rejected");
	return size;
}
#endif

/* Shared endpoint setup for the echo and the loader. */
static int bulk_begin(void)
{
	uint64_t sctlr;
	__asm__ volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
	if ((sctlr & 5u) || !bulk_region_valid((uintptr_t)bulk_rx, sizeof(bulk_rx)) ||
	    !bulk_region_valid((uintptr_t)bulk_tx, sizeof(bulk_tx)) ||
	    !bulk_region_valid((uintptr_t)bulk_buffer, sizeof(bulk_buffer)) ||
	    (read_status(MTU3_IPPC + 0xa4) >> 16) < 0x1003u ||
	    (read_status(MTU3_IPPC + 0x28) & 0xffu) ||
	    ((read_status(RX_QUEUE) | read_status(TX_QUEUE)) & QMU_ACTIVE)) {
		con_str("LAPIS USB", "bulk skipped: unsupported DMA or endpoint state");
		return 0;
	}
	/* This USB2 IP shares its FIFO. Use one 512-byte slot in each of
	 * the two halves, leaving the first 64 bytes reserved for EP0. */
	uint32_t fifo_half = ((read_status(MTU3_MAC + 0xc08) / BULK_PACKET) / 2) * BULK_PACKET;
	if (fifo_half < BULK_PACKET || (64 + fifo_half) / 16 > 0x1fffu ||
	    (read_status(USB_DEVICE_CONF) & 7u) != 3u) {
		con_str("LAPIS USB", "bulk skipped: unexpected FIFO size or link speed");
		return 0;
	}
	/* A zero CSR1 selects bulk, one slot, and one packet per interval. */
	write_control(TX_EP1_CSR + 4, 0);
	write_control(RX_EP1_CSR + 4, 0);
	write_control(TX_EP1_CSR + 8, (9u << 16) | (64u / 16));
	write_control(RX_EP1_CSR + 8, (9u << 16) | ((64u + fifo_half) / 16));
	write_control(TX_EP1_CSR, (1u << 29) | BULK_PACKET);
	write_control(RX_EP1_CSR, (1u << 29) | BULK_PACKET);
	write_control(QMU_FORMAT, UINT32_MAX);
	write_control(TX_QUEUE_ERRORS, EP1_QUEUE_ERRORS);
	write_control(RX_QUEUE_ERRORS, EP1_QUEUE_ERRORS);
	write_control(QMU_EVENTS, TX_DONE_EVENT | RX_DONE_EVENT);
	write_control(QMU_EVENT_SET, TX_DONE_EVENT | RX_DONE_EVENT);
	return 1;
}

/* Disconnect and quiesce the queues; the caller reports the counters. */
static void bulk_quiet(uint64_t frequency)
{
	write_control(USB2_POWER, read_status(USB2_POWER) & ~USB_SOFT_CONN);
	write_control(TX_QUEUE, QMU_STOP);
	write_control(RX_QUEUE, QMU_STOP);
	uint64_t stop_deadline = ticks() + frequency / 100;
	while (((read_status(TX_QUEUE) | read_status(RX_QUEUE)) & QMU_ACTIVE) &&
	    ticks() < stop_deadline) {
	}
}

static void bulk_end(uint64_t frequency, uint32_t rx_bytes, uint32_t tx_bytes)
{
	uint32_t events = read_status(QMU_EVENTS);
	bulk_quiet(frequency);
	uint32_t active = (read_status(TX_QUEUE) | read_status(RX_QUEUE)) & QMU_ACTIVE;
	con_hex2("LAPIS USB", "bulk RX bytes=", rx_bytes, " TX bytes=", tx_bytes);
	con_hex2("LAPIS USB", "bulk QMU events=", events, " active=", active);
	con_hex2("LAPIS USB", "bulk RX errors=", read_status(RX_QUEUE_ERRORS),
	    " TX errors=", read_status(TX_QUEUE_ERRORS));
	if (active) {
		con_str("LAPIS USB", "bulk did not stop: asserting reset");
		/* Only called after we temporarily released the global reset. */
		write_control(IP_RESET, read_status(IP_RESET) | SOFTWARE_RESET);
#ifdef LAPIS_DUAL_PROBE
		dual_power_reboot();
#else
		for (;;)
			__asm__ volatile("wfe");
#endif
	}
}

#ifndef LAPIS_USB_LOADER
static void probe_bulk(uint64_t frequency)
{
	if (!bulk_begin())
		return;
	uint64_t deadline = ticks() + frequency * 8;
	if (!bulk_queue(RX_QUEUE, RX_QUEUE_HIGH, bulk_rx, (uintptr_t)bulk_buffer, BULK_PACKET, 0))
		return;
	int received = bulk_wait(bulk_rx, RX_DONE_EVENT, RX_QUEUE_ERRORS, deadline);
	uint32_t length = bulk_rx[0].length & 0xfffffu;
	int transmitted = 0;
	uint32_t reply_length = 0;
	if (received && length && length <= BULK_PACKET) {
		reply_length = length;
#ifdef LAPIS_USB_GETVAR
		reply_length = bulk_response(length);
#endif
		if (!bulk_queue(TX_QUEUE, TX_QUEUE_HIGH, bulk_tx, (uintptr_t)bulk_buffer, 0, reply_length))
			return;
		transmitted = bulk_wait(bulk_tx, TX_DONE_EVENT, TX_QUEUE_ERRORS, deadline);
	}
	if (transmitted) {
		/* Let usbfs return the completed IN transfer before disconnect. */
		uint64_t drained = ticks();
		while (ticks() - drained < frequency &&
		    !(read_status(USB2_EVENTS) & USB_BUS_RESET)) {
		}
	}
	bulk_end(frequency, received ? length : 0, transmitted ? reply_length : 0);
}
#endif /* !LAPIS_USB_LOADER */
