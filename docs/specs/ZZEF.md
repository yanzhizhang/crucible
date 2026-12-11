# ZZEF (cte::TermZZEF)

Source: slot 5 0xdaff0 (0xdb0f0..0xdb6b1), slot 7.
Engine: families/zzef.hpp.
Terms zzef, zzef2 (one output each). Config keys: hl, lvlIdxList (a list of level indices).

## Slot 5 (snapshot; session windows, plus a separate pre- / post-window check on rec+0x18)
Level block L = rec+0x48 (count DWORD +0; +0x08 ask px, +0x20 bid px, +0x38 ask qty, +0x50 bid qty arrays).
mid = 0.5 * (ask0 + bid0) when both are valid (>= 1e-10, ask >= bid); NaN (K 176498) otherwise.
Compute only if the previous mid m_prev = [0x128] > 0 AND |m_prev - mid| < 1e-5 (K 176b00): the touch did not move.
Then over lvlIdxList (int vector [0x130..0x138]), for each index i:
- if i < count: dB += bidq[i] - prev_bid[i]; dA += askq[i] - prev_ask[i]
- else: dB += 0 - prev_bid[i]; dA += 0 - prev_ask[i]
(prev_bid = [0x110] array, prev_ask = [0xf8] array; 10 levels kept.)
D = |dB| + |dA|; if D > 1e-5: x = (dB - dA) / D and Ema@0x148.push(clk, x) (shared Ema, half-life = hl); else no push.
Always afterwards: [0x128] = mid, and the current 10 levels of both qty arrays are copied into the prev buffers
(zero-filled beyond the current depth).

## Slot 7 (one output)
Lunch-free session clock t (34200 / 41400 / 46800, 7200 / 14400 / 54000). With the Ema SUM V = [0x160], last update
time t0 = [0x168], hl = [0x150]: r = (t - t0) / hl; out = V * exp(-ln2 * r) when 0 < r < 20, V when t <= t0, 0 when
r >= 20 or t <= 0 (same decay-to-now read-out as ZZAV).

## PM quirks kept
One-sided quote (PM_QUIRKS 28): PM's mid is still a number, so the touch "stands still" and every snapshot pushes
(+1 / -1 as the queue at the limit grows / shrinks). The engine takes the side that is there as the mid.

## Open
1. Which number PM uses as the mid of a one-sided quote is not read (any constant gives the same pushes while the
   side stays empty).
