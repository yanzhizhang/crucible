# PM quirks -- behaviour reproduced as is, candidates for a later improved version

The engine reproduces PM's factors exactly, including the places where PM's code does something that looks unintended
or fragile. Each such place is listed here so that a later version of the factors (ours, not the reproduction) can change
it deliberately. Nothing here is changed in the reproduction: the default build must keep matching PM.

Rule for adding an entry: the behaviour is confirmed (asm read or a grade that lands), and a different treatment would
plausibly make the factor better or safer. Each entry names the family, what PM does, when it matters, and the candidate
improvement. The code carries a one-line "PM quirk" comment pointing at the entry number.

| # | Family | What PM does | When it matters | Candidate improvement |
|---|--------|--------------|-----------------|-----------------------|
| 1 | ZZAL (b) | Averages the two sides' size-weighted mean prices as (v1 + v2) / 2 even when one side of the book is empty (its mean is 0). | Limit-up / limit-down and any one-sided book: the output drops by ln 2 (about -.69) for as long as the side is empty. | Use the non-empty side alone, or hold the last two-sided value. |
| 2 | ZZBT (e..h) | When no level on the asked side has positive weight, the "max-weight level" falls back to the lowest price in the whole map. | Thin books and the first minutes: the log distance jumps to an unrelated far price. | Return 0 (no level), or the nearest level on the asked side. |
| 3 | ZZFQ | A price bucket's averages are pushed only in bins where an order, cancel or trade touched it; an untouched bucket keeps its last average for the rest of the day and stays in every sum. | Prices the market has left behind keep contributing their old traded-qty average. | Decay untouched buckets to the current time before summing, or drop buckets not touched for some multiple of the half-life. |
| 4 | Ema (all) | The decay constant is the literal 0.6931472 (ln 2 rounded to 7 digits), not the double ln 2. | Every half-life is longer than nominal by a factor of about 1 + 2.7e-8: irrelevant for trading, only for bit-exactness. | Use the exact constant. |
| 5 | Day state (all) | The binary has no start-of-day reset: day totals and day highs / lows are only cleared because the daily state file is rewritten with those keys zeroed before the next start. | A restart from a state file that was not post-processed carries yesterday's day totals into today. | Reset the day keys in the engine at the first event of a new trading day. |
| 6 | ZZWA (f..k) | The lag rings return 0 until they are full (slot rings) or have spanned their window once (time windows), so the "change over the lag" outputs equal the raw level during warm-up. | The first lag-length of every day: a level, not a difference, is fed to the model. | Output 0 (or NaN) until the lag is available. |
| 7 | ZZJX | The reference of every bin's frozen log return is the pre close, stored once; the current, unfinished bin is not part of the price grid. | The outputs are returns on yesterday's close averaged per price cell, so they mostly restate the day's return; three terms with different bin widths correlate at .999. | Measure each bin against the current price at output time (a true "return to then"), which makes the terms differ. |

Related, not quirks of the factor code: the order book rules in docs/specs/BOOK.md (no price cage, market orders at fixed
far prices) are PM's model of the exchange and are reproduced there.
