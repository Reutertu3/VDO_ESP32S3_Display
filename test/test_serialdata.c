/*
 * Host test for the UART line parser.
 * Run:  gcc -std=c11 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -DSERIALDATA_HOST_TEST -Imain test/test_serialdata.c main/serialdata.c -lm -o /tmp/t && /tmp/t
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "serialdata.h"

static int parse(const char *text, vehicle_data_t *data)
{
    char line[128];
    strcpy(line, text);
    return serialdata_parse_line(line, data);
}

int main(void)
{
    vehicle_data_t d = {0};

    assert(parse("SPD=87.5,GPS=1", &d) == 2);
    assert(d.speed_kmh == 87.5f && d.gps_fix);

    assert(parse("WTR=91,OIL=104.5,BAT=13.9", &d) == 3);
    assert(d.water_temp_c == 91.0f && d.oil_temp_c == 104.5f && d.battery_v == 13.9f);
    assert(d.speed_kmh == 87.5f);                       /* Other values stay. */

    assert(parse("SPD=50,GPS=0*00", &d) == 0);          /* Wrong checksum: full line ignored. */
    assert(d.speed_kmh == 87.5f);
    assert(parse("SPD=87.5,GPS=1*0A", &d) == 2);        /* Correct checksum (example in serialdata.h). */
    assert(parse("SPD=1*0", &d) == 0);                  /* Checksum too short. */

    assert(parse("SPD=abc,WTR=90", &d) == 1);           /* Bad number: only that value ignored. */
    assert(parse("SPD=12x", &d) == 0);
    assert(parse("SPD=", &d) == 0);
    assert(parse("SPD=nan", &d) == 0);
    assert(parse("SPD=999", &d) == 0);                  /* Out of range. */
    assert(parse("BAT=-1", &d) == 0);
    assert(parse("XYZ=1,garbage,=,", &d) == 0);         /* Unknown key, no "=". */
    assert(parse("", &d) == 0);
    assert(d.speed_kmh == 87.5f && d.water_temp_c == 90.0f && d.battery_v == 13.9f);

    puts("test_serialdata: all checks passed");
    return 0;
}
