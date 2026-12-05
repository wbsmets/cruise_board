// Draws the cruise dashboard into a Canvas4C from the schedule JSON.
// Pure drawing code: no Wi-Fi, no hardware, so it can also be compiled on a
// computer to render preview images (see tools/preview/).
#pragma once
#include <ArduinoJson.h>
#include <time.h>
#include "Canvas4C.h"

struct DashStatus {
  bool offline = false;        // showing cached data because the download failed
  bool timeValid = true;       // clock was set at least once
  float batteryV = 0.0f;       // 0 = no battery reading
  int batteryPct = -1;         // -1 = hide battery indicator
};

// `now` is local Charlottetown time.
void drawDashboard(Canvas4C &c, JsonDocument &doc, const struct tm &now, const DashStatus &st);

// Fallback screen when there is no schedule at all (first boot without Wi-Fi).
void drawMessage(Canvas4C &c, const char *title, const char *line1, const char *line2);
