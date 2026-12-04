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
- Saved keys: <name>.c.0 .. <name>.c.<nb> and <name>.nb (DWORD [0x184]).
- Load (0xe7e12..): for i < nb: T[i] = c.<i>; then [0xf8] = c.<nb> (the offset is the extra last entry).
  ctor default [0xf8] = 0 (0xe75bb) when nothing is loaded.
- Slot 12 (end of day, once per argument != [0x1c8]): n = max(last bin of B1, B2); for each bin i: per-bin imbalance
  (B1[i] - B2[i]) / (B1[i] + B2[i]) banded with the same thresholds into T[i] (count DWORD [0x1a0]); a transition
  table at [0x198] is updated from consecutive bins; finally [0xf8] = the whole-day (A - B) / (A + B).

## Open (multi-day runs only)
1. Slot 12's exact per-bin value written into T[i] (code vs raw imbalance; blendvpd at 0xe5690) and the [0x198]
   transition update. Not needed when seeding each day from PM's .jz (T and the offset are loaded from c.<i>).
