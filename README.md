<div align="center">

# VDO Dashboard for ESP32-S3

**A smooth, frame-locked vehicle dashboard on a 5.0 in 800 × 480 RGB display**

[![Firmware](https://github.com/Reutertu3/VDO_ESP32S3_Display/actions/workflows/firmware.yml/badge.svg)](https://github.com/Reutertu3/VDO_ESP32S3_Display/actions/workflows/firmware.yml)
[![Release](https://img.shields.io/github/v/release/Reutertu3/VDO_ESP32S3_Display)](https://github.com/Reutertu3/VDO_ESP32S3_Display/releases/latest)
[![Web flasher](https://img.shields.io/badge/web%20flasher-install-ff6700?logo=googlechrome&logoColor=white)](https://reutertu3.github.io/VDO_ESP32S3_Display/)
![ESP32-S3](https://img.shields.io/badge/MCU-ESP32--S3-E7352C?logo=espressif&logoColor=white)
![ESP-IDF](https://img.shields.io/badge/ESP--IDF-v6.2-E7352C?logo=espressif&logoColor=white)
![LVGL](https://img.shields.io/badge/LVGL-8.3.11-343839)
![Display](https://img.shields.io/badge/display-800%C3%97480%20%40%2042%20Hz-ff6700)
![Docs](https://img.shields.io/badge/docs-ASD--STE100-blue)
![License](https://img.shields.io/badge/license-Apache%202.0-green)

<img src="docs/images/screen_main.png" alt="Main screen: speedometer at 87 km/h" width="720">

**[Web flasher](https://reutertu3.github.io/VDO_ESP32S3_Display/)**: write the latest release to the board from Chrome or Edge.
Refer to [8.7.1](#871-with-the-web-flasher).

</div>

---

## Contents

1. [Description](#1-description)
2. [Screens](#2-screens)
3. [Hardware](#3-hardware)
4. [Wiring](#4-wiring)
5. [Software architecture](#5-software-architecture)
6. [The two builds](#6-the-two-builds)
7. [Releases and CI](#7-releases-and-ci)
8. [Procedures](#8-procedures)
9. [Configuration](#9-configuration)
10. [Troubleshooting](#10-troubleshooting)
11. [Project structure](#11-project-structure)
12. [Documentation rules (ASD-STE100)](#12-documentation-rules-asd-ste100)
13. [License](#13-license)

Other documents:

| Document | Content |
|:---------|:--------|
| [INTERFACE.md](INTERFACE.md) | Vehicle data interface: UART, line format, fields, checksum, parser rules |
| [GRAPHICS.md](GRAPHICS.md) | Graphics pipeline: why the display runs smoothly, measurements, how to examine the display |
| [CHANGELOG.md](CHANGELOG.md) | Changes of each release |

---

## 1 Description

This firmware shows vehicle data on a JC8048W550 display board.
The vehicle data comes in as ASCII lines on a UART. Refer to [INTERFACE.md](INTERFACE.md).

| Data | Key | Unit | Gauge |
|:-----|:---:|:-----|:------|
| Speed | `SPD` | km/h | Speedometer, 0 to 110 km/h |
| Coolant temperature | `WTR` | °C | "Wasser", 40 to 140 °C |
| Oil temperature | `OIL` | °C | "Schmierung", 40 to 140 °C |
| Battery voltage | `BAT` | V | "Batterie", 8 to 16 V |
| GPS fix | `GPS` | 0 / 1 | Spinner and text when there is no fix |

**Main features**

- 🎯 **Frame-locked output.** The UI loop runs at the panel refresh rate. There is no tearing.
- 🪶 **Smooth needles.** A low-pass filter moves the needles. Data at 5 Hz or 10 Hz gives smooth movement.
- ⚡ **Static layer.** The firmware draws the dials one time at start. During operation, LVGL draws only the needles.
- 🧵 **Two cores.** Core 1 runs only the UI. Core 0 runs the UART, the touch and the display interrupt.
- 🛡️ **Safe input.** The UART parser rejects bad numbers, values out of range and lines with a wrong checksum.
- 🚀 **Two builds.** A normal build, and an experimental build with PSRAM at 120 MHz (30 % shorter render time).
- ℹ️ **Menu.** Touch and hold the screen (not a button) for 1 s. The menu shows the firmware, the display and the vehicle data link.
- 🎨 **Colour calibration.** Saturation, contrast, gamma and the gain of each colour channel, with a test picture. The panel shows each change at once.
- 🔍 **Debug messages.** One switch enables the frame rate, the render time and the lost frames on the USB-C log.

> [!NOTE]
> The firmware starts in **demo mode**. In demo mode, all needles move from minimum to maximum and back.
> To use real vehicle data, refer to [8.3](#83-connect-the-vehicle-data).

---

## 2 Screens

The screenshots come from the real firmware code. The tool [`tools/screenshots/build.sh`](tools/screenshots/build.sh) makes them on a PC (refer to [8.6](#86-make-the-screenshots)).

| Main screen | Main screen, no GPS fix |
|:-----------:|:-----------------------:|
| <img src="docs/images/screen_main.png" alt="Main screen" width="400"> | <img src="docs/images/screen_main_gps_wait.png" alt="Main screen without GPS fix" width="400"> |
| Speedometer. Push **Monitor** to open the secondary screen. | Without a GPS fix, a spinner and the text "Warten auf Satelliten..." show. |

| Secondary screen |
|:----------------:|
| <img src="docs/images/screen_secondary.png" alt="Secondary screen" width="400"> |
| Coolant temperature, battery voltage and oil temperature. Push **Main** to go back. |

### 2.1 Menu

Touch and hold a screen (not a button) for 1 s to open the menu. The menu has two pages.
Push **Information** or **Colour** to change the page. Push **Close** to go back to the dashboard.

| Information | Colour |
|:-----------:|:------:|
| <img src="docs/images/screen_info.png" alt="Information page" width="400"> | <img src="docs/images/screen_colour.png" alt="Colour page" width="400"> |

While the menu is open, the dashboard stops: the needles and the GPS spinner do not move. LVGL then draws only the menu.

The **Information** page shows these items. It updates them two times per second.

| Item | Content |
|:-----|:--------|
| Firmware | Version, build date and time. `-120MHz_ex` shows the experimental build. |
| ESP-IDF | ESP-IDF version of the build |
| Display, PSRAM | Resolution, pixel clock, refresh rate, PSRAM clock |
| Free memory | Free internal RAM and free PSRAM |
| Uptime | Time since the start |
| Lost panel frames | Refer to [5.3](#53-frame-rate-and-psram-bandwidth) |
| Vehicle data | `Demo mode`, `No data received`, `No data for N s` (more than 2 s), or `Connected, last line N ms ago` |
| Lines | Accepted and rejected UART lines since the start |
| Speed … Battery | The last valid values (refer to [INTERFACE.md](INTERFACE.md)) |

The **Colour** page calibrates the colours of the panel. Each panel drifts in its own way, for example to green.

| Value | Range | Function |
|:------|:-----:|:---------|
| Saturation | 0 … 200 % | 0 % is grey. More than 100 % gives stronger colours. |
| Contrast | 50 … 150 % | Contrast about the middle grey |
| Gamma | 50 … 200 % | The exponent in percent. More is darker in the mid tones. |
| Red, Green, Blue | 50 … 150 % | The gain of each channel. Use them to remove a colour tint. |

1. Open the menu. Push **Colour**.
2. Move a slider. The panel shows the change at once.
3. Look at the test picture. Make sure that the grey ramp stays grey from black to white.
4. To go back to 100 % for all values, push **Reset**.
5. Push **Close**. The firmware saves the values in NVS. They stay after a restart.

The firmware converts each drawn pixel through a table of all 65 536 RGB565 colours (128 KB in internal RAM).
The model is the same as in DoorMoji. At 100 % for all values, the firmware does not convert: there is no cost.
With a calibration, the render time increases by approximately 1.5 ms for each frame.

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Main: Start
    Main --> Secondary: Push "Monitor"
    Secondary --> Main: Push "Main"
    Main --> Info: Hold 1 s
    Secondary --> Info: Hold 1 s
    Info --> Main: Push "Close" (opened on Main)
    Info --> Secondary: Push "Close" (opened on Secondary)
    Info: Menu, Information page (dashboard stopped)
    Colour: Menu, Colour page (dashboard stopped)
    Info --> Colour: Push "Colour"
    Colour --> Info: Push "Information"
    Colour --> Main: Push "Close" (save)
    state Main {
        direction LR
        NoFix: No GPS fix (spinner)
        Fix: GPS fix
        NoFix --> Fix: GPS=1
        Fix --> NoFix: GPS=0
    }
```

---

## 3 Hardware

| Item | Specification |
|:-----|:--------------|
| Board | JC8048W550C_I (Guition / Shenzhen Jingcai) |
| Module | ESP32-S3-WROOM-1 N16R8: 16 MB flash (Puya PY25Q128HA), 8 MB octal PSRAM |
| Display | 5.0 in IPS, ST7262 driver, 800 × 480, RGB565 on a 16-bit parallel RGB bus |
| Touch | GT911 capacitive touch on I2C |
| USB-C | CH340C USB-to-UART converter on UART0 (log and flash) |
| Supply | 5 V, approximately 320 mA |

Reference documents in [`Doc/`](Doc/):

| Document | Content | In this repository |
|:---------|:--------|:------------------:|
| [`JC8048W550-1.png`](Doc/JC8048W550-1.png), [`JC8048W550-2.png`](Doc/JC8048W550-2.png) | Board schematic | ✅ |
| [`5.0 inches IO pin distribution.xlsx`](Doc/5.0%20inches%20IO%20pin%20distribution.xlsx) | Pin table | ✅ |
| [`Dimensions.png`](Doc/Dimensions.png) | Board dimensions | ✅ |
| `JC8048B050N_I.pdf` | Panel data sheet (ST7262 timing) | ❌ |
| `JC8048W550 Specifications-EN .pdf` | Board specification | ❌ |

The files marked ❌ are third-party data sheets. Get them from the board supplier.
This README contains all data from these files that the firmware uses.

> [!IMPORTANT]
> The native USB lines of the ESP32-S3 (IO19, IO20) are also the touch I2C lines.
> The USB-C connector connects to the CH340C, not to the native USB. Thus the firmware does not use the native USB.

---

## 4 Wiring

### 4.1 Pin assignment

| Function | GPIO | Note |
|:---------|:-----|:-----|
| RGB data B0 … B4 | 8, 3, 46, 9, 1 | Panel B3 … B7 |
| RGB data G0 … G5 | 5, 6, 7, 15, 16, 4 | Panel G2 … G7 |
| RGB data R0 … R4 | 45, 48, 47, 21, 14 | Panel R3 … R7 |
| HSYNC, VSYNC, DE, PCLK | 39, 41, 40, 42 | |
| Backlight enable | 2 | Active high. The pin table shows IO21. The schematic shows IO2. IO2 is correct. |
| Touch SDA, SCL | 19, 20 | 4.7 kΩ pull-up resistors on the board |
| Touch reset, interrupt | 38, 18 | Not used by the firmware. The touch is polled. |
| **Vehicle data RX** | **17** | UART1, connector P4 |
| Log TX, RX | 43, 44 | UART0 to the CH340C |

### 4.2 Vehicle data connection

Use connector **P4** (4-pin, 1.25 mm pitch). The full specification is in [INTERFACE.md](INTERFACE.md).

```mermaid
flowchart LR
    subgraph src["Data source (3.3 V UART)"]
        gnd1["GND"]
        tx["TX"]
    end
    subgraph p4["JC8048W550, connector P4"]
        p1["1 GND"]
        p2["2 3.3 V (do not use)"]
        p3["3 IO17 = UART1 RX"]
        p4n["4 IO18 (do not use)"]
    end
    gnd1 --- p1
    tx -- "115200 8N1" --> p3
```

> [!CAUTION]
> Do not connect the data source to IO18. IO18 is the GT911 interrupt line (through R17 = 0 Ω).
> A signal on IO18 can change the touch I2C address and stop the touch.

> [!CAUTION]
> The data source must use 3.3 V signal levels. A 5 V or 12 V signal causes damage to the ESP32-S3.

---

## 5 Software architecture

### 5.1 Tasks and cores

```mermaid
flowchart LR
    subgraph core0["Core 0"]
        direction TB
        uart["serial task<br/>UART1 RX, parser"]
        touch["touch task<br/>GT911 poll, 15 ms"]
        isr["LCD interrupt<br/>bounce buffer copy"]
    end
    subgraph core1["Core 1"]
        direction TB
        ui["ui task<br/>needle filter, LVGL"]
    end
    uart -- "serialdata_get()<br/>spinlock" --> ui
    touch -- "one 32-bit word" --> ui
    isr -- "frame start<br/>semaphore" --> ui
    ui -- "frame buffer" --> panel[("RGB panel<br/>41.7 Hz")]
```

| Core | Task or interrupt | Function |
|:----:|:------------------|:---------|
| 0 | `serial` | Reads UART1 and parses the lines. |
| 0 | `touch` | Reads the GT911 each 15 ms. |
| 0 | LCD interrupt | Copies the frame buffer into the bounce buffer. |
| 1 | `ui` | Runs LVGL. Only this task calls LVGL functions. |

### 5.2 Display pipeline

The firmware uses these steps to get the panel refresh rate:

1. At start, the firmware makes each screen with LVGL meters, labels and icons. The meters have no needles.
2. The firmware draws each screen one time into an image in PSRAM (the **static layer**). Then it deletes these widgets.
3. During operation, a screen has only the static layer, the needles, the pivots, the button and the GPS status.
4. LVGL draws only the changed areas. To redraw the background, LVGL copies pixels from the static layer.
5. LVGL draws directly into one of two frame buffers in PSRAM (**direct mode**).
6. At the end of a frame, the firmware selects the new buffer. Then it waits for the next panel frame.
   Thus LVGL never writes into the buffer that the panel shows.
7. A bounce buffer in internal RAM supplies the panel. An interrupt fills it from PSRAM, 10 lines at a time.

```mermaid
flowchart LR
    static[("Static layer<br/>PSRAM")] -- "background copy" --> lvgl["LVGL<br/>core 1"]
    lvgl -- "changed areas" --> fb0[("Frame buffer A<br/>PSRAM, 768 KB")]
    lvgl -. "next frame" .-> fb1[("Frame buffer B<br/>PSRAM, 768 KB")]
    fb0 -- "interrupt, core 0<br/>10 lines" --> bb["Bounce buffer<br/>internal RAM"]
    fb1 -.-> bb
    bb -- "GDMA" --> panel["ST7262 panel"]
```

```mermaid
sequenceDiagram
    participant UI as ui task (core 1)
    participant LV as LVGL
    participant DRV as RGB driver
    participant P as Panel
    loop One panel frame
        UI->>UI: Filter the needle values
        UI->>LV: lv_timer_handler()
        LV->>LV: Draw changed areas into the back buffer
        LV->>DRV: Show the back buffer (one line, no cache write-back)
        DRV-->>P: Change the buffer at the next frame start
        P-->>UI: Frame start (semaphore)
    end
```

### 5.3 Frame rate and PSRAM bandwidth

The panel refresh rate is the maximum frame rate:

```text
refresh rate = PCLK / ((800 + HBP + HFP + HPW) × (480 + VBP + VFP + VPW))
             = PCLK / ((800 + 40 + 20 + 4) × (480 + 8 + 8 + 4))
             = PCLK / (864 × 500)
             = 41.7 Hz at 18 MHz (normal build, one frame each 24 ms)
             = 46.3 Hz at 20 MHz (-120MHz_ex build, one frame each 21.6 ms)
```

The panel and LVGL use the same PSRAM. The panel reads 768 KB in each frame. LVGL reads and writes the changed areas.
If the bounce buffer copy is late, the panel shows wrong lines for one frame: the image tears.

```mermaid
flowchart TD
    A["Fast needle movement"] --> B["Large changed areas"]
    B --> C["LVGL copies much data<br/>PSRAM to PSRAM"]
    C --> D{"PSRAM bandwidth<br/>sufficient?"}
    D -- "yes" --> E["Bounce buffer on time"]
    D -- "no" --> F["Bounce buffer late"]
    F --> H["Wrong lines for one frame = tear"]
    E --> I["Clean frame"]
```

The full history and the measurements are in [GRAPHICS.md](GRAPHICS.md).
The panel settings are the same as in [DoorMoji](https://github.com/Reutertu3/DoorMoji), which runs on the same board with no tearing:

| Setting | Value | Why |
|:--------|:------|:----|
| Pixel clock | 18 MHz (`-120MHz_ex`: 20 MHz) | The panel reads less data each second. More PSRAM bandwidth stays free for LVGL. PSRAM at 120 MHz has more bandwidth. |
| Horizontal porches | back 40, front 20 | Longer line blanking: more time for the DMA between two lines. |
| Bounce buffer | 10 lines | Short interrupts on core 0 |
| `CONFIG_LCD_RGB_RESTART_IN_VSYNC` | not set | With this option, the driver restarts the DMA at each VSYNC. A late VSYNC interrupt then shifts the image. Without it, the driver restarts the DMA only after a desync. |
| Flush | one line | The flush gives one line to `esp_lcd_panel_draw_bitmap`, not the full frame. With a full frame, the driver writes 768 KB from the cache back to PSRAM with the interrupts off. The bounce buffer reads through the same cache and does not need this write-back. |

Version 1.0.0 used 23 MHz or 25 MHz, porches of 8 and 8, a bounce buffer of 20 lines and a DMA restart at each VSYNC.
The image tore on the board, but the counters in the log did not show it.

The log shows the frame rate each 5 seconds, for example `I (12345) main: 41.7 FPS`.
With `DEBUG_MESSAGES` 1, it also shows the render time and the lost panel frames (refer to [8.4](#84-get-debug-messages)).
A lost panel frame is a frame that the driver had to restart. The counter does not find all tears.
Thus look at the panel after each change of the panel settings.

> [!NOTE]
> When no needle moves, the frame rate decreases. This is correct. LVGL does not draw a frame that has no change.

### 5.4 Panel timing against the ST7262 data sheet

| Parameter | Data sheet | Firmware | Result |
|:----------|:-----------|:---------|:------:|
| Pixel clock | 23 … 27 MHz (typical 25) | 18 MHz, `-120MHz_ex`: 20 MHz | ⚠️ Below the range. The panel shows a correct image (test on the board, also in DoorMoji). |
| Horizontal period | typical 816, maximum 896 PCLK | 864 PCLK | ✅ |
| Vertical period | typical 496, maximum 504 lines | 500 lines | ✅ |
| HSYNC, VSYNC polarity | active low | active low | ✅ |
| DE polarity | active high | active high | ✅ |
| Backlight after signal start | 250 ms or more | 250 ms or more | ✅ |

The ST7262 counts the sync pulse as part of the back porch. The ESP32-S3 counts them separately.

---

## 6 The two builds

Each release has two builds. The source code is the same. The file [`sdkconfig.psram120`](sdkconfig.psram120) makes the difference.

| Item | Normal build | `-120MHz_ex` build |
|:-----|:-------------|:-------------------|
| Release file | `vdo-dashboard-vX.Y.Z.zip` | `vdo-dashboard-vX.Y.Z-120MHz_ex.zip` |
| Version in the log and the menu | `1.1.0` | `1.1.0-120MHz_ex` |
| PSRAM clock | 80 MHz | 120 MHz (experimental in ESP-IDF) |
| Flash clock | 80 MHz | 120 MHz (above the 104 MHz rating) |
| Pixel clock | 18 MHz | 20 MHz |
| Panel refresh rate | 41.7 Hz | 46.3 Hz |
| Use | **Operation in the vehicle** | Tests, stable temperature |

### 6.1 Measurements

Measured on the board in demo mode, 60 s, ESP-IDF v6.2-beta1, `DEBUG_MESSAGES` 1:

| Measurement | Normal build (18 MHz) | `-120MHz_ex` build (20 MHz) |
|:------------|-------------:|-------------------:|
| Render time, average | 6.7 to 9.2 ms | 4.7 to 6.9 ms |
| Render time, average, with a colour calibration | – | 6.1 to 7.9 ms |
| Render time, maximum (after start) | 14.0 ms | 11.1 ms |
| Lost panel frames | 0 | 0 |
| Frame rate with moving needles | 41.7 FPS | 46.3 FPS |

The render time must stay below one panel frame (24 ms at 18 MHz, 21.6 ms at 20 MHz).

> [!NOTE]
> 20 MHz in the `-120MHz_ex` build was checked on the board: the image is clean. If the image tears on another board, set 18 MHz in [`main/config.h`](main/config.h).

### 6.2 Why the 120 MHz build is experimental

> [!WARNING]
> Do not use the `-120MHz_ex` build in a vehicle. A vehicle has large temperature changes.

- ESP-IDF marks octal PSRAM at 120 MHz as experimental. The timing is tuned one time at start.
  After a temperature change of approximately 20 °C, PSRAM access can fail at random. The code runs from PSRAM.
  Thus the firmware crashes.
- ESP-IDF can adjust the timing with the temperature sensor, but only with GigaDevice or XMC flash.
  This board has Puya flash. With this option, the start stops.
- Flash and PSRAM share the MSPI clock. ESP-IDF has no timing table for flash at 80 MHz with PSRAM at 120 MHz.
  Thus the flash also runs at 120 MHz. The flash is rated 104 MHz.

The same build runs on [DoorMoji](https://github.com/Reutertu3/DoorMoji) on the same board.
Its [GRAPHICS.md](https://github.com/Reutertu3/DoorMoji/blob/main/GRAPHICS.md#fourth-round-psram-at-120-mhz) has the details.

---

## 7 Releases and CI

The workflow [`.github/workflows/firmware.yml`](.github/workflows/firmware.yml) runs on GitHub Actions.

```mermaid
flowchart LR
    push["Push, pull request<br/>or tag v*"] --> test["host-test<br/>parser and colour table tests"]
    test --> b1["firmware<br/>normal build"]
    test --> b2["firmware<br/>-120MHz_ex build"]
    b1 --> art["Build artifacts<br/>(zip)"]
    b2 --> art
    art --> tag{"Tag v*?"}
    tag -- "yes" --> rel["release<br/>GitHub release with<br/>both zip files and<br/>CHANGELOG section"]
    tag -- "no" --> done["End"]
```

| Job | Function |
|:----|:---------|
| `host-test` | Compiles and runs [`test/test_serialdata.c`](test/test_serialdata.c) and [`test/test_calib.c`](test/test_calib.c) with gcc. |
| `firmware` | Builds the two builds in the container `espressif/idf:v6.2-beta1`. A compiler warning in `main/` stops the job. |
| `release` | Only for a tag `v*`. Makes a GitHub release with the two zip files and the section of the version from [CHANGELOG.md](CHANGELOG.md). |

The workflow [`.github/workflows/pages.yml`](.github/workflows/pages.yml) runs after each successful run of **Firmware**.
It publishes the [web flasher](https://reutertu3.github.io/VDO_ESP32S3_Display/) on GitHub Pages
with the two builds of the latest release (refer to 8.7).
GitHub sends release files without CORS headers, thus the browser cannot read them from the release directly.
The workflow copies `vdo-dashboard-full.bin` of each build to the Pages site and writes a manifest for each build.

> [!NOTE]
> Before the first run, set **Settings, Pages, Source** to **GitHub Actions** in the repository.

Each zip file contains:

| File | Content |
|:-----|:--------|
| `vdo-dashboard-full.bin` | Bootloader, partition table and application in one file. Write it at address `0x0`. |
| `bootloader/bootloader.bin`, `partition_table/partition-table.bin`, `vdo_dashboard.bin` | The separate parts |
| `flash_args` | Addresses and options for `esptool write-flash @flash_args` |

---

## 8 Procedures

### 8.1 Build and flash the firmware

**Requirements:** ESP-IDF v6.2 (installed with EIM), a USB-C cable.

1. Open a terminal in the project folder.
2. Activate ESP-IDF:
   ```sh
   source ~/.espressif/tools/activate_idf_v6.2-beta1.sh
   ```
3. Build the firmware:
   ```sh
   idf.py build
   ```
4. Connect the board to the PC with the USB-C cable.
5. Flash the firmware and start the monitor:
   ```sh
   idf.py -p /dev/ttyUSB0 flash monitor
   ```
6. To stop the monitor, push <kbd>Ctrl</kbd> + <kbd>]</kbd>.

> [!TIP]
> The first build downloads LVGL and the GT911 driver into `managed_components/`.
> The file `sdkconfig.defaults` contains all project settings. If you delete `sdkconfig`, the build makes it again.

### 8.2 Build the 120 MHz build

> [!WARNING]
> This build is experimental. Refer to [6.2](#62-why-the-120-mhz-build-is-experimental).

1. Do steps 1 and 2 of [8.1](#81-build-and-flash-the-firmware).
2. Build into a separate folder:
   ```sh
   idf.py -B build-psram120 -D SDKCONFIG=build-psram120/sdkconfig \
          -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.psram120" build
   ```
3. Flash the firmware:
   ```sh
   idf.py -B build-psram120 -p /dev/ttyUSB0 flash monitor
   ```
4. Make sure that the log shows `App version: 1.1.0-120MHz_ex` and `PSRAM 120 MHz`.

### 8.3 Connect the vehicle data

1. Open [`main/config.h`](main/config.h).
2. Set `SERIAL_DEMO_MODE` to `0`.
3. Connect the data source to connector P4 (refer to [4.2](#42-vehicle-data-connection)).
4. Build and flash the firmware (refer to [8.1](#81-build-and-flash-the-firmware)).
5. Send a test line from the data source, for example `SPD=50`.
6. Make sure that the speedometer needle moves to 50 km/h.

The line format is in [INTERFACE.md](INTERFACE.md).

### 8.4 Get debug messages

The debug messages show:

- Received UART lines and rejected UART lines, with the cause.
- Touch press and release, with the position.
- Screen changes.
- Each 5 seconds: the render time and the lost panel frames, for example
  `main: Render time: average 7.50 ms, maximum 12.60 ms. Lost panel frames: 0`.
- Opening and closing of the menu, and the saved colour calibration.

The render time is the LVGL time for one frame, without the wait for the panel.
It must stay below one panel frame (24 ms at 18 MHz, 21.6 ms at 20 MHz).
The number of lost panel frames must not increase.
The Information page of the menu also shows the lost panel frames and the vehicle data link, without a new build.

1. Open [`main/config.h`](main/config.h).
2. Set `DEBUG_MESSAGES` to `1`.
3. Build and flash the firmware (refer to [8.1](#81-build-and-flash-the-firmware)).
4. Connect the USB-C connector to the PC. The port shows as `/dev/ttyUSB0` on Linux.
5. Start a serial monitor at 115200 baud:
   ```sh
   idf.py -p /dev/ttyUSB0 monitor
   ```

### 8.5 Test the UART parser and the colour table on a PC

> [!NOTE]
> Do not activate ESP-IDF in the terminal for this procedure. The ESP-IDF tools replace the PC assembler.

1. Open a **new** terminal in the project folder.
2. Compile and run the test:
   ```sh
   gcc -std=c11 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -DSERIALDATA_HOST_TEST \
       -Imain test/test_serialdata.c main/serialdata.c -lm -o /tmp/test_serialdata \
     && /tmp/test_serialdata
   ```
3. Make sure that the output is `test_serialdata: all checks passed`.
4. Compile and run the colour table test:
   ```sh
   gcc -std=c11 -Wall -Wextra -DCALIB_HOST_TEST -Imain test/test_calib.c main/calib.c -lm \
       -o /tmp/test_calib && /tmp/test_calib
   ```
5. Make sure that the output is `test_calib: all checks passed`.

### 8.6 Make the screenshots

The tool runs the real dashboard code with LVGL on a PC.

**Requirements:** gcc, Python 3 with Pillow, LVGL in `managed_components/` (do step 8.1 one time).

1. Open a new terminal in the project folder. Do not activate ESP-IDF.
2. Run the tool:
   ```sh
   tools/screenshots/build.sh
   ```
3. Make sure that the tool writes the PNG files into `docs/images/`.

### 8.7 Flash a release

#### 8.7.1 With the web flasher

**Requirements:** Chrome or Edge on a computer. Other browsers cannot write to a serial port.

1. Connect the board to the computer with a USB cable.
2. Open the [web flasher](https://reutertu3.github.io/VDO_ESP32S3_Display/).
3. Select the build. Use the normal build for the vehicle.
4. Click **Connect** and select the serial port of the board.
5. Click **Install**.
6. Push the reset button of the board, or disconnect and connect the cable.

> [!NOTE]
> The full installation writes the flash from address `0x0` to the end of the application.
> This also erases the NVS partition, thus the colour calibration goes back to the neutral values.

#### 8.7.2 With esptool

**Requirements:** `esptool` (in ESP-IDF, or `pip install esptool`).

1. Download the zip file from the [releases](https://github.com/Reutertu3/VDO_ESP32S3_Display/releases). Use the normal build for the vehicle.
2. Unzip the file.
3. Open a terminal in the unzipped folder.
4. Write the firmware:
   ```sh
   esptool --chip esp32s3 -p /dev/ttyUSB0 write-flash 0x0 vdo-dashboard-full.bin
   ```

### 8.8 Make a release

1. Change `PROJECT_VER` in [`CMakeLists.txt`](CMakeLists.txt).
2. Add a section `## X.Y.Z (date)` at the top of [CHANGELOG.md](CHANGELOG.md).
3. Commit the changes.
4. Make a tag and push it:
   ```sh
   git tag vX.Y.Z
   git push origin main vX.Y.Z
   ```
5. Make sure that the workflow **Firmware** completes. The release then shows the two zip files.

---

## 9 Configuration

All tuning values are in [`main/config.h`](main/config.h).

| Value | Default | Function |
|:------|:--------|:---------|
| `LCD_PIXEL_CLOCK_HZ` | 18 MHz, `-120MHz_ex`: 20 MHz | Pixel clock. It sets the refresh rate. Refer to [5.3](#53-frame-rate-and-psram-bandwidth) before you change it. |
| `LCD_HSYNC_*` | back 40, front 20, pulse 4 | Horizontal panel timing (refer to [5.4](#54-panel-timing-against-the-st7262-data-sheet)). |
| `LCD_VSYNC_*` | back 8, front 8, pulse 4 | Vertical panel timing |
| `LCD_BOUNCE_BUFFER_LINES` | 10 | Bounce buffer height. Do not set `0`. |
| `NEEDLE_SMOOTHING_S` | 0.12 s | Needle filter time constant. A larger value gives a slower needle. |
| `TOUCH_POLL_MS` | 15 ms | Touch read interval. |
| `TOUCH_LONG_PRESS_MS` | 1000 ms | Touch hold time that opens the menu. |
| `SERIAL_UART_NUM`, `SERIAL_BAUD_RATE` | 1, 115200 | Vehicle data UART. |
| `SERIAL_PIN_RX`, `SERIAL_PIN_TX` | 17, −1 | Vehicle data pins. −1 = no pin. |
| `SERIAL_DEMO_MODE` | 1 | `1` makes test data. `0` reads the UART. |
| `DEBUG_MESSAGES` | 0 | `1` sends debug messages (refer to [8.4](#84-get-debug-messages)). |

---

## 10 Troubleshooting

| Problem | Possible cause | Corrective action |
|:--------|:---------------|:------------------|
| The image tears or shows a horizontal shift for one frame. | The PSRAM bandwidth is too low for the pixel clock. | Make sure that the panel settings agree with [5.3](#53-frame-rate-and-psram-bandwidth). Decrease `LCD_PIXEL_CLOCK_HZ` in steps of 1 MHz. Look at the panel after each step. |
| The colours are wrong, or the image has a colour tint. | The panel drifts, or the calibration is wrong. | Open the menu, push **Colour**, and adjust the values. Push **Reset** for the original colours. |
| The needles do not move. | The menu is open, or no data comes in. | Push **Close**. Then touch and hold the screen for 1 s and read "Vehicle data" in the menu. |
| The `-120MHz_ex` build crashes or restarts. | The temperature changed after the start. | Use the normal build. |
| The display stays dark. | The backlight level is wrong. | Change `LCD_BK_LIGHT_ON_LEVEL`. |
| The needles do not move with vehicle data. | No valid data comes in. | Refer to [INTERFACE.md, 10](INTERFACE.md#10-diagnosis). |
| The touch does not operate. | The GT911 does not answer. | Look for `GT911 not found` in the log. Make sure that nothing connects to IO18, IO19 or IO20. |
| The frame rate is less than the refresh rate when the needles move. | The render time is longer than one frame. | Set `DEBUG_MESSAGES` to `1`. Read the render time. Decrease the needle width or the number of needles on one screen. |
| `idf.py` is not found. | ESP-IDF is not active in the terminal. | Do step 2 of [8.1](#81-build-and-flash-the-firmware). |

---

## 11 Project structure

```text
.
├── .github/workflows/
│   ├── firmware.yml        CI: parser test, two builds, release
│   └── pages.yml           Web flasher on GitHub Pages
├── flasher/index.html      Web flasher page (ESP Web Tools)
├── main/
│   ├── main.c              Start sequence and UI loop
│   ├── config.h            Pins and tuning values
│   ├── display.c/.h        RGB panel driver, LVGL display port, frame synchronization
│   ├── dashboard.c/.h      Screens, static layer, needles
│   ├── serialdata.c/.h     UART task, line parser, shared vehicle data
│   ├── touch.c/.h          GT911 driver and LVGL input device
│   ├── infomenu.c/.h       Menu: Information and Colour pages (touch and hold)
│   ├── calib.c/.h          Colour calibration: table, NVS storage
│   └── ui/                 Fonts and icons from EEZ Studio
├── test/
│   ├── test_serialdata.c   PC test for the UART parser
│   └── test_calib.c        PC test for the colour table
├── tools/screenshots/      PC tool that makes the screenshots
├── docs/images/            Screenshots
├── Doc/                    Board schematic, pin table (data sheets: local only)
├── sdkconfig.defaults      All ESP-IDF and LVGL settings
├── sdkconfig.psram120      Settings of the 120 MHz build
├── INTERFACE.md            Vehicle data interface
├── GRAPHICS.md             Graphics pipeline and smooth display
├── CHANGELOG.md            Changes of each release
├── LICENSE                 Apache License 2.0
└── CMakeLists.txt          Project and firmware version
```

---

## 12 Documentation rules (ASD-STE100)

All documentation and code comments in this project use **ASD-STE100 Simplified Technical English**.

Use this prompt when you write or change documentation, by hand or with an AI assistant:

```text
Write in ASD-STE100 Simplified Technical English.
- Use only approved STE words, or technical names and technical verbs of this project.
- Use one word for one meaning. Use the same term for the same item each time.
- Write procedural sentences with a maximum of 20 words.
- Write descriptive sentences with a maximum of 25 words.
- Write one instruction in one sentence. Write the instruction in the imperative.
- Use the active voice.
- Use numbered steps for procedures, in the sequence of the work.
- Start a step with a verb. Put a condition before the instruction ("If ..., do ...").
- Use WARNING for a risk of injury or death. Use CAUTION for a risk of damage
  to equipment. Use NOTE for supplementary information.
- Put a warning or a caution before the step that it applies to.
- Do not use contractions, slang or idioms.
- Keep technical names, code identifiers, file names and values exactly as they are.
```

---

## 13 License

Copyright 2026 M. Reuter.

The source code of this project is licensed under the [Apache License, Version 2.0](LICENSE).

**Third-party content.** The Apache License does not apply to these items:

| Item | Location | Owner |
|:-----|:---------|:------|
| LVGL 8.3.11 | `managed_components/` (downloaded at build time, not in this repository) | LVGL LLC, MIT License |
| GT911 and `esp_lcd_touch` drivers | `managed_components/` (downloaded at build time) | Espressif Systems, Apache License 2.0 |
| Bitmap fonts (Futura Heavy, DIN, Organetto) | `main/ui/ui_font_*.c` | The owners of the original typefaces |
| Board schematic, pin table, board images | `Doc/` | Shenzhen Jingcai Intelligent Co., Ltd / Espressif Systems |

"VDO" is a trademark of its owner. This project has no connection with the trademark owner.
