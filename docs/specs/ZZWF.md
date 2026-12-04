# ZZWF (cte::TermZZWF)

Status: spec complete (slot 3, ctor and slot 7 read); one inferred binding (see Open).

Source: slot 3 0x1232e0, slot 7 0x123b50, ctor 0x122cb9..0x123198; ZZCR loader 0x80c00..0x81800.
cfg keys: zzwf.hl (Ema@0x118), zzwf.lq -> DWORD [0x110] (quantile pick), zzwf.mlc. mlc is read in the ctor into double
[0x140] (0x122ebe), and no ZZWF slot reads [0x140] (slots 2 / 4 / 5 / 7 / 8: 0 references), so mlc has no effect.

## Ctor thresholds
- Per-process cache 0x80b40 (-> [0x100]); entry = 0x80c20(cache, this stock); missing -> thresholds unset.
- Source: hstats ZZCR samplerR.parquet (per sid, no time axis). The loader reads columns in the order sid, as.q50,
  ps.q50, ab.q50, pb.q50, as.q90, ps.q90, ab.q90, pb.q90, as.q95, ps.q95, ..., as.q98 (interleaved by quantile). By read
  order the per-stock entry holds four 0x18-byte vectors: +0x00 as, +0x18 ps, +0x30 ab, +0x48 pb (q50, q90, q95, q98
  each).
- lq: 50 -> index 0, 90 -> 1, 95 -> 2, any other -> 3 (= q50 / q90 / q95 / q98).
- [0x148] = entry+0x18 [i] = ps.q* (BUY-side threshold); [0x150] = entry+0x00 [i] = as.q* (SELL-side threshold);
  [0x158] = min([0x148], [0x150]).

## Slot 3 (per trade)
1. Session tod windows on t = rec+0x18; clk = 0x132aa0(rec+0x20).
2. key = rec+0x30, s = +1.0 (K 17aa40); if rec+0x28 >= rec+0x30 (signed compare, jg): key = rec+0x28, s = -1.0
   (K 17e320).
3. Hash map [0x160..0x188] keyed by the order id; FIFO of entries [0x198..0x1a8] (with an atomic flag). New entry:
   cum = 0 (int), first / last time = clk, pushed flag DWORD = -1 (0xffffffff).
4. On every trade: cum = (int)((double)cum + rec+0x40) (truncation via cvttsd2si), last = clk.
   If cum >= [0x158] and the flag is still negative: BUY (s > 0): if cum >= [0x148] -> push; SELL: if cum >= [0x150]
   -> push. Push: flag = 0; Ema@0x118.push(clk, s) (0x1329d0), once per aggressive order.
5. Eviction sweep (0x1235c8..; compare K 17bd68 = 5.0 at 0x123608; erase via 0x15b580 at 0x1239b8), run after the
   trade's own update / push (0x12355b..0x1235c8) on every trade: FIFO entries with clk - last >= 5.0 s are removed from
   map and queue.

## Slot 7 (output)
Zero before the open and outside the 5-s guard bands. V = [0x138], t0 = [0x130], hl = [0x120]:
V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives; V when t <= t0).
out = min(V_now, 5.0) when V_now > K 17cee0 = -5.0: clip to [-5, 5] (as ZZRB / ZZOE).
Reading: zzwf = EMA of +-1 for each aggressive order whose cumulative filled qty reaches the side's per-stock
lq-quantile.

## Open
1. The ZZCR member order (+0x00 as, +0x18 ps) is inferred from the column read order; the stores at 0x80ed4 / 0x81402
   (lea [rbx+0x10] / [r12+0x30]) were not traced.
