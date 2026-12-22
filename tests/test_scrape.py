"""Parser tests against sample HTML shaped like CruiseDig's listing.
Run: python -m pytest -q   (or: python tests/test_scrape.py)"""
import sys
from datetime import date, datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "scraper"))
import scrape  # noqa: E402


def entry(slug, ship, line, pax, day, arrive, depart):
    return f"""
    <div class="views-row"><div class="call">
      <a href="/ships/{slug}"><img src="/img/{slug}.jpg" alt=""></a>
      <div class="info">
        <h3><a href="https://cruisedig.com/ships/{slug}">{ship}</a></h3>
        <div class="line">{line}</div>
        <div class="pax">{pax} passengers</div>
      </div>
      <div class="when">
        <span class="date">{day}</span>
        <span class="arr">Arrival</span> <span>{arrive}</span>
        <span class="dep">Departure</span> <span>{depart}</span>
      </div>
    </div></div>"""


PAGE = f"""<html><body>
<h2>Ship schedule</h2><p>Showing the next 50 calls in local Atlantic Time</p>
<div class="view-content">
{entry("ms-volendam", "ms Volendam", "Holland America Line", "1,432", "Mon 24 May", "8:00 am", "11:00 pm")}
{entry("oceania-vista", "Oceania Vista", "Oceania Cruises", "1.200", "Wed 2 Jun", "8:00 am", "Not yet published")}
{entry("caribbean-princess", "Caribbean Princess", "Princess Cruises", "3,766", "Wed 2 Jun", "10:00 am", "6:00 pm")}
{entry("seabourn-quest", "Seabourn Quest", "Seabourn", "540", "Tue 2 Nov", "8:00 am", "5:00 pm")}
{entry("ms-volendam", "ms Volendam", "Holland America Line", "1,432", "Sat 6 May", "12:00 pm", "12:00 am")}
</div>
<a href="https://cruisedig.com/cruise-crowd-calendar/charlottetown-prince-edward-island?day=2026-12-06">Sun 6 Dec</a>
</body></html>"""

TODAY = date(2026, 12, 5)


def test_parse_fields():
    calls = scrape.parse_page(PAGE, TODAY)
    assert len(calls) == 5
    v = calls[0]
    assert (v.ship, v.line, v.pax, v.date, v.arrive, v.depart) == (
        "ms Volendam", "Holland America Line", 1432, "2027-05-24", "08:00", "23:00")


def test_unpublished_time_and_dot_thousands():
    c = scrape.parse_page(PAGE, TODAY)[1]
    assert c.pax == 1200 and c.arrive == "08:00" and c.depart is None


def test_year_rollover():
    calls = scrape.parse_page(PAGE, TODAY)
    assert calls[3].date == "2027-11-02"
    assert calls[4].date == "2028-05-06"
    assert calls[4].arrive == "12:00" and calls[4].depart == "00:00"


def test_dashboard_offseason():
    calls = scrape.parse_page(PAGE, TODAY)
    hist = [scrape.asdict(c) for c in calls]
    d = scrape.build_dashboard(hist, datetime(2026, 12, 5, 6, 0, tzinfo=scrape.PORT_TZ))
    assert d["in_season"] is False
    assert d["next"]["ship"] == "ms Volendam"
    assert d["days_until_next"] == 170
    assert d["season"]["year"] == 2027 and d["season"]["calls"] == 4
    assert d["season"]["busiest_day"]["date"] == "2027-06-02"
    assert d["season"]["multi_ship_days"] == 1
    assert len(d["next7"]) == 7 and d["today"]["ships"] == []
    assert d["voyage_start"] is None
    d2 = scrape.build_dashboard(hist, datetime(2026, 12, 5, 6, 0, tzinfo=scrape.PORT_TZ),
                                voyage_start="2026-11-01")
    assert d2["voyage_start"] == "2026-11-01"
    d3 = scrape.build_dashboard(hist, datetime(2027, 12, 5, 6, 0, tzinfo=scrape.PORT_TZ),
                                voyage_start="2026-11-01")
    assert d3["voyage_start"] == "2027-11-02"   # learned from history
    months = {m["m"]: m["calls"] for m in d["season"]["by_month"]}
    assert months[5] == 1 and months[6] == 2 and months[8] == 0 and months[11] == 1


def test_dashboard_in_season_day():
    calls = scrape.parse_page(PAGE, TODAY)
    hist = [scrape.asdict(c) for c in calls]
    d = scrape.build_dashboard(hist, datetime(2027, 6, 2, 7, 0, tzinfo=scrape.PORT_TZ))
    assert d["in_season"] is True
    assert len(d["today"]["ships"]) == 2 and d["today"]["pax"] == 4966
    assert d["next"]["ship"] == "Seabourn Quest"


def test_empty_page_returns_nothing():
    assert scrape.parse_page("<html><body>No schedule found</body></html>", TODAY) == []


REAL = Path(__file__).parent / "fixtures" / "cruisedig_arrivals_2026-12-05.html"


def test_real_page_snapshot():
    """Saved copy of the live page (5 Dec 2026). Fails if the parser regresses."""
    html = REAL.read_text(encoding="utf-8")
    calls = scrape.parse_page(html, TODAY)
    assert len(calls) == 50
    assert all(c.line and c.pax for c in calls)
    assert (calls[0].ship, calls[0].date, calls[0].arrive) == ("ms Volendam", "2027-05-24", "08:00")
    assert calls[-1].date == "2027-10-14"
    assert scrape.parse_headline(html) == {"calls": 64, "pax": 104000}
    hist = [scrape.asdict(c) for c in calls]
    d = scrape.build_dashboard(hist, datetime(2026, 12, 5, 14, tzinfo=scrape.PORT_TZ),
                               scrape.parse_headline(html))
    months = {m["m"]: m for m in d["season"]["by_month"]}
    assert months[9]["calls"] == 25 and "partial" not in months[9]
    assert months[10].get("partial") and months[11].get("partial")


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_"):
            fn()
            print("ok", name)
