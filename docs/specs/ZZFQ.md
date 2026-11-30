# ZZFQ (cte::TermZZFQ): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slots 2 / 3 compact, slot 4 head). Slots 5 (183) and 7 (213) not paged.
Status: **partial**. One term; ptdata = hstats ZZGW; the model uses zzfq.b and zzfq.e.

## State: a volume-at-price profile
Price buckets: 0xded50(map, price, tick [0x108]) maps a price to its bucket key; 0xe4840(map [0x168], key) returns the
bucket's entry (flags / sums).
- slot 2 (new order, WORD rec+0x40 = 0x0100 or 0xff00: side codes): bucket of the order price rec+0x30 gets flag = 1
  (price levels that received orders).
- slot 3 (trade, side BYTE rec+0x50, qty rec+0x40, price rec+0x38 > 0):
  side 0xff: [0x158] (total) += qty; bucket(price).sell += qty (entry +0x48), flag = 1
  side 1:    [0x150] (total) += qty; bucket(price).buy  += qty, flag = 1
So per price bucket: aggressor-split traded volume; per side: totals.

## Slot 7 (outputs a..f; rows 1-207 filtered)
1. If [0x1a0] (a profile-ready flag / count) is valid: a std::function over the bucket map ([rsp+0x68], built rows 20-70)
   computes six profile statistics V0..V5 (rsp+0x10..0x38) from the volume-at-price buckets.
2. Seek ZZGW ([0x100]) to t and read the six prior fields (indices vector [0x110..0x118]) into F0..F5 ([0x128]).
3. out[i] = (V_i - F_i) / s_i with s = [0x140] for i = 0, 1 and [0x148] for i = 2..5 (two ZZGW dispersion fields),
   each clipped to [-10, 10] (K 17bd40 / 17bd48); NaN → the clip bound path.
Model columns b and e = out[1], out[4].

## Open
1. The six profile statistics (the std::function body: likely buy / sell volume shares above / below the current price
   and their value-area bounds), and slot 4 (cancel) effect, slot 5 (snapshot: probably reads the current mid / book to locate buckets) and slot 7 outputs
   (b, e: e.g. share of volume traded above / below the current price, or a volume-weighted price vs mid; ZZGW prior used
   for normalisation).
