// Draws the cruise dashboard into a Canvas4C from the schedule JSON.
// Pure drawing code: no Wi-Fi, no hardware, so it can also be compiled on a
// computer to render preview images (see tools/preview/).
#pragma once
#include <ArduinoJson.h>
#include <time.h>
#include "Canvas4C.h"

enum View { VIEW_MAIN = 0, VIEW_UPCOMING = 1, VIEW_WEEK = 2, VIEW_SEASON = 3, VIEW_GUIDE = 4, VIEW_COUNT = 5 };

struct DashStatus {
  bool offline = false;        // showing cached data because the download failed
  bool lowBattery = false;     // show LOW BATTERY in the header
  bool timeValid = true;       // clock was set at least once
  float batteryV = 0.0f;       // 0 = no battery reading
  int batteryPct = -1;         // -1 = hide battery indicator
};

// `now` is local Charlottetown time.
void drawView(Canvas4C &c, int view, JsonDocument &doc, const struct tm &now, const DashStatus &st);
void drawDashboard(Canvas4C &c, JsonDocument &doc, const struct tm &now, const DashStatus &st);

// Sleep mode screen (doc may be nullptr if no schedule has been downloaded yet).
void drawSleepScreen(Canvas4C &c, JsonDocument *doc, const struct tm &now, const DashStatus &st);

// Wi-Fi setup instructions + QR code; timedOut = setup window closed without success.
void drawSetupScreen(Canvas4C &c, const char *apName, bool timedOut);

// First screen out of the box, before Wi-Fi is set up (hold the button 5 s to start setup).
void drawWelcomeScreen(Canvas4C &c);

void drawLowBattery(Canvas4C &c, float volts);

// Fallback screen when there is no schedule at all (first boot without Wi-Fi).
void drawMessage(Canvas4C &c, const char *title, const char *line1, const char *line2);
