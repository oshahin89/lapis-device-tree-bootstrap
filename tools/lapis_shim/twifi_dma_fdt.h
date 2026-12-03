#pragma once
#include <stddef.h>
#include <stdint.h>

#define WLAN_DMA_POOL_BASE 0x86b00000u
#define WLAN_DMA_POOL_SIZE 0x01400000u
#ifdef LAPIS_WIFI_PHY_CAL_PROBE
#define CONNSYS_EMI_BASE 0x85e00000u
#define CONNSYS_EMI_SIZE 0x00d00000u
#endif

#ifdef LAPIS_WIFI_SCAN_CCIF_LOG_DIAG
#define WLAN_CCIF_AP_BASE 0x18000000u
#define WLAN_CCIF_AP_SIZE 0x00700000u
#define WLAN_CCIF_STATUS_OFFSET 0x0003d010u
static int wlan_ccif_aperture_valid;
#endif

static uint32_t fdt_word(const uint32_t *word)
{
	return __builtin_bswap32(*word);
}

static int fdt_name_is(const char *name, size_t available, const char *expected)
{
	for (size_t i = 0; i < available; i++) {
		if (name[i] != expected[i])
			return 0;
		if (!expected[i])
			return 1;
	}
	return 0;
}

/* Validate the exact Lapis reservation and the WLAN consumer's phandle. */
static int wlan_dma_pool_matches(uintptr_t dtb)
{
#ifdef LAPIS_WIFI_SCAN_CCIF_LOG_DIAG
	wlan_ccif_aperture_valid = 0;
	int wifi_ap_range = 0, wifi_ap_index = 0;
#endif
	if (!dtb || (dtb & 3))
		return 0;
	const uint32_t *header = (const uint32_t *)dtb;
	if (fdt_word(header) != 0xd00dfeedu)
		return 0;
	uint32_t total = fdt_word(header + 1);
	uint32_t structure = fdt_word(header + 2), strings = fdt_word(header + 3);
	uint32_t strings_size = fdt_word(header + 8), structure_size = fdt_word(header + 9);
	if (total < 40 || total > 0x200000 || dtb > UINTPTR_MAX - total ||
	    structure < 40 || (structure & 3) || (structure_size & 3) ||
	    structure > total || structure_size > total - structure ||
	    strings > total || strings_size > total - strings)
		return 0;
	const uint32_t *next = (const uint32_t *)(dtb + structure);
	const uint32_t *end = next + structure_size / 4;
	int depth = 0, reserved = 0, wifi = 0, pool = 0, no_map = 0, range = 0;
#ifdef LAPIS_WIFI_PHY_CAL_PROBE
	int conn = 0, conn_range = 0, conn_no_map = 0;
#endif
	uint32_t consumer = 0, phandle = 0;
	while (next < end) {
		uint32_t token = fdt_word(next++);
		if (token == 1) { /* FDT_BEGIN_NODE */
			const char *name = (const char *)next;
			size_t available = (const char *)end - name;
			size_t length = 0;
			while (length < available && name[length])
				length++;
			if (length == available)
				return 0;
			depth++;
			if (depth == 2) {
				reserved = fdt_name_is(name, length + 1, "reserved-memory");
				wifi = fdt_name_is(name, length + 1, "wifi@18400000");
			}
			if (depth == 3 && reserved)
				pool = fdt_name_is(name, length + 1,
				    "mblock-43-shared-dma-pool_wifi-reserve-memory_dma");
#ifdef LAPIS_WIFI_PHY_CAL_PROBE
			if (depth == 3 && reserved)
				conn = fdt_name_is(name, length + 1, "mblock-42-consys_emi_reserved");
#endif
			next += (length + 4) / 4;
		} else if (token == 2) { /* FDT_END_NODE */
			if (depth == 0)
				return 0;
			if (depth-- == 3)
				pool = 0;
#ifdef LAPIS_WIFI_PHY_CAL_PROBE
			if (depth == 2)
				conn = 0;
#endif
		} else if (token == 3) { /* FDT_PROP */
			if (end - next < 2)
				return 0;
			uint32_t length = fdt_word(next++), offset = fdt_word(next++);
			if (offset >= strings_size || length > (size_t)(end - next) * 4)
				return 0;
			const char *name = (const char *)(dtb + strings + offset);
			size_t available = strings_size - offset;
			if (depth == 2 && wifi && length == 4 && fdt_name_is(name, available, "memory-region"))
				consumer = fdt_word(next);
#ifdef LAPIS_WIFI_SCAN_CCIF_LOG_DIAG
			if (depth == 2 && wifi && fdt_name_is(name, available, "remap-idx"))
				wifi_ap_index = length == 4 && fdt_word(next) == 1;
			if (depth == 2 && wifi && fdt_name_is(name, available, "reg"))
				wifi_ap_range = length == 32 && !fdt_word(next + 4) &&
				    fdt_word(next + 5) == WLAN_CCIF_AP_BASE && !fdt_word(next + 6) &&
				    fdt_word(next + 7) == WLAN_CCIF_AP_SIZE;
#endif
			if (depth == 3 && pool) {
				if (length == 4 && fdt_name_is(name, available, "phandle"))
					phandle = fdt_word(next);
				if (length == 0 && fdt_name_is(name, available, "no-map"))
					no_map = 1;
				if (length == 16 && fdt_name_is(name, available, "reg"))
					range = !fdt_word(next) && fdt_word(next + 1) == WLAN_DMA_POOL_BASE &&
					    !fdt_word(next + 2) && fdt_word(next + 3) == WLAN_DMA_POOL_SIZE;
			}
#ifdef LAPIS_WIFI_PHY_CAL_PROBE
			if (depth == 3 && conn) {
				if (length == 0 && fdt_name_is(name, available, "no-map"))
					conn_no_map = 1;
				if (length == 16 && fdt_name_is(name, available, "reg"))
					conn_range = !fdt_word(next) && fdt_word(next + 1) == CONNSYS_EMI_BASE &&
					    !fdt_word(next + 2) && fdt_word(next + 3) == CONNSYS_EMI_SIZE;
			}
#endif
			next += (length + 3) / 4;
		} else if (token == 9) { /* FDT_END */
#ifdef LAPIS_WIFI_PHY_CAL_PROBE
			if (!conn_range || !conn_no_map)
				return 0;
#endif
#ifdef LAPIS_WIFI_SCAN_CCIF_LOG_DIAG
			wlan_ccif_aperture_valid = depth == 0 && wifi_ap_range && wifi_ap_index;
#endif
			return depth == 0 && consumer && consumer == phandle && no_map && range;
		} else if (token != 4) { /* FDT_NOP */
			return 0;
		}
	}
	return 0;
}
