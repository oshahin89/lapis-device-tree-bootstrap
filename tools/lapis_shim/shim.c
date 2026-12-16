/*
 * lapis XNU boot shim: report the entry state on the LK framebuffer, then
 * hand over to loader_boot(). On any error the reason stays on screen and
 * the CPU parks; the watchdog is already off, so recovery is
 * Power + Vol-down into LK fastboot.
 */
#include <stdint.h>
#include "console.h"
#include "loader.h"
#include "ufsinit.h"
#include "xnuwatch.h"
#ifdef LAPIS_DUAL
#include "dual.h"
#include "pstore.h"
#endif
#ifdef LAPIS_WIFI_USB_ENTRY_GATE
#if !defined(LAPIS_DUAL_PROBE) || !defined(LAPIS_WIFI_WM_LIVENESS_PROBE)
#error "The USB entry gate is for the paired dual WM liveness probes"
#endif
int usb_entry_witness(void);
#endif

#define rsr(r) ({ uint64_t _v; __asm__ volatile("mrs %0, " r : "=r"(_v)); _v; })

static void __attribute__((noreturn)) park(void)
{
	for (;;)
		__asm__ volatile("wfe");
}

void shim_main(uint64_t dtb)
{
	xw_dtb = dtb;
#ifdef LAPIS_DUAL
	int pick = dual_pick();
	if (pick == DUAL_ANDROID)
		dual_chain_android(dtb);
	dual_wdt_off();
#ifdef LAPIS_DUAL_PROBE
	if (pick == DUAL_PROBE) {
		ps_init();
		con_tee = ps_putc;
#ifdef LAPIS_WIFI_USB_ENTRY_GATE
		if (!usb_entry_witness()) {
			con_str("LAPIS USB", "entry not configured; skipping Wi-Fi");
#ifdef LAPIS_QEMU
			dual_power_android(dtb);
#else
			con_tee = 0;
			dual_chain_android(dtb);
#endif
		}
		con_str("LAPIS USB", "entry configured and restored; starting Wi-Fi");
#endif
		probe_main(dtb, 1u << 2);
		dual_power_android(dtb);
	}
#endif
#endif
	con_clear(BLUE);
	con_str("LAPIS", "XNU boot shim");
	con_skip();
	con_hex2("EL", "cur=", (uint32_t)(rsr("CurrentEL") >> 2), "midr=", (uint32_t)rsr("midr_el1"));
	con_hex("MPIDR", rsr("mpidr_el1"));
	con_hex("SCTLR1", rsr("sctlr_el1"));
	con_hex2("MMFR0", "tg16=", (uint32_t)((rsr("id_aa64mmfr0_el1") >> 20) & 0xf),
		 "pa=", (uint32_t)(rsr("id_aa64mmfr0_el1") & 0xf));
	con_hex2("DTB", "at=", (uint32_t)dtb,
		 "magic=", dtb ? __builtin_bswap32(*(volatile uint32_t *)dtb) : 0);
	con_hex("CNTFRQ", rsr("cntfrq_el0"));
	con_skip();

	/* LK leaves the UFS host off; bring it up so xnu's driver can adopt it.
	 * A failure is reported but not fatal: RAM-disk roots don't need UFS. */
#ifdef LAPIS_QEMU
	/* tools/lapis_shim/qemu_shim.py: no EL3 there for the MediaTek SiP call */
	const char *ufs = "skipped (LAPIS_QEMU)";
#else
	const char *ufs = ufs_bring_up();
#endif
	con_str("UFS", ufs ? ufs : "host up, device initialised");
	if (!ufs) {
		/* PWM-G1 after LINKSTARTUP is ~MB/s; switch to HS (v31: ~800 MB/s).
		 * If the change fails, redo the bring-up so xnu still gets a PWM link. */
		unsigned int gear = 0, lanes = 0;
		const char *hs = ufs_set_hs(&gear, &lanes);
		con_str("UFS", hs ? hs : "HS mode (FAST, rate B)");
		if (hs) {
			ufs = ufs_bring_up();
			con_str("UFS", ufs ? ufs : "recovered in PWM");
		}
	}
	if (!ufs)
		con_hex("UFS TUR", (uint64_t)ufs_park_tur());	/* slot 0 holds a read for the hakios ufshc */
	con_skip();

	const char *why = loader_boot();
	con_skip();
	con_str("ERROR", why);
#ifdef LAPIS_DUAL
	dual_power_reboot();
#endif
	park();
}

void exc_report(uint64_t slot, uint64_t esr, uint64_t elr, uint64_t far)
{
	con_skip();
	con_hex("EXC slot", slot);
	con_hex("ESR", esr);
	con_hex("ELR", elr);
	con_hex("FAR", far);
#ifdef LAPIS_DUAL
	dual_power_reboot();
#endif
	park();
}
