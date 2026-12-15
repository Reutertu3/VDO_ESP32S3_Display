# Changes

The text follows ASD-STE100 (Simplified Technical English).

## Unreleased

### Added

- **Web flasher** on GitHub Pages: select the normal build or the `-120MHz_ex` build of the latest release
  and write it to the board from Chrome or Edge. The workflow `pages.yml` publishes it.

## 1.1.0 (2026-12-15)

### Added

- **Information menu.** Touch and hold a screen (not a button) for 1 s. The menu shows the firmware
  version, the ESP-IDF version, the display and PSRAM settings, the free memory, the uptime, the lost
  panel frames, the state of the vehicle data link and the last values. While the menu is open, the
  needles and the GPS spinner stop. Push **Close** to go back.
- **Colour calibration** (menu, page **Colour**): saturation, contrast, gamma and the gain of red, green
  and blue, with a test picture. The panel shows each change at once. **Close** saves the values in NVS.
  The model is the same as in DoorMoji. At 100 % for all values, there is no cost.

### Fixed

- **Image tears.** 1.0.0 still tore on the board. The panel settings are now the same as in DoorMoji,
  which runs on the same board with no tearing: pixel clock 18 MHz, horizontal porches 40 and 20,
  bounce buffer 10 lines, no DMA restart at each VSYNC (`CONFIG_LCD_RGB_RESTART_IN_VSYNC` not set).
  The normal build runs at 41.7 Hz. The `-120MHz_ex` build runs at 20 MHz (46.3 Hz).

## 1.0.0 (2026-12-14)

First release.

### Added

- **Experimental build with PSRAM at 120 MHz** (`-120MHz_ex`). The panel refresh rate is 61 Hz.
  The render time is approximately 30 % shorter. The firmware can crash when the temperature
  changes by approximately 20 °C after the start. The log shows the version `1.0.0-120MHz_ex`.
- **CI pipeline.** Each push builds the two builds and runs the UART parser test.
  A tag `v*` makes a GitHub release with the two builds.
- **Lost frame counter.** With `DEBUG_MESSAGES` 1, the log shows the number of lost panel frames.
- **[INTERFACE.md](INTERFACE.md)**: the specification of the vehicle data interface.

### Changed

- **ESP-IDF 6.2** (v6.2-beta1). The build uses ESP-IDF 6.2.0 or later.
- **Pixel clock 23 MHz (56 Hz) in the normal build.** At 25 MHz with PSRAM at 80 MHz, the panel
  lost one frame each 10 s. The 120 MHz build keeps 25 MHz (61 Hz).

### Fixed

- **Image tears.** The flush gave the full frame to the panel driver. The driver then wrote 768 KB
  from the cache back to PSRAM with the interrupts off, and the bounce buffer copy was late.
  The flush now gives one line. The bounce buffer reads through the cache and needs no write-back.
