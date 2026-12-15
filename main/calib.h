/*
 * Colour calibration of the panel. Each panel drifts in its own way (for example to green).
 * The values are percent. 100 changes nothing.
 * The display converts each drawn pixel through a table of all 65 536 RGB565 colours
 * (display_set_lut). The model is the same as in DoorMoji (main/calib.c).
 *
 * Define CALIB_HOST_TEST to compile only the calculation on a PC (test/test_calib.c).
 */
#ifndef CALIB_H
#define CALIB_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t saturation;       /* 0 (grey) ... 200 */
    uint8_t contrast;         /* 50 ... 150 */
    uint8_t gamma;            /* 50 ... 200: the exponent in percent. More is darker in the mid tones. */
    uint8_t red, green, blue; /* 50 ... 150: the gain of each channel */
} calib_t;

#define CALIB_COUNT   6
#define CALIB_NEUTRAL { 100, 100, 100, 100, 100, 100 }

/* The limits and the names of the values, in the sequence of the struct. */
extern const uint8_t calib_min[CALIB_COUNT], calib_max[CALIB_COUNT];
extern const char *const calib_names[CALIB_COUNT];

/* Put each value into its limits. */
void calib_clamp(calib_t *c);
bool calib_is_neutral(const calib_t *c);
/* Make the table: lut[c] is the colour that the panel gets for the RGB565 colour c. */
void calib_make_lut(const calib_t *c, uint16_t *lut);

/* Read the calibration from NVS and apply it. Call this one time, after display_init(). */
void calib_init(void);
/* Return the calibration that is in use. */
calib_t calib_get(void);
/* Apply a calibration at once (the panel shows the change), but do not save it. UI task only. */
void calib_apply(const calib_t *c);
/* Save the calibration that is in use to NVS. */
void calib_save(void);

#endif /* CALIB_H */
