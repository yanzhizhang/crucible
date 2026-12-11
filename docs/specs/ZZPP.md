# ZZPP (cte::TermZZPP)

Engine: research/engine/cpp/families/zzhi.hpp (zzpp_term; shared with ZZHI). Two terms (zzpp, zzpp2), outputs a..f.
Stateless across records (slot 7 only). cfg key: <term>.lvlId. ptdata = hstats ZZQI samplerS.
Debug knob: CRUCIBLE_ZZPP_DBG.

## Source
Slot 7 0xff990..0x10005d, ctor 0x1030b0..0x1036b5; lvlPlain update 0x84120.

## Ctor
- [this+0x108] = dynamic_cast<misc::hob::lvlPlain*> (typeinfo 0x1b52c8, 0x103184).
- DWORD [0x110] = cfg lvlId (0x1031f8).
- ZZQI field indices from 1- / 2-char literals (0x1034ec..0x1036b5; first literal begin r14 = end - 2, 0x103234):
  [0x114] = "ab", [0x118] = "a", [0x11c] = "b", [0x120] = "cd", [0x124] = "c", [0x128] = "d".

## Book
Per-level int = lvlPlain level+0x10 = order count. It is hob level +0x20 copied at 0x8431c (qty +0x08 from hob +0x08).
Hob +0x20 is set 0 on a new level (0x8935c), written on add (0x890bb) and decremented at 0x876c0, 0x87a26, 0x87b75,
0x88bae, 0x88eb5: a live order count. Side +0x10 = asks, +0x28 = bids.

## Slot 7 (outputs a..f)
Zero before the open (trading clock <= 0).
1. Seek 0x136170(table [0x100], second arg = the captured time), as the other ZZQI / ZZVC readers; the engine seeks on
   the local second (rec+0x18).
   F_k = 0x1362c0(table, field [0x114 + 4k]) into [0x130 + 8k], k = 0..5 (F0..F5 = ab, a, b, cd, c, d).
2. 0xffa5f..0xffa77: lvlId = DWORD [0x110]; lvlId == 0 -> 0xfffb0: out[k] = cbrt(F_k), k = 0..5, and no book is read.
3. Otherwise nlvl = lvlId (< 0 -> all, cmovns INT_MAX). Over the first nlvl levels: s1 = sum of the order counts over
   side +0x10 (asks), s2 = sum over side +0x28 (bids) (cvtsi2sd, addsd); T = s1 + s2.
4. Outputs:
   - a = cbrt(T - F0), b = cbrt(s1 - F1), c = cbrt(s2 - F2) (0xffdb9 / 0xffddb / 0xffdf8)
   - d = (T - F0) / F3, e = (s1 - F1) / F4, f = (s2 - F2) / F5, each 0 when its divisor is 0
     (0x10005d / 0x10004c / 0x10003b, no cbrt)

## Open
1. The lvlId > 0 term fits the formula only to about 1 %, and PM's lvlId == 0 values differ from cbrt of the engine's
   ZZQI row by a few percent: the ZZQI row / seek time may be off by a bin.
