# ZZSO (cte::TermZZSO)

Engine: research/engine/cpp/families/zzso.hpp (ac_grid = the quantile grid, shared with ZZOE); sod.py key zzso.vr.
One term zzso, one output: Ema of +-1 for large new orders priced near the mid.

## Source
Slot 2 0x112270, slot 7 0x11050 (as recorded), ctor 0x116b4f..0x117005, mid helper 0x1337e0, table loader 0x7f400
(helpers 0x7afc0 / 0x7ecd0 / 0x160f10; grid 0x7f780..0x7facd; rows 0x7fd36..0x800fc).
cfg keys: zzso.lsq -> DWORD [0x108] (quantile column), zzso.lvlId -> DWORD [0x10c] (band N), zzso.hl (Ema@0x118).

## Ctor / start-of-day inputs
- [0x198] = sqrt(v / 240.0), v = the stock's ZZDS field 'vr' (2-char key ending at 17aff2; value via 0x1362c0; ctor
  0x116f8a..0x117005: divsd 240.0, sqrtsd). v is read from the 30-minute ZZDS sampler of the latest data day before D
  (hstats/HS300/ZZDS/{P}/sampler.nc), first time row.
- Tables: the ctor builds a key string with fmt "{}" (0x161de0 / 0xc6eb0 / 0x15b400), then calls 0x7f400 on a
  function-local static cache (std::unordered_map, guard 0x49a1e0, object 0x49a180, atexit destructor). 0x7f400 is
  get-or-load and returns three vectors moved into [0x150] (grid), [0x168] (SELL entries), [0x180] (BUY entries). Tables
  are loaded once per key per process and shared by every instance with the same key.

## Tables (ZZAC samplerR)
- Source: <mirror>/hstats/HS300/ZZAC/<D-1>/samplerR.parquet: 300 sids x 48 time bins (rec_epoch), columns sid,
  as.q5 as.q10 as.q20 as.q50 as.q70 as.q80 as.q90 as.q95 as.q98, the same bs.*, rec_epoch. No hstats .nc has any as.* /
  bs.* column.
- Entry (loader 0x7fbb0.. string refs): 7 doubles = 56 bytes: +0x00 q5, +0x08 q10, +0x10 q20, +0x18 q50, +0x20 q90,
  +0x28 q95, +0x30 q98 (q70 / q80 are not loaded). SELL [0x168] = as.*, BUY [0x180] = bs.* (as = ask / sell orders,
  bs = bid / buy orders).
- Grid (0x7f780..0x7f935): a date string + " 09:35:00" (bin width DWORD == 0x12c = 300 s) or " 09:31:00"
  (== 0x3c = 60 s) and " 15:00:00", each + ".000000", parsed with 0x16ddd0 (timegm - 8 h -> epoch). Loop
  0x7f960..0x7fab2: t from the start epoch in steps of the bin width. For each t: tod = t + 28800 split into h / m / s,
  snprintf "%02ld:%02ld:%02ld" (K 174a5e), map[label] = step index (0x7f180). No lunch skip: every step gets a label.
- Row placement (0x7fd36..0x800fc): for each samplerR row, rec_epoch -> +28800 -> "HH:MM:SS" label; look it up in the
  label -> index map; not found -> row skipped. Found: per-sid entry vector (created on first sight: n_grid entries of
  56 bytes, zeroed), slot = vec + 56 * index, the 7 columns written at +0x00 .. +0x30. Rows are matched by time of
  day; the date of rec_epoch is ignored. Grid entries with no row stay 0 and fail the "q > 0" test.
- Rows are labelled by the END of their bin. The bin width is the ZZAC row spacing.

## Mid helper 0x1337e0
ask = best level of map [impl+0xf8], bid = best level of map [impl+0x100]. Levels whose price == K 176490 (1e-6,
exact) are skipped. Both sides present: ask < bid (jb) -> NaN (K 17aa20); bid <= 0.0 (K 17aa38) -> NaN; else
mid = 0.5 * (ask + bid) (K 176480). Only the ask side: the ask price (when > 0); only the bid side: the bid price
(when > 0); neither: NaN (0x1339f0 loads NaN).

## Slot 2 (per new order; deletes excluded)
1. Session windows on the local time of day t = rec+0x18 (literals 34200 - 1e-5, 41550, 46800 - 1e-5, 54150); require
   [0x198]'s v > 0 and not NaN.
2. m = 0x1337e0(book [0xf8]+0x48), the book with this order applied. delta = N * [0x198] / 10.0 (K 17bd40 = 10.0;
   K 17aa40 = 1.0). up = m * (1 + delta) -> [0x1a0], lo = m * (1 - delta) -> [0x1a8]. A NaN mid makes both band tests
   false.
3. Grid cursor DWORD [0x148] (ctor 0) advances while rec+0x18 (0x112292 -> [rsp], compared at 0x1123b5 / 0x1123d7) >
   grid[cursor+1] (strict, never back).
4. Either table empty -> return. Side BYTE rec+0x41: 1 -> BUY table [0x180], 0xff -> SELL table [0x168], other ->
   return. The size bound q is the row of the label grid[cursor+1], i.e. of the current bin (PM_QUIRKS 17): before
   09:40 the 09:40 row, after 13:00 the 13:05 row; past the last label the last row stays; from 11:30:00 on the next
   label is a lunch step with no row, so q = 0. Column by lsq: 50 -> +0x18 (q50), 90 -> +0x20 (q90), 95 -> +0x28
   (q95), other -> +0x30 (q98).
5. Require q > 0 and the order qty rec+0x38 > q (strict), else return (nothing pushed).
6. BUY: if N >= 0 require price rec+0x30 >= lo; push +1.0. SELL: if N >= 0 require price <= up; push -1.0
   (K 17a9c8). N < 0 skips the band test. Push = Ema@0x118.push(clk, x) (0x1329d0), clk = 0x132aa0(rec+0x20), rec+0x20
   = the exchange stamp.
   0x132aa0(t): fmod(t, 86400) on an epoch t, lunch-free offsets in UTC tod (5400 = 09:30 China, 12600, 18000)
   -> 0..14400.
Non-qualifying orders push nothing.

## Slot 7 (one output)
Zero before the open. out = the Ema@0x118 sum [0x130] decayed to now (0 at >= 20 half-lives), clipped to [-5, 5]
(as ZZOE / ZZWF).

## PM quirks kept
PM_QUIRKS 17 (size-bound row = the label after the cursor).

## Open
1. The table key (what "{}" formats) and the date string's source for the grid.
2. Slot 7 exact listing (the clip is taken from PM's output, not from the listing).
3. Grid end: the loop 0x7f960..0x7fab2 was read as running while t < the 15:00:00 epoch (exclusive); the engine's grid
   includes the 15:00:00 label as the last bin's row.
