# ZZPK (cte::TermZZPK)

Status: spec.
Engine: research/engine/cpp/families/zzpk_pm.hpp (held). Probes: CRUCIBLE_ZZPK_PRE=1 (byte [0x150]),
CRUCIBLE_ZZPK_D=pc (D = previous close).

Source: vtable 0x1b2b00; own code only in slots 5 0xfddc0 / 7 0xfdfa0 (slot 6 = shared 0x8c440, no index input).
Model column: `zzpk` (one output). Keys (runtime_consts names): zzpk.hl (the Ema half-life), zzpk.loadCp (binding
unread).

## Slot 5 (the stock's snapshot rec)
- Local tod of rec+0x18 inside [34199.99999, 41550] or [46799.99999, 54150] (the ZZFB window); else return.
- Trading clock e (fmod(t, 86400) UTC: x - 5400 / lunch 7200 / x - 10800); e <= 0 -> continue only if byte [0x150].
- C [0x108] = rec+0x60 (last price, as recorded).
- D [0x110]: when D == 0 (not NaN) and rec+0x70 > 0 -> D = rec+0x70 (the first positive open).
- Ema@0x118.push(e, C) (0x1329d0; weight [0x128], sum [0x130]).
- H [0xf8]: H == 0 -> H = rec+0x78; else rec+0x78 > 0 and > H -> H = rec+0x78 (day high).
- L [0x100]: L == 0 -> L = rec+0x80; else rec+0x80 > 0 and < L -> L = rec+0x80 (day low).

## Slot 7 (output)
e <= 0 -> out = 0. Else:
num = 2 * (H - L) - |C - D| (andpd mask 174a00);
out = num / ([0x130] / [0x128]), i.e. divided by the Ema mean of the last price. Weight 0 -> num / 0 (no guard).

## Open
1. Byte [0x150] (probe CRUCIBLE_ZZPK_PRE=1).
2. zzpk.loadCp binding (probe CRUCIBLE_ZZPK_D=pc: D = previous close).
