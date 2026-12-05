/*
  Charlottetown cruise dashboard
  Seeed XIAO ESP32C3 + Waveshare 3.97" e-Paper HAT+ (G), 800x480, 4 colours

  Every wake-up:
    1. connect to Wi-Fi, set the clock (Atlantic time)
    2. download schedule.json from GitHub Pages and keep a copy in flash
       (if the download fails, use the saved copy and show OFFLINE)
    3. draw the dashboard, update the e-paper, power the display off
    4. deep sleep until the next refresh time (see REFRESH_HOURS in config.h)

  Libraries (Arduino Library Manager): "Adafruit GFX Library" (and the
  "Adafruit BusIO" it asks for), "ArduinoJson" by Benoit Blanchon (v7).
  Board: Tools > Board > esp32 > XIAO_ESP32C3

  Copy config.example.h to config.h and fill in your Wi-Fi details first.
*/
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>
#include <sys/time.h>
#include <esp_sleep.h>

#include "config.h"
#include "Canvas4C.h"
#include "dashboard_ui.h"
#include "DEV_Config.h"
#include "EPD_3in97g.h"

static const char *CACHE_PATH = "/schedule.json";
RTC_DATA_ATTR static uint32_t bootCount = 0;
RTC_DATA_ATTR static bool clockEverSet = false;

// ------------------------------------------------------------------ Wi-Fi / time
static bool connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_TIMEOUT_MS) delay(200);
  bool ok = WiFi.status() == WL_CONNECTED;
  Serial.printf("[wifi] %s\n", ok ? WiFi.localIP().toString().c_str() : "failed");
  return ok;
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
  }
  Serial.printf("[batt] %.2f V\n", v);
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

static void goToSleep() {
  uint64_t s = secondsUntilNextRefresh();
  Serial.printf("[sleep] %llu min\n", (unsigned long long)(s / 60));
  Serial.flush();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  esp_sleep_enable_timer_wakeup(s * 1000000ULL);
  esp_deep_sleep_start();
}

// ------------------------------------------------------------------ main
void setup() {
  bootCount++;
  Serial.begin(115200);
  delay(1500);                              // let USB serial attach (for debugging)
  Serial.printf("\n[boot] #%u\n", bootCount);
  setenv("TZ", PORT_TZ, 1);                 // RTC keeps time across deep sleep
  tzset();
  LittleFS.begin(true);

  DashStatus st;
  readBattery(st);

  String body;
  bool fresh = false;
  if (connectWiFi()) {
    syncClock();
    fresh = download(body);
    if (fresh) saveCache(body);
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  if (!fresh && !loadCache(body)) body = "";
  st.offline = !fresh;
  st.timeValid = clockEverSet;

  Canvas4C canvas(800, 480);
  if (!canvas.ok()) {
    Serial.println("[mem] could not allocate the frame buffer");
    goToSleep();
  }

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
  if (haveData) {
    drawDashboard(canvas, doc, now, st);
  } else {
    drawMessage(canvas, "Waiting for Wi-Fi",
                "Couldn't download the cruise schedule yet.",
                "It will try again automatically.");
  }
  showOnPaper(canvas);
  goToSleep();
}

void loop() {}
