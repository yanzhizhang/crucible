# ZZUC (cte::TermZZUC): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 5 0x185d0 filtered 1-124, slot 7 0x189b0 filtered 1-83). Status: **partial**.
One term; ptdata = hstats ZZUG samplerS (daily). Shares the stat objects of ZZHI (weighted mean / median, 0x85bb0).

## Slot 5 (snapshot)
1. 0x1336f0(rec time) then trading clock; the binned sampler B@0x198.push(clk, rec+0x60 = last price) (0x133d50, as ZZSA).
2. When the bin index DWORD [0x1b8] advances past [0x190] (a new bin):
   - seek ZZUG ([0x100]) to rec time; F0 = [0x120], F1 = [0x128], F2 = [0x130] (fields DWORD [0x110] / [0x114] / [0x118]).
   - Object O = [0x108] holds three histogram stats S (dirty flags +0x40 / +0xa8 / +0x110, as ZZHI's S objects); refresh
     each with 0x85bb0 → values M0 = O+0x68, M1 = O+0xd0, M2 = O+0x138 (weighted means).
   - Push the deviations into two rolling objects (virtual call [obj]->push(x, ·)): R1 = [0x140] gets (M0 - F0), (M1 - F1),
     (M2 - F2); R2 = [0x158] gets z_i = (M_i - F_i) / D_i with D_0 = [0x170], D_1 = [0x178], D_2 = [0x180] (three ZZUG
     dispersion fields), each clipped to [-10, 10] (K 17bd48 / 17bd40); a zero / NaN dispersion skips the push.
   - Afterwards the three histograms of O are cleared (counts [O+0x130] = 0, results zeroed): they are per-bin stats,
     rebuilt from the book each bin (same S objects as ZZHI: order-size histograms of ask / bid / both).
## Slot 7 (outputs a..f)
Seek ZZUG to t. With R1 = [0x140] (fields +0x10 / +0x40 / +0x70 = three running means) and R2 = [0x158] (fields +0x10 /
+0x40 / +0x70), each output is 0 when its source is NaN:
- a, b, c = R1 means of the three deviations
- d, e, f = R2 means (scaled deviations)
Alternative path (rows 52-83): out = f(R.x / F) with f = cbrt (plt 0x1b4b0, verified).

## Open
1. What the three histograms in O are (same as ZZHI S1 / S2 / S3: ask / bid / both order sizes?) and the R objects' class
   (rolling mean vs EMA).
2. Exact choice between the plain and cbrt paths (cbrt verified) (a flag), and ZZUG field names for [0x110..0x118] / [0x170].
