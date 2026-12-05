# ZZMO (cte::TermZZMO)

Status: spec complete. One term zzmo (one output); stateless (slot 7 only).
Book = misc::ob full-depth price book ([this+0xf8] -> impl).

Source: vtable 0x1b3690 (slots 0 / 1 = 0x6b880 / 0x6b8b0, 2-6 = the shared empty stub 0x8c440, 7 = 0xf8490); ctor stores
the vtable at 0xf7702. Same shape as ZZLF (docs/specs/ZZLF.md) without the size band and the rung ladder.

## Ctor (0xf7702..)
Byte [0x120] = 0, DWORD [0x100] = 1, [0x108..0x118] = 0, then cfg keys through the getter 0x161de0:
- [0x100] int `lvlId` (default 1; key 17a38a); [0x108] double `lt` (key 17c3f0).
- string `name` (default ""; key 18008b) = the term's own cfg `name` (zzmo), formatted with "{}" by 0xc6eb0 and handed to
  0xf76e0 (output naming). The cfg entry has keys lt / lvlId / name / type only: no ptdata.

## Slot 7 (0xf8490..0xf8927)
1. Gate 0x1336f0(t); outside the session: out = 0.
2. lvlId <= 0: out = 0.
3. Session clock c(x) as ZZLF's f5c00: fmod(x, 86400) on UTC seconds; x - 5400 before 12600, 7200 from 12600 to 18000,
   x - 10800 after (09:30 / 11:30 / 13:00 CST).
4. Walk lvlId levels on each side together, from the best price: side A = the map at [impl+0xf8] (ask), side B = the map at
   [impl+0x100] (bid); step k = 0 .. lvlId-1 takes the k-th level of each side while it exists (Rb-tree step 0x1be80, or
   0x1b6b0 for a level whose byte +0x24 == 1).
   Per level: walk its order list (first node at the level, next +0x38; size +0x08, time +0x20) and add the size of every
   order with c(time) >= c(t) - lt (placed within the last lt seconds). Add the level sum to S_A / S_B.
5. out = (S_B - S_A) / (S_A + S_B); 0 when S_A + S_B == 0.
Reading: bid-minus-ask imbalance of the volume placed in the last lt seconds and still resting within lvlId levels.

## Open
None for the output. Engine build: families/zzmo.hpp.
