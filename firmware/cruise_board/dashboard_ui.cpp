#include "dashboard_ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "logos.h"
#include "line_logos.h"
#include "setup_qr.h"
#include "fonts/InterDisplay_Bold9pt_caps.h"
#include "fonts/InterDisplay_Bold16pt7b.h"
#include "fonts/InterDisplay_Bold26pt7b.h"
#include "fonts/InterDisplay_ExtraBold80pt_digits.h"
#include "fonts/Inter_Medium10pt7b.h"
#include "fonts/Inter_Medium9pt7b.h"
#include "fonts/Inter_SemiBold12pt7b.h"

// ----------------------------------------------------------------- type styles
static const GFXfont *F_SMALL = &Inter_Medium10pt7b;               // details
static const GFXfont *F_TINY = &Inter_Medium9pt7b;                 // names in the week view
static const GFXfont *F_LABEL = &Inter_SemiBold12pt7b;             // section labels
static const GFXfont *F_HEAD = &InterDisplay_Bold16pt7b;           // ship names, title
static const GFXfont *F_STAT = &InterDisplay_Bold26pt7b;           // stat numbers
static const GFXfont *F_HERO = &InterDisplay_ExtraBold80pt_digits; // digits , - . / only
static const GFXfont *F_BADGE = &InterDisplay_Bold9pt_caps;        // A-Z, digits, & only

static const int W = 800, H = 480;
static const char *MONTHS[] = {"January", "February", "March", "April", "May", "June", "July",
                               "August", "September", "October", "November", "December"};
static const char *DOW[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday",
                            "Saturday"};

// ----------------------------------------------------------------- date helpers
struct YMD { int y, m, d; };

static bool parseDate(const char *s, YMD &out) {
  return s && sscanf(s, "%d-%d-%d", &out.y, &out.m, &out.d) == 3;
}

// days since 1970-01-01 (Howard Hinnant's algorithm)
static long daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}
static long dayNum(const YMD &a) { return daysFromCivil(a.y, a.m, a.d); }

// inverse of daysFromCivil
static YMD civilFromDays(long z) {
  z += 719468;
  const long era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  const int d = (int)(doy - (153 * mp + 2) / 5 + 1);
  const int m = (int)(mp < 10 ? mp + 3 : mp - 9);
  return YMD{(int)(yoe + era * 400 + (m <= 2)), m, d};
}
static int weekday(const YMD &a) { return (int)((dayNum(a) % 7 + 11) % 7); }  // 0 = Sunday

// "08:00" -> "8 AM", "13:30" -> "1:30 PM"
static void fmtTime(const char *hhmm, char *out, size_t n) {
  int h, m;
  if (!hhmm || sscanf(hhmm, "%d:%d", &h, &m) != 2) { snprintf(out, n, "TBA"); return; }
  const char *ap = h < 12 ? "AM" : "PM";
  int h12 = h % 12 == 0 ? 12 : h % 12;
  if (m == 0) snprintf(out, n, "%d %s", h12, ap);
  else snprintf(out, n, "%d:%02d %s", h12, m, ap);
}

static void fmtThousands(long v, char *out, size_t n) {
  char tmp[24];
  snprintf(tmp, sizeof tmp, "%ld", v);
  int len = strlen(tmp), o = 0;
  for (int i = 0; i < len && o < (int)n - 1; i++) {
    out[o++] = tmp[i];
    int left = len - i - 1;
    if (left > 0 && left % 3 == 0 && o < (int)n - 1) out[o++] = ',';
  }
  out[o] = 0;
}

static void fmtCompact(long v, char *out, size_t n) {  // 104000 -> "104K"
  if (v >= 10000) snprintf(out, n, "%ldK", (v + 500) / 1000);
  else fmtThousands(v, out, n);
}

static void fmtShortDate(const YMD &d, char *out, size_t n) {  // "Mon, May 24"
  snprintf(out, n, "%.3s, %.3s %d", DOW[weekday(d)], MONTHS[d.m - 1], d.d);
}

// ----------------------------------------------------------------- text helpers
static int textW(Canvas4C &c, const GFXfont *f, const char *s) {
  int16_t x1, y1;
  uint16_t w, h;
  c.setFont(f);
  c.setTextWrap(false);
  c.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  return x1 + w;
}

static int text(Canvas4C &c, int x, int y, const GFXfont *f, uint16_t col, const char *s) {
  c.setFont(f);
  c.setTextWrap(false);
  c.setTextColor(col);
  c.setCursor(x, y);
  c.print(s);
  return x + textW(c, f, s);
}

static void textC(Canvas4C &c, int cx, int y, const GFXfont *f, uint16_t col, const char *s) {
  text(c, cx - textW(c, f, s) / 2, y, f, col, s);
}

static void textR(Canvas4C &c, int rx, int y, const GFXfont *f, uint16_t col, const char *s) {
  text(c, rx - textW(c, f, s), y, f, col, s);
}

// Shrink-to-fit: cut the string with "..." until it fits maxW.
static void fitText(Canvas4C &c, const GFXfont *f, const char *in, int maxW, char *out, size_t n) {
  snprintf(out, n, "%s", in ? in : "");
  if (textW(c, f, out) <= maxW) return;
  size_t len = strlen(out);
  while (len > 1) {
    out[--len] = 0;
    char tmp[96];
    snprintf(tmp, sizeof tmp, "%s...", out);
    if (textW(c, f, tmp) <= maxW) { snprintf(out, n, "%s", tmp); return; }
  }
}

static void hline(Canvas4C &c, int x, int y, int w, int thick, uint16_t col) {
  c.fillRect(x, y, w, thick, col);
}

// ----------------------------------------------------------------- cruise line marks
static const int MARK = LINE_LOGO_SIZE;   // 36 px square next to ship names
static const int MARK_GAP = 10;

static void normKey(const char *in, char *out, size_t n) {
  size_t o = 0;
  for (; in && *in && o < n - 1; in++) {
    char ch = *in;
    if (ch >= 'A' && ch <= 'Z') ch += 32;
    if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) out[o++] = ch;
  }
  out[o] = 0;
}

struct Abbr { const char *key, *abbr; };
static const Abbr ABBRS[] = {
    {"hollandamerica", "HAL"}, {"norwegian", "NCL"},  {"celebrity", "CEL"}, {"princess", "PCL"},
    {"silversea", "SIL"},      {"oceania", "OCE"},    {"regent", "RSS"},    {"carnival", "CCL"},
    {"tui", "TUI"},            {"ponant", "PON"},     {"windstar", "WSC"},  {"cunard", "CUN"},
    {"phoenix", "PHX"},        {"azamara", "AZA"},    {"explora", "EXP"},   {"pocruises", "P&O"},
    {"saga", "SGA"},           {"seabourn", "SBN"},   {"royalcaribbean", "RCI"}, {"msc", "MSC"},
    {"viking", "VIK"},         {"disney", "DCL"},     {"virgin", "VV"},     {"hapag", "HLC"},
    {"aida", "AID"},           {"crystal", "CRY"},    {"ambassador", "AMB"}, {"fredolsen", "FOC"},
    {"lindblad", "LEX"},       {"hurtigruten", "HX"}, {"scenic", "SCN"},    {"marella", "MAR"},
    {"costa", "CST"},          {"vikingocean", "VIK"},
};

static bool startsWith(const char *s, const char *p) { return strncmp(s, p, strlen(p)) == 0; }

// Short badge text for a cruise line: known abbreviation, else initials.
static void lineAbbr(const char *line, char *out, size_t n) {
  char k[64];
  normKey(line, k, sizeof k);
  for (const Abbr &a : ABBRS)
    if (startsWith(k, a.key)) { snprintf(out, n, "%s", a.abbr); return; }
  // initials of words, skipping generic ones
  size_t o = 0;
  const char *p = line ? line : "";
  while (*p && o < 3 && o < n - 1) {
    while (*p == ' ') p++;
    const char *w = p;
    while (*p && *p != ' ') p++;
    size_t len = p - w;
    if (!len) break;
    if ((len == 6 && !strncmp(w, "Cruise", 6)) || (len == 7 && !strncmp(w, "Cruises", 7)) ||
        (len == 4 && !strncmp(w, "Line", 4)) || (len == 5 && !strncmp(w, "Ocean", 5)))
      continue;
    char ch = w[0];
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) out[o++] = ch;
  }
  out[o] = 0;
  if (!o) snprintf(out, n, "?");
}

static const uint8_t *findLineLogo(const char *line) {
  char k[64];
  normKey(line, k, sizeof k);
  for (int i = 0; i < LINE_LOGO_COUNT; i++)
    if (LINE_LOGOS[i].key && startsWith(k, LINE_LOGOS[i].key)) return LINE_LOGOS[i].data;
  return nullptr;
}

// Logo if we have one, otherwise a black badge with the abbreviation.
static void drawLineMark(Canvas4C &c, int x, int y, const char *line) {
  if (const uint8_t *logo = findLineLogo(line)) {
    // white = transparent, so the logo sits directly on the card colour
    c.drawImage4C(x, y, logo, MARK, MARK, C_WHITE);
    return;
  }
  char ab[8];
  lineAbbr(line, ab, sizeof ab);
  c.fillRoundRect(x, y, MARK, MARK, 5, C_BLACK);
  c.setFont(F_BADGE);
  int16_t x1, y1;
  uint16_t w, h;
  c.getTextBounds(ab, 0, 0, &x1, &y1, &w, &h);
  c.setTextColor(C_WHITE);
  c.setCursor(x + (MARK - (int)w) / 2 - x1, y + (MARK - (int)h) / 2 - y1);
  c.print(ab);
}

// ----------------------------------------------------------------- pieces
static void drawLogoSlot(Canvas4C &c, int x, int y, const uint8_t *logo) {
  if (logo) {
    c.drawImage4C(x, y, logo, LOGO_W, LOGO_H, LOGO_TRANSPARENT);
    return;
  }
  // placeholder until real logos are converted (tools/logo2epd.py)
  for (int i = 0; i < LOGO_W; i += 6) {
    c.drawFastHLine(x + i, y, 3, C_BLACK);
    c.drawFastHLine(x + i, y + LOGO_H - 1, 3, C_BLACK);
    c.drawFastVLine(x, y + i, 3, C_BLACK);
    c.drawFastVLine(x + LOGO_W - 1, y + i, 3, C_BLACK);
  }
  textC(c, x + LOGO_W / 2, y + LOGO_H / 2 + 6, F_SMALL, C_BLACK, "LOGO");
}

static void drawBattery(Canvas4C &c, int x, int baseline, int pct) {
  int y = baseline - 13, w = 26, h = 13;
  c.drawRect(x, y, w, h, C_BLACK);
  c.fillRect(x + w, y + 4, 3, 5, C_BLACK);
  int fill = (w - 4) * (pct < 0 ? 0 : pct > 100 ? 100 : pct) / 100;
  c.fillRect(x + 2, y + 2, fill, h - 4, pct <= 15 ? C_RED : C_BLACK);
}

// Header band: logos in the corners, title, one line under it, rule below.
static void drawHeaderBand(Canvas4C &c, const char *title, const char *line, uint16_t lineCol,
                           const char *flag, int battPct) {
  const int ly = (92 - LOGO_H) / 2;           // centred in the header band
  drawLogoSlot(c, 12, ly, LOGO_LEFT);
  drawLogoSlot(c, W - 12 - LOGO_W, ly, LOGO_RIGHT);
  textC(c, W / 2, 46, F_HEAD, C_BLACK, title);
  int w = textW(c, F_SMALL, line) + (flag ? textW(c, F_SMALL, flag) : 0) + (battPct >= 0 ? 44 : 0);
  int x = W / 2 - w / 2;
  x = text(c, x, 76, F_SMALL, lineCol, line);
  if (flag) x = text(c, x, 76, F_SMALL, C_RED, flag);
  if (battPct >= 0) drawBattery(c, x + 14, 76, battPct);
  hline(c, 0, 92, W, 3, C_BLACK);
}

static void drawHeader(Canvas4C &c, const struct tm &now, const DashStatus &st) {
  // date line: "Saturday, December 5  |  Updated 6:05 AM" [+ OFFLINE] [+ battery]
  char line[80], t[16], hhmm[8];
  snprintf(hhmm, sizeof hhmm, "%02d:%02d", now.tm_hour, now.tm_min);
  fmtTime(hhmm, t, sizeof t);
  if (st.timeValid)
    snprintf(line, sizeof line, "%s, %s %d  |  Updated %s", DOW[now.tm_wday], MONTHS[now.tm_mon], now.tm_mday, t);
  else
    snprintf(line, sizeof line, "Clock not set yet");
  // one status flag at most: low battery matters more than being offline
  const char *flag = st.lowBattery ? "  LOW BATTERY" : st.offline ? "  OFFLINE" : nullptr;
  drawHeaderBand(c, "PORT OF CHARLOTTETOWN", line, C_BLACK, flag, st.batteryPct);
}

// Big number + unit on one baseline, e.g. "170" "days"
static void drawHero(Canvas4C &c, int x, int baseline, long value, const char *unit) {
  char num[16];
  fmtThousands(value, num, sizeof num);
  int end = text(c, x, baseline, F_HERO, C_BLACK, num);
  text(c, end + 16, baseline, F_STAT, C_BLACK, unit);
}

static void drawCallSummary(Canvas4C &c, int x, int y, int maxW, JsonObject call) {
  // y = baseline of ship name; two detail lines below
  char buf[96], a[16], d[16], pax[16], date[24], fit[96];
  drawLineMark(c, x, y - 26, call["line"] | "");
  int tx = x + MARK + MARK_GAP;
  fitText(c, F_HEAD, call["ship"] | "Unknown ship", maxW - MARK - MARK_GAP, fit, sizeof fit);
  text(c, tx, y, F_HEAD, C_BLACK, fit);

  long p = call["pax"] | 0L;
  fmtThousands(p, pax, sizeof pax);
  if (p > 0) snprintf(buf, sizeof buf, "%s  |  %s pax", (const char *)(call["line"] | ""), pax);
  else snprintf(buf, sizeof buf, "%s", (const char *)(call["line"] | ""));
  fitText(c, F_SMALL, buf, maxW, fit, sizeof fit);
  text(c, x, y + 28, F_SMALL, C_BLACK, fit);

  YMD dt;
  if (parseDate(call["date"] | "", dt)) fmtShortDate(dt, date, sizeof date);
  else snprintf(date, sizeof date, "?");
  fmtTime(call["arrive"] | (const char *)nullptr, a, sizeof a);
  fmtTime(call["depart"] | (const char *)nullptr, d, sizeof d);
  snprintf(buf, sizeof buf, "%s  |  %s - %s", date, a, d);
  fitText(c, F_SMALL, buf, maxW, fit, sizeof fit);
  text(c, x, y + 54, F_SMALL, C_BLACK, fit);
}

// ----------------------------------------------------------------- left column
static void drawCountdown(Canvas4C &c, long days, JsonObject next, bool firstOfSeason, int seasonYear) {
  const int x = 28;
  char label[48];
  if (firstOfSeason) snprintf(label, sizeof label, "FIRST SHIP OF %d ARRIVES IN", seasonYear);
  else snprintf(label, sizeof label, "NEXT SHIP ARRIVES IN");
  text(c, x, 136, F_LABEL, C_RED, label);
  drawHero(c, x - 6, 262, days, days == 1 ? "day" : "days");
  drawCallSummary(c, x, 306, 400, next);
}

static void drawToday(Canvas4C &c, JsonArray todays) {
  const int x = 28;
  text(c, x, 136, F_LABEL, C_RED, "IN PORT TODAY");
  int n = todays.size();
  drawHero(c, x - 6, 262, n, n == 1 ? "ship" : "ships");
  long pax = 0;
  const char *firstIn = nullptr, *lastOut = nullptr;
  for (JsonObject s : todays) {
    pax += s["pax"] | 0L;
    const char *a = s["arrive"] | (const char *)nullptr;
    const char *d = s["depart"] | (const char *)nullptr;
    if (a && (!firstIn || strcmp(a, firstIn) < 0)) firstIn = a;
    if (d && (!lastOut || strcmp(d, lastOut) > 0)) lastOut = d;
  }
  char p[16], buf[64], a[16], d[16];
  fmtThousands(pax, p, sizeof p);
  snprintf(buf, sizeof buf, "%s passengers", p);
  text(c, x, 306, F_HEAD, C_BLACK, buf);
  fmtTime(firstIn, a, sizeof a);
  fmtTime(lastOut, d, sizeof d);
  snprintf(buf, sizeof buf, "First in %s  |  last out %s", a, d);
  text(c, x, 340, F_SMALL, C_BLACK, buf);
}

// ----------------------------------------------------------------- right card
static const int CARD_X = 456, CARD_Y = 108, CARD_W = 320, CARD_H = 262;

static void cardFrame(Canvas4C &c, uint16_t fill, const char *title) {
  c.fillRect(CARD_X, CARD_Y, CARD_W, CARD_H, fill);
  text(c, CARD_X + 18, CARD_Y + 32, F_LABEL, C_BLACK, title);
}

static void statRow(Canvas4C &c, int baseline, int labelX, const char *num, const char *label) {
  text(c, CARD_X + 18, baseline, F_STAT, C_BLACK, num);
  text(c, labelX, baseline, F_SMALL, C_BLACK, label);
}

static void drawSeasonCard(Canvas4C &c, JsonDocument &doc, int seasonYear) {
  char title[32], n1[16], n2[16], n3[16], n4[16];
  snprintf(title, sizeof title, "%d SEASON", seasonYear);
  cardFrame(c, C_YELLOW, title);

  JsonObject season = doc["season"];
  JsonObject next12 = doc["next_12_months"];
  long calls = next12["calls"] | (season["calls"] | 0L);
  long pax = next12["pax"] | (season["pax_total"] | 0L);
  snprintf(n1, sizeof n1, "%ld", calls);
  fmtCompact(pax, n2, sizeof n2);
  YMD b;
  if (parseDate(season["busiest_day"]["date"] | "", b))
    snprintf(n3, sizeof n3, "%.3s %d", MONTHS[b.m - 1], b.d);
  else
    snprintf(n3, sizeof n3, "-");
  snprintf(n4, sizeof n4, "%ld", season["multi_ship_days"] | 0L);

  int numW = 0;
  for (const char *n : {n1, n2, n3, n4}) numW = max(numW, textW(c, F_STAT, n));
  int lx = CARD_X + 18 + numW + 16;
  statRow(c, 190, lx, n1, "ship calls");
  statRow(c, 242, lx, n2, "passengers");
  statRow(c, 294, lx, n3, "busiest day");
  statRow(c, 346, lx, n4, "2+ ship days");
}

static void drawUpcomingCard(Canvas4C &c, JsonArray upcoming, long todayNum, JsonObject skip) {
  cardFrame(c, C_YELLOW, "AFTER THAT");
  int y = CARD_Y + 66, shown = 0;
  for (JsonObject call : upcoming) {
    YMD d;
    if (!parseDate(call["date"] | "", d) || dayNum(d) <= todayNum) continue;
    if (call == skip) continue;
    char date[24], a[16], line[64], fit[64];
    const int tx = CARD_X + 18 + MARK + MARK_GAP, tw = CARD_X + CARD_W - 16 - tx;
    fmtShortDate(d, date, sizeof date);
    fmtTime(call["arrive"] | (const char *)nullptr, a, sizeof a);
    drawLineMark(c, CARD_X + 18, y - 12, call["line"] | "");
    snprintf(line, sizeof line, "%s  %s", date, a);
    text(c, tx, y, F_SMALL, C_RED, line);
    fitText(c, F_HEAD, call["ship"] | "?", tw, fit, sizeof fit);
    text(c, tx, y + 28, F_HEAD, C_BLACK, fit);
    y += 64;
    if (++shown == 3) break;
  }
}

static void drawTodayCard(Canvas4C &c, JsonArray todays) {
  int n = todays.size();
  char title[40];
  if (n > 3) snprintf(title, sizeof title, "TODAY'S SHIPS  (+%d more)", n - 3);
  else snprintf(title, sizeof title, "TODAY'S SHIPS");
  cardFrame(c, C_YELLOW, title);
  const int tx = CARD_X + 18 + MARK + MARK_GAP, tw = CARD_X + CARD_W - 16 - tx;

  // Pick one detail format that fits every row, so the list stays consistent.
  static const char *FORMATS[] = {"%s - %s  |  %s pax", "%s-%s  |  %s pax", "%s-%s | %s pax", "%s - %s  |  %s"};
  int fmt = 3;
  for (int f = 0; f < 3 && fmt == 3; f++) {
    bool fits = true;
    int k = 0;
    for (JsonObject s : todays) {
      if (k++ == 3) break;
      char a[16], d[16], pax[16], buf[64];
      fmtTime(s["arrive"] | (const char *)nullptr, a, sizeof a);
      fmtTime(s["depart"] | (const char *)nullptr, d, sizeof d);
      fmtThousands(s["pax"] | 0L, pax, sizeof pax);
      snprintf(buf, sizeof buf, FORMATS[f], a, d, pax);
      if (textW(c, F_SMALL, buf) > tw) { fits = false; break; }
    }
    if (fits) fmt = f;
  }

  int y = CARD_Y + 72, shown = 0;
  for (JsonObject s : todays) {
    char fit[64], a[16], d[16], pax[16], buf[64];
    drawLineMark(c, CARD_X + 18, y - 22, s["line"] | "");
    fitText(c, F_HEAD, s["ship"] | "?", tw, fit, sizeof fit);
    text(c, tx, y, F_HEAD, C_BLACK, fit);
    fmtTime(s["arrive"] | (const char *)nullptr, a, sizeof a);
    fmtTime(s["depart"] | (const char *)nullptr, d, sizeof d);
    fmtThousands(s["pax"] | 0L, pax, sizeof pax);
    snprintf(buf, sizeof buf, FORMATS[fmt], a, d, pax);
    fitText(c, F_SMALL, buf, tw, fit, sizeof fit);
    text(c, tx, y + 24, F_SMALL, C_BLACK, fit);
    y += 64;
    if (++shown == 3) break;
  }
}

// ----------------------------------------------------------------- bottom strip
static const int STRIP_TOP = 382;

static void drawMonthStrip(Canvas4C &c, JsonArray months, int currentMonth) {
  hline(c, 28, STRIP_TOP, W - 56, 1, C_BLACK);
  int n = months.size();
  if (n == 0) return;
  int maxCalls = 1;
  for (JsonObject m : months) maxCalls = max(maxCalls, (int)(m["calls"] | 0));
  int cellW = (W - 56) / n, base = 448, maxH = 40;
  int i = 0;
  for (JsonObject m : months) {
    int mo = m["m"] | 1, calls = m["calls"] | 0;
    bool partial = m["partial"] | false;  // site hasn't listed this month in full yet
    int cx = 28 + i * cellW + cellW / 2;
    int bw = cellW - 34;
    if (calls > 0) {
      int h = max(4, calls * maxH / maxCalls);
      c.fillRect(cx - bw / 2, base - h, bw, h, mo == currentMonth ? C_BLACK : C_RED);
      char num[12];
      snprintf(num, sizeof num, partial ? "%d+" : "%d", calls);
      textC(c, cx, base - h - 6, F_SMALL, C_BLACK, num);
    } else {
      hline(c, cx - bw / 2, base - 2, bw, 2, C_BLACK);
      if (partial) textC(c, cx, base - 10, F_SMALL, C_BLACK, "?");
    }
    char mn[4];
    snprintf(mn, sizeof mn, "%.3s", MONTHS[(mo - 1) % 12]);
    textC(c, cx, 472, F_SMALL, C_BLACK, mn);
    i++;
  }
}

static void drawWeekStrip(Canvas4C &c, JsonArray upcoming, long todayNum) {
  int cellW = (W - 56) / 7;
  for (int i = 0; i < 7; i++) {
    long dn = todayNum + i;
    int ships = 0;
    long pax = 0;
    for (JsonObject call : upcoming) {
      YMD d;
      if (parseDate(call["date"] | "", d) && dayNum(d) == dn) {
        ships++;
        pax += call["pax"] | 0L;
      }
    }
    int x = 28 + i * cellW, y = STRIP_TOP + 4, w = cellW - 8, h = H - y - 6;
    if (ships > 0) c.fillRect(x, y, w, h, C_YELLOW);
    c.drawRect(x, y, w, h, C_BLACK);
    if (i == 0) {  // today: thick red frame
      for (int t = 0; t < 3; t++) c.drawRect(x - t, y - t, w + 2 * t, h + 2 * t, C_RED);
    }
    int cx = x + w / 2;
    char label[16];
    snprintf(label, sizeof label, "%.3s - %d", DOW[(int)((dn % 7 + 11) % 7)], civilFromDays(dn).d);
    textC(c, cx, y + 22, F_SMALL, i == 0 ? C_RED : C_BLACK, i == 0 ? "Today" : label);
    char buf[16];
    if (ships > 0) {
      snprintf(buf, sizeof buf, "%d", ships);
      textC(c, cx, y + 54, F_HEAD, C_BLACK, buf);
      fmtCompact(pax, buf, sizeof buf);
      textC(c, cx, y + 78, F_SMALL, C_BLACK, buf);
    } else {
      textC(c, cx, y + 54, F_HEAD, C_BLACK, "-");
    }
  }
}


// ----------------------------------------------------------------- off-season voyage strip
// A ship sails from the left (end of last season) toward a lighthouse on the
// right (first ship of the new season). Its position = share of the off-season
// that has passed.
static const int SEA_Y = 442;          // mean waterline (raised to leave room for captions)
static const int SHORE_X = 690;        // where the rocks begin

static void thickLine(Canvas4C &c, int x0, int y0, int x1, int y1, uint16_t col, int t = 3) {
  for (int k = 0; k < t; k++) c.drawLine(x0, y0 + k, x1, y1 + k, col);
}

// Rolling swells: a smooth wave line, with a second, smaller swell line below
// it for depth. Drawn from x0 to x1 around the waterline seaY; s = scale.
static void drawWaves(Canvas4C &c, int x0, int x1, int seaY = SEA_Y, int s = 1) {
  const float P = 64.0f * s, A = 6.0f * s;      // wave length and height
  int px = x0, py = seaY;
  for (int x = x0; x <= x1; x++) {
    // sharpened sine: rounder crests, slightly flatter troughs
    float v = sinf((x - x0) * 6.2832f / P);
    float h = v > 0 ? v : v * 0.6f;
    int y = seaY - (int)lroundf(h * A);
    thickLine(c, px, py, x, y, C_BLACK, s == 1 ? 3 : 2 * s + 1);
    px = x; py = y;
  }
  // background swell, half a wave out of step, in short strokes
  const int step = 64 * s, len = 22 * s, dy = 11 * s;
  for (int x = x0 + 20 * s; x + len <= x1; x += step) {
    int qx = x, qy = seaY + dy;
    for (int k = 0; k <= len; k++) {
      float v = sinf(k * 3.1416f / len);
      int y = seaY + dy - (int)lroundf(v * 3 * s);
      for (int t = 0; t < 2 * s; t++) c.drawLine(qx, qy + t, x + k, y + t, C_BLACK);
      qx = x + k; qy = y;
    }
  }
}

// Cruise ship facing right; (x, y) = left end of the waterline. ~104 x 54 px at s = 1.
static void drawShip(Canvas4C &c, int x, int y, int s = 1) {
  const int L = 96 * s;
  // clear the sea behind the ship
  c.fillRect(x - 4 * s, y - 54 * s, L + 14 * s, 60 * s, C_WHITE);
  // hull: flat stern on the left, raked bow on the right
  c.fillTriangle(x, y - 22 * s, x + L + 8 * s, y - 22 * s, x + 6 * s, y, C_BLACK);
  c.fillTriangle(x + 6 * s, y, x + L + 8 * s, y - 22 * s, x + L - 6 * s, y, C_BLACK);
  c.fillRect(x + 4 * s, y - 15 * s, L - 2 * s, 3 * s, C_RED);                  // red stripe
  // superstructure with windows
  c.fillRect(x + 12 * s, y - 34 * s, L - 26 * s, 12 * s, C_WHITE);
  for (int k = 0; k < s; k++) c.drawRect(x + 12 * s + k, y - 34 * s + k, L - 26 * s - 2 * k, 12 * s - 2 * k, C_BLACK);
  for (int wx = x + 17 * s; wx < x + L - 18 * s; wx += 8 * s) c.fillRect(wx, y - 30 * s, 4 * s, 4 * s, C_BLACK);
  c.fillRect(x + 22 * s, y - 42 * s, L - 50 * s, 8 * s, C_WHITE);
  for (int k = 0; k < s; k++) c.drawRect(x + 22 * s + k, y - 42 * s + k, L - 50 * s - 2 * k, 8 * s - 2 * k, C_BLACK);
  // two funnels, red with black tops
  for (int fx : {x + 32 * s, x + 52 * s}) {
    c.fillRect(fx, y - 54 * s, 10 * s, 13 * s, C_RED);
    for (int k = 0; k < s; k++) c.drawRect(fx + k, y - 54 * s + k, 10 * s - 2 * k, 13 * s - 2 * k, C_BLACK);
    c.fillRect(fx, y - 54 * s, 10 * s, 4 * s, C_BLACK);
  }
}

// Rocky headland with a flat top, a red-and-white striped lighthouse standing
// fully on it, and a yellow beam pointing back at the incoming ship.
// cx = lighthouse centre, seaY = waterline, s = scale, beam = beam length.
static void drawLighthouse(Canvas4C &c, int cx = W - 44, int seaY = SEA_Y, int s = 1, int beam = 140) {
  const int plateau = seaY - 12 * s;        // flat rock top the tower stands on
  const int capL = cx - 24 * s;             // left edge of the flat top
  // headland: flat top, sloping face down to the water, one boulder at the foot
  c.fillRect(capL, plateau, W - capL, H - plateau, C_BLACK);
  c.fillTriangle(capL, plateau, capL - 18 * s, H, capL, H, C_BLACK);
  c.fillRoundRect(capL - 30 * s, seaY + 6 * s, 26 * s, H - seaY, 8 * s, C_BLACK);
  // tower: tapered, bold red and white bands
  const int top = seaY - 44 * s, bottom = plateau - 1;
  for (int y = top; y <= bottom; y++) {
    float f = (float)(y - top) / (bottom - top);
    int half = 7 * s + (int)(f * 5 * s);
    bool red = ((y - top) / (8 * s)) % 2 == 0;
    c.drawFastHLine(cx - half, y, half * 2 + 1, C_BLACK);
    c.drawFastHLine(cx - half + s, y, half * 2 + 1 - 2 * s, red ? C_RED : C_WHITE);
  }
  // gallery, lamp room, cap
  c.fillRect(cx - 10 * s, top - 3 * s, 21 * s, 3 * s, C_BLACK);
  c.fillRect(cx - 6 * s, top - 11 * s, 13 * s, 8 * s, C_YELLOW);
  for (int k = 0; k < s; k++) c.drawRect(cx - 6 * s + k, top - 11 * s + k, 13 * s - 2 * k, 8 * s - 2 * k, C_BLACK);
  c.fillTriangle(cx - 8 * s, top - 11 * s, cx + 8 * s, top - 11 * s, cx, top - 18 * s, C_BLACK);
  // beam toward the incoming ship
  c.fillTriangle(cx - 7 * s, top - 7 * s, cx - beam, top - 17 * s, cx - beam, top + 5 * s, C_YELLOW);
}

static float voyageFrac(long startDay, long arriveDay, long todayNum) {
  float frac = arriveDay > startDay ? (float)(todayNum - startDay) / (arriveDay - startDay) : 1.0f;
  return frac < 0 ? 0 : frac > 1 ? 1 : frac;
}

static void drawVoyageStrip(Canvas4C &c, long startDay, long arriveDay, long todayNum,
                            const char *arriveLabel, const char *startLabel) {
  float frac = voyageFrac(startDay, arriveDay, todayNum);
  drawWaves(c, 20, W - 80);
  drawLighthouse(c);
  const int shipW = 104, x0 = 24, x1 = W - 110 - shipW;
  drawShip(c, x0 + (int)(frac * (x1 - x0)), SEA_Y + 3);

  // captions under the water
  if (startLabel) text(c, 28, 474, F_SMALL, C_BLACK, startLabel);
  if (arriveLabel) textR(c, W - 112, 474, F_SMALL, C_BLACK, arriveLabel);
}

// Crescent moon and a few stars, for the night-time sleep scene.
static void drawStar(Canvas4C &c, int x, int y, int r, uint16_t col) {
  c.drawFastHLine(x - r, y, 2 * r + 1, col);
  c.drawFastVLine(x, y - r, 2 * r + 1, col);
  c.drawFastHLine(x - r / 2, y - 1, r + 1, col);
  c.drawFastHLine(x - r / 2, y + 1, r + 1, col);
}

static void drawMoon(Canvas4C &c, int x, int y, int r) {
  c.fillCircle(x, y, r, C_BLACK);
  c.fillCircle(x, y, r - 2, C_YELLOW);
  c.fillCircle(x + r / 2 + 2, y - r / 3, r - 1, C_WHITE);   // bite out of it: a crescent
}

// The same scene at double size, filling the bottom of the sleep screen.
static const int BIG_SEA_Y = 430;
static void drawBigScene(Canvas4C &c, float frac, const char *startLabel, const char *arriveLabel) {
  const int s = 2, cx = W - 70;
  drawMoon(c, 404, 288, 17);
  drawStar(c, 250, 282, 5, C_BLACK);
  drawStar(c, 318, 304, 3, C_BLACK);
  drawStar(c, 150, 296, 4, C_BLACK);
  drawWaves(c, 20, W - 100, BIG_SEA_Y, s);
  const int beam = 160;
  drawLighthouse(c, cx, BIG_SEA_Y, s, beam);
  // the ship stops just short of the beam's tip so they never overlap
  const int shipW = 104 * s, x0 = 24, x1 = cx - beam - 12 - shipW;
  drawShip(c, x0 + (int)(frac * (x1 - x0)), BIG_SEA_Y + 3 * s, s);
  if (startLabel) text(c, 28, 474, F_SMALL, C_BLACK, startLabel);
  if (arriveLabel) textR(c, cx - 24 * s - 70, 474, F_SMALL, C_BLACK, arriveLabel);
}

// ----------------------------------------------------------------- shared context
// What's going on today, worked out from the schedule using the device's own
// clock (the JSON can be up to a day old).
struct Ctx {
  YMD today{1970, 1, 1};
  long todayNum = 0;
  JsonArray upcoming;
  JsonDocument tmp;
  JsonArray todays;
  JsonObject next;
  long days = -1;            // days until the next call after today (-1 = none)
  YMD nd{0, 0, 0};           // date of that call
  bool inSeason = false;
  int seasonYear = 1970;
};

static void buildCtx(Ctx &x, JsonDocument &doc, const struct tm &now) {
  x.today = YMD{now.tm_year + 1900, now.tm_mon + 1, now.tm_mday};
  x.todayNum = dayNum(x.today);
  x.upcoming = doc["upcoming"].as<JsonArray>();
  x.todays = x.tmp["t"].to<JsonArray>();
  for (JsonObject call : x.upcoming) {
    YMD d;
    if (!parseDate(call["date"] | "", d)) continue;
    long dn = dayNum(d);
    if (dn == x.todayNum) x.todays.add(call);
    else if (dn > x.todayNum && x.next.isNull()) x.next = call;
  }
  if (!x.next.isNull() && parseDate(x.next["date"] | "", x.nd)) x.days = dayNum(x.nd) - x.todayNum;
  x.inSeason = x.todays.size() > 0 || (x.days >= 0 && x.days <= 14);
  x.seasonYear = doc["season"]["year"] | (int)x.today.y;
}

static void drawVoyageFor(Canvas4C &c, JsonDocument &doc, Ctx &x) {
  YMD vs{x.nd.y - 1, 11, 1};                       // default: Nov 1 of the year before
  parseDate(doc["voyage_start"] | "", vs);
  char a[32], b[32];
  snprintf(a, sizeof a, "%.3s %d: first ship", MONTHS[x.nd.m - 1], x.nd.d);
  snprintf(b, sizeof b, "%.3s %d: last ship", MONTHS[vs.m - 1], vs.d);
  drawVoyageStrip(c, dayNum(vs), dayNum(x.nd), x.todayNum, a, b);
}

static void viewTitle(Canvas4C &c, const char *title) {
  text(c, 28, 126, F_LABEL, C_RED, title);
}

static void shortShip(const char *in, char *out, size_t n) {   // "ms Volendam" -> "Volendam"
  const char *s = in ? in : "";
  if (!strncmp(s, "ms ", 3) || !strncmp(s, "MS ", 3) || !strncmp(s, "mv ", 3)) s += 3;
  snprintf(out, n, "%s", s);
}

// ----------------------------------------------------------------- view 0: dashboard
static void drawMainView(Canvas4C &c, JsonDocument &doc, Ctx &x) {
  if (x.todays.size() > 0) {
    drawToday(c, x.todays);
    drawTodayCard(c, x.todays);
  } else if (x.days >= 0) {
    drawCountdown(c, x.days, x.next, x.days > 30, x.nd.y);
    if (x.inSeason) drawUpcomingCard(c, x.upcoming, x.todayNum, x.next);
    else drawSeasonCard(c, doc, x.seasonYear);
  } else {
    text(c, 28, 136, F_LABEL, C_RED, "NO SHIPS SCHEDULED");
    text(c, 28, 180, F_HEAD, C_BLACK, "Next season's schedule");
    text(c, 28, 214, F_HEAD, C_BLACK, "isn't published yet.");
    drawSeasonCard(c, doc, x.seasonYear);
  }
  if (x.inSeason) drawWeekStrip(c, x.upcoming, x.todayNum);
  else if (x.days >= 0) drawVoyageFor(c, doc, x);
  else drawMonthStrip(c, doc["season"]["by_month"].as<JsonArray>(), 0);
}

// ----------------------------------------------------------------- view 1: upcoming list
static void drawUpcomingView(Canvas4C &c, Ctx &x) {
  viewTitle(c, "UPCOMING SHIPS");
  textR(c, 640, 126, F_SMALL, C_BLACK, "IN PORT");
  textR(c, 772, 126, F_SMALL, C_BLACK, "PAX");
  const int rowH = 56;
  int y = 136, shown = 0;
  for (JsonObject call : x.upcoming) {
    YMD d;
    if (!parseDate(call["date"] | "", d) || dayNum(d) < x.todayNum) continue;
    bool isToday = dayNum(d) == x.todayNum;
    if (shown % 2 == 0) c.fillRect(20, y, W - 40, rowH, C_WHITE);
    hline(c, 20, y + rowH - 1, W - 40, 1, C_BLACK);
    char dow[8], md[12], a[16], dd[16], times[40], pax[16], fit[64];
    snprintf(dow, sizeof dow, "%.3s", DOW[weekday(d)]);
    snprintf(md, sizeof md, "%.3s %d", MONTHS[d.m - 1], d.d);
    text(c, 28, y + 24, F_LABEL, isToday ? C_RED : C_BLACK, isToday ? "Today" : dow);
    text(c, 28, y + 47, F_SMALL, C_BLACK, md);
    drawLineMark(c, 124, y + 10, call["line"] | "");
    fitText(c, F_HEAD, call["ship"] | "?", 330, fit, sizeof fit);
    text(c, 172, y + 28, F_HEAD, C_BLACK, fit);
    fitText(c, F_SMALL, call["line"] | "", 330, fit, sizeof fit);
    text(c, 172, y + 49, F_SMALL, C_BLACK, fit);
    fmtTime(call["arrive"] | (const char *)nullptr, a, sizeof a);
    fmtTime(call["depart"] | (const char *)nullptr, dd, sizeof dd);
    snprintf(times, sizeof times, "%s-%s", a, dd);
    textR(c, 640, y + 34, F_SMALL, C_BLACK, times);
    fmtThousands(call["pax"] | 0L, pax, sizeof pax);
    textR(c, 772, y + 34, F_LABEL, C_BLACK, pax);
    y += rowH;
    if (++shown == 6) break;
  }
  if (!shown) text(c, 28, 200, F_HEAD, C_BLACK, "No upcoming ships listed yet.");
}

// ----------------------------------------------------------------- view 2: week ahead
static void drawWeekView(Canvas4C &c, Ctx &x) {
  viewTitle(c, "THE WEEK AHEAD");
  const int top = 138, cellW = (W - 56) / 7, h = H - top - 8;
  for (int i = 0; i < 7; i++) {
    long dn = x.todayNum + i;
    YMD d = civilFromDays(dn);
    int cx0 = 28 + i * cellW, w = cellW - 8, cx = cx0 + w / 2;
    // ships that day
    JsonObject list[8];
    int n = 0;
    long pax = 0;
    for (JsonObject call : x.upcoming) {
      YMD cd;
      if (parseDate(call["date"] | "", cd) && dayNum(cd) == dn) {
        if (n < 8) list[n] = call;
        n++;
        pax += call["pax"] | 0L;
      }
    }
    if (n) c.fillRect(cx0, top, w, h, C_YELLOW);
    c.drawRect(cx0, top, w, h, C_BLACK);
    if (i == 0) for (int t = 0; t < 3; t++) c.drawRect(cx0 - t, top - t, w + 2 * t, h + 2 * t, C_RED);
    char dow[8], md[12];
    snprintf(dow, sizeof dow, "%.3s", DOW[weekday(d)]);
    snprintf(md, sizeof md, "%.3s %d", MONTHS[d.m - 1], d.d);
    textC(c, cx, top + 26, F_LABEL, i == 0 ? C_RED : C_BLACK, i == 0 ? "Today" : dow);
    textC(c, cx, top + 48, F_SMALL, C_BLACK, md);
    hline(c, cx0 + 8, top + 58, w - 16, 1, C_BLACK);
    if (!n) {
      textC(c, cx, top + 150, F_HEAD, C_BLACK, "-");
      continue;
    }
    int y = top + 66;
    for (int k = 0; k < n && k < 3; k++) {
      drawLineMark(c, cx - MARK / 2, y, list[k]["line"] | "");
      // ship name on up to two lines: as many words as fit on the first line
      char nm[48], l1[48], l2[48], fit[48];
      shortShip(list[k]["ship"] | "?", nm, sizeof nm);
      l1[0] = l2[0] = 0;
      const int maxW = w - 4;
      char *word = strtok(nm, " ");
      while (word) {
        char trial[48];
        snprintf(trial, sizeof trial, l1[0] ? "%s %s" : "%s%s", l1, word);
        if (!l2[0] && (!l1[0] || textW(c, F_TINY, trial) <= maxW)) snprintf(l1, sizeof l1, "%s", trial);
        else {
          snprintf(trial, sizeof trial, l2[0] ? "%s %s" : "%s%s", l2, word);
          snprintf(l2, sizeof l2, "%s", trial);
        }
        word = strtok(nullptr, " ");
      }
      fitText(c, F_TINY, l1, maxW, fit, sizeof fit);
      textC(c, cx, y + MARK + 17, F_TINY, C_BLACK, fit);
      if (l2[0]) {
        fitText(c, F_TINY, l2, maxW, fit, sizeof fit);
        textC(c, cx, y + MARK + 35, F_TINY, C_BLACK, fit);
      }
      y += 82;
    }
    char buf[24];
    if (n > 3) {
      snprintf(buf, sizeof buf, "+%d more", n - 3);
      textC(c, cx, H - 40, F_SMALL, C_BLACK, buf);
    }
    fmtCompact(pax, buf, sizeof buf);
    char pb[32];
    snprintf(pb, sizeof pb, "%s pax", buf);
    textC(c, cx, H - 16, F_SMALL, C_BLACK, pb);
  }
}

// ----------------------------------------------------------------- view 3: season overview
static void drawSeasonView(Canvas4C &c, JsonDocument &doc, Ctx &x) {
  char title[32];
  snprintf(title, sizeof title, "%d SEASON", x.seasonYear);
  viewTitle(c, title);
  JsonObject season = doc["season"];
  JsonObject next12 = doc["next_12_months"];
  char n1[16], n2[16], n3[16], n4[16];
  snprintf(n1, sizeof n1, "%ld", next12["calls"] | (season["calls"] | 0L));
  fmtCompact(next12["pax"] | (season["pax_total"] | 0L), n2, sizeof n2);
  YMD b;
  if (parseDate(season["busiest_day"]["date"] | "", b)) snprintf(n3, sizeof n3, "%.3s %d", MONTHS[b.m - 1], b.d);
  else snprintf(n3, sizeof n3, "-");
  snprintf(n4, sizeof n4, "%ld", season["multi_ship_days"] | 0L);
  const char *nums[] = {n1, n2, n3, n4};
  const char *labels[] = {"ship calls", "passengers", "busiest day", "2+ ship days"};
  const int bw = (W - 56) / 4;
  for (int i = 0; i < 4; i++) {
    int bx = 28 + i * bw;
    c.fillRect(bx, 140, bw - 10, 92, i == 0 ? C_YELLOW : C_WHITE);
    c.drawRect(bx, 140, bw - 10, 92, C_BLACK);
    text(c, bx + 14, 194, F_STAT, C_BLACK, nums[i]);
    text(c, bx + 14, 220, F_SMALL, C_BLACK, labels[i]);
  }
  // ships per month, large
  JsonArray months = season["by_month"].as<JsonArray>();
  int n = months.size();
  if (!n) {
    text(c, 28, 320, F_SMALL, C_BLACK, "Monthly totals appear after the next schedule update.");
    return;
  }
  int maxCalls = 1;
  for (JsonObject m : months) maxCalls = max(maxCalls, (int)(m["calls"] | 0));
  const int base = 446, maxH = 150, cellW = (W - 56) / n;
  int i = 0;
  for (JsonObject m : months) {
    int mo = m["m"] | 1, calls = m["calls"] | 0;
    bool partial = m["partial"] | false;
    int cx = 28 + i * cellW + cellW / 2, bw2 = cellW - 30;
    if (calls > 0) {
      int hh = max(6, calls * maxH / maxCalls);
      c.fillRect(cx - bw2 / 2, base - hh, bw2, hh, C_RED);
      char num[12];
      snprintf(num, sizeof num, partial ? "%d+" : "%d", calls);
      textC(c, cx, base - hh - 8, F_LABEL, C_BLACK, num);
    } else {
      hline(c, cx - bw2 / 2, base - 2, bw2, 2, C_BLACK);
      textC(c, cx, base - 12, F_LABEL, C_BLACK, partial ? "?" : "0");
    }
    char mn[4];
    snprintf(mn, sizeof mn, "%.3s", MONTHS[(mo - 1) % 12]);
    textC(c, cx, 472, F_SMALL, C_BLACK, mn);
    i++;
  }
}

// ----------------------------------------------------------------- entry points
// Quick guide (view 4): the artwork in guide_art.h (tools/welcome2epd.py ... GUIDE_ART),
// or a short built-in version.
#if defined(__has_include)
#if __has_include("guide_art.h")
#include "guide_art.h"
#define HAVE_GUIDE_ART 1
#endif
#endif

static void drawGuideView(Canvas4C &c) {
#ifdef HAVE_GUIDE_ART
  c.drawImage4C(0, 0, GUIDE_ART, GUIDE_ART_W, GUIDE_ART_H);
#else
  c.fillScreen(C_WHITE);
  drawHeaderBand(c, "CRUISEDECK GUIDE", "Tap the button to move through the screens", C_RED, nullptr, -1);
  const char *rows[][2] = {
      {"Tap", "Next screen: home, upcoming, week, season, guide"},
      {"Hold 3 s", "Sleep or wake"},
      {"Hold 10 s", "Set up Wi-Fi again"},
      {"Hold 20 s", "Start fresh (forgets Wi-Fi)"},
  };
  int y = 150;
  for (auto &r : rows) {
    text(c, 28, y, F_LABEL, C_RED, r[0]);
    text(c, 180, y, F_SMALL, C_BLACK, r[1]);
    y += 48;
  }
  text(c, 28, y + 20, F_SMALL, C_BLACK, "Updates by itself at about 12:05 and 6:05, morning and evening.");
#endif
}

void drawView(Canvas4C &c, int view, JsonDocument &doc, const struct tm &now, const DashStatus &st) {
  if (view == VIEW_GUIDE) { drawGuideView(c); return; }
  c.fillScreen(C_WHITE);
  drawHeader(c, now, st);
  Ctx x;
  buildCtx(x, doc, now);
  switch (view) {
    case VIEW_UPCOMING: drawUpcomingView(c, x); break;
    case VIEW_WEEK: drawWeekView(c, x); break;
    case VIEW_SEASON: drawSeasonView(c, doc, x); break;
    default: drawMainView(c, doc, x); break;
  }
}

void drawDashboard(Canvas4C &c, JsonDocument &doc, const struct tm &now, const DashStatus &st) {
  drawView(c, VIEW_MAIN, doc, now, st);
}

// Sleep mode: looks like a quiet data page. Next ship on the left, days to go
// on the right, a big night-time ship-and-lighthouse scene below. "Asleep" is
// only mentioned in the header line.
void drawSleepScreen(Canvas4C &c, JsonDocument *doc, const struct tm &now, const DashStatus &st) {
  c.fillScreen(C_WHITE);
  char line[80];
  if (st.timeValid)
    snprintf(line, sizeof line, "Asleep since %.3s, %.3s %d  |  Press the button to wake",
             DOW[now.tm_wday], MONTHS[now.tm_mon], now.tm_mday);
  else
    snprintf(line, sizeof line, "Asleep  |  Press the button to wake");
  drawHeaderBand(c, "PORT OF CHARLOTTETOWN", line, C_BLACK, st.lowBattery ? "  LOW BATTERY" : nullptr,
                 st.batteryPct);

  Ctx x;
  if (doc) buildCtx(x, *doc, now);
  const int lx = 28, rx = W - 28;
  float frac = 0;
  char start[32] = "", arrive[32] = "";
  if (doc && x.todays.size() > 0) {
    int n = x.todays.size();
    text(c, lx, 136, F_LABEL, C_RED, "IN PORT TODAY");
    drawCallSummary(c, lx, 186, 400, x.todays[0]);
    textR(c, rx, 136, F_LABEL, C_RED, "TODAY");
    char num[8];
    snprintf(num, sizeof num, "%d", n);
    const char *unit = n == 1 ? "ship" : "ships";
    int uw = textW(c, F_STAT, unit);
    textR(c, rx - uw - 14, 258, F_HERO, C_BLACK, num);
    textR(c, rx, 258, F_STAT, C_BLACK, unit);
    frac = 1;
  } else if (doc && x.days >= 0) {
    char label[48];
    if (x.days > 30) snprintf(label, sizeof label, "FIRST SHIP OF %d", x.nd.y);
    else snprintf(label, sizeof label, "NEXT SHIP");
    text(c, lx, 136, F_LABEL, C_RED, label);
    drawCallSummary(c, lx, 186, 400, x.next);
    textR(c, rx, 136, F_LABEL, C_RED, "ARRIVES IN");
    char num[16];
    fmtThousands(x.days, num, sizeof num);
    const char *unit = x.days == 1 ? "day" : "days";
    int uw = textW(c, F_STAT, unit);
    textR(c, rx - uw - 14, 258, F_HERO, C_BLACK, num);
    textR(c, rx, 258, F_STAT, C_BLACK, unit);
    YMD vs{x.nd.y - 1, 11, 1};
    parseDate((*doc)["voyage_start"] | "", vs);
    frac = voyageFrac(dayNum(vs), dayNum(x.nd), x.todayNum);
    snprintf(start, sizeof start, "%.3s %d: last ship", MONTHS[vs.m - 1], vs.d);
    snprintf(arrive, sizeof arrive, "%.3s %d: first ship", MONTHS[x.nd.m - 1], x.nd.d);
    if (x.days <= 30) start[0] = 0;          // mid-season: the "last ship" date means little
  } else {
    text(c, lx, 136, F_LABEL, C_RED, "NEXT SHIP");
    text(c, lx, 186, F_HEAD, C_BLACK, doc ? "Next season's schedule" : "No schedule downloaded yet");
    if (doc) text(c, lx, 220, F_HEAD, C_BLACK, "isn't published yet.");
  }
  drawBigScene(c, frac, start[0] ? start : nullptr, arrive[0] ? arrive : nullptr);
}

// Wi-Fi setup instructions with a QR code that joins the setup network.
void drawSetupScreen(Canvas4C &c, const char *apName, bool timedOut) {
  c.fillScreen(C_WHITE);
  drawHeaderBand(c, "CRUISEDECK", timedOut ? "Wi-Fi setup timed out" : "Wi-Fi setup", C_RED, nullptr, -1);

  if (timedOut) {
    text(c, 28, 150, F_HEAD, C_BLACK, "Couldn't connect to Wi-Fi.");
    text(c, 28, 190, F_SMALL, C_BLACK, "It will try again by itself in a few hours.");
    text(c, 28, 222, F_SMALL, C_BLACK, "To set up Wi-Fi now, hold the button for");
    text(c, 28, 248, F_SMALL, C_BLACK, "10 seconds, then follow the steps on screen.");
    return;
  }
  text(c, 28, 138, F_LABEL, C_RED, "1");
  text(c, 56, 138, F_SMALL, C_BLACK, "On your phone, open Wi-Fi settings and join:");
  text(c, 56, 172, F_HEAD, C_BLACK, apName);
  text(c, 56, 200, F_SMALL, C_BLACK, "(or point your camera at the code)");
  text(c, 28, 250, F_LABEL, C_RED, "2");
  text(c, 56, 250, F_SMALL, C_BLACK, "A setup page opens. Tap Configure WiFi,");
  text(c, 56, 276, F_SMALL, C_BLACK, "pick your home network, enter its password.");
  text(c, 56, 302, F_SMALL, C_BLACK, "(No page? Open 192.168.4.1 in a browser.)");
  text(c, 28, 352, F_LABEL, C_RED, "3");
  text(c, 56, 352, F_SMALL, C_BLACK, "Tap Save. CruiseDeck restarts and shows");
  text(c, 56, 378, F_SMALL, C_BLACK, "the cruise schedule within a minute.");
  text(c, 28, 450, F_SMALL, C_BLACK, "Setup stays open for 10 minutes.");

  // QR code on the right
  const int scale = 6, qs = SETUP_QR_SIZE * scale, qx = W - 40 - qs, qy = 120;
  c.fillRect(qx - 12, qy - 12, qs + 24, qs + 24, C_WHITE);
  c.drawRect(qx - 14, qy - 14, qs + 28, qs + 28, C_BLACK);
  for (int r = 0; r < SETUP_QR_SIZE; r++)
    for (int k = 0; k < SETUP_QR_SIZE; k++)
      if (SETUP_QR[r][k] == '1') c.fillRect(qx + k * scale, qy + r * scale, scale, scale, C_BLACK);
  textC(c, qx + qs / 2, qy + qs + 38, F_SMALL, C_BLACK, "Scan to join");
}

// First screen out of the box (shown until Wi-Fi is set up). Uses the artwork
// in welcome_art.h when that file exists (made with tools/welcome2epd.py),
// otherwise a built-in version.
#if defined(__has_include)
#if __has_include("welcome_art.h")
#include "welcome_art.h"
#define HAVE_WELCOME_ART 1
#endif
#endif

void drawWelcomeScreen(Canvas4C &c) {
#ifdef HAVE_WELCOME_ART
  c.drawImage4C(0, 0, WELCOME_ART, WELCOME_ART_W, WELCOME_ART_H);
#else
  c.fillScreen(C_WHITE);
  drawHeaderBand(c, "WELCOME TO CRUISEDECK", "Charlottetown's cruise ships, at a glance", C_RED, nullptr, -1);
  text(c, 28, 146, F_LABEL, C_RED, "GET STARTED");
  text(c, 28, 194, F_STAT, C_BLACK, "Hold the button for 5 seconds");
  text(c, 28, 236, F_HEAD, C_BLACK, "to connect CruiseDeck to your Wi-Fi.");
  text(c, 28, 276, F_SMALL, C_BLACK, "Then follow the steps on the screen. It takes about two minutes.");
  drawVoyageStrip(c, 0, 10, 8, nullptr, nullptr);
#endif
}

void drawLowBattery(Canvas4C &c, float volts) {
  char v[48];
  snprintf(v, sizeof v, "The battery is empty (%.2f V).", volts);
  drawMessage(c, "Please charge me", v, "Plug in a USB-C cable. I'll start again by myself.");
}

void drawMessage(Canvas4C &c, const char *title, const char *line1, const char *line2) {
  c.fillScreen(C_WHITE);
  hline(c, 0, 0, W, 8, C_RED);
  textC(c, W / 2, 200, F_STAT, C_BLACK, title);
  if (line1) textC(c, W / 2, 260, F_SMALL, C_BLACK, line1);
  if (line2) textC(c, W / 2, 292, F_SMALL, C_BLACK, line2);
  hline(c, 0, H - 8, W, 8, C_RED);
}
