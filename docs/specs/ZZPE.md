# ZZPE (cte::TermZZPE): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 7 0xfda20 13 rows, slot 8 0xff080 76 rows, ctor 0x102600 rows 330-415,
.rodata 17ca40). Status: **spec** (complete). vptr 0x1b3b40.

## Config
One term zzpe: fn (str) = the barra style file (CEDxr4d/sod/barra/<D>_stats.nc; "barra path empty, using dummy!").

## Ctor
Opens table T = [this+0x128] from fn; for this stock reads five style exposures (136230 name -> var index, 1362c0 read):
- [0xf8]  = STREVRSL (short-term reversal)  (string 0x17ca49, 8 chars: both ctor sites 0x102a4f / 0x102cb8 do
  lea rdx,[0x17ca51]; lea rsi,[rdx-0x8]; corrected 2026-12-03 -- the earlier "STREVRS @17ca4c" was a misread)
- [0x100] = RESVOL   (residual volatility)  (17ca54)
- [0x108] = MOMENTUM                        (17ca5b)
- [0x110] = LIQUIDTY                        (17ca64)
- [0x118] = EARNYILD                        (17ca6d)
All five start at 0 (NaN-free) and are never updated during the day.

## Slot 7 (outputs a..e) = constants
out = [0xf8], [0x100], [0x108], [0x110], [0x118] → a = STREVRSL, b = RESVOL, c = MOMENTUM, d = LIQUIDTY, e = EARNYILD.
DWORD [0x134] counts calls.

## Slot 8 (clock gate)
Before the open (trading clock <= 0) the outputs are zeroed (memset); otherwise each call writes the five constants
directly (the same stores, inlined when the vtable slot 7 is not overridden) and bumps [0x134] / [0x138].

## Engine note
Pure start-of-day inputs: read the five fields from the barra _stats.nc of the configured day (as ZZEL reads SRisk). Same
stand-in caveat as STATUS.md (1126 barra used for 1127 in the replay).

## Verified 2026-12-03 (1202 capture)
Field lookup is an exact label match (0x136230 -> 0x8cb60, unordered_map<string, int>::find). Every captured zzpe value equals
float32 of the barra _exp.nc value: the loader keeps doubles, and the float32 is PM's LightGBM input matrix (PredictForMat,
data_type float32). zzpe.a == float32(STREVRSL) on all sampled stocks.
