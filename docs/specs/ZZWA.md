# ZZWA (cte::TermZZWA)

Engine: research/engine/cpp/families/zzwa.hpp. One term zzwa, outputs a..k: full-depth book sizes against the free
float and yesterday's ZZWA / ZZMS profiles.

## Source
Slots 3 / 5 / 7 / 8, ctor near 0x125a13, R_W helper 0x142780, table lookup 0x136170 / 0x1362c0 / 0x136230,
book side code 0x88fd3..0x89350.

## Config and inputs
cfg keys: ptdata0 / ptdata / ptdata2 (str), dump, useOb. Prior-day files: CEDxr4d daily SOD (freeshare, ...),
hstats ZZMS samplerS (per minute q / n / bs / bm / bl), hstats ZZWA samplerS (per 5 min aq / bq / bn / an). Two tables
T1 = [this+0x2b0], T2 = [this+0x2c0], read at the current time (0x136170) and a field index (0x1362c0).
Ctor field bindings: five 0x136230(table, name) calls (exact label lookup, see ZZPE; a miss is fatal, no fallback), each
result stored as a DWORD field index. Each table is opened by cd040 / cd170 just before its bindings.

| store | table | label | string |
| --- | --- | --- | --- |
| [0x2c8] | T1 [0x2b0] (ZZWA samplerS) | "aq" | 0x17de7e |
| [0x2cc] | T1 | "bq" | 0x17de81 |
| [0x2d0] | T1 | "bn" | 0x17aa78 |
| [0x2d4] | T1 | "an" | 0x1742c4 |
| [0x2d8] | T2 [0x2c0] (ZZMS samplerS) | "n" | 0x1742c5 (tail of "an") |

## Book sides (misc::ob)
0x88fd3: r12 = [impl+0xf8] (default); 0x88fda / 0x88fe4 saves the order record's side byte BYTE [rec+0x41];
0x88fe8 / 0x88ff5: if it == 1, r12 = [impl+0x100]; a new level's side byte (0x89350 mov [level+0x24], al) is that same
record byte. So BUY (side 1) orders -> map +0x100 (bid map; levels side byte 1, walked by _Rb_tree_decrement from the
highest price); SELL (0xff) orders -> map +0xf8 (ask map; walked by increment from the lowest).
Hence 0x86cc0 (map +0xf8) = ask level by index, 0x86dc0 (map +0x100) = bid level by index.

## State
- Slot 3 (trade, no time gate): [0x120] += price x qty, [0x128] += qty, for nonzero non-NaN amounts.
- Slot 5 (snapshot, no time gate): [0x148] = mid (both sides >= 1e-10, ask >= bid), else the one valid side, else last
  (rec+0x60, if nonzero), else rec+0x58. ([0x130], [0x138]) = (rec+0x30, rec+0x28), two cumulative snapshot fields
  (amount, qty).
- Slot 7: walks the full order book [this+0xf8] (cfg useOb): ask levels (map +0xf8) -> [0x100] = sum p q,
  [0x108] = sum q; bid levels (map +0x100) -> [0x110] = sum p q, [0x118] = sum q (guards price > 1e-6 / < 1e6 only,
  i.e. every level).
- If [0x120] > [0x130], the trade sums ([0x120], [0x128]) replace ([0x130], [0x138]) below.

## R_W (0x142780)
Object: W at +0x00, value vector +0x08..+0x18, time vector +0x20..+0x30. W hardcoded in the ctor.
The value list starts with FIVE zeros that the time list does not have. Call R_W(t, x):
1. k = number of leading entries with time_k + W <= t (scan from the front, stop at the first time_k + W > t); if k > 0
   erase the first k entries from BOTH vectors (memmove).
2. push_back time t and value x.
3. return values[0].
So the return is the value pushed (kept times + 4) pushes ago, and 0 until five real values are behind the front.
All seven 0x142780 calls are in slot 7 (0x1228a2 .. 0x122b40), unconditional, one push per output call; time =
0x132aa0(slot 7's second argument) = the trading clock of the record time; value in xmm0.
Rings: f / g / h W = 10, i W = 300, j / k W = 60. Nothing is pushed before the open.

## Outputs (useOb path), a..k = out[0..10]; every division by 0 gives 0
A = [0x130] cum amount, Q = [0x138] cum qty (or [0x120] / [0x128] when the trade sums are larger), FS = [0x140] =
freeshare (CEDxr4d daily SOD), P = [0x148]; aq / bq / bn / an = ZZWA samplerS columns at the current time (T1),
n = ZZMS samplerS column "n" (T2); askQ = [0x108], bidQ = [0x118] total resting qty, bidN = [0x110] = sum p q on bids.
- a = askQ / Q / aq; b = bidQ / Q / bq; c = bidQ / (FS - Q) / bn
- d = clip01((askQ / (FS - Q) / an - 0.75) / 1.75) (0 below 0.75, 1 above 2.5)
- e = clip01((bidQ / (FS - Q) / bn - 0.7) / 1.8) (0 below 0.7, 1 above 2.5)
- f = x - R_10(x), x = askQ / (FS - Q); g = y - R_10(y), y = bidQ / (FS - Q); h = z - R_10(z), z = Q / askQ
- i = clip(w / R_300(w) - 1, -25, 25), w = bidN / (FS P); 0 if R_300(w) == 0
- j = v - R_60(v), v = (bidN + A) / (FS P); k = u - R_60(u), u = A / n

## Table lookup and slot 8
0x136170, mode 0 for both tables: forward-only cursor on the last row with time label <= t (before the first row:
row 0). Labels: ZZWA samplerS = 5-min bin starts 09:30 .. 14:55 (so the bin in progress); ZZMS = 1-min labels
09:30 .. 15:00 (the minute ended at or before t). The engine seeks on the row's local second (rec+0x18).
Slot 8 = the clock gate (outputs zeroed before the open unless useOb).

## PM quirks kept
PM_QUIRKS 6 (the lag rings return 0 during warm-up, so f..k equal the raw level then).

## Open
1. The loader's label -> time conversion (local seconds of day vs epoch).
2. zzwa.g sits on a value grid in PM's output and not in the engine's. y = bid qty / (free shares - Q): one side
   likely holds the free float as an integer share count, the other as a float from the start-of-day file.
3. f..k are not exact; R_W's call cadence (which calls of slot 7 push) is not settled.
