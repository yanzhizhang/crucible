# ZZPK (cte::TermZZPK): output

Sources: slots 5 0xfddc0 / 7 0xfdfa0 read on screen 2026-12-04 (supersedes the 11-30 relay, which read the divisor as
[0x128] with a [0x130] fallback). Vtable 0x1b2b00: own code only in slots 5 / 7 (slot 6 = shared 0x8c440, no index input).
Status: **spec**; coded in research/engine/cpp/families/zzpk_pm.hpp (held; probes below).

Model column: `zzpk` (one output). Keys (runtime_consts names): zzpk.hl (the Ema half-life), zzpk.loadCp (binding unread).

Slot 5 (the stock's snapshot rec):
- local tod of rec+0x18 inside [34199.99999, 41550] or [46799.99999, 54150] (the ZZFB window); else return.
- trading clock e (fmod(t, 86400) UTC: x - 5400 / lunch 7200 / x - 10800); e <= 0 -> continue only if byte [0x150].
- C [0x108] = rec+0x60 (last price, as recorded).
- D [0x110]: when D == 0 (not NaN) and rec+0x70 > 0 -> D = rec+0x70 (the first positive open).
- Ema@0x118.push(e, C) (0x1329d0; weight [0x128], sum [0x130]).
- H [0xf8]: H == 0 -> H = rec+0x78; else rec+0x78 > 0 and > H -> H = rec+0x78 (day high).
- L [0x100]: L == 0 -> L = rec+0x80; else rec+0x80 > 0 and < L -> L = rec+0x80 (day low).

Slot 7: e <= 0 -> out = 0. Else
  num = (H - L); num = num + num; num = num - |C - D|   (andpd mask 174a00)
  out = num / ([0x130] / [0x128])  -- divided by the Ema mean of the last price; weight 0 -> num / 0 (no guard).

Open (probes in zzpk_pm.hpp): byte [0x150] (CRUCIBLE_ZZPK_PRE=1), zzpk.loadCp (CRUCIBLE_ZZPK_D=pc: D = previous close).
