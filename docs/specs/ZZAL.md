# ZZAL (cte::TermZZAL)

Source: slot 5 0xcc930, slot 7 0xca150, ctor 0xce580, vptr 0x1b29a8. Own slots: 5 (snapshot), 7 (outputs), 8 (clock gate).
Engine: families/zzal.hpp.

## Config
One term zzal. Keys: hl, ptdata, ptdata2, dump.
- ptdata = hstats ZZAL samplerS (previous day, 48 five-minute bins, V = an, bn, da, db).
- ptdata2 = hstats ZZDS samplerS (previous day, daily I = 15:00:00, V = ms, msr, mb, vr, o, h, l, c).

## Slot 5 (snapshot; session windows, clk > 0)
Reference price [0x100]: from the snapshot's best levels (mid when both sides >= 1e-10, else the valid side; else the last
price rec+0x60), kept when the new value is invalid.
Book = [this+0x1b0]: side vector at book+0x10 = ASKS, book+0x28 = BIDS (levels 0x30 bytes, [lvl+0] = price,
[lvl+8] = qty). All levels are walked (full depth).
- book+0x10 (asks): Q1 = sum qty, [0x128] = sum price*qty, skipping levels whose price == 1e-6 (K 176490).
- book+0x28 (bids): Q2 = sum qty, [0x130] = sum price*qty, skipping levels whose price == 1e6 (K 176488).
  (The two prices are where market orders rest, PM_QUIRKS 14.)
- clk = trading clock (132aa0); Ema150.push(clk, Q1), Ema180.push(clk, Q2) (shared Ema, half-life = hl).
- E1 = Ema150 mean ([0x168] / [0x160]), E2 = Ema180 mean ([0x198] / [0x190]); a zero weight keeps the previous value.
- [0x108] = log(Q2 / Q1), [0x110] = (Q2 - Q1) / (Q2 + Q1)
- [0x118] = log(E2 / E1), [0x120] = (E2 - E1) / (E1 + E2) (read only by the dump branch)
- [0x138] = Q1, [0x140] = Q2.

## Slot 7 (outputs a..h)
Zero while clk <= 0.
dump = true ([0x1b8]): out = [0x128], [0x130], [0x118], [0x120] (raw). Not built in the engine.
Otherwise seek ZZAL to the row's local second (last row with label <= t) and read 4 fields: F0 = DWORD [0x1d8],
F1 = [0x1dc], F2 = [0x1e0], F3 = [0x1e4]; ctor binds F0 = an, F1 = bn, F2 = da, F3 = db (strings 1742c4 / 17aa78 /
17aa7b / 17aa7e).
Non-finite results (|x| > DBL_MAX or NaN) become 0, except f (below).
- a = log(vwap1 / pref), vwap1 = [0x128] / Q1 (0 when Q1 = 0), pref = [0x100]
- b = log(((vwap1 + vwap2) / 2) / pref), vwap2 = [0x130] / Q2 (0 when Q2 = 0)
- c = [0x130] - [0x128]
- d = ([0x128] - an) / an (0 when an = 0)
- e = ([0x130] - bn) / bn - ([0x128] - an) / an
- f = [0x108] - da = log(Q2 / Q1) - da
- g = [0x110] - db = imbalance(Q) - db
- h = (Q2 - Q1) / mb (0 when mb = 0); [0x1d0] = ZZDS daily field "mb" (string 17aa81), from ptdata2
Constants: 0.5 (176480), 1e-6, 1e6, 1e-10 (1790b8). log = libm log (plt 1b240).

## PM quirks kept
- b uses the plain average (vwap1 + vwap2) / 2 also when one side is empty (PM_QUIRKS 1; switch zzal_one_side).
- f is inf when one side is empty: log(Q2 / 0) is not guarded (PM_QUIRKS 28).

## Open
1. Slot 8 (clock gate): assumed identical to ZZWA's.
