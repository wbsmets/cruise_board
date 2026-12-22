#!/usr/bin/env python3
"""
Charlottetown cruise schedule scraper -> docs/schedule.json for the ESP32 dashboard.

Source: CruiseDig arrivals pages (ship, line, passengers, date, arrive/depart times).
Runs once a day from GitHub Actions. If the scrape finds nothing (site down or
layout changed) it exits with an error and leaves the last good JSON untouched,
so the dashboard keeps showing the previous data.

Usage:
  python scraper/scrape.py                 # scrape + write docs/schedule.json
  python scraper/scrape.py --dry-run       # scrape + print summary, write nothing
  python scraper/scrape.py --dump raw/     # also save raw HTML pages (for debugging)
  python scraper/scrape.py --html f.html   # parse a saved page instead of fetching
"""
from __future__ import annotations

import argparse
import json
import re
import sys
import urllib.robotparser
from dataclasses import dataclass, asdict, field
from datetime import date, datetime, timedelta
from pathlib import Path
from zoneinfo import ZoneInfo

import requests
from bs4 import BeautifulSoup

PORT_NAME = "Charlottetown, PEI"
PORT_TZ = ZoneInfo("America/Halifax")          # Atlantic time
BASE = "https://cruisedig.com"
ARRIVALS = BASE + "/ports/prince-edward-island-charlottetown-canada/arrivals"
USER_AGENT = "CharlottetownCruiseDashboard/1.0 (personal e-paper display; one fetch per day)"

ROOT = Path(__file__).resolve().parent.parent
OUT_JSON = ROOT / "docs" / "schedule.json"
HISTORY_JSON = ROOT / "data" / "history.json"
OVERRIDES_JSON = ROOT / "data" / "overrides.json"

MONTHS = {m: i for i, m in enumerate(
    ["jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"], 1)}

DATE_RE = re.compile(
    r"\b(?:(?:Mon|Tue|Wed|Thu|Fri|Sat|Sun)[a-z]*,?\s+)?"
    r"(\d{1,2})\s+(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec)[a-z]*\.?"
    r"(?:,?\s+(\d{4}))?", re.I)
TIME_RE = re.compile(r"\b(\d{1,2}):(\d{2})\s*([ap])?\.?\s*m?\.?\b", re.I)
UNPUBLISHED_RE = re.compile(r"not\s+yet\s+published|tba|tbd", re.I)
PAX_RE = re.compile(r"([\d][\d.,]*)\s*(?:passengers|pax|guests)", re.I)
NOISE = re.compile(r"^(arrival|arrives?|departure|departs?|passengers?|not yet published|"
                   r"ship|cruise line|time|date|—|-|\|)$", re.I)


@dataclass
class Call:
    ship: str
    line: str | None
    date: str                     # YYYY-MM-DD, port local
    arrive: str | None = None     # HH:MM 24h, port local
    depart: str | None = None
    pax: int | None = None        # listed capacity (double occupancy)
    source: str = "cruisedig"

    @property
    def key(self) -> tuple[str, str]:
        return (norm_ship(self.ship), self.date)


def norm_ship(name: str) -> str:
    n = name.lower().strip()
    n = re.sub(r"^(ms|mv|ss|m/s)\s+", "", n)
    return re.sub(r"[^a-z0-9]+", " ", n).strip()


# ---------------------------------------------------------------- fetching

def fetch_pages(dump_dir: Path | None) -> list[str]:
    s = requests.Session()
    s.headers["User-Agent"] = USER_AGENT

    # Fetch robots.txt with our own session (Python's built-in reader uses a generic
    # user agent that some sites refuse, which it then treats as "disallow everything").
    r = s.get(BASE + "/robots.txt", timeout=30)
    if r.status_code == 200:
        rp = urllib.robotparser.RobotFileParser()
        rp.parse(r.text.splitlines())
        if not rp.can_fetch(USER_AGENT, ARRIVALS):
            sys.exit("robots.txt disallows fetching the arrivals page; stopping.")
    elif r.status_code in (401, 403, 429, 503):
        sys.exit(f"The site refused our request for robots.txt (HTTP {r.status_code}); "
                 "it appears to block automated access, so stopping.")
    else:
        print(f"[warn] robots.txt returned HTTP {r.status_code}; continuing politely")
    # The site shows the next 50 calls on one page; its month selector loads later
    # dates in the browser, with no plain URL we can request. One fetch per run.
    r = s.get(ARRIVALS, timeout=30)
    r.raise_for_status()
    if dump_dir:
        dump_dir.mkdir(parents=True, exist_ok=True)
        (dump_dir / "arrivals_0.html").write_text(r.text, encoding="utf-8")
    pages = [r.text]
    return pages


# ---------------------------------------------------------------- parsing

def _ship_slug(href: str) -> str:
    """'/ships/ms-volendam', 'https://cruisedig.com/ships/ms-volendam/' -> 'ms-volendam'"""
    return href.split("/ships/", 1)[-1].split("?")[0].strip("/")


def _entry_container(a):
    """Walk up from a ship link to the smallest element holding one whole call."""
    node = a
    for _ in range(8):
        node = node.parent
        if node is None:
            return None
        txt = node.get_text(" ", strip=True)
        ship_hrefs = {_ship_slug(x.get("href", "")) for x in node.select('a[href*="/ships/"]')}
        if len(ship_hrefs) > 1:
            return None                    # went too far: covers several calls
        if PAX_RE.search(txt) and DATE_RE.search(txt) and TIME_RE.search(txt) or (
                PAX_RE.search(txt) and DATE_RE.search(txt) and UNPUBLISHED_RE.search(txt)):
            return node
    return None


def _to_24h(h: str, m: str, ap: str | None) -> str:
    hh = int(h)
    if ap:
        ap = ap.lower()
        if ap == "p" and hh != 12:
            hh += 12
        if ap == "a" and hh == 12:
            hh = 0
    return f"{hh:02d}:{int(m):02d}"


def _parse_container(node, ship_name: str):
    txt = node.get_text(" ", strip=True)
    dm = DATE_RE.search(txt)
    if not dm:
        return None
    day, mon, year = int(dm.group(1)), MONTHS[dm.group(2)[:3].lower()], dm.group(3)

    pm = PAX_RE.search(txt)
    pax = int(re.sub(r"[.,]", "", pm.group(1))) if pm else None

    # times in reading order; "not yet published" occupies a slot as None
    after_date = txt[dm.end():] if TIME_RE.search(txt[dm.end():]) or UNPUBLISHED_RE.search(txt[dm.end():]) else txt
    slots = [(m.start(), _to_24h(m.group(1), m.group(2), m.group(3))) for m in TIME_RE.finditer(after_date)]
    slots += [(m.start(), None) for m in UNPUBLISHED_RE.finditer(after_date)]
    slots.sort()
    arrive = slots[0][1] if len(slots) > 0 else None
    depart = slots[1][1] if len(slots) > 1 else None

    # cruise line: first leftover text fragment after the ship name
    line = None
    strings = [s.strip() for s in node.stripped_strings]
    try:
        start = strings.index(ship_name) + 1
    except ValueError:
        start = 0
    for s in strings[start:]:
        if (s == ship_name or NOISE.match(s) or PAX_RE.search(s) or DATE_RE.fullmatch(s)
                or TIME_RE.fullmatch(s) or DATE_RE.search(s) or TIME_RE.search(s)
                or len(s) < 3):
            continue
        line = s
        break
    return day, mon, (int(year) if year else None), arrive, depart, pax, line


def parse_page(html: str, today: date) -> list[Call]:
    soup = BeautifulSoup(html, "html.parser")
    calls, seen_nodes = [], set()
    ref = today
    for a in soup.select('a[href*="/ships/"]'):
        name = a.get_text(" ", strip=True)
        if not name:
            continue                        # image-only link; the text link follows
        node = _entry_container(a)
        if node is None or id(node) in seen_nodes:
            continue
        seen_nodes.add(id(node))
        parsed = _parse_container(node, name)
        if not parsed:
            continue
        d, m, y, arrive, depart, pax, line = parsed
        if y is None:                       # infer year: listings run forward in time
            y = ref.year
            if date(y, m, d) < ref - timedelta(days=7):
                y += 1
        dt = date(y, m, d)
        ref = max(ref, dt)
        calls.append(Call(ship=name, line=line, date=dt.isoformat(),
                          arrive=arrive, depart=depart, pax=pax))
    return calls


HEADLINE_RE = re.compile(r"next 12 months:\s*([\d,]+)\s*calls and\s*([\d,]+)\s*passengers", re.I)


def parse_headline(html: str) -> dict | None:
    """Site-wide summary, e.g. 'next 12 months: 64 calls and 104,000 passengers'."""
    m = HEADLINE_RE.search(html)
    if not m:
        return None
    return {"calls": int(m.group(1).replace(",", "")), "pax": int(m.group(2).replace(",", ""))}


# ---------------------------------------------------------------- merging

def apply_overrides(calls: list[Call]) -> list[Call]:
    if not OVERRIDES_JSON.exists():
        return calls
    ov = json.loads(OVERRIDES_JSON.read_text())
    by_key = {c.key: c for c in calls}
    for r in ov.get("remove", []):
        by_key.pop((norm_ship(r["ship"]), r["date"]), None)
    for e in ov.get("edit", []):
        c = by_key.get((norm_ship(e["ship"]), e["date"]))
        if c:
            for k, v in e.items():
                if k not in ("ship", "date"):
                    setattr(c, k, v)
    for a in ov.get("add", []):
        c = Call(ship=a["ship"], line=a.get("line"), date=a["date"], arrive=a.get("arrive"),
                 depart=a.get("depart"), pax=a.get("pax"), source="manual")
        by_key[c.key] = c
    return sorted(by_key.values(), key=lambda c: (c.date, c.arrive or "99:99", c.ship))


def merge_history(calls: list[Call], today: date) -> list[dict]:
    """Keep every call ever seen so past seasons can be summarised. Future calls are
    replaced by the latest scrape (handles cancellations); past ones are frozen."""
    hist = json.loads(HISTORY_JSON.read_text()) if HISTORY_JSON.exists() else []
    past = [h for h in hist if h["date"] < today.isoformat()]
    fresh = [asdict(c) for c in calls if c.date >= today.isoformat()]
    keys = {(norm_ship(h["ship"]), h["date"]) for h in past}
    # a scrape can still list today's/yesterday's calls; keep them in past once passed
    for c in calls:
        if c.date < today.isoformat() and c.key not in keys:
            past.append(asdict(c))
    return sorted(past + fresh, key=lambda h: (h["date"], h.get("arrive") or "99:99"))


# ---------------------------------------------------------------- output

def _by_month(season: list[dict], complete_until: str | None = None) -> list[dict]:
    """complete_until: last date the source lists in full (None = everything is listed).
    Months from that date on are flagged partial so the display can show "19+" / "?"."""
    if not season:
        return []
    first, last = int(season[0]["date"][5:7]), int(season[-1]["date"][5:7])
    first, last = min(first, 5), max(last, 11)       # always show May..Nov at least
    out = []
    for m in range(first, last + 1):
        cs = [c for c in season if int(c["date"][5:7]) == m]
        row = {"m": m, "calls": len(cs), "pax": sum(c["pax"] or 0 for c in cs)}
        if complete_until and f"{season[0]['date'][:4]}-{m:02d}" >= complete_until[:7]:
            row["partial"] = True
        out.append(row)
    return out


def _voyage_start(calls: list[dict], today: date, fallback: str | None) -> str | None:
    """Last call before today (end of the previous season), else the manual setting."""
    past = [c["date"] for c in calls if c["date"] < today.isoformat()]
    return past[-1] if past else fallback


def build_dashboard(calls: list[dict], now: datetime, next12: dict | None = None,
                    voyage_start: str | None = None) -> dict:
    today = now.date()
    t = today.isoformat()
    upcoming = [c for c in calls if c["date"] >= t]
    future = [c for c in calls if c["date"] > t]

    def day_summary(d: date) -> dict:
        cs = [c for c in calls if c["date"] == d.isoformat()]
        return {"date": d.isoformat(), "dow": d.strftime("%a"), "ships": len(cs),
                "pax": sum(c["pax"] or 0 for c in cs)}

    nxt = future[0] if future else None
    # "season" = this year's calls if any remain, otherwise next year's
    season_year = int(upcoming[0]["date"][:4]) if upcoming else today.year
    season = [c for c in calls if c["date"].startswith(str(season_year))]
    by_day: dict[str, list[dict]] = {}
    for c in season:
        by_day.setdefault(c["date"], []).append(c)
    busiest = max(by_day.items(), key=lambda kv: sum(c["pax"] or 0 for c in kv[1]), default=None)

    last_year = [c for c in calls if c["date"].startswith(str(season_year - 1))]
    # The source lists only the next ~50 calls. If its 12-month total is higher,
    # anything from the last listed date onward may be incomplete.
    complete_until = (upcoming[-1]["date"] if upcoming and next12
                      and next12.get("calls", 0) > len(upcoming) else None)

    return {
        "updated": now.isoformat(timespec="minutes"),
        "port": PORT_NAME,
        "tz": "AST4ADT,M3.2.0,M11.1.0",
        "in_season": bool(by_day.get(t)) or (bool(upcoming) and upcoming[0]["date"] <= (today + timedelta(days=14)).isoformat()),
        "today": {"ships": [c for c in calls if c["date"] == t],
                  "pax": sum(c["pax"] or 0 for c in calls if c["date"] == t)},
        "next": nxt,
        "days_until_next": (date.fromisoformat(nxt["date"]) - today).days if nxt else None,
        "next7": [day_summary(today + timedelta(days=i)) for i in range(7)],
        "upcoming": upcoming[:20],
        "season": {
            "year": season_year,
            "calls": len(season),
            "ship_days": len(by_day),
            "pax_total": sum(c["pax"] or 0 for c in season),
            "first": season[0]["date"] if season else None,
            "last": season[-1]["date"] if season else None,
            "busiest_day": ({"date": busiest[0], "ships": len(busiest[1]),
                             "pax": sum(c["pax"] or 0 for c in busiest[1])} if busiest else None),
            "multi_ship_days": sum(1 for v in by_day.values() if len(v) > 1),
            # calls and passengers per month, May..Nov style, including empty months
            "by_month": _by_month(season, complete_until),
        },
        # Site's own 12-month total. The detailed list only covers the next 50 calls,
        # so use this for headline numbers when "listed_calls" is lower.
        "next_12_months": next12,
        # start of the off-season "voyage" graphic: the last call before the next one
        "voyage_start": _voyage_start(calls, today, voyage_start),
        "listed_calls": len(upcoming),
        "last_season": ({"year": season_year - 1, "calls": len(last_year),
                         "pax_total": sum(c["pax"] or 0 for c in last_year)} if last_year else None),
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--dump", type=Path)
    ap.add_argument("--html", type=Path, nargs="*")
    ap.add_argument("--now", help="override current time (ISO), for testing")
    args = ap.parse_args()

    now = datetime.fromisoformat(args.now).replace(tzinfo=PORT_TZ) if args.now else datetime.now(PORT_TZ)
    pages = [p.read_text(encoding="utf-8") for p in args.html] if args.html else fetch_pages(args.dump)

    calls: list[Call] = []
    seen = set()
    for html in pages:
        for c in parse_page(html, now.date()):
            if c.key not in seen:
                seen.add(c.key)
                calls.append(c)

    if not calls:
        print("ERROR: no cruise calls parsed. Site may be down or its layout changed. "
              "Run with --dump raw/ and inspect. Leaving existing schedule.json untouched.")
        return 1
    missing_line = sum(1 for c in calls if not c.line)
    missing_pax = sum(1 for c in calls if c.pax is None)
    if missing_line > len(calls) // 2 or missing_pax > len(calls) // 2:
        print(f"ERROR: parse looks wrong ({missing_line} calls without line, "
              f"{missing_pax} without passengers). Not writing output.")
        return 1

    calls = apply_overrides(calls)
    history = merge_history(calls, now.date())
    next12 = next((h for h in map(parse_headline, pages) if h), None)
    ov = json.loads(OVERRIDES_JSON.read_text()) if OVERRIDES_JSON.exists() else {}
    dash = build_dashboard(history, now, next12, ov.get("previous_season_end"))

    print(f"parsed {len(calls)} calls from {len(pages)} page(s): "
          f"{calls[0].date} -> {calls[-1].date}")
    nxt = dash["next"]
    if nxt:
        print(f"next: {nxt['ship']} ({nxt['line']}) {nxt['date']} {nxt['arrive']}-{nxt['depart']} "
              f"~{nxt['pax']} pax, in {dash['days_until_next']} days")
    if next12:
        print(f"site headline: next 12 months {next12['calls']} calls, {next12['pax']:,} passengers")
    if args.dry_run:
        print(json.dumps(dash, indent=2)[:3000])
        return 0

    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    HISTORY_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(json.dumps(dash, separators=(",", ":")), encoding="utf-8")
    HISTORY_JSON.write_text(json.dumps(history, indent=1), encoding="utf-8")
    print(f"wrote {OUT_JSON.relative_to(ROOT)} ({OUT_JSON.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
