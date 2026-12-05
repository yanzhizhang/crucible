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
1. Session gate 0x1336f0(t). Grid cursor DWORD [0x120] advanced along the time grid [0x128..0x130] to t (per-bin weight
   tables [0x140] / [0x158] at that index).
2. s = [0x170] (ZZDS daily scale; must be > 0 and finite, else out = 0). m = mid from 0x1337e0(book).
3. Price ladder around m (vectorised; constants 17ca00 = (10, 10), 17ca10, 17ca20 = (5, 6), 17ca30 = (7, 8),
   17c9f0 = (1, 2)): rungs r_k = m +- k * s * c_k / 10 for k in 1..8, stored in two ascending vectors
   [0x178..] (ask side, above m) and [0x190..] (bid side, below m).
4. Walk the ask map from the best price. For each level, find its rung index j (first r_j > price, upper bound) and add
   level qty * w[j] (weight table [0x140] at the current bin, via 0xf5c00) into SA = [0x1a8]. Same for the bid map into
   SB = [0x1b0] with table [0x158].
5. out = (SB - SA) / (SB + SA); 0 when non-finite or |x| > DBL_MAX; zeroed before the open.
Reading: distance-weighted depth imbalance. Weights are given per rung (price distance in units of yesterday's daily
scale) and per intraday bin.

## Open
1. Rung multipliers are read: 17c9f0..17ca30 hold 1, 2, ..., 8 and 17ca00 = (10, 10), so rung k sits k * s / 10 from the mid
   (k = 1..8).
2. 0xf5c00's full body (which field per code, the time test, what it returns into the tables [0x140] / [0x158]); the
   roles of `lvlId` and `lt`.
3. The ZZDS field behind [0x170].
