/*
 * Lapis MT6878 modem resource inventory.
 *
 * This is an offline resource-map report, not a modem driver. It prints only
 * constants transcribed from the saved Android runtime FDT. It does not map
 * or read MMIO, start clocks, request interrupts, access shared memory, or DMA.
 * Enable explicitly with boot-arg lapismodem_inventory=1.
 */
#include <pexpert/pexpert.h>

#include <sys/systm.h>

#include "lapis_modem_map.h"

void
hakios_lapis_modem_inventory_init(void)
{
	int enabled = 0;

	if (!PE_parse_boot_argn("lapismodem_inventory", &enabled, sizeof(enabled)) || !enabled) {
		return;
	}

	printf("LAPIS MODEM INVENTORY: Android runtime FDT map; descriptive only, no hardware access\n");
	printf("LAPIS MODEM INVENTORY: CCIF AP=%#llx MD=%#llx size=%#llx IRQ SPI=%u,%u\n",
	    LAPIS_CCIF_AP, LAPIS_CCIF_MD, LAPIS_CCIF_SIZE, LAPIS_CCIF_IRQ_AP, LAPIS_CCIF_IRQ_MD);
	printf("LAPIS MODEM INVENTORY: DPMAIF=%#llx size=%#llx IRQ SPI=%u,%u\n",
	    LAPIS_DPMAIF, LAPIS_DPMAIF_SIZE, LAPIS_DPMAIF_IRQ_RX, LAPIS_DPMAIF_IRQ_TX);
	printf("LAPIS MODEM INVENTORY: MD control=%#llx size=%#llx IRQ SPI=%u\n",
	    LAPIS_MD_CONTROL, LAPIS_MD_CONTROL_SIZE, LAPIS_MD_CONTROL_IRQ);
	printf("LAPIS MODEM INVENTORY: AP/MD C-SMEM=%#llx+%#llx NC-SMEM=%#llx+%#llx\n",
	    LAPIS_MD_C_SMEM, LAPIS_MD_C_SMEM_SIZE, LAPIS_MD_NC_SMEM, LAPIS_MD_NC_SMEM_SIZE);
	printf("LAPIS MODEM INVENTORY: DPMAIF pools cache=%#llx nocache=%#llx, allocation=%#llx+%#llx\n",
	    LAPIS_DPMAIF_CACHE_SIZE, LAPIS_DPMAIF_NOCACHE_SIZE,
	    LAPIS_DPMAIF_POOL_ALLOC_BASE, LAPIS_DPMAIF_POOL_ALLOC_SIZE);
	printf("LAPIS MODEM INVENTORY: runtime pool addresses unresolved; do not enable modem/DMA\n");
}
