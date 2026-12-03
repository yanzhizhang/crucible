# ZZAL (cte::TermZZAL): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (dossier; slot 5 0xcc930 unfiltered rows 1-400, slot 7 0xca150 unfiltered 1-169).
Status: **spec**. Arithmetic and ctor bindings decoded; the remaining open points are listed at the end.

## Config
One term zzal: hl (int), ptdata (str), ptdata2 (str), dump (bool).
- ptdata = hstats ZZAL samplerS (previous day, 48 five-minute bins, V = an, bn, da, db).
- ptdata2 = hstats ZZDS samplerS (previous day, daily I = 15:00:00, V = ms, msr, mb, vr, o, h, l, c).
- vptr 0x1b29a8, ctor 0xce580 (819 rows). Own slots: 5 (snapshot, 416 rows), 7 (outputs, 171), 8 (clock gate, 59).

## Slot 5 (snapshot)
Reference price [0x100]: from the snapshot's best levels (mid when both sides > 1e-10, else the valid side; else the last
price rec+0x60), kept when the new value is invalid.
Book = [this+0x1b0], the per-level book also used by ZZYJ's 868c0: side 1 vector at book+0x10, side 0 at book+0x28
(levels 0x30 bytes, [lvl+0] = price, [lvl+8] = qty). All levels are walked (full depth).
- side 1 (book+0x10, read as bids): Q1 = Σ qty, [0x128] = Σ price·qty, skipping levels whose price == 1e-6 (K 176490).
- side 0 (book+0x28, read as asks): Q2 = Σ qty, [0x130] = Σ price·qty, skipping levels whose price == 1e6 (K 176488).
- clk = trading clock (132aa0); Ema150.push(clk, Q1), Ema180.push(clk, Q2) (shared Ema, half-life = cfg hl).
- E1 = Ema150 mean ([0x168] / [0x160]), E2 = Ema180 mean ([0x198] / [0x190]); a zero weight keeps the previous value.
- [0x108] = log(Q2 / Q1), [0x110] = (Q2 - Q1) / (Q2 + Q1)
- [0x118] = log(E2 / E1), [0x120] = (E2 - E1) / (E1 + E2)
- [0x138] = Q1, [0x140] = Q2.

## Slot 7 (outputs; 8 when dump is false)
dump = true ([0x1b8]): out = [0x128], [0x130], [0x118], [0x120] (raw).
Otherwise seek ZZAL to t (last row with label <= t) and read 4 fields: F0 = DWORD[0x1d8], F1 = [0x1dc], F2 = [0x1e0],
F3 = [0x1e4]; ctor binds F0 = an, F1 = bn, F2 = da, F3 = db (strings 1742c4 / 17aa78 / 17aa7b / 17aa7e). Non-finite results (|x| > DBL_MAX or NaN) become 0.
- a = log(vwap1 / pref), vwap1 = [0x128] / Q1 (0 when Q1 = 0), pref = [0x100]
- b = log(((vwap1 + vwap2) / 2) / pref), vwap2 = [0x130] / Q2; one side missing: the other side alone
- c = [0x130] - [0x128]
- d = ([0x128] - an) / an (0 when an = 0)
- e = ([0x130] - bn) / bn - ([0x128] - an) / an
- f = [0x108] - da = log(Q2 / Q1) - da
- g = [0x110] - db = imbalance(Q) - db
- h = (Q2 - Q1) / mb (0 when mb = 0); [0x1d0] = ZZDS daily field "mb" (string 17aa81), from ptdata2
Constants: 0.5 (176480), 1e-6, 1e6, 1e-10 (1790b8). log = libm log (plt 1b240).

## Open
1. Which book side is bid: side 1 = book+0x10 follows the 868c0 convention (ZZYJ), not verified for this book object.
2. The equality guards (price == 1e-6 / 1e6) as sentinel skips: confirm against the book's empty-level fill value.
3. Slot 8 (clock gate, 59 rows): assumed identical to ZZWA's.

2026-12-03 (grades K / L, facts): side 1 (book+0x10) = ASKS. With c4f0174's bids walk-first (grade K) zzal.a..h were 0 exact; with
asks (grade L, 00a7eda) .634-.759. The earlier "PM = -engine on 4 samples" reading (grade I2) does not hold on the full grade.
