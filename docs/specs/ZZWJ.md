# ZZWJ (cte::TermZZWJ): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (dossier; slot 5 0x128790 filtered 1-80; slot 7 0x129450 filtered + unfiltered
57-136). Status: **partial**. One term; own slots 5 (snapshot, 357 rows) and 7 (outputs, 545 rows).

## Slot 5 (snapshot)
Inside the session windows, copies ~10 per-side snapshot level arrays (rec+0x48 .. : prices / volumes of each level, both
sides) into member ring buffers [0x138], [0x150], [0x168], [0x180] (vectors of pointers to per-snapshot level arrays) at
ring index DWORD [0x198]; ring length = DWORD [0x110] (cfg window in snapshots); [0xf8] = per-slot counts, [0x118] = base.

## Slot 7 (outputs; partial)
For each slot i of the ring (stepping (idx + k) mod N, N = [0x110]), and each level j of the snapshot, it compares the
current level arrays with the ones N snapshots back:
- price-level matching: if p_now(j) == p_then(j) the volume change is v_now - v_then; if the level moved, the full
  volume enters on one side (comisd chains at rows 89-136);
- sums of volume changes are accumulated per side (xmm0 = side 1, xmm4 = side 2), then combined with max (row 287) and
  multiplied (rows 229 / 241) into the outputs stored at [r12+0x28..] and [rdi].
Reading: an order-flow-imbalance (OFI) family over the full snapshot depth with a lookback of N snapshots.

## Open
1. Rows 137-545 of slot 7: exact OFI formula per output, the normalisation (DBL_MAX guard at row 224), and the output count.
2. cfg key behind DWORD [0x110] (window) and which snapshot fields are copied (price vs volume arrays per side).
