# ZZLF (cte::TermZZLF)

Status: spec (open points below). One term zzlf (one output); ptdata = hstats ZZDS (daily).

Source: vtable 0x1b37f8 (slots 0 / 1 = 0x6b880 / 0x6b8b0, 2-6 = the shared empty stub 0x8c440, 7 = 0xf7bc0): no event
handlers, slot 7 alone reads the book. Ctor stores the vtable at 0xfbfcb. Constants 17c9f0..17ca30. Stateless apart from two
scratch sums.
Book = misc::ob full-depth price book ([this+0xf8] -> impl).

## Ctor (0xfbfcb..)
Zeroes [0x110..0x1c0] (vectors 0x128 / 0x138 / 0x148 / 0x158 / 0x178 / 0x188 / 0x198 / 0x1a8, byte 0x1c0) and sets DWORD [0x108] = 1,
then reads four cfg keys through the getter 0x161de0 (key = the bytes before the pointer it is passed):
- [0x108] int `lvlId` (default 1); [0x110] double `lt`; [0x118] int `low`; [0x11c] int `high`.
Then 0xc6eb0 / 0xc4a70 (ptdata load) and [0x100].
0xf5c00 (called per ZZDS record) switches on [0x118] and on [0x11c] over the codes 5, 10, 20, 50, 95, 98 and loads a
different double field of the record for each (+0x00, +0x10, +0x18, +0x30, ...): `low` / `high` select which quantile
field of the ZZDS record is used (nearby key strings bs.q70 / bs.q80). It then reduces the session time with fmod(t, 86400)
and the 17a980 / 17a988 / 17a990 clock constants and walks a linked list (next at +0x38) of records.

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
   f5c00(level, rec) walks the level's resting-order list (node: size +0x08, time +0x20, next +0x38) and sums the sizes
   of orders that pass the age test against `lt` ([0x110], seconds on the session clock) and lie between rec's `low`
   and `high` quantile fields ([0x118] / [0x11c] pick the field by code 5 / 10 / 20 / 50 / 95 / 98).
5. out = (SB - SA) / (SB + SA); 0 when non-finite or |x| > DBL_MAX; zeroed before the open.
Reading: bid-minus-ask imbalance of recently placed, typically sized resting volume within lvlId rungs (rung = k / 10 of
yesterday's ZZDS scale) of the mid; 'typical' = between two of the ZZDS per-bin order-size quantiles of that side.

## Open
1. f5c00 details: the field offset per quantile code, and the direction of the age test (orders younger or older than lt).
   The f8130 path for levels flagged +0x24.
2. How the ctor fills [0x140] / [0x158] (0xc6eb0 / 0xc4a70) from ZZDS, and the grid [0x128..0x130] that moves [0x120].
3. The ZZDS field behind [0x170].
