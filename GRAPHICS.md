# Graphics pipeline and smooth display

This document tells why firmware 1.1.0 shows the needles much more smoothly than the original project.
The original project is the 2025 state of this firmware: ESP-IDF 5.3.2, the Espressif `rgb_panel` example and an EEZ Studio UI.
The text follows ASD-STE100 (Simplified Technical English).
For the main documentation, refer to [README.md](README.md).

---

## 1 Summary

The panel timing did not change. The original project, DoorMoji and 1.1.0 all use a pixel clock of 18 MHz
and the same porches. The improvement comes from **how much the firmware draws** and **how it gives the frames to the panel**.

| # | Change | Original project | 1.1.0 | Effect |
|:-:|:-------|:-----------------|:------|:-------|
| 1 | Gauge drawing | `lv_meter` widgets. Each needle step draws ticks, labels and needle again in the needle area. | Static layer: the gauges are drawn one time into a picture. The needles are `lv_line` objects on top. | Each frame draws only two thin lines and copies the background below them. |
| 2 | Needle movement | Integer values, no filter. The speed needle moves in steps of 2.45°. | Float values with a low-pass filter (`NEEDLE_SMOOTHING_S` 0.12 s). | The needle moves a fraction of a degree in each frame. |
| 3 | Frame buffers | One frame buffer. The flush copies a 230 KB draw buffer with the CPU into the buffer that the panel shows. | Two frame buffers, LVGL direct mode. LVGL draws into the buffer that the panel does not show. | No tears from half-drawn frames. No copy of the full draw buffer. |
| 4 | Bounce buffer | Size 0: `(10 × 800 / 115200) × 115200` is 0 in integer arithmetic. The GDMA reads PSRAM directly. | 10 lines in internal RAM. | The panel does not wait for PSRAM directly. |
| 5 | Render loop | LVGL timer with a fixed period of 30 ms (33 FPS or less), not related to the panel. | One render for each panel frame. The flush waits for the frame start. | Each panel frame shows a new and complete image at a regular time. |
| 6 | Other load | EEZ flow evaluation in each loop, on-screen performance monitor, touch read each 120 ms. | No EEZ flow, no performance monitor, touch read each 15 ms. | Less CPU time for each frame. Faster touch response. |
| 7 | Caches | Instruction cache 16 KB. Data cache 32 KB, 32-byte lines. | Instruction cache 32 KB. Data cache 64 KB, 64-byte lines. | Fewer PSRAM accesses for code and pixel data. |
| 8 | PSRAM | 80 MHz only. | 80 MHz, or 120 MHz in the `-120MHz_ex` build. | The `-120MHz_ex` build renders approximately 30 % faster and uses a pixel clock of 20 MHz. |

> [!NOTE]
> The frame rate of the original project was not measured. Its performance monitor showed only on the panel, not in the log.
> To measure it, flash the original firmware again. This overwrites the firmware on the board.

---

## 2 Draw path

### 2.1 Original project

```mermaid
flowchart LR
    flow["EEZ flow<br/>integer values"] --> meter["lv_meter<br/>ticks, labels, needle"]
    meter -- "draw, every 30 ms" --> db[("Draw buffer<br/>PSRAM, 230 KB")]
    db -- "CPU copy in flush" --> fb[("1 frame buffer<br/>PSRAM, 768 KB")]
    fb -- "GDMA reads PSRAM<br/>no bounce buffer" --> panel["ST7262 panel"]
```

1. The EEZ flow reads the values and gives integers to the `lv_meter` widgets.
2. A needle change makes the area of the old and of the new needle invalid.
   This area is the rectangle from the gauge center to the needle tip. For the speedometer, it can be approximately 236 × 236 pixels.
3. In this area, LVGL draws the background, the arc, the ticks, the labels and the needle again, with anti-aliasing.
4. The flush copies the draw buffer with the CPU into the frame buffer. The panel reads this frame buffer at the same time.
   Thus the panel can show a part of the old frame and a part of the new frame (a tear).
5. The GDMA reads each line directly from PSRAM. LVGL and the CPU copy use PSRAM at the same time.

### 2.2 Firmware 1.1.0

```mermaid
flowchart LR
    filter["Low-pass filter<br/>float values"] --> line["2 lv_line needles"]
    static[("Static layer<br/>PSRAM")] -- "background copy" --> lvgl["LVGL, core 1<br/>direct mode"]
    line --> lvgl
    lvgl -- "changed areas" --> fb[("2 frame buffers<br/>PSRAM, 768 KB each")]
    fb -- "interrupt, core 0<br/>10 lines" --> bb["Bounce buffer<br/>internal RAM"]
    bb -- "GDMA" --> panel["ST7262 panel"]
```

1. The filter moves each needle a small step to its target value. A needle is an `lv_line` object.
2. LVGL draws the changed areas directly into the frame buffer that the panel does not show.
   To draw the background again, LVGL copies pixels from the static layer. It does not draw ticks or labels.
3. At the end of a frame, the flush selects the new frame buffer. It waits until the panel reads it.
4. An interrupt on core 0 copies the frame buffer into a bounce buffer in internal RAM, 10 lines at a time.
5. The GDMA sends the bounce buffer to the panel.

The interrupt of step 4 must be in time. If it is late, the GDMA sends old lines, and the panel shows a tear.
The interrupt waits for PSRAM when LVGL uses PSRAM (step 2). Thus large LVGL copies can make it late.

---

## 3 Settings

| Setting | Original project | 1.1.0, normal build | 1.1.0, `-120MHz_ex` build |
|:--------|:-----------------|:--------------------|:--------------------------|
| ESP-IDF | 5.3.2 | 6.2 (v6.2-beta1) | 6.2 (v6.2-beta1) |
| PSRAM clock | 80 MHz | 80 MHz | 120 MHz |
| Pixel clock | 18 MHz | 18 MHz | 20 MHz |
| Horizontal porches (back, front, pulse) | 40, 20, 4 | 40, 20, 4 | 40, 20, 4 |
| Vertical porches (back, front, pulse) | 8, 8, 4 | 8, 8, 4 | 8, 8, 4 |
| Panel refresh rate | 41.7 Hz | 41.7 Hz | 46.3 Hz |
| Frame buffers | 1 | 2 | 2 |
| LVGL mode | partial, draw buffer of 0.3 screen | direct mode | direct mode |
| Bounce buffer | 0 (none) | 10 lines | 10 lines |
| Tear protection | none | frame-locked flush | frame-locked flush |
| LVGL refresh | timer, 30 ms | one render for each panel frame | one render for each panel frame |
| Gauges | `lv_meter`, drawn again | static layer | static layer |
| Needle values | integer | float, low-pass filter | float, low-pass filter |
| Instruction cache, data cache | 16 KB, 32 KB (32-byte lines) | 32 KB, 64 KB (64-byte lines) | 32 KB, 64 KB (64-byte lines) |
| Performance monitor | on the panel | off | off |
| Touch read period | 120 ms | 15 ms | 15 ms |
| Frames on the panel each second | not measured, 33 or less | 41.7 | 46.3 |
| Render time, average | not measured | 6.7 to 9.2 ms | 4.7 to 6.9 ms |
| Render time, maximum | not measured | 14.0 ms | 11.1 ms |
| Tears on the panel | yes | no | no |

---

## 4 The changes in detail

### 4.1 Static layer and line needles

The gauges have many parts: 111 ticks on the speedometer, labels, arcs, icons. These parts do not move.
At start, the firmware draws all gauges one time and keeps the result as a picture in PSRAM (`lv_snapshot`, `main/dashboard.c`).
The screen shows this picture as its background. The `lv_meter` objects do not stay on the screen.

The needles are `lv_line` objects on top of the picture. The firmware reads the needle geometry from the meter,
thus the needles have the same position and length as the `lv_meter` needles.

When a needle moves, LVGL copies the background below the old and the new needle from the picture and draws one line.
It does not calculate ticks, labels or arcs again.

### 4.2 Needle filter

In the original project, the EEZ flow gave integer values to the meters. The speedometer has 110 km/h on 270°.
Thus each step of 1 km/h moved the needle 2.45°, and the needle jumped.

In 1.1.0, each needle has a float position. In each frame, a first-order low-pass filter moves it to the target value
(`main/dashboard.c`, `update_needle`). The filter uses the real time between two frames.
Thus the movement is the same at 41.7 Hz and at 46.3 Hz. The time constant is `NEEDLE_SMOOTHING_S` in [`main/config.h`](main/config.h).

### 4.3 Two frame buffers and direct mode

In the original project, the panel and the CPU used the same frame buffer.
The flush copied the draw buffer into it while the panel read it. This made tears.

In 1.1.0, the driver has two frame buffers. LVGL draws directly into the buffer that the panel does not show (direct mode).
The flush then selects this buffer and waits for the next frame. LVGL copies the changed areas into the other buffer,
thus both buffers stay correct. The panel always shows a complete frame.

### 4.4 Bounce buffer

The original project calculated the bounce buffer size as a multiple of the draw buffer size.
In integer arithmetic, `10 × 800 / 115200` is 0, thus the size was 0, and the driver used no bounce buffer.
The GDMA then read each line directly from PSRAM, at the same time as LVGL and the CPU copy.

In 1.1.0, the bounce buffer has 10 lines in internal RAM (`LCD_BOUNCE_BUFFER_LINES`).
An interrupt fills it from PSRAM. The GDMA reads only internal RAM.

### 4.5 Frame-locked render loop

In the original project, LVGL drew every 30 ms (`CONFIG_LV_DISP_DEF_REFR_PERIOD` 30), and the panel showed a frame every 24 ms.
Thus some frames showed the same image two times, and the needle speed changed from frame to frame.

In 1.1.0, the main loop renders one time for each panel frame (`main/main.c`).
The flush waits for the start of the next frame (`main/display.c`). Each panel frame shows a new image.

### 4.6 Less load on the CPU

- The EEZ flow framework (approximately 11000 lines) evaluated all widget properties in each loop. 1.1.0 does not use it.
- The performance monitor drew its label on the panel in each frame. 1.1.0 shows the render time in the log only (`DEBUG_MESSAGES`).
- Larger caches keep more code and pixel data in the chip. The CPU reads PSRAM less frequently.

### 4.7 Tears in the first 2026 builds (1.0.0 and 1.1.0)

The first ESP-IDF 6 build of this firmware already had items 4.1 to 4.6.
It used a pixel clock of 25 MHz and still showed tears. Two changes removed them:

| # | Change | Effect | Version |
|:-:|:-------|:-------|:-------:|
| 1 | The flush gives one line to the panel driver, not the full frame. | The driver does not write 768 KB from the cache back to PSRAM with the interrupts off. | 1.0.0 |
| 2 | Panel settings of [DoorMoji](https://github.com/Reutertu3/DoorMoji): pixel clock 18 MHz, horizontal porches 40 and 20, bounce buffer 10 lines, no DMA restart at each VSYNC. | The panel needs less PSRAM bandwidth and has more time for each line. A late interrupt does not shift the image. | 1.1.0 |

> [!IMPORTANT]
> Change 1 alone did not remove the tears: firmware 1.0.0 still tore on the board.
> The four panel settings of change 2 changed together in 1.1.0. Thus it is not known which of them removed the tears.

**One-line flush.** In direct mode, the flush calls `esp_lcd_panel_draw_bitmap` with the frame buffer.
The driver does not copy the pixels. It only selects the buffer.
But the driver also writes the cache back to PSRAM for the lines of the call (`esp_cache_msync`).
With the full frame, it writes 768 KB, with the interrupts off, and the bounce buffer interrupt must wait.
The bounce buffer interrupt reads the frame buffer through the same cache. Thus it does not need the write-back.
The flush now gives one line (`main/display.c`). DoorMoji found the same problem (DoorMoji commit `ac96967`).

**Panel settings.**

| Setting | Why it helps |
|:--------|:-------------|
| Pixel clock 18 MHz in place of 25 MHz | The panel reads 28 % less data each second. More PSRAM bandwidth stays free for LVGL. The bounce buffer interrupt has more time. |
| Horizontal porches 40 and 20 in place of 8 and 8 | Each line has 64 clocks of blanking in place of 20. The GDMA and the panel have more time between two lines. |
| Bounce buffer 10 lines in place of 20 | Each interrupt copies less data. The interrupt is shorter and blocks core 0 for less time. |
| `CONFIG_LCD_RGB_RESTART_IN_VSYNC` not set | With this option, the driver restarts the GDMA at each VSYNC. If the VSYNC interrupt is late, the restart shifts the image for one frame. Without it, the driver restarts the GDMA only after a desync. |

The ST7262 data sheet gives 23 to 27 MHz for the pixel clock. 18 MHz and 20 MHz are below this range,
but the panel shows a correct image (test on the board, also in DoorMoji).

The fewer frames each second do not make the needles less smooth. Each frame is complete and comes at a regular time.
At 25 MHz, the panel lost frames, and the render time was almost one full frame (maximum 13 to 16 ms of 16.4 ms).

### 4.8 PSRAM at 120 MHz (`-120MHz_ex` build)

With PSRAM at 120 MHz, LVGL draws approximately 30 % faster, and the bounce buffer interrupt waits less.
Thus this build can use a pixel clock of 20 MHz (46.3 Hz). The image is clean on the board.
The build is experimental. Refer to [README.md, 6.2](README.md#62-why-the-120-mhz-build-is-experimental).

---

## 5 What did not help

These measurements were made on the board at PSRAM 80 MHz and pixel clock 25 MHz, with the one-line flush.

| Change | Lost panel frames in 60 s |
|:-------|--------------------------:|
| Bounce buffer 20 lines (start value) | 6 |
| Bounce buffer 10, 16 or 40 lines | more than 40 |
| Bounce buffer 24 lines | 6 |
| Bounce buffer 30 lines | 1 |
| Pixel clock 23 MHz, bounce buffer 20 lines | 0 |

- A different bounce buffer size alone did not remove the lost frames. 10 lines were bad at 25 MHz, with porches of 8,
  but are good at 18 MHz, with porches of 40 and 20.
- Pixel clock 23 MHz removed the lost frames in the log, but the panel still tore (firmware 1.0.0).

---

## 6 How to examine the display

### 6.1 Counters in the log

With `DEBUG_MESSAGES` 1, the log shows each 5 s:

```text
main: Render time: average 7.50 ms, maximum 12.60 ms. Lost panel frames: 0
```

| Value | Limit |
|:------|:------|
| Render time, maximum | Less than one frame time (24 ms at 18 MHz, 21.6 ms at 20 MHz). Keep a margin. |
| Lost panel frames | Must not increase. A lost frame is a frame that the driver had to restart. |

The Information page of the menu also shows the lost panel frames.

### 6.2 Look at the panel

> [!WARNING]
> The counters do not find all tears. Firmware 1.0.0 showed 0 lost panel frames and a correct VSYNC time,
> but the panel tore. After each change of the panel settings, look at the panel in demo mode for one minute or more.

1. Set `SERIAL_DEMO_MODE` to `1` in [`main/config.h`](main/config.h). The needles then move all the time.
2. Build and flash the firmware.
3. Look at the needles of the main screen and of the secondary screen for one minute or more.
4. Make sure that no needle breaks, jumps or shows lines at a wrong position.

### 6.3 Change the panel settings

All values are in [`main/config.h`](main/config.h). Change one value at a time. Then do 6.1 and 6.2.

| Value | Normal build | `-120MHz_ex` build |
|:------|:-------------|:-------------------|
| `LCD_PIXEL_CLOCK_HZ` | 18 MHz | 20 MHz |
| `LCD_HSYNC_BACK_PORCH`, `LCD_HSYNC_FRONT_PORCH`, `LCD_HSYNC_PULSE_WIDTH` | 40, 20, 4 | 40, 20, 4 |
| `LCD_VSYNC_BACK_PORCH`, `LCD_VSYNC_FRONT_PORCH`, `LCD_VSYNC_PULSE_WIDTH` | 8, 8, 4 | 8, 8, 4 |
| `LCD_BOUNCE_BUFFER_LINES` | 10 | 10 |
