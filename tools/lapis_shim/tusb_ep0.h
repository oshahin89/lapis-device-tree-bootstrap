/* Private USB2 enumeration test, included by tusb.c after its MMIO helpers.
 * Register offsets and CSR semantics are from the Linux MTU3 driver.
 * 1209:0001 is a shared, non-unique pid.codes ID for in-house tests only. */
#define EP0_CSR		(MTU3_MAC + 0x100)
#define EP_EVENTS	(MTU3_MAC + 0x080)
#define EP_EVENT_ENABLE	(MTU3_MAC + 0x088)
#define EP0_RX_COUNT	(MTU3_MAC + 0x108)
#define EP0_FIFO	(MTU3_MAC + 0x300)
#define USB_DEVICE_CONF	(MTU3_MAC + 0x800)
#define USB_MISC	(MTU3_MAC + 0xc84)
#define USB3_CONFIG	(MTU3_MAC + 0x141c)
#define USB2_POWER	(MTU3_MAC + 0x2404)
#define USB2_EVENTS	(MTU3_MAC + 0x241c)

#define EP0_SETUP	(1u << 17)
#define EP0_TX_READY	(1u << 18)
#define EP0_TX_DIR	(1u << 20)
#define EP0_END		(1u << 19)
#define EP0_STALL	(1u << 25)
#define EP0_STALL_SENT	(1u << 22)
#define EP0_FIFO_FULL	(1u << 23)
#define EP0_IRQ		1u
#define EP0_SETUP_END	(1u << 16)
#define EP0_WRITE_MASK	~((1u << 16) | EP0_SETUP | EP0_STALL_SENT)
#define USB_BUS_RESET	(1u << 2)
#define USB_SOFT_CONN	(1u << 6)
#define USB_HS_ENABLE	(1u << 5)
#define USB_ADDRESS	(0x7fu << 24)

#ifndef LAPIS_USB_ENTRY_MARKER
#include "tusb_bulk.h"
#endif
#ifdef LAPIS_USB_LOADER
#include "tusb_loader.h"
#endif

struct ep0_trace_entry {
	const char *event;
	uint32_t first;
	uint32_t second;
};

struct ep0_trace {
	struct ep0_trace_entry entries[24];
	unsigned used;
};

static void ep0_trace_add(struct ep0_trace *trace, const char *event,
    uint32_t first, uint32_t second)
{
	if (trace->used < sizeof(trace->entries) / sizeof(trace->entries[0])) {
		trace->entries[trace->used++] = (struct ep0_trace_entry){ event, first, second };
	}
}

static void ep0_reply(const uint8_t *bytes, unsigned len, uint32_t csr)
{
	write_control(EP0_CSR, (csr & EP0_WRITE_MASK) | EP0_SETUP | EP0_TX_DIR);
	/* Responses fit in a single packet. Pack complete FIFO words explicitly. */
	while (len >= 4) {
		uint32_t word = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
		    ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
		*(volatile uint32_t *)EP0_FIFO = word;
		bytes += 4;
		len -= 4;
	}
	if (len >= 2) {
		*(volatile uint16_t *)EP0_FIFO = (uint16_t)(bytes[0] | (bytes[1] << 8));
		bytes += 2;
		len -= 2;
	}
	if (len)
		*(volatile uint8_t *)EP0_FIFO = *bytes;
	write_control(EP0_CSR, (read_status(EP0_CSR) & EP0_WRITE_MASK) | EP0_TX_READY);
}

static void probe_ep0(uint64_t frequency)
{
	/* Entry marker is EP0-only; the other variants also advertise bulk. */
	static const uint8_t device[] = {
		18, 1, 0, 2, 0, 0, 0, 64, 9, 0x12, 1, 0, 0, 1, 1, 2,
#ifdef LAPIS_USB_ENTRY_MARKER
		0, 1
#else
		3, 1
#endif
	};
	static const uint8_t config[] = {
#ifdef LAPIS_USB_ENTRY_MARKER
		9, 2, 18, 0, 1, 1, 0, 0x80, 50,
		9, 4, 0, 0, 0, 0xff, 0, 0, 0,
#else
		9, 2, 32, 0, 1, 1, 0, 0x80, 50,
#if defined(LAPIS_USB_GETVAR) || defined(LAPIS_USB_LOADER)
		9, 4, 0, 0, 2, 0xff, 0x42, 0x03, 4, /* Fastboot interface */
#else
		9, 4, 0, 0, 2, 0xff, 0, 0, 0,
#endif
		7, 5, 0x01, 2, 0, 2, 0,
		7, 5, 0x81, 2, 0, 2, 0
#endif
	};
	static const uint8_t lang[] = {4, 3, 0x09, 0x04};
	static const uint8_t manufacturer[] = {
		12, 3, 'L', 0, 'a', 0, 'p', 0, 'i', 0, 's', 0
	};
#ifdef LAPIS_USB_ENTRY_MARKER
	static const uint8_t product[] = {
		24, 3, 'L', 0, 'a', 0, 'p', 0, 'i', 0, 's', 0, ' ', 0,
		'E', 0, 'n', 0, 't', 0, 'r', 0, 'y', 0
	};
#else
	static const uint8_t product[] = {
		34, 3, 'L', 0, 'a', 0, 'p', 0, 'i', 0, 's', 0, ' ', 0,
		'U', 0, 'S', 0, 'B', 0, ' ', 0, 'l', 0, 'o', 0, 'a', 0,
		'd', 0, 'e', 0, 'r', 0
	};
	static const uint8_t serial[] = {
		20, 3, 'L', 0, 'A', 0, 'P', 0, 'I', 0, 'S', 0,
		'0', 0, '0', 0, '0', 0, '1', 0
	};
	static const uint8_t iface[] = {
		18, 3, 'f', 0, 'a', 0, 's', 0, 't', 0, 'b', 0, 'o', 0, 'o', 0, 't', 0
	};
#endif
	static const uint8_t status[] = {0, 0};
	unsigned resets = 0, setups = 0, configured = 0;
	int tx_pending = 0, tx_irq = 0, end_pending = 0, configuration_pending = 0, forced = 0;
	uint8_t configuration = 0;
	struct ep0_trace trace;
	trace.used = 0;

	uint32_t saved_misc = read_status(USB_MISC);
	uint32_t saved_power = read_status(USB2_POWER);
#ifdef LAPIS_USB_LOADER
	usb_saved_misc = saved_misc;
	usb_saved_power = saved_power;
#endif
	uint32_t link_power = (saved_power & ~USB_SOFT_CONN) | USB_HS_ENABLE | 1u;
	write_control(USB3_CONFIG, read_status(USB3_CONFIG) & ~1u);
	write_control(USB_DEVICE_CONF, 0);
	write_control(EP0_CSR, 64);
	/* Poll the endpoint event latch; leave MAC-level IRQ routing unchanged. */
	write_control(EP_EVENTS, EP0_IRQ | EP0_SETUP_END);
	write_control(EP_EVENT_ENABLE, EP0_IRQ | EP0_SETUP_END);
	write_control(USB2_EVENTS, USB_BUS_RESET);
	con_hex("LAPIS USB EP0 initial OTG_STS", read_status(MTU3_IPPC + 0x18));
	con_str("LAPIS USB", "EP0 waiting for host, up to 12 seconds");
	write_control(USB2_POWER, link_power | USB_SOFT_CONN);

	uint64_t start = ticks();
	while (ticks() - start < frequency * 12) {
		uint32_t events = read_status(USB2_EVENTS);
		if (events & USB_BUS_RESET) {
			ep0_trace_add(&trace, "bus reset", read_status(EP0_CSR),
			    read_status(USB_DEVICE_CONF));
			write_control(USB2_EVENTS, USB_BUS_RESET);
			write_control(USB_DEVICE_CONF, read_status(USB_DEVICE_CONF) & ~USB_ADDRESS);
			write_control(EP0_CSR, 64);
			tx_pending = tx_irq = end_pending = configuration_pending = 0;
			configuration = 0;
#ifdef LAPIS_WIFI_USB_ENTRY_GATE
			configured = 0;
#endif
			resets++;
		}
		uint32_t ep_events = read_status(EP_EVENTS) & (EP0_IRQ | EP0_SETUP_END);
		if (ep_events)
			write_control(EP_EVENTS, ep_events);
		uint32_t csr = read_status(EP0_CSR);
		if (csr & EP0_STALL_SENT) {
			ep0_trace_add(&trace, "stall sent", csr, 0);
			write_control(EP0_CSR, (csr & EP0_WRITE_MASK & ~EP0_STALL) | EP0_STALL_SENT);
			csr = read_status(EP0_CSR);
		}
		if (end_pending && !(csr & EP0_END)) {
			ep0_trace_add(&trace, "status completed", csr, 0);
			end_pending = 0;
		}
		if (configuration_pending && !(csr & EP0_END)) {
			configured = 1;
#ifndef LAPIS_USB_ENTRY_MARKER
			break;
#else
			/* Keep serving EP0 through the bounded window for host sampling. */
			configuration_pending = 0;
#endif
		}
		if (csr & EP0_SETUP) {
			tx_pending = tx_irq = end_pending = configuration_pending = 0;
			csr &= ~EP0_STALL;
			uint32_t count = read_status(EP0_RX_COUNT);
			if (count != 8) {
				ep0_trace_add(&trace, "unexpected setup length", count, csr);
				write_control(EP0_CSR, (csr & EP0_WRITE_MASK) | EP0_SETUP | EP0_STALL);
				continue;
			}
			uint32_t request = read_status(EP0_FIFO);
			uint32_t fields = read_status(EP0_FIFO);
			ep0_trace_add(&trace, "setup", request, fields);
			unsigned type = request & 0xffu, code = (request >> 8) & 0xffu;
			unsigned value = request >> 16, index = fields & 0xffffu, len = fields >> 16;
			setups++;
			const uint8_t *reply = 0;
			unsigned size = 0;
			if (type == 0x80 && code == 6 && len) {
				if (value == 0x0100 && !index) {
					reply = device;
					size = sizeof(device);
				} else if (value == 0x0200 && !index) {
					reply = config;
					size = sizeof(config);
				} else if ((value >> 8) == 3) {
					/* String descriptors; accept any language ID. */
					unsigned which = value & 0xffu;
					if (which == 0) {
						reply = lang;
					} else if (which == 1) {
						reply = manufacturer;
					} else if (which == 2) {
						reply = product;
#ifndef LAPIS_USB_ENTRY_MARKER
					} else if (which == 3) {
						reply = serial;
					} else if (which == 4) {
						reply = iface;
#endif
					}
					if (reply)
						size = reply[0];
				}
			} else if (type == 0x80 && code == 0 && !value && !index && len == 2) {
				reply = status;
				size = sizeof(status);
			} else if (type == 0x80 && code == 8 && !value && !index && len == 1) {
				reply = &configuration;
				size = 1;
			} else if (!type && !index && !len &&
			    ((code == 5 && value <= 127) || (code == 9 && value <= 1))) {
				if (code == 5) {
					uint32_t conf = read_status(USB_DEVICE_CONF) & ~USB_ADDRESS;
					write_control(USB_DEVICE_CONF, conf | (value << 24));
				} else {
					configuration = (uint8_t)value;
					configuration_pending = value == 1;
#ifdef LAPIS_WIFI_USB_ENTRY_GATE
					if (!configuration_pending)
						configured = 0;
#endif
				}
				write_control(EP0_CSR, (csr & EP0_WRITE_MASK) | EP0_SETUP | EP0_END);
				ep0_trace_add(&trace, "status queued", read_status(EP0_CSR), value);
				end_pending = 1;
				continue;
			}
			if (reply) {
				unsigned send = len < size ? len : size;
				ep0_reply(reply, send, csr);
				ep0_trace_add(&trace, "tx queued", read_status(EP0_CSR), send);
				tx_pending = 1;
			} else {
				write_control(EP0_CSR, (csr & EP0_WRITE_MASK) | EP0_SETUP | EP0_STALL);
			}
		} else if (tx_pending) {
			if (ep_events & EP0_IRQ) {
				ep0_trace_add(&trace, "tx event", csr, ep_events);
				tx_irq = 1;
			}
			/* TX_READY alone was already low in the first trace, even
			 * though the FIFO held data. Wait for completion to latch. */
			if (tx_irq && !(csr & (EP0_TX_READY | EP0_FIFO_FULL))) {
				write_control(EP0_CSR, (csr & EP0_WRITE_MASK) | EP0_END);
				ep0_trace_add(&trace, "tx completed", csr, read_status(EP0_CSR));
				tx_pending = tx_irq = 0;
				end_pending = 1;
			}
		}
		if (!forced && !resets && !setups && ticks() - start >= frequency * 4) {
			/* Match the board DT's force-vbus quirk. This sets the
			 * MAC's session input, with xHCI and host VBUS off. */
			write_control(USB2_POWER, link_power);
			write_control(USB_MISC, saved_misc | 3u);
			write_control(USB2_POWER, link_power | USB_SOFT_CONN);
			forced = 1;
			con_str("LAPIS USB", "EP0 forced MAC VBUS detection");
		}
	}
	ep0_trace_add(&trace, "final CSR/events", read_status(EP0_CSR), read_status(EP_EVENTS));
#ifndef LAPIS_USB_ENTRY_MARKER
	if (configured) {
#ifdef LAPIS_USB_LOADER
		usb_loader(frequency, usb_prepare_boot);
#else
		probe_bulk(frequency);
#endif
	}
#endif
	write_control(USB2_POWER, saved_power & ~USB_SOFT_CONN);
	write_control(USB_MISC, saved_misc);
	for (unsigned i = 0; i < trace.used; i++)
		con_hex2("LAPIS USB EP0", trace.entries[i].event, trace.entries[i].first,
		    " ", trace.entries[i].second);
	con_hex2("LAPIS USB", "EP0 bus resets=", resets, " setup packets=", setups);
	con_hex2("LAPIS USB", "EP0 configured=", configured, " forced_vbus=", (uint32_t)forced);
#ifdef LAPIS_WIFI_USB_ENTRY_GATE
	entry_configured = configured;
#endif
}
