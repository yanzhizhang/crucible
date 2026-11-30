# ZZSA (cte::TermZZSA): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 5 0x111f50 rows 1-136, sampler member 0x133d50, slot 7 0x111870 rows 1-97,
slot 12 0x1121c0 rows 1-21). Status: **spec**; open points at the end. Three terms; no ptdata (uses the shared end-of-day
state through slot 12).

## Sampler member 0x133d50 (time-binned series)
Object B: DWORD [+0] = bin width w (seconds of trading clock), DWORD [+4] = number of bins n, double vector at +0x28,
DWORD [+0x20] = last written bin, double [+0x18] = last value. push(t, x): k = round(t / w) (roundsd mode 9 = floor-ish /
nearest per MXCSR; treat as round-half-even); if 0 <= k < n: store x at bin k; forward-fill bins last+1 .. k-1 with the
previous value; remember k and x; returns k > last.

## Slot 5 (snapshot, session windows; pre-open if BYTE [0x1b0])
P = mid of the best levels (valid side alone when the other is missing; NaN when neither; ask < 1e-10 treated as missing).
clk = trading clock. Ema@0x180.push(clk, P). Then B1@0xf8.push(clk, P) and B2@0x138.push(clk, rec+0x80)
(second series: a snapshot field, likely cumulative volume or amount; see Open).

## Slot 7 (outputs a, b)
k = round(clk / w) for B1 (bin width DWORD [0xfc] / n [0xf8]). If k is out of range or bins are empty, out = 0.
With P_k = B1[k] ([0x120] vector), V_k = B2[k] ([0x160] vector) and R = [0x190] (reference price, see slot 12):
- a = (P_k - R) / R
- b = (V_k - R?) …: listing computes xmm0 = P_k / R? — exactly: when R is valid: a = (P_k - R) / R and b = (V_k - [0x198] / R?)
Precise form from rows 57-76: q = [0x198] / R; a = (P_k - q) / q, b = (V_k - q) / q (each 0 / NaN-guarded). If R is NaN,
out = (P_k, V_k) raw.

## Slot 12 (end of day / state dump)
If [0x1b8] != 0 (a day-level value present), writes [0x190] into a shared map keyed by [0x1c8] (call 0xb6330) for the next
day's start: the reference R is yesterday's closing value carried across days via the checkpoint.

## Open
1. What rec+0x80 is (B2's input) and the exact roles of [0x190] / [0x198] (R = previous close? [0x198] = a scale).
2. Bin width / count values (cfg keys) per term stay on 97.
