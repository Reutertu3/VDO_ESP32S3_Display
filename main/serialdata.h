/*
 * Vehicle data from the UART.
 *
 * Protocol (ASCII, one message per line, line end "\n" or "\r\n"):
 *
 *     KEY=VALUE[,KEY=VALUE...][*HH]
 *
 *   SPD  Speed in km/h               (0 ... 400)
 *   WTR  Coolant temperature in °C   (-40 ... 200)
 *   OIL  Oil temperature in °C       (-40 ... 200)
 *   BAT  Battery voltage in V        (0 ... 40)
 *   GPS  GPS fix, 0 = no fix, 1 = fix
 *
 *   *HH  Optional checksum: two hex digits, XOR of all bytes before the "*".
 *        If the checksum is present and wrong, the system ignores the full line.
 *
 * Examples:
 *     SPD=87.5,GPS=1
 *     WTR=91,OIL=104.5,BAT=13.9
 *     SPD=87.5,GPS=1*0A
 *
 * The system ignores unknown keys and values that are not numbers or not in range.
 * The other values of the same line stay valid.
 */
#ifndef SERIALDATA_H
#define SERIALDATA_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float speed_kmh;
    float water_temp_c;
    float oil_temp_c;
    float battery_v;
    bool gps_fix;
} vehicle_data_t;

/* State of the vehicle data link, for the information menu. */
typedef struct {
    bool demo;                /* SERIAL_DEMO_MODE is 1: the UART is not used. */
    uint32_t lines_accepted;  /* Lines with one or more valid values. */
    uint32_t lines_rejected;  /* Lines with a wrong checksum, no valid value, or too long. */
    int64_t last_accepted_us; /* esp_timer time of the last accepted line. 0 = none. */
} serialdata_stats_t;

/* Start the UART task on IO_TASK_CORE. */
void serialdata_start(void);

/* Copy the most recent vehicle data into *out. Any task can call this function. */
void serialdata_get(vehicle_data_t *out);

/* Copy the link state into *out. Any task can call this function. */
void serialdata_get_stats(serialdata_stats_t *out);

/* Parse one line (without line end) and write the valid values into *data.
 * The function changes the content of line.
 * Return the number of values that the function accepted. */
int serialdata_parse_line(char *line, vehicle_data_t *data);

#endif /* SERIALDATA_H */
