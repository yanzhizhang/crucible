# ZZBO (cte::TermZZBO): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slots 2 / 3 / 4 complete, slot 7 0xcb0b0 first rows; compact).
Status: **partial**. One term; the model uses zzbo.a and zzbo.c.

## State: outstanding order quantity per side (accumulators on [r8] = this)
- slot 2 (new order, side BYTE rec+0x41): side 1 → [0x1d8] += rec+0x38; side 0xff → [0x1d0] += rec+0x38
- slot 3 (trade, side BYTE rec+0x50): side 1 → [0x1d0] -= rec+0x40; side 0xff → [0x1d8] -= rec+0x40
  (an aggressive buy consumes resting sell quantity and vice versa)
- slot 4 (cancel, side BYTE rec+0x50): [0x1d8] -= rec+0x48 for the cancelled side (compact listing shows both side values
  branching to the same store; verify)
All three hooks only act inside the session windows (pre-/post-open records ignored).
So [0x1d8] / [0x1d0] ≈ the net order quantity added to the book per side since the open (orders - fills - cancels).

## Slot 7 (outputs a..c; decoded)
Zero before the open (memset). With two shared Ema objects at 0x108 (weight [0x118], sum [0x120]) and 0x138 (weight
[0x148], sum [0x150]):
- a = [0x120] / [0x118]  (Ema1 mean; 0 when the weight is 0)
- b = [0x150] / [0x148]  (Ema2 mean)
- c = a - b
Model columns: a and c.

## Open
1. Slot 5 (227 rows): which values are pushed into Ema1 / Ema2 (expected: the side net-added quantities [0x1d8] / [0x1d0],
   possibly normalised by visible depth).
2. Slot 5 (227 rows: snapshot) not paged: probably resets / anchors the sums to the visible book.
