# ZZEF (cte::TermZZEF): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 5 0xdaff0 rows 1-140 of 366, compact). Slot 7 (73 rows) not paged.
Status: **partial**. Terms zzef, zzef2 (one output each).

## Slot 5 (snapshot; session windows, including a separate pre-/post-window check on rec+0x18)
1. Mid P of the best levels (one side when the other is missing; 1e-10 guard); P_prev = [0x128].
2. Only when |P - P_prev| exceeds a tolerance (andpd abs vs K at 17b…; i.e. the mid moved): over the configured level list
   L = int vector [0x130..0x138] (indices < level count), compare the current per-level arrays V1 = rec+0x50 and
   V2 = rec+0x38 with the previous snapshot's copies [0x110] / [0xf8]:
   S1 = Σ (V1_now[i] - V1_prev[i]), S2 = Σ (V2_now[i] - V2_prev[i]) (with a fallback using only now / prev values when a
   level is missing — the standard order-flow-imbalance case split).
3. x = (S1 - S2) / scale (scale = xmm5, a depth normaliser); Ema@0x148.push(clk, x) (shared Ema, half-life = cfg hl).
4. [0x128] = P; the level arrays are copied for the next snapshot.
Reading: EMA of multi-level order-flow imbalance (OFI) computed at mid-change events.

## Open
1. Slot 5 rows 141-366 (the level-missing branches, the scale, the array copy) and slot 7 (73 rows; expected: Ema mean,
   maybe decayed to now).
2. cfg level list per term.
