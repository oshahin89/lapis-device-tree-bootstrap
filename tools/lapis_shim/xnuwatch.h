#pragma once
#include <stdint.h>

/* see xnuwatch.c: watch a hakios xnu-12377 kernel from cpu1 and catch its return */
void xw_prepare(uint64_t lo, uint64_t hi, uint64_t pa_minus_va);
int64_t xw_watch(void);
extern uint64_t xw_dtb;
