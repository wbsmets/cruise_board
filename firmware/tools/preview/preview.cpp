// Render the dashboard to a PNG-ready PPM on a computer.
// usage: preview schedule.json "2026-12-05 14:05" out.ppm [offline] [batt%] [view]
//   view: 0 main, 1 upcoming, 2 week, 3 season, sleep, nodata, setup, timeout, welcome, lowbatt
#include <stdio.h>
#include <fstream>
#include <sstream>
#include <ArduinoJson.h>
#include "Canvas4C.h"
#include "dashboard_ui.h"

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: %s schedule.json 'YYYY-MM-DD HH:MM' out.ppm [offline] [batt]\n", argv[0]); return 2; }
  std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf();
  JsonDocument doc;
  if (deserializeJson(doc, ss.str())) { fprintf(stderr, "bad json\n"); return 1; }
  struct tm now = {};
  sscanf(argv[2], "%d-%d-%d %d:%d", &now.tm_year, &now.tm_mon, &now.tm_mday, &now.tm_hour, &now.tm_min);
  now.tm_year -= 1900; now.tm_mon -= 1;
  time_t t = timegm(&now); gmtime_r(&t, &now);   // fills tm_wday
  DashStatus st;
  st.offline = argc > 4 && atoi(argv[4]);
  st.batteryPct = argc > 5 ? atoi(argv[5]) : -1;
  Canvas4C c(800, 480);
  const char *v = argc > 6 ? argv[6] : "0";
  if (!strcmp(v, "sleep")) drawSleepScreen(c, &doc, now, st);
  else if (!strcmp(v, "setup")) drawSetupScreen(c, "CruiseDeck Setup", false);
  else if (!strcmp(v, "timeout")) drawSetupScreen(c, "CruiseDeck Setup", true);
  else if (!strcmp(v, "welcome")) drawWelcomeScreen(c);
  else if (!strcmp(v, "nodata")) drawSleepScreen(c, nullptr, now, st);
  else if (!strcmp(v, "lowbatt")) drawLowBattery(c, 3.27f);
  else drawView(c, atoi(v), doc, now, st);
  FILE *o = fopen(argv[3], "wb");
  fprintf(o, "P6\n800 480\n255\n");
  const unsigned char pal[4][3] = {{20, 20, 20}, {235, 233, 225}, {232, 190, 30}, {190, 40, 35}};
  for (int y = 0; y < 480; y++) for (int x = 0; x < 800; x++) fwrite(pal[c.getPixel(x, y)], 1, 3, o);
  fclose(o);
  return 0;
}
