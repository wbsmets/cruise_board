# CruiseDeck

CruiseDeck is a small e-paper display that shows the cruise ships coming into
Charlottetown, PEI. This repo holds both halves: a daily job that scrapes the
schedule and publishes `schedule.json`, and the firmware in [`firmware/`](firmware/).

(The repo is still called `cruise_board`, so the schedule's GitHub Pages address
doesn't change.)

```
CruiseDig arrivals pages ──► scraper/scrape.py ──► docs/schedule.json ──► GitHub Pages ──► ESP32
                               ▲
                     data/overrides.json (manual fixes)
```

## 1. Try it on your computer first

```bash
pip install -r requirements.txt
python scraper/scrape.py --dry-run --dump raw/
```

You should see something like:

```
parsed 50 calls from 1 page(s): 2027-05-24 -> 2027-10-14
next: ms Volendam (Holland America Line) 2027-05-24 08:00-23:00 ~1432 pax, in 170 days
```

CruiseDig lists the next 50 calls in detail; later calls appear as the season moves
forward, and `history.json` keeps them all. The site's 12-month totals are captured
separately in `next_12_months`.

If it prints `ERROR: no cruise calls parsed`, or the ship, line or times look wrong,
send the files from `raw/` (the saved pages) and the parser can be adjusted to match.

Run the tests with `python tests/test_scrape.py`.

## 2. Put it on GitHub

1. Create a **public** repo (for example `cruise_board`) and push this folder to it.
   GitHub Pages is free on public repos. The schedule data is public anyway.
2. **Settings → Pages → Build and deployment:** Source = *Deploy from a branch*, Branch = `main`, folder = `/docs`.
3. **Actions tab → "Update cruise schedule" → Run workflow** to run it once now.
   After that it runs every day at about 5–6 AM Atlantic time.
4. Your ESP32 URL will be:
   `https://wbsmets.github.io/cruise_board/schedule.json`

If a run fails (site down, layout change), the old `schedule.json` stays in place and
GitHub emails you about the failed run. The dashboard keeps showing the last good data.

## 3. Manual corrections

Edit `data/overrides.json` on GitHub (pencil icon) to remove a cancelled call, change
a time, or add a call the site is missing. The change applies on the next run.

## What's in schedule.json

| Field | Meaning |
|---|---|
| `updated` | When the scraper last ran (Atlantic time) |
| `tz` | POSIX time zone string for the ESP32 (`configTzTime`) |
| `in_season` | Ships today or within the next 14 days |
| `today` | Ships in port today and their combined passenger capacity |
| `next`, `days_until_next` | The next call after today, for the countdown |
| `next7` | Ship count and passengers for each of the next 7 days |
| `upcoming` | Next 20 calls in detail |
| `season` | Totals for the current or coming season, busiest day, multi-ship days |
| `next_12_months` | The site's own 12-month total (calls, passengers). Use for headline numbers |
| `listed_calls` | How many upcoming calls are listed in detail (the site shows the next 50) |
| `last_season` | Previous season totals (fills in once a season has been tracked) |

Passenger numbers are listed ship capacity (double occupancy), not actual counts.
All dates and times are Charlottetown local time.

`data/history.json` keeps every call seen, so past seasons can be summarised later.
