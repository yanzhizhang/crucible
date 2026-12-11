# ZZAB (cte::TermZZAB)

Source: vtable 0x1b1530; slot 5 0xc3400, slot 7 0xc3610, slot 12 0xc3720.
Engine: families/zzab_pm.hpp (families/zzab.hpp keeps the rule Ema zzab2.r as state only).
Terms zzab, zzab2 (one output each). Config keys: hl, blen, loadCp.

## State
- Ema@0xf8 (weight [0x108], sum [0x110]), half-life = hl.
- Binned last-value sampler@0x130 (0x133d50): width DWORD [0x130] = blen, count DWORD [0x134], vector [0x158].

## Slot 5 (snapshot)
Gate: session windows; trading clock e > 0 unless BYTE [0x170].
px = the snapshot's LAST price (rec+0x60), not the mid; NaN / 0 -> skip.
Ema.push(e, px); sampler.push(e, px).

## Slot 7 (one output)
e <= 0 -> 0.
r = Ema sum / weight (0 when the weight is 0); r <= 0 or NaN -> 0.
k = floor(e / blen); B[k] = NaN (K 17aa20) outside [0, count).
out = B[k] / r - 1 (K 17aa40 = 1.0).

## loadCp
A term with loadCp restores its Ema from yesterday's .jz keys <term>.r.sum / .wgt / .t (time = saved - 14220, PM_QUIRKS 12)
and dumps it under the same keys.

## Open
1. The bin count is assumed ceil(14400 / blen) (not read).
2. BYTE [0x170] is assumed off.
3. The output is close but not exact on every row; the cause is not found.
