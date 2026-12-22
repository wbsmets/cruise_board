/*
  CruiseDeck: Charlottetown cruise dashboard
  Seeed XIAO ESP32C3 + Waveshare 3.97" e-Paper HAT+ (G), 800x480, 4 colours

  Normal wake-ups (12:05 AM, 6:05 AM, 12:05 PM, 6:05 PM, see config.h):
    connect to the saved Wi-Fi, set the clock, download schedule.json (keep a
    copy in flash; if the download fails use the copy and show OFFLINE), draw
    the current view, power the display off, deep sleep.

  The button (D3 to GND):
    tap           next view: dashboard > upcoming ships > week ahead > season > guide
    hold ~3 s     sleep mode on/off (sleep = no updates until the next tap)
    hold ~10 s    Wi-Fi setup: the board becomes a "CruiseDeck Setup"
                  network and the screen shows how to connect a phone to it
    hold ~20 s    factory reset: forget Wi-Fi and the saved schedule, show the
                  welcome screen (do this before boxing it up as a gift)

  Wi-Fi details are saved by the setup page (not in the code). Without saved
  Wi-Fi it shows the welcome screen; holding the button 5 s there opens setup.

  Libraries (Arduino Library Manager): "Adafruit GFX Library" (+ "Adafruit
  BusIO"), "ArduinoJson" by Benoit Blanchon (v7), "WiFiManager" by tzapu.
  Board: Tools > Board > esp32 > XIAO_ESP32C3
  Partition scheme: Tools > Partition Scheme > Huge APP (3MB No OTA/1MB SPIFFS)
*/
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WiFiManager.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>
#include <sys/time.h>
#include <esp_sleep.h>
#include <esp_wifi.h>
#include <driver/gpio.h>

#include "config.h"
#include "Canvas4C.h"
#include "dashboard_ui.h"
#include "DEV_Config.h"
#include "EPD_3in97g.h"

// ------------------------------------------------------------------ defaults
// (so an older config.h without these settings still compiles)
#ifndef BUTTON_PIN
#define BUTTON_PIN D3
#endif
#ifndef SETUP_AP_NAME
#define SETUP_AP_NAME "CruiseDeck Setup"
#endif
#ifndef SETUP_TIMEOUT_S
#define SETUP_TIMEOUT_S 600
#endif
#ifndef HOLD_SLEEP_MS
#define HOLD_SLEEP_MS 2500      // the guide says 3 s; a little early still counts
#endif
#ifndef HOLD_SETUP_MS
#define HOLD_SETUP_MS 8000       // the guide says 10 s
#endif
#ifndef HOLD_WELCOME_MS
#define HOLD_WELCOME_MS 4000     // the welcome screen says 5 s
#endif
#ifndef HOLD_RESET_MS
#define HOLD_RESET_MS 15000      // factory reset; the guide says 20 s
#endif
#ifndef LOW_BATTERY_V
#define LOW_BATTERY_V 3.45f
#endif
#ifndef EMPTY_BATTERY_V
#define EMPTY_BATTERY_V 3.30f
#endif
#ifndef HAS_BATTERY
#define HAS_BATTERY 0
#endif
#ifndef BATTERY_PIN
#define BATTERY_PIN A1
#endif

static const char *CACHE_PATH = "/schedule.json";

// kept in RTC memory across deep sleep
RTC_DATA_ATTR static uint32_t bootCount = 0;
RTC_DATA_ATTR static bool clockEverSet = false;
RTC_DATA_ATTR static int currentView = VIEW_MAIN;
RTC_DATA_ATTR static bool sleepMode = false;
RTC_DATA_ATTR static bool welcomeShown = false;   // welcome screen is on the display

enum Press { PRESS_NONE, PRESS_TAP, PRESS_HOLD, PRESS_LONG, PRESS_RESET };
static uint32_t heldMs = 0;                 // how long the button was held this wake-up

// ------------------------------------------------------------------ button
// Measures how long the button is held (it may already be down when we wake).
static Press readPress() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  delay(20);
  if (digitalRead(BUTTON_PIN) == HIGH) {
    // woke from the button but it's already released: a quick tap
    return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO ? PRESS_TAP : PRESS_NONE;
  }
  uint32_t start = millis();
  while (digitalRead(BUTTON_PIN) == LOW && millis() - start < HOLD_RESET_MS + 500) delay(10);
  uint32_t held = millis() - start;
  heldMs = held;
  // wait for release so the button isn't still down when we go to sleep
  while (digitalRead(BUTTON_PIN) == LOW && millis() - start < 40000) delay(10);
  if (held >= HOLD_RESET_MS) return PRESS_RESET;
  if (held >= HOLD_SETUP_MS) return PRESS_LONG;
  if (held >= HOLD_SLEEP_MS) return PRESS_HOLD;
  return PRESS_TAP;
}

// ------------------------------------------------------------------ Wi-Fi / time
static bool hasSavedWiFi() {
  WiFi.mode(WIFI_STA);
  wifi_config_t conf;
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK) return false;
  return conf.sta.ssid[0] != 0;
}


static bool connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin();                             // network saved by the setup page
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS) delay(200);
  bool ok = WiFi.status() == WL_CONNECTED;
  Serial.printf("[wifi] %s\n", ok ? WiFi.localIP().toString().c_str() : "failed");
  return ok;
}

static void wifiOff() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

static bool syncClock() {
  configTzTime(PORT_TZ, "pool.ntp.org", "time.nist.gov");
  struct tm t;
  for (int i = 0; i < 20; i++) {           // up to ~10 s
    if (getLocalTime(&t, 500) && t.tm_year + 1900 >= 2025) {
      clockEverSet = true;
      return true;
    }
  }
  return false;
}

// ------------------------------------------------------------------ schedule
static bool download(String &body) {
  WiFiClientSecure client;
  client.setInsecure();                     // public, read-only data; skips certificate check
  HTTPClient http;
  http.setTimeout(15000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(client, SCHEDULE_URL)) return false;
  int code = http.GET();
  Serial.printf("[http] %d\n", code);
  if (code == 200) body = http.getString();
  http.end();
  return code == 200 && body.length() > 50;
}

static bool loadCache(String &body) {
  File f = LittleFS.open(CACHE_PATH, "r");
  if (!f) return false;
  body = f.readString();
  f.close();
  return body.length() > 50;
}

static void saveCache(const String &body) {
  File f = LittleFS.open(CACHE_PATH, "w");
  if (!f) return;
  f.print(body);
  f.close();
}

// ------------------------------------------------------------------ battery
static void readBattery(DashStatus &st) {
#if HAS_BATTERY
  uint32_t mv = 0;
  for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(BATTERY_PIN);
  float v = (mv / 16.0f) * 2.0f / 1000.0f;  // 220k/220k divider halves the voltage
  st.batteryV = v;
  if (v > 2.8f && v < 4.5f) {
    int pct = (int)((v - 3.3f) / (4.15f - 3.3f) * 100.0f);
    st.batteryPct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    st.lowBattery = v < LOW_BATTERY_V;
  }
  Serial.printf("[batt] %.2f V\n", v);
#else
  (void)st;
#endif
}

static bool batteryEmpty(const DashStatus &st) {
#if HAS_BATTERY
  return st.batteryV > 2.8f && st.batteryV < EMPTY_BATTERY_V;
#else
  (void)st;
  return false;
#endif
}

// ------------------------------------------------------------------ display
static void showOnPaper(Canvas4C &c) {
  DEV_Module_Init();                        // e-paper pins, display power on
  EPD_3IN97G_Init_Fast();
  EPD_3IN97G_Display(c.buffer());
  EPD_3IN97G_Sleep();
  delay(2000);                              // panel needs >= 2 s before power is cut
  DEV_Module_Exit();                        // PWR pin low: display fully off
}

// ------------------------------------------------------------------ sleep
static uint64_t secondsUntilNextRefresh() {
  struct tm t;
  if (!clockEverSet || !getLocalTime(&t, 100)) return 60 * 60;   // no clock: try hourly
  const int hours[] = REFRESH_HOURS;
  int nowMin = t.tm_hour * 60 + t.tm_min;
  int best = 24 * 60 + hours[0] * 60 + REFRESH_MINUTE;           // first slot tomorrow
  for (int h : hours) {
    int slot = h * 60 + REFRESH_MINUTE;
    if (slot > nowMin + 1) { best = slot; break; }
  }
  int waitMin = best - nowMin;
  return (uint64_t)waitMin * 60 - t.tm_sec + 5;
}

// Deep sleep. The button always wakes us; the timer only if timerSeconds > 0.
static void goToSleep(uint64_t timerSeconds) {
  if (timerSeconds) Serial.printf("[sleep] %lu min\n", (unsigned long)(timerSeconds / 60));
  else Serial.println("[sleep] until the button is pressed");
  Serial.flush();
  wifiOff();
  // wait until the button is released, otherwise we'd wake straight away
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  while (digitalRead(BUTTON_PIN) == LOW) delay(10);
  gpio_pullup_en((gpio_num_t)BUTTON_PIN);
  gpio_pulldown_dis((gpio_num_t)BUTTON_PIN);
  esp_deep_sleep_enable_gpio_wakeup(1ULL << BUTTON_PIN, ESP_GPIO_WAKEUP_GPIO_LOW);
  if (timerSeconds) esp_sleep_enable_timer_wakeup(timerSeconds * 1000000ULL);
  esp_deep_sleep_start();
}

// ------------------------------------------------------------------ Wi-Fi setup
static void showWelcome(Canvas4C &canvas);

static void runSetup(Canvas4C &canvas) {
  Serial.println("[setup] starting Wi-Fi setup");
  drawSetupScreen(canvas, SETUP_AP_NAME, false);
  showOnPaper(canvas);

  WiFiManager wm;
  wm.setConfigPortalTimeout(SETUP_TIMEOUT_S);
  wm.setTitle("CruiseDeck");
  std::vector<const char *> menu = {"wifi", "exit"};
  wm.setMenu(menu);
  bool ok = wm.startConfigPortal(SETUP_AP_NAME);
  if (ok) {
    Serial.println("[setup] saved, restarting");
    welcomeShown = false;
    delay(500);
    ESP.restart();
  }
  Serial.println("[setup] timed out");
  if (!hasSavedWiFi()) showWelcome(canvas);  // never set up: back to the welcome screen
  drawSetupScreen(canvas, SETUP_AP_NAME, true);
  showOnPaper(canvas);
  goToSleep(6 * 60 * 60);                   // try again in a few hours (or on a long press)
}

// Welcome screen: shown until Wi-Fi is set up. Only the button wakes it.
static void showWelcome(Canvas4C &canvas) {
  Serial.println("[welcome] no Wi-Fi saved: showing the welcome screen");
  drawWelcomeScreen(canvas);
  showOnPaper(canvas);
  welcomeShown = true;
  sleepMode = false;
  currentView = VIEW_MAIN;
  goToSleep(0);
}

// Factory reset: forget the Wi-Fi network and the saved schedule.
static void factoryReset() {
  Serial.println("[reset] forgetting Wi-Fi and the saved schedule");
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true, true);              // second true: erase the saved network
  esp_wifi_restore();
  LittleFS.remove(CACHE_PATH);
}

// ------------------------------------------------------------------ main
void setup() {
  bootCount++;
  Press press = readPress();                // first, before anything slow
  Serial.begin(115200);
  delay(1500);                              // let USB serial attach (for debugging)
  Serial.printf("\n[boot] #%u  press=%d (held %lu ms)  view=%d  sleep=%d\n", (unsigned)bootCount,
                (int)press, (unsigned long)heldMs, currentView, (int)sleepMode);
  setenv("TZ", PORT_TZ, 1);                 // RTC keeps time across deep sleep
  tzset();
  LittleFS.begin(true);

  Canvas4C canvas(800, 480);
  if (!canvas.ok()) {
    Serial.println("[mem] could not allocate the frame buffer");
    goToSleep(60 * 60);
  }

  DashStatus st;
  readBattery(st);
  if (batteryEmpty(st)) {                   // protect the battery: no Wi-Fi, check hourly
    drawLowBattery(canvas, st.batteryV);
    showOnPaper(canvas);
    goToSleep(60 * 60);
  }

  // ---- what did the button ask for?
  if (press == PRESS_RESET) {
    factoryReset();
    showWelcome(canvas);
  }
  if (welcomeShown) {                       // the welcome screen is up: only a 5 s hold does anything
    if (heldMs >= HOLD_WELCOME_MS) runSetup(canvas);
    if (hasSavedWiFi()) welcomeShown = false;   // set up some other way: carry on normally
    else goToSleep(0);                      // leave the welcome screen as it is
  }
  bool online = true;                       // fetch fresh data this time?
  if (press == PRESS_LONG) runSetup(canvas);
  if (press == PRESS_HOLD) {
    sleepMode = !sleepMode;
    if (!sleepMode) currentView = VIEW_MAIN;
  } else if (press == PRESS_TAP) {
    if (sleepMode) {                        // waking up from sleep mode
      sleepMode = false;
      currentView = VIEW_MAIN;
    } else {                                // flip to the next view, using saved data
      currentView = (currentView + 1) % VIEW_COUNT;
      online = false;
    }
  }

  if (!hasSavedWiFi()) showWelcome(canvas);  // out of the box (or after a reset): no Wi-Fi yet

  // a scheduled update while the guide is up goes back to the dashboard
  if (press == PRESS_NONE && currentView == VIEW_GUIDE) currentView = VIEW_MAIN;

  // ---- data
  String body;
  bool fresh = false;
  if (online && !sleepMode) {
    if (connectWiFi()) {
      syncClock();
      fresh = download(body);
      if (fresh) saveCache(body);
    }
    wifiOff();
  }
  if (!fresh && !loadCache(body)) body = "";
  st.offline = online && !sleepMode && !fresh;
  st.timeValid = clockEverSet;

  struct tm now = {};
  getLocalTime(&now, 100);
  JsonDocument doc;
  bool haveData = body.length() && !deserializeJson(doc, body.c_str(), body.length());
  if (haveData && !clockEverSet) {
    // No clock yet: fall back to the date the schedule was generated.
    int y, m, d, hh, mm;
    if (sscanf(doc["updated"] | "", "%d-%d-%dT%d:%d", &y, &m, &d, &hh, &mm) == 5) {
      now.tm_year = y - 1900; now.tm_mon = m - 1; now.tm_mday = d;
      now.tm_hour = hh; now.tm_min = mm;
      mktime(&now);                         // fills in the weekday
    }
  }

  // ---- draw
  if (sleepMode) {
    drawSleepScreen(canvas, haveData ? &doc : nullptr, now, st);
    showOnPaper(canvas);
    goToSleep(0);                           // no timer: only the button wakes it
  }
  if (haveData || currentView == VIEW_GUIDE) {
    drawView(canvas, currentView, doc, now, st);
  } else {
    drawMessage(canvas, "Waiting for Wi-Fi",
                "Couldn't download the cruise schedule yet.",
                "It will try again automatically.");
  }
  showOnPaper(canvas);
  goToSleep(secondsUntilNextRefresh());
}

void loop() {}
