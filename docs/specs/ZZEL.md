# ZZEL (cte::TermZZEL)

Source: slot 7 0xda930, slot 8 (clock gate).
Engine: research/engine/sod.py (TABLE rows zzel.a, zzel.b).

## State
Two start-of-day constants: [0xf8], [0x100].

## Slot 7 / slot 8 (outputs a, b)
out[0] = [0xf8], out[1] = [0x100]; DWORD [0x12c] counts calls. Slot 8 zeroes the outputs before the open.

## Open
1. The sources are marked guessed in the engine: zzel.a = ZZDS samplerS field msr, zzel.b = barra SRisk of T-1
   (a and b possibly the other way round).
