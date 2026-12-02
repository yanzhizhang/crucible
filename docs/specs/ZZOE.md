# ZZOE (cte::TermZZOE): output 

Sources: relay 2026-11-30 (slot 7 0xfe060, 90 rows); slot 2 (135 rows, orders) not paged. Status: **near-complete**.
Slot 7: zero before the open / outside the 5-s guard bands. V = [0x130], t0 = [0x138], hl = [0x120]:
V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives; V when t <= t0); out = min(V_now, 5.0) when V_now > K 17cee0
(same cap as ZZRB).
Slot 2 (per order; session windows; decoded): side flag sil = (order side). The order price p = rec+0x38 is compared with
a reference price r from a time-gridded table (cursor DWORD [0x148] advanced along [0x158] to the order's clock; entry
fields +0x18 / +0x28 / +0x30 chosen by DWORD [0x108] (a cfg mode); r > 0 required). If 0 < r < p ... (p beyond r) and the
order's level-count gate DWORD [0x10c] passes, push x = +1.0 (side 1) or -1.0 (side 0xff, K 17a9c8) into the Ema@0x118
with the order's clock. So the Ema is a signed count rate of orders priced beyond the reference -- an aggressive-order
direction indicator, decayed to now and capped at 5 in slot 7.
Open: the reference table / field names behind [0x158] and DWORD [0x108] / [0x10c].

K 17cee0 = -5.0 (97 rodata, 2026-12-02): out = min(V_now, 5.0) when V_now > -5.0, i.e. effectively clip to [-5, 5].

## Slot 2 exact (97 listing 2026-12-03, 0xfdad0, 137 instr) -- supersedes the slot 2 reading above
Same skeleton as ZZSO slot 2 (see ZZSO.md "Slot 2 exact"); cfg keys zzoe.lsq -> DWORD [0x108], zzoe.lvlId -> DWORD [0x10c] (N),
zzoe.hl (Ema@0x118). Grid [0x150..0x158] and side tables [0x168] (SELL) / [0x180] (BUY) as in ZZSO (universe default).
1. Session tod windows on t = rec+0x18. clk = 0x132aa0(rec+0x20); grid cursor DWORD [0x148] advanced while clk > grid[cur+1].
2. Either table empty -> return. Side BYTE rec+0x41: 1 -> BUY table, 0xff -> SELL table, other -> return. Entry = table + 0x38*cur.
3. ob = [[this+0xf8]+0x48]; null -> return. c = DWORD [ [[ob+0x30]+0xf0] + 4 ] (an int inside the object next to the two
   side level maps [ob+0x30]+0xf8 / +0x100 used by the mid helper 0x1337e0; meaning OPEN -- likely a level/depth count).
4. q by lsq: 50 -> +0x18, 90 -> +0x20, 95 -> +0x28, other -> +0x30. Require q > 0.0 (K 174a08) and qty rec+0x38 > q.
5. Gate: proceed if N >= c, or if N < 0; otherwise return (no push).  (No price band here -- that is the ZZSO difference.)
6. Push +1.0 (BUY) / -1.0 (SELL) into Ema@0x118 at clk.  Non-qualifying orders push nothing.
Slot 7 unchanged: decayed value, clip [-5, 5] (see above).
Open: meaning of c (step 3); universe-default table contents (shared with ZZSO).
c CONFIRMED (book code 0x88230..0x88299, 2026-12-03, facts): impl = [ob+0x30]; r15 = [impl+0xf0] (the "last event" object),
r14 = [impl+0xf8] (a side level map; this block uses +0xf8 only -- the twin for +0x100 not read). ebx = 0, step the map's levels
(_Rb_tree_increment) adding 1 per step until a level's price equals the record price [rsp+8] (ucomisd equal, 0x88272); not found
-> ebx = -1 (0x8828a). DWORD [r15+0x4] = ebx (0x88299). So c = 0-based level index of the record's price on that side's map
(-1 = price not in the book). Elsewhere c is reset to 0 (0x89163). ZZOE gate "N < 0 or N >= c": the order's price is within the
first N+1 levels (index <= N) or is a new price level.
c TWIN / TIMING (2026-12-03): the c loop (0x88230..0x88299) lies in a book function starting ~0x87fdb that has NO direct callers (reached
indirectly); no +0x100 access within +-60 instructions of the loop, so the bid-side twin (if any) and whether the book applies an order
before the terms' slot 2 runs are UNREAD (needs the dispatcher trace).
DISPATCH ORDER (2026-12-03): no plain virtual-call loop over terms (call [vptr+0x10..0x38] with +8 step) and no std::function vector
loop exists in libCtePolicyBTE; the term dispatch is elsewhere (policyserver_bin or a per-type path) -- NOT read. Structural evidence
(not a read): the book-update code fills per-record state that slot 2 consumes for the SAME record (ZZOE's c at [impl+0xf0]+4 and
ZZQO's obj+0x48 / +0x90 order lists, reset per book event at 0x89163), which only makes sense if the book applies the record before
the terms' slot 2/3/4 run. The final grade can confirm (book-first is the engine's order).
