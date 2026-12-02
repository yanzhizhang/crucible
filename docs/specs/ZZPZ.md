# ZZPZ (cte::TermZZPZ): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 5 0x1052a0 compact rows 1-140 of 363; slot 7 0x10aed0 call / store /
constant overview of all 1382 rows). Status: **near-complete**; shares its algorithm with ZZYG. One term; the model uses
zzpz.a, zzpz.b, zzpz.c, zzpz.d.

## Slot 5 (snapshot; session windows)
A ring of 10 snapshots: slot index DWORD [0x188] advances mod 10 (imul 0x66666667 / sar 0x22 = ÷10). For each snapshot
the per-level arrays of the record (rec+0x48 → +0x08, +0x38, +0x20, +0x50: the four level arrays — prices and volumes of
both sides) are copied, 10 levels each, into the ring-slot rows of four member matrices [0xf8], [0x110], [0x128], [0x140]
(zero-filled when the record has fewer levels; a snapshot with no levels zeroes the row).
So the state is the last 10 snapshots × 10 levels × {bid px, bid vol, ask px, ask vol}.

## Slot 7 (outputs a..d; 1382 rows)
Ingredients visible in the overview:
- the lunch-free clock (34200 / 41400 / 46800 / 7200 / 54000, as ZZYG);
- exponential decay weights w = exp(-ln2 · dt / hl) with the 20-half-life cutoff (exp at plt 0x1b1b0, sign-flipped
  arguments via the 17aa30 mask; ln2 = 17afa0, 20 = 17af98);
- NaN masking (174a00 / 174a10 abs-vs-DBL_MAX tests) and 1e-5 tolerances (176b00);
- ~20 vector appends (0x7e920 realloc-insert): per-level or per-snapshot series built from the 10×10 ring;
- virtual pushes into two rolling objects (call rax) and stores of four outputs.
Reading: decay-weighted statistics of the last 10 snapshots' 10-level book (likely depth-change / OFI-type quantities per
level with time decay), condensed into four outputs.

## Slot 7 rows 1-554 (decoded): ZZYG's algorithm, evaluated at output time
Rows 1-300 repeat ZZYG slot 5 step for step: lunch-free clock, append the current best bid / ask to the touch vectors
[0x158..0x168] / [0x170..0x180], and match each against the previous snapshot's 10 level prices (|Δ| < 1e-5) to find
how many levels the touch moved. Rows 300-450: two EMA banks (entries at [0x1a8] and [0x1c0], 0x28-byte records with
hl +0x08, accumulators +0x10 / +0x18, time +0x20) are decayed (2^(-dt / hl) via exp, 20-half-life cutoff, NaN / 1e-10
guards) and updated; each output entry is
  out[k] = (E_a,k - E_b,k) / (E_a,k + E_b,k)
stored into the output vector [r15 + k·8] (rows 395-412, NaN / DBL_MAX → 0), one per configured half-life k.
Rows 450-554: the touch / ratio vectors are trimmed and re-appended (bookkeeping, as ZZYG rows 923-1207).
So ZZPZ = ZZYG's touch-level-movement imbalance, sampled as outputs at several half-lives (zzpz.a..d = 4 half-lives).

## Open
1. The window lengths / which touch statistic feeds bank a vs b (shared open item with ZZYG) and the four hl values (cfg).
2. Rows 555-900 skimmed: per matched level, the level's value (entries +0x08..+0x40) is appended to the touch vectors,
   then windowed sums form ratios clipped at 2 (17af90) — the same as ZZYG rows 560-922. Rows 900-1382 not skimmed.

## Formula-first block (2026-12-03)
Model columns zzpz.a, .b, .c, .d = out[0..3]. OUTPUT (slot 7 rows 395-412): out[k] = (E_a,k - E_b,k) / (E_a,k + E_b,k) over
two EMA banks ([0x1a8], [0x1c0]; entry hl +0x08, accum +0x10 / +0x18, time +0x20; 2^(-dt/hl), 20-half-life cutoff), one
per configured half-life k (4 entries -> a..d); NaN / DBL_MAX -> 0. The banks are updated at OUTPUT time in slot 7 with
the ZZYG touch statistics (rows 1-300: append best bid / ask, 1e-5 level match vs the previous snapshot; rows 555-900:
windowed sums, ratios clipped at 2). State: 10-snapshot x 10-level ring (slot 5).
OPEN (not chased): bank a vs b inputs (same open item as ZZYG x1 / x2), the 4 hl values (cfg), whether E is the decayed
sum or the mean (ZZYG slot 7 outputs the decayed sum).
INPUTS: runtime-only (10-level snapshot ring; cfg hl list).
