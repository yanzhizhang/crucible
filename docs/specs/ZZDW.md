# ZZDW (cte::TermZZDW)

Source: slot 5 0xd4f40, slot 7 0xd5110, ctor around 0xd9a89.
Engine: families/zzdw.hpp.
One term zzdw (one output). Config keys: type, hl, blen, ptdata.
ptdata -> hstats/sod/HS300/ZZHL/YYYYMMDD/samplerS.nc. hl -> [0x110] (Ema half-life).
The sampler file is opened by 0x16f4b0 (stored at [0x100]); DWORD [0x108] = 0x136230(file, field name) with the name
taken from 0x161de0's default (no cfg key). ZZHL's samplerS has a single field V = ['n'] (S 300, D = D-1 label,
I 236 one-minute labels '09:31:00' .. '14:55:00' with the last label repeated), so [0x108] = index of 'n' = 0.

## Slot 5 (snapshot; session windows; pre-open only if BYTE [0x1a0])
1. Binned sampler B@0x160.push(clk, rec+0x60 = last price) (0x133d50).
2. When a new bin starts (bin index DWORD [0x180] >= [0x158]): [0x158] = index + 1 (once per bin);
   - seek ZZHL ([0x100]) to rec time (last label <= now); F = field 'n' -> [0x148] (yesterday's same-minute value);
   - v = 0x89dc0(book [0xf8], side 1, callback 0xd5...): a misc::ob walk of the bid side giving the total resting bid
     order count;
   - Ema@0x118.push(clk, v - F) (shared Ema, half-life = hl).

## Slot 7 (one output)
Seek ZZHL to t (inline cursor over the table's time grid, flags +0x98 / +0x99 as in 0x136170).
m = Ema mean [0x130] / [0x128] (0 when the weight is 0); out = cbrt(m) (plt 0x1b4b0 = cbrt).
So out = cbrt(EMA of (total resting bid order count - yesterday's n for the current minute label)).

## Open
1. The once-per-bin trigger ([0x158] = index + 1) is marked guessed in the engine.
