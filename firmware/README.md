# Cruise dashboard firmware

Seeed **XIAO ESP32C3** + Waveshare **3.97" e-Paper HAT+ (G)** (800 x 480, black/white/yellow/red).
Wakes four times a day, downloads `schedule.json`, draws the dashboard, then deep-sleeps.

| Off-season | Ship day | Quiet in-season day |
|---|---|---|
| ![](docs/preview_offseason.png) | ![](docs/preview_ship_day.png) | ![](docs/preview_quiet_day.png) |

## Wiring (XIAO label → display pin)

| XIAO | Display |
|---|---|
| 3V3 | VCC |
| GND | GND |
| D10 | DIN |
| D8 | SCLK |
| D7 | CS |
| D3 | DC |
| D2 | RST |
| D5 | BUSY |
| D4 | PWR |
| A1 (D1) | battery divider midpoint (BAT+ → 220k → A1 → 220k → GND), optional |

## Setup

1. Arduino IDE → **Boards Manager**: install "esp32 by Espressif Systems".
   **Tools → Board → esp32 → XIAO_ESP32C3**.
2. **Library Manager**: install **Adafruit GFX Library** (say yes to Adafruit BusIO) and **ArduinoJson** (v7).
3. Copy `cruise_board/config.example.h` to `cruise_board/config.h` and fill in the Wi-Fi name and password.
4. Open `cruise_board/cruise_board.ino`, pick the `usbmodem` port, Upload.
   If no port appears: hold **B**, plug in USB, release, then upload; press **R** afterwards.

Serial Monitor (115200) shows `[wifi]`, `[http]` and `[sleep]` lines on every wake-up.

## How it behaves

- **Refresh times:** 12:05 AM, 6:05 AM, 12:05 PM and 6:05 PM Charlottetown time (`REFRESH_HOURS` in `config.h`).
- **Off-season** (no ship within 14 days): countdown to the first ship and season totals. The bottom
  strip shows a ship sailing from last season's final call (left) toward a striped lighthouse (right);
  its position is the share of the off-season that has passed. The start date comes from
  `voyage_start` in schedule.json (set `previous_season_end` in `data/overrides.json` until the
  scraper has seen a full season).
- **In season:** today's ships and passengers, or a countdown to the next ship, plus the next 7 days.
- **No Wi-Fi:** shows the last downloaded schedule (kept in flash) and `OFFLINE` in the header.
  Dates and countdowns still update from the XIAO's own clock.
- **Battery:** set `HAS_BATTERY 1` in `config.h` once the LiPo and divider are fitted to show a battery icon.

## Logos

```bash
pip install pillow
python firmware/tools/logo2epd.py left-logo.png right-logo.png
```

Current logos (sources in `logos/`) were made with:

```bash
python firmware/tools/logo2epd.py firmware/logos/daves-lobster-favicon.png firmware/logos/experience-pei.png --smooth-left --darken-right 215
```

`--smooth-left` / `--smooth-right` redraws a small pixelated icon (like a 32 px favicon) as a smooth
one-colour shape that fills the slot.

`--darken-left` / `--darken-right N` turns pale details (lighter than brightness N) into black so they
don't disappear. Colours a logo barely uses are dropped automatically, so soft edges don't leave specks.

This rewrites `cruise_board/logos.h` (80 x 80 px each, mapped to the four panel colours) and
saves `logos_preview.png` so you can check them. Simple, bold logos work best. Use `--dither` for photos.

## Cruise line logos

Each ship name gets a 36 x 36 mark for its cruise line. By default that's a black badge with a short
code (HAL, NCL, CEL, PCL ...; unknown lines get their initials). To use real logos, put images in
`cruise-logos/` (see the README there) and run:

```bash
python firmware/tools/linelogos2epd.py cruise-logos/
```

This rewrites `cruise_board/line_logos.h`. Any line with a file shows its logo; the rest keep badges.

## Previewing on a computer

`tools/preview/` compiles the drawing code on a Mac/Linux machine and renders a screen image from any
`schedule.json`, so layout changes can be checked without flashing:

```bash
git clone https://github.com/adafruit/Adafruit-GFX-Library
git clone https://github.com/bblanchon/ArduinoJson
GFX=Adafruit-GFX-Library/src AJ=ArduinoJson/src firmware/tools/preview/build.sh
firmware/tools/preview/preview docs/schedule.json "2026-12-05 14:05" out.ppm
```

## Files

- `cruise_board.ino`: Wi-Fi, clock, download/cache, battery, deep sleep
- `dashboard_ui.cpp/.h`: all drawing (layout lives here)
- `Canvas4C.h`: Adafruit GFX surface in the panel's 2-bit, 4-colour format
- `line_logos.h`: cruise line logos (generated); badges are drawn in `dashboard_ui.cpp`
- `fonts/`: Inter (SIL Open Font License), converted with Adafruit's fontconvert
- `EPD_3in97g.*`, `DEV_Config.*`, `Debug.h`: Waveshare's driver, pins set for the XIAO
