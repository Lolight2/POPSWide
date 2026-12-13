#include "patch_engine.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    unsigned char ram[16] = {0};
    PwA7 codes[2] = {{2, 0x1234, 0x5678, 0}, {6, 0xABCD, 0xEF01, 0}};
    ram[2] = 0x34; ram[3] = 0x12;
    ram[6] = 0xCD; ram[7] = 0xAB;

    ram[6] = 0x44; /* mismatch must reject the entire batch */
    assert(pw_a7_apply(ram, sizeof(ram), codes, 2) == PW_MISMATCH);
    assert(ram[2] == 0x34 && codes[0].owned == 0);
    ram[6] = 0xCD;

    assert(pw_a7_apply(ram, sizeof(ram), codes, 2) == PW_OK);
    assert(ram[2] == 0x78 && ram[3] == 0x56 && codes[0].owned);
    assert(pw_a7_apply(ram, sizeof(ram), codes, 2) == PW_OK); /* no redundant write */
    ram[6] = 0x55; /* game changed the second location */
    pw_a7_restore(ram, sizeof(ram), codes, 2);
    assert(ram[2] == 0x34 && ram[3] == 0x12);
    assert(ram[6] == 0x55); /* never overwrite an unexpected value */

    codes[0].address = 15;
    assert(pw_a7_apply(ram, sizeof(ram), codes, 1) == PW_INVALID);
    codes[0].address = 3;
    assert(pw_a7_apply(ram, sizeof(ram), codes, 1) == PW_INVALID);
    puts("patch engine mock: pass");
    return 0;
}
