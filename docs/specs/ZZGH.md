# ZZGH (cte::TermZZGH)

Source: slot 7 0xe5200, slot 12 0xe5570, ctor / load around 0xe759d..0xe7e6e.
Engine: families/zzgh.hpp.
Terms zzgh, zzgh2; the model uses zzgh.b and zzgh2.b. Config keys: type, blen, loadCp.
w = DWORD [0x180] = blen (bin width, seconds of trading clock).

## Slot 3 (per trade)
Two binned series: B1@0x100 = buy trade amount, B2@0x140 = sell trade amount, on the local trading clock.
A trade adds its amount to its side's bin.
Each side is the binned sampler 0x133d50: when a push skips bins, the skipped bins are filled with the LAST PUSHED VALUE,
i.e. the amount of that side's previous trade (not 0).

## Slot 7 (outputs a, b)
1. clk = trading clock; clk <= 0 -> outputs 0. m = floor(clk / w) (roundsd imm 9); if fmod(clk, w) < w / 2
   (w / 2 by integer division, strict <) then m -= 1 (only completed bins are used). m <= 0, or no trade yet -> outputs 0.
2. A = mean of bins 0 .. m-1 of B1@0x100, B = the same for B2@0x140 (0x133ca0(B, end = m, start = 0), sum / count).
3. If A == 0 or B == 0 (or NaN): outputs 0. x = (A - B) / (A + B); y = x - [0xf8].
4. Code c = 4 if y > 0.6 (17bd50); 3 if y > 0.2 (17b3c8); 2 if y > -0.2 (17bd58); 1 if y > -0.6 (17bd60); else 0
   (all strict > against the lower edge).
5. out[0] = x (raw imbalance, before the offset); out[1] = 25 * m + 5 * c + T[m] (K 17bd70 = 25, 17bd68 = 5),
   T = double vector [0x1a8] (yesterday's per-bin table).

## Carry (loadCp / dumpCp)
- Saved keys: <name>.c.<i> (one per bin i of the trading clock at width blen) and <name>.nb.
- <name>.c.<i> holds slot 12's banded CODE (0 = no entry, else 1..4), not the raw imbalance.
- <name>.nb is a float: the imbalance x of the latest slot-7 call that computed one (yesterday's value until then).
- Load: T[i] = c.<i> for every bin i (absent keys = 0), and the offset [0xf8] = <name>.nb. The offset stays yesterday's
  value all day. ctor default [0xf8] = 0 (0xe75bb) when nothing is loaded.
- dumpCp at a cut: bins the day has not reached keep yesterday's T[i].
- Slot 12 (end of day, once per argument != [0x1c8]): n = max(last bin of B1, B2); for each bin i: per-bin imbalance
  (B1[i] - B2[i]) / (B1[i] + B2[i]) banded with the same thresholds into T[i] (count DWORD [0x1a0]); a transition
  table at [0x198] is updated from consecutive bins; finally [0xf8] = the whole-day (A - B) / (A + B).

## Open (day-end state only; not needed when each day is seeded from PM's .jz)
1. Slot 12's per-bin rewrite of T[i] (blendvpd at 0xe5690) and the [0x198] transition update are not read in full.
   The engine's day-end codes (a value on an edge goes up, an empty bin = 2) do not reproduce PM's T on every bin.
2. The engine's trade gate (exchange second in [09:30:00, 14:57:00), trading clock inside the session) is fitted.
