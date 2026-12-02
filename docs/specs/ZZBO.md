# ZZBO (cte::TermZZBO): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slots 2 / 3 / 4 complete, slot 7 0xcb0b0 first rows; compact).
Status: **complete** (2026-12-03). One term; the model uses zzbo.a and zzbo.c.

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

## Slot 5 (snapshot; rows 1-164 filtered)
- Binned sampler B@0x1e8.push(clk, ·) (0x133d50); work happens once per new bin (index DWORD [0x1e0]).
- Ema@0x198.push(clk, [0x1d8]) then [0x1d8] = 0 (the per-bin net added quantity of side 1 is reset each bin).
- Visible depth: walk the first nlvl = DWORD [0x1c8] levels of each side of misc::ob (0x86cc0 / 0x86dc0 best level,
  0x86d60 next level), summing level qty → D_1, D_2.
- x_2 = cbrt([0x1d0] / D_2) (cbrt = plt 0x1b4b0), and the same for side 1, pushed into the Emas read by slot 7
  (cube root of net added quantity relative to visible depth); [0x1d0] reset likewise.

## Open
1. Exact pairing Ema1 ↔ side and the depth side used as denominator (own vs opposite side).
2. Slot 5 (227 rows: snapshot) not paged: probably resets / anchors the sums to the visible book.

## Slot 5 exact (97 listing 2026-12-03, 0xcc180, 226 instr) -- closes open items 1 and 2
Gate: session tod windows; clk = trading clock; clk <= 0 -> skip unless BYTE [0x228].
B@0x1e8.push(clk, .) (0x133d50); the body runs only when the bin index ([0x208]) advanced past [0x1e0] (once per bin).
nlvl = DWORD [0x1c8] (cfg).
- nlvl > 0 (normal path):
  D_ask = sum of qty over the first nlvl ASK levels from the best (0x86cc0 = best ask level of misc::ob, 0x86d60 next);
  D_bid = the same over the first nlvl BID levels (0x86dc0).
  x1 = cbrt([0x1d0] / D_ask) if D_ask > 0 else 0;   x2 = cbrt([0x1d8] / D_bid) if D_bid > 0 else 0   (cbrt plt 0x1b4b0)
  Ema1@0x108.push(clk, x1);  Ema2@0x138.push(clk, x2);  then [0x1d0] = [0x1d8] = 0 (movups zero pair).
- nlvl == 0: the raw sums are pushed (no depth normalisation, no cbrt) when nonzero, each reset after its push (rare
  config; the 0x198 vs 0x138 target of the second push was not confirmed).
So with slots 2 / 3 / 4: [0x1d0] = SELL-side net added qty in the bin (new sell orders + ... - buy-initiated fills),
[0x1d8] = BUY-side. Outputs (slot 7): a = Ema1 mean = EMA of cbrt(sell net added / ask depth(nlvl)),
b = Ema2 mean = EMA of cbrt(buy net added / bid depth(nlvl)), c = a - b. Model: zzbo.a, zzbo.c.
Still to verify from slot 4: the cancel side mapping ("both side values branch to the same store").

## Slot 4 verified (97 listing 0xc9f50, 44 instr) and cfg
Cancel (side BYTE rec+0x50): side 1 AND side 0xff both jump to the same store: [0x1d8] -= rec+0x48. Sell cancels
therefore reduce the BUY-side sum, and [0x1d0] is never reduced by cancels (a PM quirk; reproduce it). Other side codes:
return. Session tod windows as in slot 5.
cfg keys (runtime_consts.tsv names): zzbo.hl (both Emas), zzbo.lvlId (nlvl = DWORD [0x1c8]), zzbo.blen (bin width).
