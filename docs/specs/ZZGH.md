# ZZGH (cte::TermZZGH)

Status: complete for runs seeded from PM state. Trade-set state (slot 3) ~97% / 93% in the engine.
Source: slot 7 0xe5200, slot 12 0xe5570, ctor / load around 0xe759d..0xe7e6e. Terms zzgh, zzgh2; the model uses zzgh.b
and zzgh2.b.
cfg keys: type, blen, loadCp (zzgh, zzgh2). w = DWORD [0x180] = blen (bin width, seconds of trading clock).

## Slot 3 (per trade)
Fills the two binned series B1@0x100 and B2@0x140 from trades.

## Slot 7 (outputs a, b)
1. clk = trading clock; clk <= 0 -> outputs 0. m = floor(clk / w) (roundsd imm 9); if fmod(clk, w) < w / 2
   (w / 2 by integer division, strict <) then m -= 1 (only completed bins are used). m <= 0 -> outputs 0.
2. A = mean of the last m bins of B1@0x100, B = the same for B2@0x140 (0x133ca0 window, sum / count).
3. If A == 0 or B == 0 (or NaN): zero path. x = (A - B) / (A + B); y = x - [0xf8].
4. Code c = 4 if y > 0.6 (17bd50); 3 if y > 0.2 (17b3c8); 2 if y > -0.2 (17bd58); 1 if y > -0.6 (17bd60); else 0
   (all strict > against the lower edge).
5. out[0] = x (raw imbalance, before the offset); out[1] = 25 * m + 5 * c + T[m] (K 17bd70 = 25, 17bd68 = 5),
   T = double vector [0x1a8] (yesterday's per-bin table).

## Carry (loadCp / dumpCp)
- Saved keys: <name>.c.<i> (one per bin i of the trading clock at width blen) and <name>.nb. Every non-zero c.<i> in PM's
  day-end .jz is a band code 1 / 2 / 3 / 4 (1130..1203 .jz), so T[i] holds slot 12's banded CODE, not the raw imbalance.
  <name>.nb holds a float (e.g. -0.0459, 0.0337), not the DWORD count [0x184]: it fits the offset [0xf8], the whole-day
  (A - B) / (A + B) (the engine's day-end nb is within .01 of PM's on the stocks checked).
- Load: T[i] = c.<i> for every bin i of the width (948 / 1422; absent keys = 0), and [0xf8] = <name>.nb (the float).
  Graded: reading nb as an entry count left T empty (T[m] = 0 on every row; zzgh.b .099, zzgh2.b .113 on 1204); this load
  gives .998 / .996 on 1204 (.999 / .997 on 1202, .998 / .995 on 1203). ctor default [0xf8] = 0 (0xe75bb) when nothing is
  loaded. The remainder: today's trade bins (slot 3) differ on 1-2 % (zzgh) / 2-4 % (zzgh2) of the completed bins at the
  1204 cuts.
- dumpCp at a cut (PM): bins not reached yet keep yesterday's T[i] (equal to the seed at every 1204 cut); the engine's
  dump writes its own codes there (cut-dump comparisons of c.<i> must split at the current bin).
- Slot 12 (end of day, once per argument != [0x1c8]): n = max(last bin of B1, B2); for each bin i: per-bin imbalance
  (B1[i] - B2[i]) / (B1[i] + B2[i]) banded with the same thresholds into T[i] (count DWORD [0x1a0]); a transition
  table at [0x198] is updated from consecutive bins; finally [0xf8] = the whole-day (A - B) / (A + B).

## Open (multi-day runs only)
1. Slot 12's per-bin rewrite of T[i] (the code is settled, see Carry; blendvpd at 0xe5690) and the [0x198] transition
   update. Not needed for the outputs when each day is seeded from PM's .jz; needed for the day-end state. The engine's
   day-end T vs PM's (1203, two stocks per term): 100-200 bins where PM has a code and ours is 0, 93-270 where both have one
   but differ (mostly ours 4 where PM has 1-3, i.e. one side of the bin empty in ours), 7-72 where only ours has one.
