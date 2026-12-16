#pragma once
#include <stdint.h>

/* Boot the SWEETXNU payload appended to the shim Image; returns only on error. */
const char *loader_boot(void);

/* Boot a SWEETXNU payload staged in RAM (USB loader); returns only on error. */
const char *loader_boot_at(uintptr_t base, uint64_t size);

/* Validate a staged payload without touching RAM; NULL when it can boot. */
const char *loader_check_at(uintptr_t base, uint64_t size);
