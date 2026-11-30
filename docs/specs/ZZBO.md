# ZZBO (cte::TermZZBO): engine spec decoded from the runtime (partial)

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

## Slot 7 (outputs a..c; partial)
Zero before the open. Reads [0x118] and the two sums; outputs are normalised side differences of the net added quantity
(not yet read in full).

## Open
1. Slot 7 (56 rows) for a / b / c and the normaliser [0x118].
2. Slot 5 (227 rows: snapshot) not paged: probably resets / anchors the sums to the visible book.
