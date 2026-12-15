/*
 * PC test for the colour table (main/calib.c).
 * Build and run: refer to README.md, section 8.5.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "calib.h"

static uint16_t lut[65536];

int main(void)
{
    /* Neutral: each colour stays the same. */
    calib_t neutral = CALIB_NEUTRAL;
    assert(calib_is_neutral(&neutral));
    calib_make_lut(&neutral, lut);
    for (uint32_t c = 0; c < 65536; c++) {
        assert(lut[c] == c);
    }

    /* Saturation 0: each colour becomes grey. R = B. G (6 bits) and R (5 bits) round separately:
     * G = 2 R within 2 steps. */
    calib_t grey = CALIB_NEUTRAL;
    grey.saturation = 0;
    calib_make_lut(&grey, lut);
    for (uint32_t c = 0; c < 65536; c++) {
        int r = lut[c] >> 11, g = (lut[c] >> 5) & 63, b = lut[c] & 31;
        assert(r == b && abs(2 * r - g) <= 2);
    }

    /* Limits. */
    calib_t wild = { 255, 0, 255, 0, 255, 0 };
    calib_clamp(&wild);
    assert(wild.saturation == 200 && wild.contrast == 50 && wild.gamma == 200);
    assert(wild.red == 50 && wild.green == 150 && wild.blue == 50);

    puts("test_calib: all checks passed");
    return 0;
}
