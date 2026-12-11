# ZZJA (cte::TermZZJA)

Source: slot 5, slot 7 0xf0e10, ctor ~0xef088..0xef430 (H binding 0xef33a..0xef403). 13 vtable slots; own code only in
slots 5 / 7.
Engine: families/zzja.hpp; inputs from research/engine/sod.py (table ZZJAH, key zzja.s<N>); solvers
research/engine/zzja_solve.py, zzja_match.py.
One term zzja (one output). Config keys: name, type, prevDays (-> DWORD [0x140]), forH (-> BYTE [0x150]; absent for zzja).

## H binding (ctor)
0x1354c0 looks the "{}"-formatted name up in a registry (found -> throw duplicate); 0x1464b0 registers a sampler object
under that name; 0xc4a70(this, sampler) sizes / zero-fills the term's vector [0x108..] from the sampler's size fields;
[0x148] = a process-wide double (0xc73f0, guard 0x1b8008). So H [0x110] is a framework-filled sampler registered under
"zzja", filled outside ZZJA's term code (not from the .jz, not from a cfg field).
Data: H[k] = mean over the previous prevDays days of 1min_src dollarVolumeTotal[k]; S = [0x130] = mean of CEDxr4d daily
EOD 'tot' over the same days.

## Slot 5 (snapshot)
Inside the session (5-s guard bands; pre-open if BYTE [0x144], post if [0x145]) it only stores [0x128] = rec+0x30
(C = the snapshot's day-cumulative AMOUNT).

## Slot 7 (one output)
Zero before the open (unless BYTE [0x144]). Clock: u = fmod(t, 86400) (UTC seconds), lunch-free with 5400 / 12600 / 18000.
k = floor(clk / 60) + 15 (K 17af80 = 60.0; roundsd imm 9): H is a per-minute curve indexed from 09:15.
k > 256, or H[k] == 0 / NaN -> the output is skipped (keeps its previous value).
out = ssqrt(C / H[k] * S) (signed square root: negative -> -sqrt|x|, NaN -> libm sqrt path).

## Open
None.
