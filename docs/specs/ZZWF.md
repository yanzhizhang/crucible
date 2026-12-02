# ZZWF (cte::TermZZWF): output (state partial)

Sources: relay 2026-11-30 (slot 7 0x123b50, 90 rows); slot 3 (486 rows, trades) not paged. Status: **partial**.
Slot 7: zero before the open / outside the 5-s guard bands. V = [0x138], t0 = [0x130], hl = [0x120]:
V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives, V when t <= t0); out = min(V_now, 5.0) when
V_now > K 17cee0 (the same capped decayed-EMA output as ZZRB / ZZOE).
Slot 3 (per trade; filtered read): an order-id-keyed hash map ([0x160..0x188], rehash policy, FIFO eviction via
0x15b580 sweep and window K 17e320) counts trades per aggressive order (key from rec+0x40-area ids); when an order's
fill count / notional crosses the threshold [0x148] / [0x150] (cfg), its age (clk - first fill time, K 17bd68 cap 5)
is pushed into Ema@0x118 (twice per event: value and 1.0 weight). Same mechanism family as ZZRB (time to N fills).
Open: the exact key (buy vs sell order id) and thresholds [0x148] / [0x150].

K 17cee0 = -5.0 (97 rodata, 2026-12-02): out = min(V_now, 5.0) when V_now > -5.0, i.e. effectively clip to [-5, 5].

## Slot 3 + ctor exact (97 listing 2026-12-03: slot 3 0x1232e0 485 instr, ctor ~0x122cb9..0x123198) -- supersedes the slot 3 text above
cfg keys: zzwf.hl (Ema@0x118), zzwf.lq -> DWORD [0x110] (quantile pick), zzwf.mlc (see ZZRB; not seen in this slot-3 pass).
Ctor thresholds: per-process cache 0x80b40 (-> [0x100]), entry = 0x80c20(cache, this stock); missing -> thresholds unset.
lq: 50 -> index 0, 90 -> 1, 95 -> 2, any other -> 3  (= q50 / q90 / q95 / q98: the 4 quantile columns of
hstats ZZCR samplerR.parquet, per sid, no time axis).  [0x148] = vecA[i] (vecA = entry+0x18), [0x150] = vecB[i]
(vecB = entry+0x00), [0x158] = min([0x148], [0x150]). Which ZZCR groups (as/ab vs ps/pb) are vecA / vecB: OPEN -- grade both;
[0x148] is the BUY-side threshold, [0x150] the SELL-side one.
Slot 3 (per trade r12):
1. Session tod windows on t = rec+0x18; clk = 0x132aa0(rec+0x20).
2. key = rec+0x30, sign s = +1.0 (K 17aa40); if rec+0x28 >= rec+0x30 (signed compare, jg) then key = rec+0x28, s = -1.0 (K 17e320).
3. Hash map [0x160..0x188] keyed by the order id; FIFO of entries [0x198..0x1a8] (with an atomic flag). New entry:
   cum = 0 (int), first/last time = clk, pushed flag DWORD = -1 (0xffffffff).
4. On every trade: cum = (int)((double)cum + rec+0x40) (truncation via cvttsd2si), last = clk.
   If cum >= [0x158] and the flag is still negative: BUY (s > 0): if cum >= [0x148] -> push; SELL: if cum >= [0x150] -> push.
   Push: flag = 0; Ema@0x118.push(clk, s) (0x1329d0) -- +1 / -1 ONCE per aggressive order (not its age; earlier text wrong).
5. Eviction sweep: FIFO entries with clk - last >= 5.0 s (K 17bd68) are removed from map and queue.
Slot 7 unchanged (decayed value clipped to [-5, 5]).
So zzwf = EMA of +-1 for each aggressive order whose cumulative filled qty reaches the side's per-stock lq-quantile.
PAIR (ZZCR loader 0x80c00..0x81800 string refs, 2026-12-03): columns are read in the order sid, as.q50, ps.q50, ab.q50, pb.q50,
as.q90, ps.q90, ab.q90, pb.q90, as.q95, ps.q95, ..., as.q98 (interleaved by quantile). By read order the per-stock entry holds
four 0x18-byte vectors +0x00 as, +0x18 ps, +0x30 ab, +0x48 pb (q50, q90, q95, q98 each). ZZWF reads entry+0x18 -> [0x148] BUY
threshold and entry+0x00 -> [0x150] SELL threshold, i.e. BUY = ps.q*, SELL = as.q* (member order inferred from read order;
the stores at 0x80ed4 / 0x81402 lea [rbx+0x10] / [r12+0x30] were not traced).
CONFIRMS (97, 2026-12-03, facts): the 5.0 s eviction sweep (0x1235c8.., compare K 17bd68 at 0x123608, erase via 0x15b580 at 0x1239b8)
runs AFTER the trade's own update / push (0x12355b..0x1235c8) on every trade. cfg mlc is read in the ctor into double [0x140]
(0x122ebe) and NO ZZWF slot reads [0x140] (slots 2 / 4 / 5 / 7 / 8 bodies: 0 references) -> mlc has no effect.
