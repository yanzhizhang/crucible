# ZZPE (cte::TermZZPE)

Status: complete. 1202 capture: every captured zzpe value equals float32 of the barra value (zzpe.a == float32(STREVRSL)
on all sampled stocks).

Source: vptr 0x1b3b40; slot 7 0xfda20, slot 8 0xff080, ctor 0x102600; .rodata 17ca40.

## Config
One term zzpe. fn (str) = the barra style file (CEDxr4d/sod/barra/<D>_stats.nc; "barra path empty, using dummy!").

## Ctor
Opens table T = [this+0x128] from fn. For this stock reads five style exposures (0x136230 name -> var index, 0x1362c0
read). The lookup is an exact label match (0x136230 -> 0x8cb60, unordered_map<string, int>::find).
- [0xf8] = STREVRSL (short-term reversal) (string 0x17ca49, 8 chars: both ctor sites 0x102a4f / 0x102cb8 do
  lea rdx,[0x17ca51]; lea rsi,[rdx-0x8])
- [0x100] = RESVOL (residual volatility) (17ca54)
- [0x108] = MOMENTUM (17ca5b)
- [0x110] = LIQUIDTY (17ca64)
- [0x118] = EARNYILD (17ca6d)
All five start at 0 (NaN-free) and are never updated during the day. The loader keeps doubles; the float32 is PM's
LightGBM input matrix (PredictForMat, data_type float32).

## Slot 7 (outputs a..e) = constants
a = [0xf8] STREVRSL, b = [0x100] RESVOL, c = [0x108] MOMENTUM, d = [0x110] LIQUIDTY, e = [0x118] EARNYILD.
DWORD [0x134] counts calls.

## Slot 8 (clock gate)
Before the open (trading clock <= 0) the outputs are zeroed (memset). Otherwise each call writes the five constants
directly (the same stores, inlined when vtable slot 7 is not overridden) and bumps [0x134] / [0x138].

## Engine
Pure start-of-day inputs: read the five fields from the barra file of the configured day (as ZZEL reads SRisk). Same
stand-in caveat as STATUS.md (a previous day's barra used in the replay).

## Open
1. File name: the ctor's fn names <D>_stats.nc, but the graded values were matched against the barra _exp.nc file.
   Which file the runtime reads (or whether both hold the same values) is not settled.
