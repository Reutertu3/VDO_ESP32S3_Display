<div align="center">

# VDO Dashboard for ESP32-S3

**A smooth, frame-locked vehicle dashboard on a 5.0 in 800 × 480 RGB display**

![ESP32-S3](https://img.shields.io/badge/MCU-ESP32--S3-E7352C?logo=espressif&logoColor=white)
![ESP-IDF](https://img.shields.io/badge/ESP--IDF-v6.0.1-E7352C?logo=espressif&logoColor=white)
![LVGL](https://img.shields.io/badge/LVGL-8.3.11-343839)
![Display](https://img.shields.io/badge/display-800%C3%97480%20%40%2061%20Hz-ff6700)
![Docs](https://img.shields.io/badge/docs-ASD--STE100-blue)
![License](https://img.shields.io/badge/license-Apache%202.0-green)

<img src="docs/images/screen_main.png" alt="Main screen: speedometer at 87 km/h" width="720">

</div>

---

## Contents

1. [Description](#1-description)
2. [Screens](#2-screens)
3. [Hardware](#3-hardware)
4. [Wiring](#4-wiring)
5. [Software architecture](#5-software-architecture)
6. [UART protocol](#6-uart-protocol)
7. [Procedures](#7-procedures)
8. [Configuration](#8-configuration)
9. [Troubleshooting](#9-troubleshooting)
10. [Project structure](#10-project-structure)
11. [Documentation rules (ASD-STE100)](#11-documentation-rules-asd-ste100)
12. [License](#12-license)

---

## 1 Description

This firmware shows vehicle data on a JC8048W550 display board.
The vehicle data comes in on a UART line.

| Data | Unit | Gauge |
|:-----|:-----|:------|
| Speed | km/h | Speedometer, 0 to 110 km/h |
| Coolant temperature | °C | "Wasser", 40 to 140 °C |
| Oil temperature | °C | "Schmierung", 40 to 140 °C |
| Battery voltage | V | "Batterie", 8 to 16 V |
| GPS fix | yes / no | Spinner and text when there is no fix |

**Main features**

- 🎯 **Frame-locked output.** The UI loop runs at the panel refresh rate (61 Hz). There is no tearing.
- 🪶 **Smooth needles.** A low-pass filter moves the needles. Data at 5 Hz or 10 Hz gives smooth movement.
- ⚡ **Static layer.** The firmware draws the dials one time at start. During operation, LVGL draws only the needles.
- 🧵 **Two cores.** Core 1 runs only the UI. Core 0 runs the UART, the touch and the display interrupt.
- 🛡️ **Safe input.** The UART parser rejects bad numbers, values out of range and lines with a wrong checksum.
- 🔍 **Debug messages.** One switch enables debug messages on the USB-C connector.

> [!NOTE]
> The firmware starts in **demo mode**. In demo mode, all needles move from minimum to maximum and back.
> To use real vehicle data, refer to [7.2](#72-connect-the-vehicle-data).

---

## 2 Screens

The screenshots come from the real firmware code. The tool [`tools/screenshots/build.sh`](tools/screenshots/build.sh) makes them on a PC (refer to [7.5](#75-make-the-screenshots)).

| Main screen | Main screen, no GPS fix |
|:-----------:|:-----------------------:|
| <img src="docs/images/screen_main.png" alt="Main screen" width="400"> | <img src="docs/images/screen_main_gps_wait.png" alt="Main screen without GPS fix" width="400"> |
| Speedometer. Push **Monitor** to open the secondary screen. | Without a GPS fix, a spinner and the text "Warten auf Satelliten..." show. |

| Secondary screen |
|:----------------:|
| <img src="docs/images/screen_secondary.png" alt="Secondary screen" width="600"> |
| Coolant temperature, battery voltage and oil temperature. Push **Main** to go back. |

---

## 3 Hardware

| Item | Specification |
|:-----|:--------------|
| Board | JC8048W550C_I (Guition / Shenzhen Jingcai) |
| Module | ESP32-S3-WROOM-1 N16R8: 16 MB flash, 8 MB octal PSRAM |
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

Use connector **P4** (4-pin, 1.25 mm pitch).

```
   Data source                     JC8048W550, connector P4
 +-------------+                  +------------------------+
 |         GND +------------------+ 1  GND                 |
 |             |                  | 2  3.3 V  (do not use) |
 |   TX (3.3V) +------------------+ 3  IO17 = UART1 RX     |
 |             |                  | 4  IO18   (do not use) |
 +-------------+                  +------------------------+
```

> [!CAUTION]
> Do not connect the data source to IO18. IO18 is the GT911 interrupt line (through R17 = 0 Ω).
> A signal on IO18 can change the touch I2C address and stop the touch.

> [!CAUTION]
> The data source must use 3.3 V signal levels. A 5 V or 12 V signal causes damage to the ESP32-S3.

IO17 also connects to the speaker amplifier input and to the battery voltage divider (33 kΩ / 100 kΩ, through R31 = 0 Ω).
This load is acceptable for a UART input.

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
    ui -- "frame buffer" --> panel[("RGB panel<br/>61 Hz")]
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
7. A bounce buffer in internal RAM supplies the panel. This permits a higher pixel clock.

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
        LV->>DRV: Show the back buffer
        DRV-->>P: Change the buffer at the next frame start
        P-->>UI: Frame start (semaphore)
    end
```

### 5.3 Frame rate

The panel refresh rate is the maximum frame rate:

```
refresh rate = PCLK / ((800 + HBP + HFP + HPW) × (480 + VBP + VFP + VPW))
             = 25 MHz / (820 × 500)
             = 61 Hz
```

The log shows the frame rate each 5 seconds, for example `I (12345) main: 60.9 FPS`.

> [!NOTE]
> When no needle moves, the frame rate decreases. This is correct. LVGL does not draw a frame that has no change.

### 5.4 Panel timing against the ST7262 data sheet

| Parameter | Data sheet | Firmware | Result |
|:----------|:-----------|:---------|:------:|
| Pixel clock | 23 … 27 MHz (typical 25) | 25 MHz | ✅ |
| Horizontal period | typical 816, maximum 896 PCLK | 820 PCLK | ✅ |
| Vertical period | typical 496, maximum 504 lines | 500 lines | ✅ |
| HSYNC, VSYNC polarity | active low | active low | ✅ |
| DE polarity | active high | active high | ✅ |
| Backlight after signal start | 250 ms or more | 250 ms or more | ✅ |

The ST7262 counts the sync pulse as part of the back porch. The ESP32-S3 counts them separately.
Thus the firmware periods are 4 clocks longer than the typical values. They are in the limits.

---

## 6 UART protocol

| Parameter | Value |
|:----------|:------|
| Interface | UART1, RX on IO17 |
| Format | 115200 baud, 8 data bits, no parity, 1 stop bit |
| Encoding | ASCII, one message per line |
| Line end | `\n` or `\r\n` |
| Maximum line length | 127 characters |

### 6.1 Message format

```
KEY=VALUE[,KEY=VALUE...][*HH]
```

| Key | Value | Unit | Range |
|:---:|:------|:----:|:-----:|
| `SPD` | Speed | km/h | 0 … 400 |
| `WTR` | Coolant temperature | °C | −40 … 200 |
| `OIL` | Oil temperature | °C | −40 … 200 |
| `BAT` | Battery voltage | V | 0 … 40 |
| `GPS` | GPS fix: `0` = no fix, `1` = fix | – | 0 … 1 |

`*HH` is optional. `HH` is the XOR of all bytes before `*`, as two hexadecimal digits.

### 6.2 Examples

```text
SPD=87.5,GPS=1
WTR=91,OIL=104.5,BAT=13.9
SPD=87.5,GPS=1*0A
```

### 6.3 Rules

- A line can contain one or more values.
- A value that is not in the line stays at its last value.
- If the checksum is present and wrong, the firmware ignores the full line.
- The firmware ignores unknown keys.
- The firmware ignores a value that is not a number or not in range. The other values of the line stay valid.

---

## 7 Procedures

### 7.1 Build and flash the firmware

**Requirements:** ESP-IDF v6.0.1 or later, a USB-C cable.

1. Open a terminal in the project folder.
2. Activate ESP-IDF:
   ```sh
   source ~/.espressif/tools/activate_idf_v6.0.1.sh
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

### 7.2 Connect the vehicle data

1. Open [`main/config.h`](main/config.h).
2. Set `SERIAL_DEMO_MODE` to `0`.
3. Connect the data source to connector P4 (refer to [4.2](#42-vehicle-data-connection)).
4. Build and flash the firmware (refer to [7.1](#71-build-and-flash-the-firmware)).
5. Send a test line from the data source, for example `SPD=50`.
6. Make sure that the speedometer needle moves to 50 km/h.

### 7.3 Get debug messages

The debug messages show:

- Received UART lines and rejected UART lines, with the cause.
- Touch press and release, with the position.
- Screen changes.
- The render time each 5 seconds, for example `main: Render time: average 4.10 ms, maximum 9.80 ms`.

The render time is the LVGL time for one frame, without the wait for the panel.
It must stay below one panel frame (16.4 ms at 61 Hz).

1. Open [`main/config.h`](main/config.h).
2. Set `DEBUG_MESSAGES` to `1`.
3. Build and flash the firmware (refer to [7.1](#71-build-and-flash-the-firmware)).
4. Connect the USB-C connector to the PC. The port shows as `/dev/ttyUSB0` on Linux.
5. Start a serial monitor at 115200 baud:
   ```sh
   idf.py -p /dev/ttyUSB0 monitor
   ```

### 7.4 Test the UART parser on a PC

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

### 7.5 Make the screenshots

The tool runs the real dashboard code with LVGL on a PC.

**Requirements:** gcc, Python 3 with Pillow, LVGL in `managed_components/` (do step 7.1 one time).

1. Open a new terminal in the project folder. Do not activate ESP-IDF.
2. Run the tool:
   ```sh
   tools/screenshots/build.sh
   ```
3. Make sure that the tool writes the PNG files into `docs/images/`.

---

## 8 Configuration

All tuning values are in [`main/config.h`](main/config.h).

| Value | Default | Function |
|:------|:--------|:---------|
| `LCD_PIXEL_CLOCK_HZ` | 25 MHz | Pixel clock. It sets the refresh rate. ST7262 limits: 23 … 27 MHz. |
| `LCD_*_PORCH`, `LCD_*_PULSE_WIDTH` | 8, 8, 4 | Panel timing (refer to [5.4](#54-panel-timing-against-the-st7262-data-sheet)). |
| `LCD_BOUNCE_BUFFER_LINES` | 20 | Bounce buffer height. `0` disables the bounce buffer. |
| `NEEDLE_SMOOTHING_S` | 0.12 s | Needle filter time constant. A larger value gives a slower needle. |
| `TOUCH_POLL_MS` | 15 ms | Touch read interval. |
| `SERIAL_UART_NUM`, `SERIAL_BAUD_RATE` | 1, 115200 | Vehicle data UART. |
| `SERIAL_PIN_RX`, `SERIAL_PIN_TX` | 17, −1 | Vehicle data pins. −1 = no pin. |
| `SERIAL_DEMO_MODE` | 1 | `1` makes test data. `0` reads the UART. |
| `DEBUG_MESSAGES` | 0 | `1` sends debug messages (refer to [7.3](#73-get-debug-messages)). |

---

## 9 Troubleshooting

| Problem | Possible cause | Corrective action |
|:--------|:---------------|:------------------|
| The image drifts, flickers or shows a horizontal shift. | The PSRAM bandwidth is too low for the pixel clock. | Decrease `LCD_PIXEL_CLOCK_HZ` in steps of 1 MHz. Do not go below 23 MHz (56 Hz). |
| The log shows `LCD underrun`. | Same as above. | Same as above. |
| The display stays dark. | The backlight level is wrong. | Change `LCD_BK_LIGHT_ON_LEVEL`. |
| The needles do not move with vehicle data. | Demo mode is off, but no valid data comes in. | Set `DEBUG_MESSAGES` to `1`. Look for `RX:` and `Rejected:` in the log. Examine the wires, the baud rate and the line format. |
| The touch does not operate. | The GT911 does not answer. | Look for `GT911 not found` in the log. Make sure that nothing connects to IO18, IO19 or IO20. |
| The frame rate is less than 60 FPS when the needles move. | The render time is longer than one frame. | Set `DEBUG_MESSAGES` to `1`. Read the render time. Decrease the needle width or the number of needles on one screen. |
| `idf.py` is not found. | ESP-IDF is not active in the terminal. | Do step 2 of [7.1](#71-build-and-flash-the-firmware). |

---

## 10 Project structure

```text
.
├── main/
│   ├── main.c              Start sequence and UI loop
│   ├── config.h            Pins and tuning values
│   ├── display.c/.h        RGB panel driver, LVGL display port, frame synchronization
│   ├── dashboard.c/.h      Screens, static layer, needles
│   ├── serialdata.c/.h     UART task, line parser, shared vehicle data
│   ├── touch.c/.h          GT911 driver and LVGL input device
│   └── ui/                 Fonts and icons from EEZ Studio
├── test/
│   └── test_serialdata.c   PC test for the UART parser
├── tools/screenshots/      PC tool that makes the screenshots
├── docs/images/            Screenshots
├── Doc/                    Board schematic, pin table (data sheets: local only)
├── sdkconfig.defaults      All ESP-IDF and LVGL settings
├── LICENSE                 Apache License 2.0
└── CMakeLists.txt
```

---

## 11 Documentation rules (ASD-STE100)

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

## 12 License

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
