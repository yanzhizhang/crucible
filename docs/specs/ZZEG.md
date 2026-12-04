# ZZEG (cte::TermZZEG)

Status: spec for the output. State (slots 3 / 5) in the engine: high / low / span exact. Latest grade 1203: zzeg.c .585
with --lake (.366 without); zzeg2 exact 0 / pearson NaN on every day.
Engine: every run must pass --lake (or --chan-hist): zzeg.c needs chan.bin (prior days' high / low). carry_time default
= hl (1202: hl .658 vs raw .158).
Source: slot 7 0xdc150.

## Slot 7 (one output)
Zero before the open (trading clock <= 0). E = [0x160] / [0x158] (Ema mean; the rEma).
out = [0x138] / E, falling back to [0x138] unchanged when the Ema weight [0x158] is 0 or E is 0 / NaN.

## Open
1. The rEma (its push clock / input) is where the engine differs; the output itself is just value / EMA.
2. Grade M's .701 on 1202 came from another change between M and ffed1b9 (bisect eng5).
3. zzeg2: exact 0 / pearson NaN on every day.
