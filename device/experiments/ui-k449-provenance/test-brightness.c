/* Use the actual archived kernel helper, not a fitted curve. */
#include <assert.h>
#include <stdio.h>
#include "backlight_core.h"
int main(void){
    const unsigned levels[]={600,586,572,559,547,536,526,516,506,498,490,482,671,956};
    const unsigned raw[]={1346,1279,1211,1151,1101,1055,1012,970,928,896,868,838,1715,3713};
    for(unsigned i=0;i<sizeof(levels)/sizeof(levels[0]);++i)assert(bl_level_to_raw(levels[i],16,4095)==raw[i]);
    puts("PASS archived backlight gamma maps exact observed DCS values");
}
