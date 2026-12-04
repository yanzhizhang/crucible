# ZZEU (cte::TermZZEU): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 5 0xda980 155 rows, slot 7 0xdac30 60 rows, compact + raw).
Status: **spec**; open points at the end. Terms zzeu, zzeu2 (one output each).

## Slot 5 (snapshot; session windows)
Level selection: an int vector L = [0x180..0x188] (cfg list of level indices, 0-based; indices >= the snapshot's level
count are skipped). With the snapshot's per-level arrays V1 = rec+0x50 (side 1) and V2 = rec+0x38 (side 2):
- A = Σ_{i in L} V1[i], B = Σ_{i in L} V2[i]
- push A into ring 1 (length N = DWORD [0x100], buffer [0x108], cursor [0x120], fill [0x124], ΣA = [0x128], ΣA² = [0x130])
- push B into ring 2 (length DWORD [0x138], buffer [0x140], cursor [0x158], fill [0x15c], ΣB = [0x160], ΣB² = [0x168])
- [0x170] = V1[0], [0x178] = V2[0] (the best-level values; 0 when the snapshot has no levels).

## Slot 7 (one output)
Zero before the open. a = ΣA / [0x170], b = ΣB / [0x178];
out = (a - b) / (a + b); 0 when a + b = 0, NaN, or |·| > DBL_MAX.
Reading: depth over the selected levels, summed over the last N snapshots and normalised by the current best-level size,
as a side imbalance.

## Open
1. Which snapshot arrays rec+0x50 / rec+0x38 are (bid / ask volumes vs prices; expected volumes) and the cfg level list per
   term.

## Update 2026-12-04 (closes open item 1)
Sides were swapped in the first engine reading: V1 = rec+0x50 = ASK qty, V2 = rec+0x38 = BID qty (tops likewise). The
bid-first reading graded pearson -1.0000; after the swap 1203 exact .0003 -> .99949 (zzeu) / .99948 (zzeu2), close .9995,
pearson 1.0 (commit 3890a7a; probe CRUCIBLE_ZZEU_SIDE=old). Status: **solved**.
