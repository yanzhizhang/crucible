# ZZEG (cte::TermZZEG): output

Sources: relay 2026-11-30 (slot 7 0xdc150, 40 rows). State (slots 3 / 5) already in the engine (STATUS.md: high / low /
span exact, rEma wrong). Status: **spec** for the output.
Slot 7: zero before the open (trading clock <= 0). E = [0x160] / [0x158] (Ema mean; the rEma), and
out = [0x138] / E, falling back to [0x138] unchanged when the Ema weight [0x158] is 0 or E is 0 / NaN.
Engine note: the mismatch is in the rEma (its push clock / input); the output is just value / EMA.

## Update 2026-12-04
- Input: zzeg.c needs chan.bin (prior days' high / low) -- every engine run must pass --lake (or --chan-hist). The 1203
  runs without it logged "0 channel rows exported" and graded .366; with it .585 (PM_DAILY_PIPELINE S5).
- carry_time: hl is the right global default (1202 hl .658 vs raw .158); grade M's .701 on 1202 came from another change
  between M and ffed1b9 (bisect eng5 running).
- zzeg2: exact 0 / pearson NaN on every day: separate open problem.
