# ZZKP (cte::TermZZKP): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 2 0xf6a80 90 rows, slot 7 0xf73f0 103 rows, compact listing).
Status: **spec**. One term zzkp (one output).

## Slot 2 (per order record; session windows; pre-open only if BYTE [0x170])
n = rec+0x30 · rec+0x38 (qty · price), side = BYTE rec+0x41:
- side 1:    [0x168] += n; Ema@0x130.push(clk, [0x168])
- side 0xff: [0x160] += n; Ema@0x100.push(clk, [0x160])
(EMAs of the cumulative order notional per side; shared Ema, half-life = cfg hl.)

## Slot 7 (one output)
Each Ema is decayed to now: D = value · exp(-ln2 · (clk - t_last) / hl) when the ratio < 20 (else 0), value unchanged when
clk <= t_last. A = decayed Ema@0x130 (side 1), B = decayed Ema@0x100 (side 0xff).
out = 2A / (A + B) - 1 = (A - B) / (A + B); 0 when A + B = 0; zeroed before the open.

## Note
plt 0x1b4b0 is the decay function here (exp, an older symbol version); an earlier PLT-index guess named it cbrt, so ZZUC's
"cbrt path" should be read as exp-decay too (see ZZUC Open).
