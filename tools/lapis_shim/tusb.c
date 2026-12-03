/* Lapis USB preflight and bounded MTU3 device power test at LK handoff.
 * Addresses come from the Lapis FDT and offsets from Linux's MTU3 driver. */
#include <stdint.h>
#include "console.h"
#ifdef LAPIS_USB_ENTRY_MARKER
#if !defined(LAPIS_DUAL_PROBE) || defined(LAPIS_USB_LOADER) || defined(LAPIS_USB_GETVAR)
#error "The USB entry marker is a standalone dual probe without a command channel"
#endif
#endif
#ifdef LAPIS_USB_LOADER
#include "ufsinit.h"
#endif
#ifdef LAPIS_DUAL_PROBE
#include "dual.h"
#endif
#if defined(LAPIS_DUAL) && !defined(LAPIS_WIFI_USB_ENTRY_GATE)
#include "xnuwatch.h"
#endif
#if defined(LAPIS_USB_ENTRY_QEMU_ACK) && !defined(LAPIS_QEMU)
#error "QEMU-only entry acknowledgment cannot be enabled on hardware"
#endif

#ifndef LAPIS_QEMU
#define MTU3_MAC	0x11201000UL
#define MTU3_IPPC	0x11203e00UL
#define IP_RESET	(MTU3_IPPC + 0x00)
#define HOST_POWER	(MTU3_IPPC + 0x04)
#define DEVICE_POWER	(MTU3_IPPC + 0x08)
#define POWER_STATUS1	(MTU3_IPPC + 0x10)
#define POWER_STATUS2	(MTU3_IPPC + 0x14)
#define USB2_PORT	(MTU3_IPPC + 0x50)
#define REF_CLOCK_CTRL	(MTU3_IPPC + 0x8c)
#define DEVICE_RESET	(MTU3_IPPC + 0x98)
#define UNIVPLL_CON0	0x1000c314UL
#define UNIVPLL_CON1	0x1000c318UL
#define SOFTWARE_RESET	1u
#define POWER_DOWN	1u
#define USB2_DISABLED	3u
#define USB2_DEVICE_CLOCKS	0x501u
#define USB2_UNREADY_PORT	0x207u

static uint32_t read_status(uintptr_t address)
{
	return *(volatile const uint32_t *)address;
}

static void write_control(uintptr_t address, uint32_t value)
{
	*(volatile uint32_t *)address = value;
	__asm__ volatile("dsb sy" ::: "memory");
}

static uint64_t ticks(void)
{
	uint64_t counter;
	__asm__ volatile("mrs %0, cntvct_el0" : "=r"(counter));
	return counter;
}

static int mac_ready(uint32_t status1, uint32_t status2)
{
	return (status1 & USB2_DEVICE_CLOCKS) == USB2_DEVICE_CLOCKS && (status2 & 1u);
}

static void read_mac_capabilities(void)
{
	con_str("LAPIS USB", "reading MAC capabilities");
	uint32_t endpoints = read_status(MTU3_MAC + 0xc10);
	con_hex2("LAPIS USB", "TX endpoints=", endpoints & 31u,
	    " RX endpoints=", (endpoints >> 8) & 31u);
}

#ifdef LAPIS_USB_LOADER
/* The loader jumps to XNU with the controller back in LK's hands, so an
 * Android return or a power cycle finds IPPC as it was left. */
static uint32_t ippc_reset_state, ippc_host_state, ippc_device_state, ippc_port_state;
static uint32_t usb_saved_power, usb_saved_misc;

static void usb_restore_link(void);
static void usb_restore_ippc(void)
{
	write_control(USB2_PORT, ippc_port_state);
	write_control(DEVICE_POWER, ippc_device_state);
	write_control(IP_RESET, ippc_reset_state);
}

/* The USB probe path does not run shim.c's UFS bring-up, which the normal
 * appended-payload path does before loader_boot(). XNU's own ufshc adopts the
 * host, so initialise it here or /dev/ufs_iosroot cannot mount. */
static void usb_prepare_boot(void)
{
	con_str("UFS", "bringing up the host for XNU");
	const char *ufs = ufs_bring_up();
	con_str("UFS", ufs ? ufs : "host up, device initialised");
	if (!ufs) {
		unsigned int gear = 0, lanes = 0;
		const char *hs = ufs_set_hs(&gear, &lanes);
		con_str("UFS", hs ? hs : "HS mode (FAST, rate B)");
		if (hs) {
			ufs = ufs_bring_up();
			con_str("UFS", ufs ? ufs : "recovered in PWM");
		}
	}
	if (!ufs)
		con_hex("UFS TUR", (uint64_t)ufs_park_tur());
}
#endif

#ifdef LAPIS_WIFI_USB_ENTRY_GATE
static int entry_configured;
#endif
#include "tusb_ep0.h"

#ifdef LAPIS_USB_LOADER
/* Undo the probe's MAC-level deanonymization before handing the core to XNU. */
static void usb_restore_link(void)
{
	write_control(USB2_POWER, usb_saved_power);
	write_control(USB_MISC, usb_saved_misc);
}
#endif

static void try_device_power(uint32_t reset, uint32_t host, uint32_t device, uint32_t port)
{
#ifdef LAPIS_USB_LOADER
	ippc_reset_state = reset;
	ippc_host_state = host;
	ippc_device_state = device;
	ippc_port_state = port;
#endif
	/* The global reset is shared with xHCI. Only exercise the fully
	 * disabled handoff state, and leave host power untouched. */
	if (!(host & POWER_DOWN) || !(device & POWER_DOWN) ||
	    (port & USB2_DISABLED) != USB2_DISABLED) {
		con_str("LAPIS USB", "device power test skipped: controller not idle");
		return;
	}
	int release_reset = (reset & SOFTWARE_RESET) != 0;
	if (release_reset) {
		write_control(IP_RESET, reset & ~SOFTWARE_RESET);
		uint32_t active_reset = read_status(IP_RESET);
		con_hex("LAPIS USB released IP_RESET", active_reset);
		if (active_reset & SOFTWARE_RESET) {
			con_str("LAPIS USB", "global reset release did not latch");
			goto restore_reset;
		}
	}
	con_str("LAPIS USB", "starting temporary device power test");
	write_control(DEVICE_POWER, device & ~POWER_DOWN);
	write_control(USB2_PORT, port & ~USB2_UNREADY_PORT);
	uint32_t active_device = read_status(DEVICE_POWER);
	uint32_t active_port = read_status(USB2_PORT);
	con_hex2("LAPIS USB", "active DEV_PWR_CTRL=", active_device, " U2_PORT_CTRL=", active_port);
	if ((active_device & POWER_DOWN) || (active_port & USB2_UNREADY_PORT)) {
		con_str("LAPIS USB", "device enable bits did not latch");
		goto restore;
	}
	uint32_t status1, status2;
	uint64_t frequency;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frequency));
	uint64_t start = ticks();
	do {
		status1 = read_status(POWER_STATUS1);
		status2 = read_status(POWER_STATUS2);
	} while (!mac_ready(status1, status2) && ticks() - start < frequency / 20);
	con_hex2("LAPIS USB", "test IP_PW_STS1=", status1, " IP_PW_STS2=", status2);
	if (mac_ready(status1, status2)) {
		read_mac_capabilities();
		/* Enter EP0 only when the global reset can also discard the
		 * test MAC state before Android takes ownership. */
		if (release_reset && frequency)
			probe_ep0(frequency);
	} else {
		con_str("LAPIS USB", "device clocks timed out");
	}

restore:
	write_control(USB2_PORT, port);
	write_control(DEVICE_POWER, device);
restore_reset:
	if (release_reset)
		write_control(IP_RESET, reset);
	if (read_status(IP_RESET) != reset || read_status(HOST_POWER) != host ||
	    read_status(USB2_PORT) != port || read_status(DEVICE_POWER) != device) {
		con_str("LAPIS USB", "device power rollback readback failed");
#ifdef LAPIS_DUAL_PROBE
		dual_power_reboot();
#endif
		return;
	}
	con_str("LAPIS USB", "reset and device power state restored");
}

static void read_controller(void)
{
	uint32_t id = read_status(MTU3_IPPC + 0xa0);
	uint32_t revision = read_status(MTU3_IPPC + 0xa4);
	uint32_t device = read_status(DEVICE_POWER);
	uint32_t status1 = read_status(POWER_STATUS1);
	uint32_t status2 = read_status(POWER_STATUS2);
	uint32_t port = read_status(USB2_PORT);
	uint32_t ip_reset = read_status(IP_RESET);
	uint32_t dev_reset = read_status(DEVICE_RESET);
	uint32_t host = read_status(HOST_POWER);

	con_hex2("LAPIS USB", "IPPC HW_ID=", id, " HW_SUB_ID=", revision);
	con_hex2("LAPIS USB", "IP_PW_STS1=", status1, " IP_PW_STS2=", status2);
	con_hex2("LAPIS USB", "DEV_PWR_CTRL=", device, " U2_PORT_CTRL=", port);
	con_hex2("LAPIS USB", "IP_RESET=", ip_reset, " DEV_RESET=", dev_reset);
	con_hex2("LAPIS USB", "HOST_PWR_CTRL=", host,
	    " REF_CK_CTRL=", read_status(REF_CLOCK_CTRL));
	con_hex2("LAPIS USB", "OTG_STS=", read_status(MTU3_IPPC + 0x18),
	    " DEV_CAP=", read_status(MTU3_IPPC + 0x28));

	if (id != 0x20180724u) {
		con_str("LAPIS USB", "device power test skipped: unexpected IPPC HW_ID");
		return;
	}
	if (dev_reset & SOFTWARE_RESET) {
		con_str("LAPIS USB", "device power test skipped: device reset held");
		return;
	}
	if (!(ip_reset & SOFTWARE_RESET) && !(device & POWER_DOWN) &&
	    !(port & USB2_UNREADY_PORT) && mac_ready(status1, status2))
		read_mac_capabilities();
	else
		try_device_power(ip_reset, host, device, port);
}
#endif

#ifdef LAPIS_WIFI_USB_ENTRY_GATE
int usb_entry_witness(void)
{
#ifndef LAPIS_QEMU
	entry_configured = 0;
#endif
#else
void shim_main(uint64_t dtb, uint64_t entry_el)
{
	(void)entry_el;
#ifdef LAPIS_DUAL
	xw_dtb = dtb;	/* the loader's return path chains Android with it */
#else
	(void)dtb;
#endif
#endif
	con_clear(BLUE);
	con_skip();
	con_str("LAPIS USB", "LK handoff preflight");
#ifdef LAPIS_USB_LOADER
	con_str("LAPIS USB", "USB2 fastboot loader (stage + run)");
#elif defined(LAPIS_WIFI_USB_ENTRY_GATE)
	con_str("LAPIS USB", "entry witness before Wi-Fi");
#elif defined(LAPIS_USB_ENTRY_MARKER)
	con_str("LAPIS USB", "entry witness rehearsal (no Wi-Fi)");
#elif defined(LAPIS_USB_GETVAR)
	con_str("LAPIS USB", "USB2 read-only fastboot getvar probe");
#else
	con_str("LAPIS USB", "USB2 bulk echo probe with delayed disconnect");
#endif
#ifdef LAPIS_QEMU
	con_str("LAPIS USB", "MT6878 hardware unavailable in QEMU");
#else
	uint32_t power = read_status(0x1c001ea8);
	uint32_t protect = read_status(0x10001c8c);
	uint32_t clocks = read_status(0x10000090);
	uint32_t gates = read_status(0x11036014);

	con_hex2("LAPIS USB", "SSUSB_PWR_CON=", power, " PERISYS_PROT_STA1=", protect);
	con_hex2("LAPIS USB", "CLK_CFG_8=", clocks, " PERAO1_STA=", gates);
	con_hex2("LAPIS USB", "power_ack=", power >> 30, " protected=", (protect >> 7) & 1u);
	con_hex2("LAPIS USB", "sys_sel=", clocks & 3u, " host_sel=", (clocks >> 8) & 3u);
	con_hex2("LAPIS USB", "sys_pdn=", (clocks >> 7) & 1u, " host_pdn=", (clocks >> 15) & 1u);
	con_hex2("LAPIS USB", "frmcnt_pdn=", (gates >> 1) & 1u, " sram_pdn_ack=", (power >> 12) & 1u);
	con_hex2("LAPIS USB", "UNIVPLL_CON0=", read_status(UNIVPLL_CON0),
	    " UNIVPLL_CON1=", read_status(UNIVPLL_CON1));
	if ((power >> 30) == 3u && !(power & (1u << 12)) &&
	    !(protect & (1u << 7)) && !(clocks & (1u << 7)) && !(gates & (1u << 1))) {
		con_str("LAPIS USB", "reading IPPC");
		read_controller();
	} else {
		con_str("LAPIS USB", "IPPC skipped: SoC prerequisites not ready");
	}
#endif
	con_str("LAPIS USB", "preflight complete");
#ifdef LAPIS_WIFI_USB_ENTRY_GATE
#ifdef LAPIS_QEMU
#ifdef LAPIS_USB_ENTRY_QEMU_ACK
	con_str("LAPIS USB", "simulated entry acknowledgment");
	return 1;
#else
	return 0;
#endif
#else
	return entry_configured;
#endif
#elif defined(LAPIS_USB_ENTRY_MARKER) && !defined(LAPIS_QEMU)
	con_str("LAPIS USB", "entry rehearsal complete; returning to Android");
	con_tee = 0;
	dual_chain_android(dtb);
#endif
#ifndef LAPIS_DUAL_PROBE
	con_str("END", "Power+Vol-down to recover");
	for (;;)
		__asm__ volatile("wfe");
#endif
}

#ifndef LAPIS_WIFI_USB_ENTRY_GATE
void exc_report(uint64_t slot, uint64_t esr, uint64_t elr, uint64_t far)
{
	con_hex("LAPIS USB exception slot", slot);
	con_hex("ESR", esr);
	con_hex("ELR", elr);
	con_hex("FAR", far);
}
#endif
