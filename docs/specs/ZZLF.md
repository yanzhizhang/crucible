# ZZLF (cte::TermZZLF)

Status: spec (open points below). One term zzlf (one output); ptdata = hstats ZZDS (daily).

Source: vtable 0x1b37f8 (slots 0 / 1 = 0x6b880 / 0x6b8b0, 2-6 = the shared empty stub 0x8c440, 7 = 0xf7bc0): no event
handlers, slot 7 alone reads the book. Ctor stores the vtable at 0xfbfcb. Constants 17c9f0..17ca30. Stateless apart from two
scratch sums.
Book = misc::ob full-depth price book ([this+0xf8] -> impl).

## Ctor (0xfbfcb..)
Zeroes [0x110..0x1c0] (vectors 0x128 / 0x138 / 0x148 / 0x158 / 0x178 / 0x188 / 0x198 / 0x1a8, byte 0x1c0) and sets DWORD [0x108] = 1,
then reads four cfg keys through the getter 0x161de0 (key = the bytes before the pointer it is passed):
- [0x108] int `lvlId` (default 1); [0x110] double `lt`; [0x118] int `low`; [0x11c] int `high` (key strings at 17c3f0 / 17b43b /
  17b436, read by the getter in vtable slots +0x20 / +0x28 of the cfg object).
- string `name` (default "", getter slot +0x18, key at 18008b) = the term's own cfg `name` (zzlf), formatted with "{}"
  (179a8c) by 0xc6eb0, then 0x15b400(.., 1) and 0xc4a70(this, ..). 0xc4a70 is the shared Term helper: it copies a field
  list (32-byte entries) into [this+0x28..0x30] and sizes the pointer vector [this+0x40..0x50] to it, zeroed.
- The cfg entry's keys: high, low, lt, lvlId, name, ptdata, type. `ptdata` is not read by this ctor's getter calls.
The ctor writes nothing else into [0x120..0x170] beyond the zeroing above.
0xf5c00(level = rsi, rec = rdx, t = xmm0) is the per-level sum of step 4 (below).

## Slot 7 (one output)
1. Session gate 0x1336f0(t). Grid cursor DWORD [0x120] advanced along the time grid [0x128..0x130] to t (per-bin ZZDS
   quantile tables [0x140] / [0x158], 56-byte records, at that index).
2. s = [0x170] (ZZDS daily scale; must be > 0 and finite, else out = 0). m = mid from 0x1337e0(book).
3. Price ladder around m (vectorised; constants 17c9f0..17ca30 = 1, 2, ..., 8 and 17ca00 = (10, 10)): rungs
   r_k = m +- k * s / 10 for k in 1..8, stored in two ascending vectors
   [0x178..] (ask side, above m) and [0x190..] (bid side, below m).
4. Walk the ask map from the best price (Rb-tree order; a level whose byte +0x24 == 1 takes the path at f8130). For each
   level: j = first rung index with rung[j] > price + eps (176b00); stop when j >= lvlId ([0x108]) or the rungs end.
   Add f5c00(level, rec) to SA = [0x1a8] (f7f62 -> f7f7d), where rec = the 56-byte record (7 doubles) at the current
   time-bin index [0x120] of the ask table [0x140]. No rung weight: the rung only bounds the walk. Bid side the same from
   the best bid with table [0x158] into SB = [0x1b0] (f8058).
   f5c00(level, rec, t) (0xf5c00..0xf5dd6, field switch to 0xf5f8b):
   - Bounds. `low` ([0x118]) and `high` ([0x11c]) pick a field of rec by code: 5 -> +0x00, 10 -> +0x08, 20 -> +0x10,
     50 -> +0x18, 90 -> +0x20, 95 -> +0x28, 98 -> +0x30 (the 7 doubles = per-bin quantiles q5 q10 q20 q50 q90 q95 q98).
     Any other code -> bound 0.
   - Session clock: c(x) = fmod(x, 86400) on UTC seconds, then x - 5400 before 12600 (09:30 / 11:30 CST), 7200 from
     12600 to 18000 (lunch), x - 10800 after 18000 (13:00). Applied to t and to each order's time.
   - Walk the level's order list (first node [level+0x10], next +0x38; node size +0x08, time +0x20). An order counts when
     c(time) >= c(t) - lt (placed within the last lt seconds, lt = [0x110]) and low <= size <= high (both inclusive);
     a bound <= 0 is no bound (the compare is against a zero register).
   - Return the sum of the counted sizes (0 when none).
5. out = (SB - SA) / (SB + SA); 0 when non-finite or |x| > DBL_MAX; zeroed before the open.
Reading: bid-minus-ask imbalance of recently placed, typically sized resting volume within lvlId rungs (rung = k / 10 of
yesterday's ZZDS scale) of the mid; 'typical' = between two of the ZZDS per-bin order-size quantiles of that side.

## Open
1. The f8130 path for levels flagged +0x24. Where slot 7 takes t (passed to f5c00 in xmm0).
2. Who fills the per-bin tables [0x140] / [0x158] and the grid [0x128..0x130]: not the ctor and not slot 7 (no stores to
   them in either); the ptdata pointers in [this+0x40] (set by the shared loader) are the remaining candidate.
3. The ZZDS field behind [0x170].
