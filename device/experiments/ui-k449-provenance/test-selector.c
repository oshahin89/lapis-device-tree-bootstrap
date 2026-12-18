#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include "late-selector.h"
int main(void){assert(k449_phase(74999999)==5);assert(k449_phase(75000000)==0);assert(k449_phase(105000000)==1);assert(k449_phase(224999999)==4);assert(k449_phase(225000000)==5);assert(k449_trigger(80000000,0,0));assert(!k449_trigger(110000000,0,1));assert(k449_trigger(110000000,109000000,1));assert(!k449_trigger(110000000,108000000,1));assert(k449_trigger(130000000,0,1));assert(!k449_trigger(225000000,224000000,5));puts("PASS bounded touch/timeout windows");}
