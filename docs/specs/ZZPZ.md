# ZZPZ (cte::TermZZPZ): engine spec decoded from the runtime (skeleton)

Sources: relay transcripts of 2026-11-30 (slot 5 0x1052a0 compact rows 1-140 of 363; slot 7 0x10aed0 call / store /
constant overview of all 1382 rows). Status: **skeleton** — structure known, formulas not read. One term; the model uses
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

## Open
1. Everything quantitative: needs ~10 pages of slot 7 (rows 300-1382) plus slot 5 rows 141-363 (the time stamps stored per
   ring slot). Estimated 1-2 hours of VDI paging; or read directly on 97 by the crucible session.
