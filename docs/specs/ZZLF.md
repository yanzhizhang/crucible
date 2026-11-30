# ZZLF (cte::TermZZLF): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 7 0xf7bc0, 486 rows; compact pages 1-2; constants 17c9f0..17ca30).
Status: **spec**; open points at the end. One term zzlf (one output); ptdata = hstats ZZDS (daily); stateless apart from
two scratch sums. Book = misc::ob full-depth price book ([this+0xf8] → impl).

## Slot 7 (one output)
1. Session gate 0x1336f0(t); grid cursor DWORD [0x120] advanced along the time grid [0x128..0x130] to t (per-bin weights
   tables [0x140] / [0x158] at that index).
2. s = [0x170] (ZZDS daily scale, > 0 and finite, else out = 0); m = mid from 0x1337e0(book).
3. Price ladder around m (vectorised, constants 17ca00 = (10, 10), 17ca10 = (0.25? , 0.125?) …, 17ca20 = (5, 6),
   17ca30 = (7, 8), 17c9f0 = (1, 2)): rungs r_k = m ± k · s · c_k / 10 for k in 1..8, stored in two ascending vectors
   [0x178..] (ask side, above m) and [0x190..] (bid side, below m).
4. Walk the ask map from the best price: for each level, find its rung index j (first r_j > price, upper bound); add
   level qty · w[j] (weights table [0x140] at the current bin, via 0xf5c00) into SA = [0x1a8]. Same for the bid map into
   SB = [0x1b0] with table [0x158].
5. out = (SB - SA) / (SB + SA), set to 0 when non-finite or |x| > DBL_MAX; zeroed before the open.
Reading: distance-weighted depth imbalance, with weights given per rung (price distance in units of yesterday's daily scale)
and per intraday bin.

## Open
1. Exact rung multipliers (decode 17ca10 as two doubles: hex 0x4010…/0x4020… look like 4.0 / 8.0; 17ca00 = (10, 10),
   17ca20 = (5, 6), 17ca30 = (7, 8), 17c9f0 = (1, 2)) and the /10 divisor (17bd..).
2. What 0xf5c00 returns (the weight for (bin, rung)) and where the weight tables come from (ctor / ptdata).
3. The ZZDS field behind [0x170].
