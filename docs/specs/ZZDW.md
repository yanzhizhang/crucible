# ZZDW (cte::TermZZDW): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 5 0xd4f40 107 rows, slot 7 0xd5110 73 rows, compact listing).
Status: **partial**. One term zzdw (one output); ptdata = hstats ZZHL samplerS (previous day, per bin).

## Slot 5 (snapshot; session windows; pre-open only if BYTE [0x1a0])
1. Binned sampler B@0x160.push(clk, rec+0x60 = last price) (0x133d50).
2. When a new bin starts (bin index DWORD [0x180] >= [0x158]): [0x158] = new index;
   - seek ZZHL ([0x100]) to rec time; F = field DWORD [0x108] → [0x148] (yesterday's same-bin value);
   - v = 0x89dc0(book [0xf8], side 1, callback 0xd5… ) — a misc::ob walk with a lambda that produces one double (a depth /
     price-level statistic of the bid side);
   - Ema@0x118.push(clk, v - F) (shared Ema, half-life = cfg hl).

## Slot 7 (one output)
Seek ZZHL to t (inline cursor over the table's time grid, flags +0x98 / +0x99 as in 0x136170).
m = Ema mean [0x130] / [0x128] (0 when the weight is 0); out = g(m) with g = plt 0x1b4b0.

## Open
1. The book-walk callback (what v is) and the ZZHL field behind DWORD [0x108].
2. plt 0x1b4b0: exp vs cbrt is unresolved (the PLT index map names it cbrt; ZZKP's use looked like a decay → exp). Resolve
   once with `objdump -d --start-address=0x1b4b0` + relocation name on 97.
