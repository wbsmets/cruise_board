// Copy this file to config.h and fill it in. config.h is not uploaded to GitHub.
#pragma once

// Wi-Fi network the dashboard will live on (2.4 GHz; the XIAO can't use 5 GHz)
#define WIFI_SSID      "your-network-name"
#define WIFI_PASSWORD  "your-password"
#define WIFI_TIMEOUT_MS 20000

// Where the daily schedule is published (GitHub Pages)
#define SCHEDULE_URL   "https://wbsmets.github.io/cruise_board/schedule.json"

// Charlottetown time (Atlantic, with daylight saving)
#define PORT_TZ        "AST4ADT,M3.2.0,M11.1.0"

// When to wake up and redraw, local hours in increasing order, plus the minute.
// The scraper runs about 5-6 AM Atlantic, so the 6:05 refresh picks up new data.
#define REFRESH_HOURS  {0, 6, 12, 18}
#define REFRESH_MINUTE 5

// Battery level indicator: set to 1 once the LiPo and the 220k/220k divider are wired
#define HAS_BATTERY    0
#define BATTERY_PIN    A1
