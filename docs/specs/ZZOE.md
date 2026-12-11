# ZZOE (cte::TermZZOE)

Engine: research/engine/cpp/families/zzoe.hpp (grid: ac_grid in zzso.hpp). One term zzoe, one output.
ZZSO's large-order +-1 Ema without the price band.

## Source
Slot 2 0xfdad0, slot 7 0xfe060; book code 0x88230..0x88299.
cfg keys: zzoe.lsq -> DWORD [0x108], zzoe.lvlId -> DWORD [0x10c] (N), zzoe.hl (Ema@0x118).
Grid [0x150..0x158], cursor DWORD [0x148], side tables [0x168] (SELL) / [0x180] (BUY): the ZZAC samplerR tables of
ZZSO.md (same loader, same rows).

## Slot 2 (per new order; deletes excluded)
1. Session windows on the local time of day t = rec+0x18 (34200 - 1e-5 .. 41550, 46800 - 1e-5 .. 54150).
2. Side BYTE rec+0x41: 1 -> BUY table, 0xff -> SELL table, other -> return. Either table empty -> return.
3. Grid cursor: advanced while rec+0x18 > grid[cur+1], never back. The size bound q is the row of the label
   grid[cur+1] (PM_QUIRKS 17). Column by lsq: 50 -> +0x18 (q50), 90 -> +0x20 (q90), 95 -> +0x28 (q95), other -> +0x30
   (q98). A label with no row gives q = 0.
4. Require q > 0.0 (K 174a08) and qty rec+0x38 > q (strict); else return.
5. ob = [[this+0xf8]+0x48]; null -> return. c = DWORD [[[ob+0x30]+0xf0] + 4]. Gate: proceed if N < 0 or N >= c.
6. Push +1.0 (BUY) / -1.0 (SELL, K 17a9c8) into Ema@0x118 at clk = trading clock of rec+0x20 (0x132aa0; rec+0x20 is
   the exchange stamp). Non-qualifying orders push nothing.

## c (book state read in step 5)
The book applies the record before slot 2 runs.
Book code 0x88230..0x88299: impl = [ob+0x30]; r15 = [impl+0xf0] (the "last event" object); r14 = [impl+0xf8] (a side
level map). ebx = 0; step the map's levels (_Rb_tree_increment), adding 1 per step, until a level's price equals the
record price [rsp+8] (ucomisd equal, 0x88272). Not found -> ebx = -1 (0x8828a). DWORD [r15+0x4] = ebx (0x88299).
c is reset to 0 at 0x89163 (per book event). The loop lies in a book function starting near 0x87fdb with no direct
callers (reached indirectly).
c = the 0-based index, on the order's own side, of the level the order came to REST on; -1 when it rested nothing.
A best-own order rests at its side's best (c = 0) whatever its price field says; a market order rests nowhere (-1).

## Slot 7 (output)
Zero before the open. V = [0x130], t0 = [0x138], hl = [0x120]:
V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives; V when t <= t0).
out = V_now clipped to [-5, 5] (K 17cee0 = -5.0; same cap as ZZRB).

## PM quirks kept
PM_QUIRKS 17 (size-bound row = the label after the cursor).

## Open
1. Bid-side twin of the c loop: the block uses [impl+0xf8] only; no +0x100 access is found near the loop.
2. The term dispatch (book first, then slot 2) is not read in the binary: no plain virtual-call loop over terms exists
   in libCtePolicyBTE. The book-update code fills per-record state that slot 2 consumes for the same record (c here;
   ZZQO's obj+0x48 / +0x90 order lists, reset at 0x89163).
