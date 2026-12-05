# Cruise line logos

Drop one image per cruise line here, named after the line as it appears on the display
(case, spaces and punctuation don't matter; the name only has to match the start):

| File | Matches |
|---|---|
| `holland-america.png` | Holland America Line |
| `norwegian.png` | Norwegian Cruise Line |
| `celebrity.png` | Celebrity Cruises |
| `p-o-cruises.png` | P&O Cruises |

Then run:

```bash
pip install pillow
python firmware/tools/linelogos2epd.py cruise-logos/
```

Square marks (funnel, flag, crest, app icon / favicon) work best at 36 x 36 px.
Lines without a file show an automatic badge (HAL, NCL, CEL, ...).
