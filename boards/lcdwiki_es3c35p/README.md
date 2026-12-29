# lcdwiki_es3c35p

Board support for the **LCDwiki ES3C35P**: a 3.5-inch 320×480 IPS LCD module on an ESP32-S3 N16R8 (16 MB QSPI flash, 8 MB octal PSRAM). The panel is a **ST77922** TDDI chip (display and capacitive touch in one controller) on QSPI, audio is an **ES8311** codec with an analog MEMS mic and an FM8002E speaker amplifier, and there is a 4-bit microSD slot. Product page: <https://www.lcdwiki.com/zh/3.5inch_ESP32-S3_Display>.

> Status: **first flash 2026-11-14: boots, PSRAM, display, audio, BOOT key and Wi-Fi came up; touch failed under bmgr, was moved into `board.cpp` and then worked; tap-to-wake from standby added afterwards (not yet re-tested).** Pins are taken from LCDwiki's pin table and cross-checked against xiaozhi-esp32's working board definition for the same module (`main/boards/lcdwiki-es3c35p`). The ST77922 touch driver in `board.cpp` is newly written around xiaozhi's register protocol. Hardware notes and the acceptance checklist: `docs/hardware/lcdwiki_es3c35p.md`.

Some listings and older notes call this screen "ST7796". On this module it is not: LCDwiki and xiaozhi both say ST77922 over QSPI, so this port uses `espressif/esp_lcd_st77922`.

## Pins

| Function | GPIO |
|---|---|
| LCD QSPI CS / CLK / D0 / D1 / D2 / D3 | 10 / 12 / 11 / 13 / 14 / 9 |
| LCD reset | EN (shared with the ESP32-S3 reset; no GPIO) |
| Backlight (PWM, active high) | 41 |
| I2C SDA / SCL (ES8311 0x18, touch 0x55, external header) | 38 / 39 |
| Touch reset / interrupt (both active low) | 48 / 47 |
| I2S MCLK / BCLK / WS / DOUT (to codec) / DIN (from codec) | 17 / 18 / 21 / 15 / 16 |
| Speaker amplifier enable (**active low**) | 1 |
| microSD CLK / CMD / D0 / D1 / D2 / D3 | 5 / 4 / 6 / 7 / 2 / 3 |
| BOOT key (talk key in Wisp) | 0 |
| Battery voltage ADC (not used yet) | 8 |
| WS2812 RGB LED (not used yet) | 40 |

## What works in Wisp (once verified on the device)

| Device | Wisp id | Notes |
|---|---|---|
| ST77922 display | `display.main` | 320×480 portrait, `rect`, `area_align` 4 (the ST77922 needs 4-pixel-aligned x windows), RGB565 big-endian, BGR. Brightness drives the GPIO41 PWM backlight. The ST77922 cannot swap X/Y, so there is no landscape mode. |
| ST77922 touch | `touch.main` | Brought up by `board.cpp` (not bmgr) after the panel init: reset pulse on GPIO48, then polled over I2C at 0x55, as xiaozhi does. Boot logs an `i2c scan` line before and after the reset. |
| Touch wake | `button.touch` | While the screen is off, a board task polls the touch every 50 ms and reports a tap as a `button.touch` press (standby `wake_source`), so a tap wakes the screen, not just BOOT. The panel is kept awake in standby (backlight off only) so touch keeps scanning. |
| BOOT key | `button.boot` | `role: "talk"`: hold to talk. |
| ES8311 DAC + amplifier | `audio_out.main` | |
| ES8311 ADC + MEMS mic | `audio_in.main` | |
| microSD | `storage.sd` | 4-bit SDMMC, mounted at `/sd`; "missing" when no card. |
| LittleFS | `storage.int` | |
| Wi-Fi | `net.wifi` | |
| PMU / RTC / IMU | — | Not on this board: `power.main`, `clock.main`, `imu.main` are recorded as `missing`. Time comes from SNTP. |

## Build

```bash
. ~/esp/esp-idf-v6.0.3/export.sh
cd firmware
idf.py set-target esp32s3          # only on a fresh checkout: makes idf.py load the bmgr extension
idf.py bmgr -c ../boards -b lcdwiki_es3c35p
idf.py -B build-lcdwiki_es3c35p \
    -D SDKCONFIG=build-lcdwiki_es3c35p/sdkconfig \
    -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;components/gen_bmgr_codes/board_manager.defaults" \
    -DWISP_BOARD=lcdwiki_es3c35p build
```

(Or, when this is the only board you build: `idf.py bmgr -c ../boards -b lcdwiki_es3c35p && idf.py -DWISP_BOARD=lcdwiki_es3c35p build`.)

## Flash

Connect the module's USB-C port (native USB-Serial-JTAG). If it does not enumerate, hold **BOOT**, tap **RESET**, release BOOT.

First flash (bootloader, partition table, app, `glyphs` and `fonts`):

```bash
idf.py -B build-lcdwiki_es3c35p -p /dev/cu.usbmodemXXXX flash monitor
```

Or with esptool alone, from the build directory:

```bash
cd build-lcdwiki_es3c35p
python -m esptool --chip esp32s3 -p /dev/cu.usbmodemXXXX -b 460800 \
    --before default_reset --after hard_reset write_flash @flash_args
```

`flash_args` lists bootloader `0x0`, partition table `0x8000`, `ota_data_initial` `0xf000`, `wisp.bin` `0x20000`, `glyphs` `0x920000` and `fonts` `0xd30000`. A merged single image can be written at `0x0` instead:

```bash
python -m esptool --chip esp32s3 merge_bin -o wisp-lcdwiki_es3c35p-merged.bin @flash_args
python -m esptool --chip esp32s3 -p /dev/cu.usbmodemXXXX -b 460800 write_flash 0x0 wisp-lcdwiki_es3c35p-merged.bin
```

Flashing Wisp replaces xiaozhi entirely (different partition table). To go back, flash xiaozhi's own image again.

After the first flash, code-only updates can use `idf.py app-flash` or the admin console's firmware upload; after changing fonts or the partition table run `idf.py fonts-flash` again.

## Files

| File | Purpose |
|---|---|
| `board_info.yaml`, `board_peripherals.yaml`, `board_devices.yaml` | esp_board_manager board definition: buses (I2C, I2S, QSPI, GPIO) and devices (ST77922 display, ES8311 as two codec devices sharing one chip, microSD). The touch is not a bmgr device. |
| `setup_device.c` | bmgr factory function: the ST77922 panel with xiaozhi's init table. |
| `board.cpp` | Wisp's `create_board()`: wraps bmgr's handles as HAL devices, brings up the ST77922 touch (its own `esp_lcd_touch` driver), adds the PWM backlight, BOOT key, SD and Wi-Fi. |
| `partitions.csv` | 16 MB layout, identical to the reference board's. |
| `sdkconfig.defaults.board` | 16 MB QIO flash, octal PSRAM (no XIP, no flash auto-suspend until the flash chip is identified), USB-Serial-JTAG console. |

## Screen-off timeout

The screen goes dark after Wisp's global default of 60 s idle (`core::kDefaultScreenOffS`, setting `screen_off_s`); change it in Settings. This board does not override it (Wisp has no per-board default for it). A tap on the screen or BOOT wakes it.
