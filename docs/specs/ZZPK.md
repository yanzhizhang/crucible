# ZZPK (cte::TermZZPK)

Engine: research/engine/cpp/families/zzpk_pm.hpp (held). One term zzpk, one output.
cfg keys: zzpk.hl (the Ema half-life), zzpk.loadCp.
Probe knobs: CRUCIBLE_ZZPK_PRE, CRUCIBLE_ZZPK_D, CRUCIBLE_ZZPK_SEED.

## Source
Vtable 0x1b2b00; own code only in slots 5 0xfddc0 / 7 0xfdfa0 (slot 6 = shared 0x8c440, no index input).

## State
H [0xf8] day high, L [0x100] day low, C [0x108] last price, D [0x110] open, Ema@0x118 (weight [0x128], sum [0x130]),
byte [0x150].

## Start-up (loadCp)
H, L, D and the Ema are restored from yesterday's .jz: keys zzpk.high, zzpk.low, zzpk.open, zzpk.p.sum / p.wgt / p.t.
The last price C is not saved.

## Slot 5 (the stock's snapshot rec)
- Local tod of rec+0x18 inside [34199.99999, 41550] or [46799.99999, 54150] (the ZZFB window); else return.
- Trading clock e (fmod(t, 86400) UTC: x - 5400 / lunch 7200 / x - 10800); e <= 0 -> continue only if byte [0x150].
- C = rec+0x60 (last price, as recorded).
- D: when D == 0 (not NaN) and rec+0x70 > 0 -> D = rec+0x70 (the first positive open).
- Ema@0x118.push(e, C) (0x1329d0).
- H: H == 0 -> H = rec+0x78; else rec+0x78 > 0 and > H -> H = rec+0x78.
- L: L == 0 -> L = rec+0x80; else rec+0x80 > 0 and < L -> L = rec+0x80.

## Slot 7 (output)
e <= 0 -> out = 0. Else:
num = 2 * (H - L) - |C - D| (andpd mask 174a00);
out = num / ([0x130] / [0x128]), i.e. divided by the Ema mean of the last price. Weight 0 -> num / 0 (no guard).

## Open
1. Byte [0x150] (what sets it). Probe CRUCIBLE_ZZPK_PRE=1: pre-open snapshots update too.
2. Which of the saved keys loadCp really restores (probe CRUCIBLE_ZZPK_SEED: all / nod / ema / 0), and whether D
   is the first open or the previous close (probe CRUCIBLE_ZZPK_D=pc).
