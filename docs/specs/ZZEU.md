# ZZEU (cte::TermZZEU)

Status: solved. Grade 1203 (commit 3890a7a): exact .99949 (zzeu) / .99948 (zzeu2), close .9995, pearson 1.0.
Engine: families/outs.hpp zzeu_term; V1 = ask qty, V2 = bid qty.
Source: slot 5 0xda980, slot 7 0xdac30. Terms zzeu, zzeu2 (one output each).

## Slot 5 (snapshot; session windows)
Level selection: an int vector L = [0x180..0x188] (cfg list of level indices, 0-based; indices >= the snapshot's level
count are skipped). With the snapshot's per-level qty arrays V1 = rec+0x50 = ASK qty and V2 = rec+0x38 = BID qty:
- A = sum over i in L of V1[i], B = sum over i in L of V2[i]
- push A into ring 1 (length N = DWORD [0x100], buffer [0x108], cursor [0x120], fill [0x124], sum A = [0x128],
  sum A^2 = [0x130])
- push B into ring 2 (length DWORD [0x138], buffer [0x140], cursor [0x158], fill [0x15c], sum B = [0x160],
  sum B^2 = [0x168])
- [0x170] = V1[0] (best ask qty), [0x178] = V2[0] (best bid qty); 0 when the snapshot has no levels.

## Slot 7 (one output)
Zero before the open. a = sum A / [0x170], b = sum B / [0x178];
out = (a - b) / (a + b); 0 when a + b = 0, NaN, or |.| > DBL_MAX.
Reading: depth over the selected levels, summed over the last N snapshots and normalised by the current best-level size,
as an ask-minus-bid imbalance.

## Open
None.
