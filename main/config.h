/*
 * Board and tuning configuration.
 * Board: JC8048W550C_I (ESP32-S3, 8 MB octal PSRAM, 5.0 in ST7262 RGB panel 800 x 480, GT911 touch).
 * Reference: board schematic Doc/JC8048W550-1.png, Doc/JC8048W550-2.png, panel data sheet Doc/JC8048B050N_I.pdf.
 *
 * Change the values in this file to tune the system. Do not change values in other files.
 */
#ifndef CONFIG_H
#define CONFIG_H

#include "sdkconfig.h"

/* ---------------------------------------------------------------------------
 * RGB panel timing.
 *
 * Panel refresh rate = PCLK / ((H_RES + HBP + HFP + HPW) * (V_RES + VBP + VFP + VPW))
 *                    = PCLK / (864 * 500)
 *                    = 41.7 Hz at 18 MHz (normal build), 46.3 Hz at 20 MHz (-120MHz_ex build).
 * The UI cannot show more frames than the panel refresh rate.
 *
 * These values are the same as in DoorMoji (github.com/Reutertu3/DoorMoji), which runs on the
 * same board with no tearing. The panel reads each frame from PSRAM, and LVGL uses the same
 * PSRAM. With a higher PCLK (23 ... 25 MHz) and short horizontal porches (8 / 8), the image
 * tore on the board.
 * The ST7262 data sheet gives PCLK 23 ... 27 MHz. 18 MHz is below this range, but the panel
 * shows a correct image (test on the board, also in DoorMoji).
 * PSRAM at 120 MHz has more bandwidth. Thus the -120MHz_ex build uses 20 MHz (checked on the board).
 * If the image drifts, flickers or tears, decrease LCD_PIXEL_CLOCK_HZ.
 * ------------------------------------------------------------------------- */
#if CONFIG_SPIRAM_SPEED >= 120
#define LCD_PIXEL_CLOCK_HZ      (20 * 1000 * 1000)
#else
#define LCD_PIXEL_CLOCK_HZ      (18 * 1000 * 1000)
#endif
#define LCD_H_RES               800
#define LCD_V_RES               480
#define LCD_HSYNC_BACK_PORCH    40
#define LCD_HSYNC_FRONT_PORCH   20
#define LCD_HSYNC_PULSE_WIDTH   4
#define LCD_VSYNC_BACK_PORCH    8
#define LCD_VSYNC_FRONT_PORCH   8
#define LCD_VSYNC_PULSE_WIDTH   4

/* Duration of one panel frame in microseconds. Calculated: do not change. */
#define LCD_FRAME_US            ((int64_t)(LCD_H_RES + LCD_HSYNC_BACK_PORCH + LCD_HSYNC_FRONT_PORCH + LCD_HSYNC_PULSE_WIDTH) * \
                                 (LCD_V_RES + LCD_VSYNC_BACK_PORCH + LCD_VSYNC_FRONT_PORCH + LCD_VSYNC_PULSE_WIDTH) * \
                                 1000000 / LCD_PIXEL_CLOCK_HZ)

/* Bounce buffer height in display lines. The bounce buffer is in internal RAM.
 * An interrupt on core 0 fills it from the frame buffer in PSRAM.
 * The value must divide LCD_V_RES with no remainder. Do not set 0: without a bounce buffer,
 * the image loses its sync when PSRAM is busy. */
#define LCD_BOUNCE_BUFFER_LINES 10

#define LCD_BK_LIGHT_ON_LEVEL   1

/* ---------------------------------------------------------------------------
 * RGB panel pins.
 * ------------------------------------------------------------------------- */
#define PIN_NUM_BK_LIGHT        2
#define PIN_NUM_HSYNC           39
#define PIN_NUM_VSYNC           41
#define PIN_NUM_DE              40
#define PIN_NUM_PCLK            42
#define PIN_NUM_DISP_EN         -1
#define PIN_NUM_DATA0           8   /* B0 */
#define PIN_NUM_DATA1           3   /* B1 */
#define PIN_NUM_DATA2           46  /* B2 */
#define PIN_NUM_DATA3           9   /* B3 */
#define PIN_NUM_DATA4           1   /* B4 */
#define PIN_NUM_DATA5           5   /* G0 */
#define PIN_NUM_DATA6           6   /* G1 */
#define PIN_NUM_DATA7           7   /* G2 */
#define PIN_NUM_DATA8           15  /* G3 */
#define PIN_NUM_DATA9           16  /* G4 */
#define PIN_NUM_DATA10          4   /* G5 */
#define PIN_NUM_DATA11          45  /* R0 */
#define PIN_NUM_DATA12          48  /* R1 */
#define PIN_NUM_DATA13          47  /* R2 */
#define PIN_NUM_DATA14          21  /* R3 */
#define PIN_NUM_DATA15          14  /* R4 */

/* ---------------------------------------------------------------------------
 * Touch controller (GT911 on I2C).
 * ------------------------------------------------------------------------- */
#define TOUCH_I2C_PORT          0
#define TOUCH_I2C_HZ            400000
#define TOUCH_PIN_SDA           19
#define TOUCH_PIN_SCL           20
#define TOUCH_POLL_MS           15
/* Touch and hold a screen for this time to open the information menu. */
#define TOUCH_LONG_PRESS_MS     1000

/* ---------------------------------------------------------------------------
 * Vehicle data UART.
 * UART0 (IO43/IO44) is the log console on the USB-C connector (CH340C). Thus the vehicle
 * data uses UART1. Connect the data source to connector P4: 1 = GND, 2 = 3.3 V, 3 = IO17.
 *
 * Only IO17 is usable. Do not use IO18: IO18 is the GT911 interrupt line (R17 = 0 ohm).
 * IO17 also connects to the speaker amplifier input (not used) and, through R31 = 0 ohm,
 * to the battery voltage divider (33 k / 100 k). This load is acceptable for a UART input.
 * The firmware only receives. Thus the UART has no TX pin (-1).
 * ------------------------------------------------------------------------- */
#define SERIAL_UART_NUM         1
#define SERIAL_BAUD_RATE        115200
#define SERIAL_PIN_RX           17
#define SERIAL_PIN_TX           -1

/* Set 1 to make test data (a needle sweep) and ignore the UART.
 * Set 0 for operation in the vehicle. */
#define SERIAL_DEMO_MODE        1

/* ---------------------------------------------------------------------------
 * Tasks.
 * Core 1 runs only the UI. Core 0 runs the UART, touch and the LCD bounce buffer interrupt.
 * ------------------------------------------------------------------------- */
#define UI_TASK_CORE            1
#define UI_TASK_PRIORITY        5
#define UI_TASK_STACK           (8 * 1024)
#define IO_TASK_CORE            0
#define IO_TASK_PRIORITY        4

/* ---------------------------------------------------------------------------
 * Needle movement.
 * Time constant of the needle filter in seconds. A larger value gives a slower, smoother needle.
 * The needle gets 63 % of the way to a new value after this time.
 * ------------------------------------------------------------------------- */
#define NEEDLE_SMOOTHING_S      0.12f

/* ---------------------------------------------------------------------------
 * Debug messages.
 *
 * DEBUG_MESSAGES 1: the firmware sends debug messages: received and rejected UART lines,
 * touch events, screen changes and the render time of each 5 s period.
 * DEBUG_MESSAGES 0: the firmware sends only information, warnings and errors.
 *
 * The log goes to UART0. On this board, UART0 connects to the USB-C connector through a
 * CH340C USB-to-UART converter (Linux: /dev/ttyUSB0, 115200 baud).
 * ------------------------------------------------------------------------- */
#define DEBUG_MESSAGES          0

#endif /* CONFIG_H */
