# LCDwiki ES3C35P — hardware notes

Board directory: `boards/lcdwiki_es3c35p/`. Status: first flash on 2026-11-14 (UTC+8): boot, octal PSRAM (8 MB, 80 MHz), ST77922 display (~15 fps), ES8311 in/out, BOOT key and Wi-Fi came up. Touch failed (see risk 4); after the fix it worked. Touch did not wake the screen from standby; tap-to-wake (risk 8) is not yet re-tested.

## Sources

- LCDwiki product page (spec table, pin table, schematic links): <https://www.lcdwiki.com/zh/3.5inch_ESP32-S3_Display> (revision of 2026-11-12).
- xiaozhi-esp32 board definition for this module, which the owner has run on it: <https://github.com/78/xiaozhi-esp32/tree/4de00aed740595a8713b01f8332b9b2cf30685bc/main/boards/lcdwiki-es3c35p> (`config.h`, `lcdwiki-es3c35p.cc`, `README.md`).

The two sources agree on every pin used here.

## Chips

| Part | Chip | Notes |
|---|---|---|
| SoC module | ESP32-S3 N16R8 | 16 MB QSPI flash, 8 MB **octal** PSRAM (LCDwiki: "8M OPI PSRAM + 16M QSPI Flash (N16R8)"). Flash vendor/ID not yet read. |
| Display + touch | ST77922 (TDDI) | 320×480 IPS, QSPI (cmd 0x02 framing, 32-bit command phase). Touch on I2C 0x55 with 16-bit registers. Cannot swap X/Y (portrait only). x windows must be 4-pixel aligned. Pixels are RGB565 big-endian, BGR order. Reset = chip EN. Sometimes mis-sold as "ST7796". |
| Backlight | 6 white LEDs | GPIO41, active high, PWM. |
| Audio codec | ES8311 (I2C 0x18) | DAC to the FM8002E amplifier, ADC from an analog MEMS mic. Speaker amp enable GPIO1 is **active low**. |
| Charger | TP4054 | Not readable over I2C. Battery voltage divider on GPIO8 (ADC), not used by Wisp yet. |
| LED | WS2812B | GPIO40, not used by Wisp yet. |
| microSD | — | 4-bit SDMMC: CLK 5, CMD 4, D0-D3 6/7/2/3. |

No PMU, RTC or IMU.

## Pin table

See `boards/lcdwiki_es3c35p/README.md`.

## Known risks / to check first

1. **PSRAM mode.** Configured as octal (OPI) per LCDwiki's N16R8 spec. If the boot log shows a PSRAM init failure, the module is a quad-PSRAM variant: switch `CONFIG_SPIRAM_MODE_OCT` to `CONFIG_SPIRAM_MODE_QUAD` in `sdkconfig.defaults.board`.
2. **Flash auto-suspend is off** because the flash chip is unknown. Read the flash ID in the boot log; if ESP-IDF lists it as suspend-capable, `CONFIG_SPI_FLASH_AUTO_SUSPEND=y` removes UI stalls during flash writes (see the 2.16's notes).
3. **Display init table** is xiaozhi's, run through `esp_lcd_st77922` 2.1.1 via esp_board_manager. The driver also sends its own MADCTL/COLMOD before the table; xiaozhi's table overrides both (0x36=0x00, 0x3A=0x01). Colours wrong → flip `rgb_ele_order` or `data_endian` in `board_devices.yaml`.
4. **Touch.** On the first flash bmgr's generic `lcd_touch/i2c` path failed: it does an address-only `i2c_master_probe(0x55)` before any driver code, so before the touch reset (GPIO48) was ever pulsed, and got no ACK (`No LCD touch found on I2C bus: i2c_master`). The touch is now brought up in `board.cpp` after `esp_board_manager_init()` in xiaozhi's order (panel init, reset low 10 ms / high 100 ms, read register 0x0009, with retries and a second reset), without gating on a probe. Boot logs `i2c scan (before touch reset)` / `(after touch reset)` lines (expected `0x18 0x55`). Axes are assumed native, as in xiaozhi.
5. **ES8311 shared by two bmgr codec devices** (DAC-only and ADC-only on the same I2C address). esp_codec_dev 2.0 reference-counts the control interface so the chip is initialised once, but stopping the ADC path writes the shared analog power register (REG0E); if playback cuts out right after recording stops, that is the cause.
6. **Mic gain** uses Wisp's default; the ES8311's ADC PGA may need a different `set_gain()` value.

8. **Touch wake from standby.** Wisp wakes on any `button.*` event, but touch is not a button and in standby ButtonService only listens to edge-event buttons; the touch INT pin (GPIO47) is not an RTC GPIO, so it cannot be a GPIO wake button. `board.cpp` adds `button.touch` (EdgeEvent, standby `wake_source`): while the screen is off a low-priority task polls the touch status over I2C every 50 ms and feeds press/release edges to ButtonService. `display.main` standby now only turns the backlight off and does not send DISPOFF/SLPIN, so the TDDI touch keeps scanning (a few mA more in standby). Side effects: touch presses while asleep are counted as button events (e.g. self-check "any button"); the waking tap may also reach the UI once it resumes. If touch stops scanning with the backlight off, nothing wakes on tap and only BOOT works, as before.

## Device acceptance checklist

| # | Item | How to test | Expected | Result |
|---|---|---|---|---|
| 1 | Boot, PSRAM | Serial log after flash | 8 MB PSRAM found (octal), no panic | |
| 2 | Flash ID | Boot log `flash` lines | Record vendor/ID here | |
| 3 | Display | Home screen | Wisp centred, colours correct, no tearing on scroll | |
| 4 | Backlight | Settings → brightness | Brightness changes; screen dark in standby, back on wake | |
| 4b | Touch wake | Wait for screen off (60 s default), tap the screen | Log `button.touch: tap while screen off -> wake`, then the screen comes back | |
| 5 | Touch | `diag` → Touch test | Point follows the finger in all four corners | |
| 6 | Talk key | Hold BOOT 300 ms, speak, release | Recognised text appears | |
| 7 | Speaker | `diag` → Mic test / a TTS reply | Audible, no pop at boot | |
| 8 | Microphone | `diag` → Mic test | Playback of the recording is audible | |
| 9 | microSD | Insert a FAT card, `diag` Storage card | `storage.sd` ok with correct capacity; "no card" when empty | |
| 10 | Wi-Fi | Admin console | Connects, `wisp.local` reachable | |
| 11 | Boot report | `WISP_BOOT_REPORT` | Only `power.main`/`clock.main`/`imu.main` missing (+ `storage.sd` without a card) | |
