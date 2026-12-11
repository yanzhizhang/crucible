# ZZWF (cte::TermZZWF)

Engine: research/engine/cpp/families/zzwf.hpp. One term zzwf, one output: Ema of +-1 once per taker order whose
cumulative filled qty reaches its side's per-stock quantile.
cfg keys: zzwf.hl (Ema@0x118), zzwf.lq -> DWORD [0x110] (quantile pick), zzwf.mlc.

## Source
Slot 3 0x1232e0, slot 7 0x123b50, ctor 0x122cb9..0x123198; ZZCR loader 0x80c00..0x81800.
mlc is read in the ctor into double [0x140] (0x122ebe), and no ZZWF slot reads [0x140] (slots 2 / 4 / 5 / 7 / 8:
0 references), so mlc has no effect (PM_QUIRKS 16).

## Ctor thresholds
- Per-process cache 0x80b40 (-> [0x100]); entry = 0x80c20(cache, this stock); missing -> thresholds unset.
- Source: hstats ZZCR samplerR.parquet (per sid, no time axis). The loader reads columns in the order sid, as.q50,
  ps.q50, ab.q50, pb.q50, as.q90, ps.q90, ab.q90, pb.q90, as.q95, ps.q95, ..., as.q98 (interleaved by quantile).
  The per-stock entry holds four 0x18-byte vectors (+0x00, +0x18, +0x30, +0x48), q50, q90, q95, q98 each.
- lq: 50 -> index 0, 90 -> 1, 95 -> 2, any other -> 3 (= q50 / q90 / q95 / q98).
- [0x148] = entry+0x18 [i] = the BUY-side threshold; [0x150] = entry+0x00 [i] = the SELL-side threshold;
  [0x158] = min([0x148], [0x150]).
- The engine takes BUY = ab.q*, SELL = as.q*.

## Slot 3 (per trade with a side)
1. Session tod windows on the local t = rec+0x18; clk = 0x132aa0(rec+0x20), rec+0x20 = the exchange stamp.
2. key = the taker's order number: buy -> rec+0x30, s = +1.0 (K 17aa40); sell -> rec+0x28, s = -1.0 (K 17e320).
   The listing picks it by a signed compare of the two ids (jg): the larger (later) id is the taker.
3. Hash map [0x160..0x188] keyed by the order id; FIFO of entries [0x198..0x1a8] (with an atomic flag). New entry:
   cum = 0 (int), first / last time = clk, pushed flag DWORD = -1 (0xffffffff).
4. On every trade: cum = (int)((double)cum + rec+0x40) (truncation via cvttsd2si), last = clk.
   From the order's SECOND trade on (PM_QUIRKS 19): if the flag is still negative and cum >= the side's threshold
   ([0x148] buy, [0x150] sell; first test cum >= [0x158]): flag = 0; Ema@0x118.push(clk, s) (0x1329d0), once per
   order. An order filled by a single trade never pushes.
5. Eviction sweep (0x1235c8..; compare K 17bd68 = 5.0 at 0x123608; erase via 0x15b580 at 0x1239b8), run after the
   trade's own update / push (0x12355b..0x1235c8) on every trade: entries with clk - last >= 5.0 s are removed from
   map and queue.

## Slot 7 (output)
Zero before the open. V = [0x138], t0 = [0x130], hl = [0x120]:
V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives; V when t <= t0).
out = V_now clipped to [-5, 5] (K 17cee0 = -5.0; as ZZRB / ZZOE).

## PM quirks kept
PM_QUIRKS 16 (mlc unused), 19 (no test on the first trade; improvement switch zzwf_first_trade).

## Open
1. Which ZZCR group each member vector holds: by column read order the entry would be +0x00 as, +0x18 ps, +0x30 ab,
   +0x48 pb, i.e. BUY = ps; the engine's BUY = ab is chosen by PM's output. The stores at 0x80ed4 / 0x81402
   (lea [rbx+0x10] / [r12+0x30]) were not traced.
