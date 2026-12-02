# ZZEF (cte::TermZZEF): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 5 0xdaff0 rows 1-140 of 366, compact). Slot 7 (73 rows) not paged.
Status: complete (slot 5 exact 2026-12-03); was: **partial**. Terms zzef, zzef2 (one output each).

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

## Slot 5 exact (97 listing 2026-12-03, 0xdb0f0..0xdb6b1) -- supersedes the "standard OFI split" assumption
Level block L = rec+0x48 (count DWORD +0; +0x08 ask px, +0x20 bid px, +0x38 ask qty, +0x50 bid qty arrays).
mid = 0.5 * (ask0 + bid0) when both valid (>= 1e-10, ask >= bid); NaN (K 176498) otherwise. Session windows as usual.
Compute only if the previous mid m_prev = [0x128] > 0 AND |m_prev - mid| < 1e-5 (K 176b00) -- the touch did not move.
Then over the cfg list lvlIdxList (int vector [0x130..0x138]), for each index i:
  if i < count: dB += bidq[i] - prev_bid[i];  dA += askq[i] - prev_ask[i]
  else:         dB += 0 - prev_bid[i];       dA += 0 - prev_ask[i]
  (prev_bid = [0x110] array, prev_ask = [0xf8] array; 10 levels kept)
D = |dB| + |dA|; if D > 1e-5: x = (dB - dA) / D and Ema@0x148.push(clk, x); else no push.
Always afterwards: [0x128] = mid, and the current 10 levels of both qty arrays are copied into the prev buffers
(zero-filled beyond the current depth).
Slot 7: out = Ema value decayed to now (as above). cfg: hl, lvlIdxList (a LIST: zzef has 1 entry, zzef2 has 5; the list
values are in PM's cfg.json, not in runtime_consts.tsv).
