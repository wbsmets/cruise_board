# CruiseDeck firmware

Seeed **XIAO ESP32C3** + Waveshare **3.97" e-Paper HAT+ (G)** (800 x 480, black/white/yellow/red).
Wakes four times a day, downloads `schedule.json`, draws the dashboard, then deep-sleeps.
One button flips between views, puts it to sleep, or starts Wi-Fi setup from a phone.

| Off-season | Ship day | Quiet in-season day |
|---|---|---|
| ![](docs/preview_offseason.png) | ![](docs/preview_ship_day.png) | ![](docs/preview_quiet_day.png) |
| **Upcoming ships** | **Week ahead** | **Season** |
| ![](docs/preview_upcoming.png) | ![](docs/preview_week.png) | ![](docs/preview_season.png) |
| **Sleep mode** | **Welcome (out of the box)** | **Wi-Fi setup** |
| ![](docs/preview_sleep.png) | ![](docs/preview_welcome.png) | ![](docs/preview_setup.png) |

## The button

| Press | Does |
|---|---|
| Tap | Next view: dashboard → upcoming ships → week ahead → season → quick guide → dashboard (redraws from saved data, no Wi-Fi). A scheduled update while the guide is up goes back to the dashboard |
| Hold ~3 s | Sleep mode on/off. Asleep = a quiet page with the next ship and a big night-time scene, no updates, near-zero battery use. A tap wakes it |
| Hold ~10 s | Wi-Fi setup |
| Hold ~20 s | Factory reset: forget the Wi-Fi network and saved schedule, show the welcome screen. Do this before boxing it up |

On the welcome screen (shown until Wi-Fi is set up) only one thing works: hold the button **5 seconds** to open Wi-Fi setup.

The view you pick stays until the next tap; scheduled updates redraw it with fresh data.
Each press takes ~20-30 s to show, since the e-paper redraws the whole screen.

## Wi-Fi setup (for the recipient)

1. Out of the box the screen says **Welcome to CruiseDeck**. Hold the button 5 seconds.
   (Later, to change networks, hold it 10 seconds.) The screen shows setup steps and a QR code.
2. On a phone, join the **CruiseDeck Setup** Wi-Fi (or scan the code). A setup page opens
   (if not, browse to 192.168.4.1). Tap **Configure WiFi**, pick the home network, enter its password, **Save**.
3. CruiseDeck restarts and shows the schedule. Setup closes after 10 minutes if nothing happens,
   and the welcome screen comes back.

The network is saved on the XIAO, not in the code. Before giving it away, hold the button
20 seconds so it forgets your network and shows the welcome screen.

## Welcome screen artwork

The welcome screen can show your own 800 × 480 picture instead of the built-in one.
Use only black `#000000`, white `#FFFFFF`, yellow `#FFFF00` and red `#FF0000`, no gradients,
text at least ~18 px tall, ~12 px margin, and put the "hold the button 5 seconds" line in the picture.

```sh
python3 firmware/tools/welcome2epd.py welcome.png firmware/cruise_board/welcome_art.h
```

Then upload again. Delete `welcome_art.h` to go back to the built-in screen.

The quick-guide view works the same way, with its own name:

```sh
python3 firmware/tools/welcome2epd.py guide.png firmware/cruise_board/guide_art.h GUIDE_ART
```

## Wiring (XIAO label → display pin)

| XIAO | Display |
|---|---|
| 3V3 | VCC |
| GND | GND |
| D10 | DIN |
| D8 | SCLK, plus a 10k resistor from D8 to 3V3 (without it, uploads fail with "Wrong boot mode") |
| D7 | CS |
| D6 | DC (moved from D3) |
| D2 | RST |
| D5 | BUSY |
| D4 | PWR |
| A1 (D1) | battery divider midpoint (BAT+ → 220k → A1 → 220k → GND), optional |
| D3 | push button to GND, plus a 100k resistor from D3 to 3V3 |
| BAT+/BAT− pads (underside) | 3.7 V LiPo (check polarity before soldering) |

## Setup

1. Arduino IDE → **Boards Manager**: install "esp32 by Espressif Systems".
   **Tools → Board → esp32 → XIAO_ESP32C3**.
2. **Library Manager**: install **Adafruit GFX Library** (say yes to Adafruit BusIO), **ArduinoJson** (v7)
   and **WiFiManager** (by tzapu).
3. **Tools → Partition Scheme → Huge APP (3MB No OTA/1MB SPIFFS)**: the firmware no longer fits the default.
4. Copy `cruise_board/config.example.h` to `cruise_board/config.h` (settings for button, battery, refresh times).
5. Open `cruise_board/cruise_board.ino`, pick the `usbmodem` port, Upload.
   It sleeps most of the time, so its port disappears: hold **B**, tap **R**, let go of B,
   pick the port again, then Upload. Press **R** when it says "Hard resetting".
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
- **Battery:** set `HAS_BATTERY 1` in `config.h` once the LiPo and divider are fitted. Shows a battery
  icon; below 3.45 V the header says LOW BATTERY; below 3.30 V it shows "Please charge me", stops
  using Wi-Fi and checks hourly until it's charged.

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
- `dashboard_ui.cpp/.h`: all drawing (layout lives here), including the extra views and setup screen
- `setup_qr.h`: QR code for joining the setup network (regenerate if `SETUP_AP_NAME` changes)
- `Canvas4C.h`: Adafruit GFX surface in the panel's 2-bit, 4-colour format
- `line_logos.h`: cruise line logos (generated); badges are drawn in `dashboard_ui.cpp`
- `fonts/`: Inter (SIL Open Font License), converted with Adafruit's fontconvert
- `EPD_3in97g.*`, `DEV_Config.*`, `Debug.h`: Waveshare's driver, pins set for the XIAO
