# ZZOE (cte::TermZZOE)

Status: near-complete.

Source: slot 2 0xfdad0, slot 7 0xfe060; book code 0x88230..0x88299. cfg keys: zzoe.lsq -> DWORD [0x108],
zzoe.lvlId -> DWORD [0x10c] (N), zzoe.hl (Ema@0x118).

## Slot 2 (per order)
Same skeleton as ZZSO slot 2 (see ZZSO.md). Grid [0x150..0x158] and side tables [0x168] (SELL) / [0x180] (BUY) as in
ZZSO (universe default).
1. Session tod windows on t = rec+0x18. clk = 0x132aa0(rec+0x20). Grid cursor DWORD [0x148] advanced while
   clk > grid[cur+1].
2. Either table empty -> return. Side BYTE rec+0x41: 1 -> BUY table, 0xff -> SELL table, other -> return.
   Entry = table + 0x38 * cur.
3. ob = [[this+0xf8]+0x48]; null -> return. c = DWORD [[[ob+0x30]+0xf0] + 4].
4. q by lsq: 50 -> +0x18, 90 -> +0x20, 95 -> +0x28, other -> +0x30. Require q > 0.0 (K 174a08) and qty rec+0x38 > q.
5. Gate: proceed if N >= c, or if N < 0; otherwise return (no push). There is no price band here; that is the
   difference from ZZSO.
6. Push +1.0 (BUY) / -1.0 (SELL, K 17a9c8) into Ema@0x118 at clk. Non-qualifying orders push nothing.

## c (book state read in step 3)
Book code 0x88230..0x88299: impl = [ob+0x30]; r15 = [impl+0xf0] (the "last event" object); r14 = [impl+0xf8] (a side
level map). ebx = 0; step the map's levels (_Rb_tree_increment), adding 1 per step, until a level's price equals the
record price [rsp+8] (ucomisd equal, 0x88272). Not found -> ebx = -1 (0x8828a). DWORD [r15+0x4] = ebx (0x88299).
So c = 0-based level index of the record's price on that side's map (-1 = price not in the book). c is reset to 0 at
0x89163 (per book event).
Gate "N < 0 or N >= c": the order's price is within the first N+1 levels (index <= N), or it is a new price level.
The loop lies in a book function starting near 0x87fdb with no direct callers (reached indirectly).

## Order of book update vs slot 2
No plain virtual-call loop over terms and no std::function vector loop exists in libCtePolicyBTE; the term dispatch is
elsewhere (policyserver_bin or a per-type path) and is not read. Structural evidence: the book-update code fills
per-record state that slot 2 consumes for the same record (c here; ZZQO's obj+0x48 / +0x90 order lists, reset at
0x89163). That only makes sense if the book applies the record before the terms' slot 2/3/4 run. Book-first is the
engine's order.

## Slot 7 (output)
Zero before the open and outside the 5-s guard bands. V = [0x130], t0 = [0x138], hl = [0x120]:
V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives; V when t <= t0).
out = min(V_now, 5.0) when V_now > K 17cee0 = -5.0, i.e. clip to [-5, 5] (same cap as ZZRB).

## Open
1. Bid-side twin of the c loop: the block uses [impl+0xf8] only; no +0x100 access is found near the loop.
2. Dispatch order (book first vs slot 2 first) is inferred, not read; the final grade can confirm.
3. Tables: see ZZSO.md (same grid / quantile tables). ZZSO.md reads the grid cursor time as rec+0x18, not clk;
   step 1 here still says clk and is unchecked against that.
