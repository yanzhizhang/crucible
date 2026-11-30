# ZZEF (cte::TermZZEF): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 5 0xdaff0 rows 1-140 of 366, compact). Slot 7 (73 rows) not paged.
Status: **partial**. Terms zzef, zzef2 (one output each).

## Slot 5 (snapshot; session windows, including a separate pre-/post-window check on rec+0x18)
1. Mid P of the best levels (one side when the other is missing; 1e-10 guard); P_prev = [0x128].
2. Only when |P - P_prev| exceeds a tolerance (andpd abs vs K at 17b…; i.e. the mid moved): over the configured level list
   L = int vector [0x130..0x138] (indices < level count), compare the current per-level arrays V1 = rec+0x50 and
   V2 = rec+0x38 with the previous snapshot's copies [0x110] / [0xf8]:
   S1 = Σ (V1_now[i] - V1_prev[i]), S2 = Σ (V2_now[i] - V2_prev[i]) (with a fallback using only now / prev values when a
   level is missing — the standard order-flow-imbalance case split).
3. x = (S1 - S2) / (|S1| + |S2|) (rows 267-285: the scale is the sum of absolute values, so x is in [-1, 1]; a zero
   scale gives NaN → K 176498 path, skipped); Ema@0x148.push(clk, x) (shared Ema, half-life = cfg hl).
4. [0x128] = P; the level arrays are copied for the next snapshot.
Reading: EMA of multi-level order-flow imbalance (OFI) computed at mid-change events.

## Slot 7 (one output; decoded)
Lunch-free session clock t (34200 / 41400 / 46800, 7200 / 14400 / 54000). With the Ema value V = [0x160], last update
time t0 = [0x168], hl = [0x150]: r = (t - t0) / hl; out = V · exp(-ln2 · r) when 0 < r < 20, V when t <= t0, 0 when
r >= 20. (Same decay-to-now pattern as ZZAV.)

## Open
1. The level-missing branches' exact case split (rows 141-200) — assumed the standard OFI split, as ZZWJ.
   Rows 199-263 copy the 10 current level values of four arrays into the previous-snapshot buffers.
2. cfg level list per term.
