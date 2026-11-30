# ZZPP (cte::TermZZPP): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 7 0xff990: rows 1-80 unfiltered, arithmetic rows 195-380 unfiltered).
Status: **spec**; open points at the end. Stateless across records (slot 7 only). Two terms; ptdata = hstats ZZQI samplerS.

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

## Open
1. ZZQI field names bound to [0x114..0x128] (ctor) and what the int32 at level+0x10 counts (orders vs lots).
2. Side meaning of +0x10 vs +0x28 (bids first per 868c0 convention).
