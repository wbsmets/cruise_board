// Copy this file to config.h and adjust if needed. config.h is not uploaded to GitHub.
#pragma once

// Wi-Fi is set up from a phone: out of the box CruiseDeck shows a welcome screen,
// and holding the button 5 s there opens setup. Nothing to fill in here.
#define SETUP_AP_NAME   "CruiseDeck Setup"     // network CruiseDeck creates during setup
#define SETUP_TIMEOUT_S 600                    // how long setup stays open (seconds)
#define WIFI_TIMEOUT_MS 20000

// Where the daily schedule is published (GitHub Pages)
#define SCHEDULE_URL   "https://wbsmets.github.io/cruise_board/schedule.json"

// Charlottetown time (Atlantic, with daylight saving)
#define PORT_TZ        "AST4ADT,M3.2.0,M11.1.0"

// When to wake up and redraw, local hours in increasing order, plus the minute.
// The scraper runs about 5-6 AM Atlantic, so the 6:05 refresh picks up new data.
#define REFRESH_HOURS  {0, 6, 12, 18}
#define REFRESH_MINUTE 5

// Button between this pin and GND (+ a 100k resistor from the pin to 3V3).
// Only D0-D3 can wake the XIAO ESP32C3 from deep sleep.
#define BUTTON_PIN     D3
#define HOLD_SLEEP_MS  3000      // hold this long for sleep mode on/off
#define HOLD_SETUP_MS  10000     // hold this long for Wi-Fi setup
#define HOLD_WELCOME_MS 5000     // on the welcome screen: hold this long to open setup
#define HOLD_RESET_MS  20000     // factory reset: forget Wi-Fi, back to the welcome screen

// Battery: set HAS_BATTERY to 1 once the LiPo and the 220k/220k divider are wired
#define HAS_BATTERY     0
#define BATTERY_PIN     A1
#define LOW_BATTERY_V   3.45f    // show LOW BATTERY below this
#define EMPTY_BATTERY_V 3.30f    // stop and show "Please charge me" below this
