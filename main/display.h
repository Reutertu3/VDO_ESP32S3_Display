#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

/* Start the RGB panel and connect it to LVGL.
 * Call this function on core 0. The panel interrupt then runs on core 0.
 * Call this function before all other LVGL functions. */
void display_init(void);

/* Wait for the start of the next panel frame, or for timeout_ms.
 * Use this function to pace the UI loop when LVGL has nothing to draw. */
void display_wait_frame(uint32_t timeout_ms);

/* Switch on the backlight. Call this after LVGL drew the first frame.
 * The function waits until 250 ms after the panel start (ST7262 power-on sequence). */
void display_backlight_on(void);

/* Return the number of frames that LVGL sent to the panel since start. */
uint32_t display_frame_count(void);

/* Return the total time in microseconds that the flush waited for the panel since start.
 * Use it to calculate the render time without the wait time. */
int64_t display_flush_wait_us(void);

/* Return the number of panel frames that were lost since start. A lost frame shows as a tear.
 * The cause is too little PSRAM bandwidth for the bounce buffer (refer to LCD_PIXEL_CLOCK_HZ). */
uint32_t display_lost_frames(void);

/* Convert each drawn pixel through lut (65 536 RGB565 colours, refer to calib.h).
 * NULL: no conversion. The display draws all again. Call this from the UI task only. */
void display_set_lut(const uint16_t *lut);

#endif /* DISPLAY_H */
