# ZZPP (cte::TermZZPP): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 7 0xff990: rows 1-80 unfiltered, arithmetic rows 195-380 unfiltered).
Status: **complete** (closure 2026-12-03 below supersedes step 3). Stateless across records (slot 7 only). Two terms; ptdata = hstats ZZQI samplerS.

## Slot 7 (outputs a..f)
1. Seek ZZQI ([0x100]) to t; read six fields (DWORD indices [0x114 .. 0x128]) into
   F0 = [0x130], F1 = [0x138], F2 = [0x140], F3 = [0x148], F4 = [0x150], F5 = [0x158].
2. nlvl = DWORD [0x110] (lvlId; <= 0 → all). Copy the first nlvl levels of each side of the level book [0x108]
   (sides at +0x10 / +0x28; per level an int32 at level+0x10 summed as a double).
   DA = Σ int(level) over side +0x10, DB = Σ over side +0x28; T = DA + DB.
3. Outputs (each 0 when its divisor is 0):
   - a = T - F0, b = DA - F1, c = DB - F2       (differences vs yesterday's same-bin value)
   - d = (T - F0) / F3, e = (DA - F1) / F4, f = (DB - F2) / F5
   When the book is empty the outputs fall back to the raw fields: out = F0, F1, F2, F3, F4, F5 (rows 342-360).
Reading: F0..F2 = yesterday's mean depth (both / side A / side B, in the int unit of the level, likely order count or lots),
F3..F5 = their dispersion; d..f are z-scores of today's depth within nlvl levels.

## Open (closed 2026-12-03, see closure)
1. ZZQI field names bound to [0x114..0x128] (ctor) and what the int32 at level+0x10 counts (orders vs lots).
2. Side meaning of +0x10 vs +0x28 (bids first per 868c0 convention).

## Closure 2026-12-03 (97 listings: slot 7 0xff990..0x10005d, ctor 0x1030b0..0x1036b5)
- Ctor: [this+0x108] = dynamic_cast<misc::hob::lvlPlain*> (typeinfo 0x1b52c8, 0x103184); DWORD [0x110] = cfg lvlId (0x1031f8);
  ZZQI field indices from 1- / 2-char literals: [0x114] = "ab", [0x118] = "a", [0x11c] = "b", [0x120] = "cd", [0x124] = "c",
  [0x128] = "d" (0x1034ec..0x1036b5; first literal begin r14 = end - 2, 0x103234).
- Per-level int = lvlPlain level+0x10 = order count (LEVELS.md / ZZOW.md read); side +0x10 = asks, +0x28 = bids. So DA = ask
  orders, DB = bid orders in the first nlvl levels (nlvl <= 0 -> all, cmovns INT_MAX).
- Outputs (step 3 above corrected):
  a = cbrt(T - ab), b = cbrt(DA - a), c = cbrt(DB - b)            (0xffdb9 / 0xffddb / 0xffdf8)
  d = (T - ab) / cd, e = (DA - a) / c, f = (DB - b) / d, each 0 when its divisor is 0 (0x10005d / 0x10004c / 0x10003b, no cbrt)
  empty book (0xfffb0): out[k] = cbrt(F_k), k = 0..5.
- Table seek on the slot's second argument (the captured time), as the other ZZQI / ZZVC readers.
Open: none in the code read; grade decides.

## Correction 2026-12-03 (97 listings 0xff990..0x10005d, 0x84120, hob writes; grade N / O samples) -- facts
- 0xffa5f..0xffa77: eax = DWORD [0x110] (lvlId); test eax,eax; je 0xfffb0. So the cbrt(F) block is the **lvlId == 0** path,
  not an empty-book test: lvlId 0 -> out[k] = cbrt(F_k), k = 0..5 (ab, a, b, cd, c, d), and no book is read. lvlId < 0 -> all levels.
  PM zzpp (lvlId 0), 603392 13:30:57: a / b / e = 20.885 / 21.096 / 17.986, i.e. cbrt of ~9110 / 9388 / 5818 (engine's ZZQI row:
  ab 9049.96, a 9607.53, c 5656.27). PM zzpp rises with the table through the day (6.07 -> 21.98), as cbrt(F) does.
- Slot 7 op order (unchanged, re-read): seek 0x136170(table [0x100], second arg); F_k = 0x1362c0(table, field [0x114 + 4k]) into
  [0x130 + 8k]; s1 = sum int over side +0x10, s2 over +0x28 (cvtsi2sd, addsd), T = s1 + s2; a = cbrt(T - F0), b = cbrt(s1 - F1),
  c = cbrt(s2 - F2); d = (T - F0) / F3, e = (s1 - F1) / F4, f = (s2 - F2) / F5, each 0 when the divisor is 0.
- lvlPlain level+0x10 = hob level +0x20 copied at 0x8431c (qty +0x08 from hob +0x08). Hob +0x20: set 0 on a new level (0x8935c),
  written on add (0x890bb), decremented at 0x876c0, 0x87a26, 0x87b75, 0x88bae, 0x88eb5 -> a live order count (engine's cnt).
- Probe CRUCIBLE_ZZPP_W=lots (grade O): zzpp2.d / e exact .0124 / .0127 -> .0001 / .0008; disproven, removed.
- Open: zzpp2 (lvlId > 0) fits the formula with the engine's F to ~1% (zzpp2.d PM -1.5905 vs -1.583), not exactly; the PM cubes
  above also differ from the engine's row by 1-3%: the ZZQI row / seek time may be off by a bin.
