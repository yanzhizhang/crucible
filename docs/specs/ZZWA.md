# ZZWA (cte::TermZZWA): engine spec decoded from the runtime (draft)

Sources: relay transcripts of 2026-11-29 (slots 3 / 5 / 7 unfiltered, ctor strings, .rodata constants). Status: slot 7 decoded;
open: the rolling object 0x142780, the ctor bindings of the ptdata field indices (+0x2c8..0x2d8), [this+0x140], misc::ob depth.

## Config and inputs
One term, zzwa: keys ptdata0 / ptdata / ptdata2 (str), dump. Prior-day files: CEDxr4d daily SOD (freeshare, ...),
hstats ZZMS samplerS (per minute q / n / bs / bm / bl), hstats ZZWA samplerS (per 5 min aq / bq / bn / an). Two tables
T1 = [this+0x2b0], T2 = [this+0x2c0], read at the current time (0x136170) and a field index (0x1362c0).

## State
- slot 3 (trade): [0x120] += price x qty, [0x128] += qty, for nonzero non-NaN amounts.
- slot 5 (snapshot): [0x148] = mid (both sides >= 1e-10, ask >= bid) else the one valid side else last (rec+0x60, if nonzero)
  else rec+0x58; ([0x130], [0x138]) = (rec+0x30, rec+0x28), two cumulative snapshot fields (amount, qty).
- slot 7: walks the full order book [this+0xf8] (cfg useOb): ASK levels (map +0xf8, side 0) -> [0x100] = Σ p q, [0x108] = Σ q;
  BID levels (map +0x100, side 1) -> [0x110] = Σ p q, [0x118] = Σ q (guards price > 1e-6 / < 1e6 only, i.e. every level).
- If [0x120] > [0x130], the trade sums ([0x120], [0x128]) replace ([0x130], [0x138]) below.

## Outputs (useOb path), a..k = out[0..10]; every division by 0 gives 0
A = [0x130] cum amount, Q = [0x138] cum qty (or [0x120] / [0x128] when the trade sums are larger), FS = [0x140] = freeshare
(CEDxr4d daily SOD), P = [0x148]; aq / bq / bn / an = ZZWA samplerS fields at the current time (table [0x2b0]), n = ZZMS
samplerS field (table [0x2c0]); askQ = [0x108], bidQ = [0x118] total resting qty, bidN = [0x110] = Σ p q on bids
(misc::ob::Orderbook, full depth, rebuilt order by order; record side 0xff = sell -> side 0 = map +0xf8 = asks). R_W(x) = the value of x about W s ago (0x142780 buffer: push (x, t), drop time + W <= t,
return the oldest kept value; t = trading clock); W hardcoded in the ctor.
- a = askQ / Q / aq;   b = bidQ / Q / bq;   c = bidQ / (FS - Q) / bn
- d = clip01((askQ / (FS - Q) / an - 0.75) / 1.75)   (0 below 0.75, 1 above 2.5)
- e = clip01((bidQ / (FS - Q) / bn - 0.7) / 1.8)     (0 below 0.7, 1 above 2.5)
- f = x - R_10(x), x = askQ / (FS - Q);   g = y - R_10(y), y = bidQ / (FS - Q);   h = z - R_10(z), z = Q / askQ
- i = clip(w / R_300(w) - 1, -25, 25), w = bidN / (FS P); 0 if R_300(w) == 0
- j = v - R_60(v), v = (bidN + A) / (FS P);   k = u - R_60(u), u = A / n
Table lookup (0x136170, mode 0 for both tables): forward-only cursor on the LAST row with time label <= t (before the first
row: row 0). Slot 8 = the clock gate (outputs zeroed before the open unless useOb). Labels: ZZWA samplerS = 5-min bin starts 09:30 .. 14:55 (so the bin in progress); ZZMS = 1-min labels 09:30 .. 15:00
(the minute ended at or before t). Open: the loader's label -> time conversion (local seconds of day vs epoch).
