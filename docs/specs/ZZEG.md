# ZZEG (cte::TermZZEG): output

Sources: relay 2026-11-30 (slot 7 0xdc150, 40 rows). State (slots 3 / 5) already in the engine (STATUS.md: high / low /
span exact, rEma wrong). Status: **spec** for the output.
Slot 7: zero before the open (trading clock <= 0). E = [0x160] / [0x158] (Ema mean; the rEma), and
out = [0x138] / E, falling back to [0x138] unchanged when the Ema weight [0x158] is 0 or E is 0 / NaN.
Engine note: the mismatch is in the rEma (its push clock / input); the output is just value / EMA.
