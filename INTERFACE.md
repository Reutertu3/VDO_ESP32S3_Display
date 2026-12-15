# Vehicle Data Interface

This document is the specification of the vehicle data interface of the VDO Dashboard.
The text follows ASD-STE100 (Simplified Technical English).
For the main documentation, refer to [README.md](README.md).

| Item | Value |
|:-----|:------|
| Interface version | 1 (firmware 1.0.0 and later) |
| Direction | Data source → dashboard. The dashboard does not send data. |
| Source code | [`main/serialdata.c`](main/serialdata.c), [`main/serialdata.h`](main/serialdata.h) |
| Test | [`test/test_serialdata.c`](test/test_serialdata.c) (refer to [README.md, 8.4](README.md#84-test-the-uart-parser-on-a-pc)) |

---

## Contents

1. [Overview](#1-overview)
2. [Physical layer](#2-physical-layer)
3. [Line format](#3-line-format)
4. [Data fields](#4-data-fields)
5. [Checksum](#5-checksum)
6. [Parser rules](#6-parser-rules)
7. [Timing](#7-timing)
8. [Examples](#8-examples)
9. [Sender examples](#9-sender-examples)
10. [Diagnosis](#10-diagnosis)

---

## 1 Overview

The data source sends ASCII lines on a UART. Each line contains one or more values.
The dashboard keeps the last valid value of each field. A low-pass filter moves the needles to the new values.

```mermaid
flowchart LR
    src["Data source<br/>(ECU bridge, GPS, sensors)"] -- "UART, 3.3 V<br/>115200 8N1" --> rx["IO17<br/>UART1 RX"]
    subgraph dash["VDO Dashboard, core 0"]
        rx --> line["Line buffer<br/>127 characters"]
        line --> parse["Parser<br/>checksum, keys, ranges"]
        parse --> store[("vehicle_data_t<br/>last valid values")]
    end
    store -- "serialdata_get()" --> ui["UI task, core 1<br/>needle filter, 41.7 Hz"]
```

---

## 2 Physical layer

| Parameter | Value |
|:----------|:------|
| Connector | P4 on the JC8048W550 board, 4 pins, 1.25 mm pitch |
| Pin 1 | GND |
| Pin 2 | 3.3 V output of the board. Do not use it to supply the data source. |
| Pin 3 | IO17 = UART1 RX (data input) |
| Pin 4 | IO18. Do not connect. |
| Signal level | 3.3 V CMOS. Idle level high. |
| Baud rate | 115200 |
| Frame | 8 data bits, no parity, 1 stop bit (8N1) |
| Flow control | None |

> [!CAUTION]
> The signal on IO17 must not be more than 3.3 V. A 5 V or 12 V signal causes damage to the ESP32-S3.
> For a 5 V source, use a level shifter or a voltage divider.

> [!CAUTION]
> Do not connect a signal to IO18 (pin 4). IO18 is the interrupt line of the touch controller.
> A signal on IO18 can stop the touch.

IO17 also connects to the speaker amplifier input and to the battery voltage divider (33 kΩ / 100 kΩ).
This load is acceptable for a UART input. Baud rate, UART number and pin are in [`main/config.h`](main/config.h).

---

## 3 Line format

```text
KEY=VALUE[,KEY=VALUE...][*HH]<LF>
```

| Part | Content |
|:-----|:--------|
| `KEY` | Field name. Upper case. Refer to [4](#4-data-fields). |
| `=` | Separator between key and value. |
| `VALUE` | Decimal number. Refer to [6.2](#62-numbers). |
| `,` | Separator between two fields. |
| `*HH` | Optional checksum. Refer to [5](#5-checksum). |
| `<LF>` | Line end: `\n` (0x0A). The parser ignores `\r` (0x0D). Thus `\r\n` is also correct. |

| Limit | Value |
|:------|:------|
| Maximum line length | 127 characters, without the line end |
| Character set | ASCII |
| Fields in one line | 1 to 5. The sequence of the fields is free. |

---

## 4 Data fields

| Key | Data | Unit | Accepted range | Dial range | Gauge |
|:---:|:-----|:----:|:--------------:|:----------:|:------|
| `SPD` | Speed | km/h | 0 … 400 | 0 … 110 | Speedometer, main screen |
| `WTR` | Coolant temperature | °C | −40 … 200 | 40 … 140 | "Wasser", secondary screen |
| `OIL` | Oil temperature | °C | −40 … 200 | 40 … 140 | "Schmierung", secondary screen |
| `BAT` | Battery voltage | V | 0 … 40 | 8 … 16 | "Batterie", secondary screen |
| `GPS` | GPS fix | – | 0 … 1 | – | Spinner and text on the main screen |

- **Accepted range.** The parser ignores a value outside this range. Refer to [6.3](#63-rejection).
- **Dial range.** A value outside the dial range moves the needle to the end of the dial.
  Example: `SPD=130` moves the needle to 110 km/h.
- **`GPS`.** A value of 0.5 or more is "fix". A value less than 0.5 is "no fix".
  When there is no fix, the main screen shows a spinner and the text "Warten auf Satelliten...".

### 4.1 Start values

The dashboard uses these values until it receives the first valid value of a field:

| Field | Start value | Needle position |
|:------|:-----------:|:----------------|
| `SPD` | 0 | 0 km/h |
| `WTR`, `OIL` | 0 | 40 °C (start of the dial) |
| `BAT` | 0 | 8 V (start of the dial) |
| `GPS` | 0 | No fix |

---

## 5 Checksum

The checksum is optional. Use it if the cable is long or near ignition parts.

- `HH` is the XOR of all bytes before the `*`, as two hexadecimal digits.
- The parser accepts upper case and lower case digits (`0A` or `0a`).
- The line must end directly after `HH`.

```text
S  P  D  =  8  7  .  5  ,  G  P  S  =  1
53 50 44 3D 38 37 2E 35 2C 47 50 53 3D 31   XOR = 0x0A   →   SPD=87.5,GPS=1*0A
```

If the checksum is present and wrong, the parser ignores the **full line**.

---

## 6 Parser rules

### 6.1 Line processing

```mermaid
flowchart TD
    A["Receive a character"] --> B{"Character?"}
    B -- "\r" --> A
    B -- "other" --> C{"Line longer than<br/>127 characters?"}
    C -- "no" --> D["Add to the line"] --> A
    C -- "yes" --> E["Mark the line as too long"] --> A
    B -- "\n" --> F{"Too long?"}
    F -- "yes" --> R1["Ignore the full line"]
    F -- "no" --> G{"Empty?"}
    G -- "yes" --> R2["Ignore"]
    G -- "no" --> H{"Checksum present?"}
    H -- "yes, wrong" --> R1
    H -- "no, or correct" --> I["Split at ','"]
    I --> J{"For each field:<br/>known key, number,<br/>in range?"}
    J -- "yes" --> K["Store the value"]
    J -- "no" --> L["Ignore this field only"]
    K --> M{"One or more values<br/>stored?"}
    L --> M
    M -- "yes" --> N["Publish the data to the UI"]
    M -- "no" --> R3["Ignore the line"]
```

### 6.2 Numbers

The parser uses `strtof`. These formats are correct:

| Format | Example |
|:-------|:--------|
| Integer | `87` |
| Decimal with a point | `87.5`, `-12.25` |
| Exponent | `8.75e1` |

- Use a point as the decimal separator. A comma separates two fields.
- Do not put spaces in a field. `SPD= 87` and `SPD=87 ` are not correct.
- The parser ignores `nan` and `inf`.

### 6.3 Rejection

| Condition | Result |
|:----------|:-------|
| The checksum is present and wrong. | The parser ignores the full line. |
| The checksum is not two hexadecimal digits at the end of the line. | The parser ignores the full line. |
| The line has more than 127 characters. | The parser ignores the full line. |
| The key is not known (for example `RPM=3000`). | The parser ignores this field. |
| The key is in lower case (for example `spd=50`). | The parser ignores this field. |
| The field has no `=`. | The parser ignores this field. |
| The value is not a number, or has more characters after the number. | The parser ignores this field. |
| The value is outside the accepted range. | The parser ignores this field. |
| The same key is two times in one line. | The parser stores the last valid value. |

A field that the parser ignores does not change the other fields of the same line.
A field that is not in the line keeps its last value.

---

## 7 Timing

| Parameter | Value |
|:----------|:------|
| Recommended update rate | 5 to 20 lines per second |
| Maximum update rate | Limited by the baud rate: approximately 11 500 characters per second |
| Needle filter | Low-pass filter, time constant 0.12 s (`NEEDLE_SMOOTHING_S` in [`main/config.h`](main/config.h)) |
| Time-out | None. A field keeps its last value until a new valid value comes in. |

The needle filter makes smooth movement at low update rates.
After a step change, the needle moves 63 % of the step in 0.12 s and 99 % in 0.55 s.

```mermaid
sequenceDiagram
    participant S as Data source
    participant P as Parser (core 0)
    participant U as UI task (core 1)
    participant D as Panel
    S->>P: SPD=50,GPS=1\n
    P->>P: Check, store
    loop Each panel frame (24 ms)
        U->>P: serialdata_get()
        U->>U: Move the needle 18 % to the target
        U->>D: Draw the changed area
    end
    S->>P: SPD=52\n (100 ms later)
```

> [!IMPORTANT]
> The dashboard has no time-out. If the data source stops, the needles stay at the last values.
> If the data source must show a failure, send a value at the start of the dial (for example `SPD=0`).

---

## 8 Examples

| Line | Result |
|:-----|:-------|
| `SPD=87.5,GPS=1` | Speed 87.5 km/h, GPS fix. |
| `WTR=91,OIL=104.5,BAT=13.9` | Three values. Speed and GPS do not change. |
| `SPD=87.5,GPS=1*0A` | Correct checksum. Two values. |
| `WTR=91,OIL=104.5,BAT=13.9*42` | Correct checksum. Three values. |
| `SPD=50,GPS=0*00` | Wrong checksum. The parser ignores the line. |
| `SPD=500,WTR=90` | `SPD` is out of range: the parser ignores it. `WTR` = 90 °C. |
| `SPD=abc,BAT=12.6` | `SPD` is not a number: the parser ignores it. `BAT` = 12.6 V. |
| `RPM=3000,SPD=30` | `RPM` is not known: the parser ignores it. `SPD` = 30 km/h. |

---

## 9 Sender examples

### 9.1 C (microcontroller)

```c
#include <stdio.h>

/* Make one line with a checksum. Return the length without the terminating zero. */
int vdo_make_line(char *buf, size_t size, float speed, float water, float oil, float battery, int gps)
{
    int n = snprintf(buf, size, "SPD=%.1f,WTR=%.0f,OIL=%.0f,BAT=%.1f,GPS=%d", speed, water, oil, battery, gps);
    unsigned char sum = 0;
    for (int i = 0; i < n; i++) {
        sum ^= (unsigned char)buf[i];
    }
    return n + snprintf(buf + n, size - n, "*%02X\n", sum);
}
```

### 9.2 Python (PC test with a USB-to-UART adapter)

```python
import functools, serial, time

def line(**fields):
    body = ",".join(f"{k}={v}" for k, v in fields.items())
    return f"{body}*{functools.reduce(lambda a, c: a ^ ord(c), body, 0):02X}\n".encode()

port = serial.Serial("/dev/ttyUSB1", 115200)
for speed in range(0, 111):
    port.write(line(SPD=speed, GPS=1))
    time.sleep(0.1)
```

> [!NOTE]
> Before you connect a PC adapter, set `SERIAL_DEMO_MODE` to `0` in [`main/config.h`](main/config.h).
> Make sure that the adapter uses 3.3 V signal levels.

---

## 10 Diagnosis

To see the link state without a new build, touch and hold the screen for 1 s.
The Information page of the menu shows "Vehicle data" and the number of accepted and rejected lines:

| Menu text | Meaning |
|:----------|:--------|
| `Demo mode (SERIAL_DEMO_MODE 1)` | The UART is not used. Set `SERIAL_DEMO_MODE` to `0`. |
| `No data received (UART1, IO17)` | No valid line since the start. |
| `No data for N s` | The last valid line came more than 2 s ago. |
| `Connected, last line N ms ago` | The link operates. |

For more detail, use the debug messages:

1. Set `DEBUG_MESSAGES` to `1` in [`main/config.h`](main/config.h).
2. Build and flash the firmware (refer to [README.md, 8.1](README.md#81-build-and-flash-the-firmware)).
3. Start the monitor: `idf.py -p /dev/ttyUSB0 monitor`.
4. Send a line from the data source.
5. Read the log:

| Log message | Meaning |
|:------------|:--------|
| `serialdata: UART1 at 115200 baud, RX IO17` | The UART is ready. |
| `serialdata: Demo mode: UART is not used` | `SERIAL_DEMO_MODE` is `1`. Set it to `0`. |
| `serialdata: RX: SPD=50` | The dashboard received this line. |
| `serialdata: Rejected: wrong checksum or no valid value` | No value of the line is valid. Refer to [6.3](#63-rejection). |
| `serialdata: Rejected: line longer than 127 characters` | Make the line shorter, or add the line end. |
| No `RX:` message | No data comes in. Examine the wires, the GND connection, the baud rate and the line end. |
