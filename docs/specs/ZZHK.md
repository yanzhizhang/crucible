# ZZHK (cte::TermZZHK)

Source: slot 7 0xecac0, book walk 0x89dc0, callbacks 0xed5b0 / 0xed640, best-price helpers 0x89970 / 0x89a50,
ctor 0xf1ff5..0xf2148.
Engine: families/zzhk.hpp (a and d built; b, c, e, f are NaN).
One term; outputs a..f; the model column is zzhk.d.
Config keys: hl -> double [0x100] (stored 0xf206a); lvlId -> DWORD [0x168] (key 0x17a38a, stored 0xf2148).
plt 0x1bd30 = round.

## Book walk
0x89dc0(ob, side, cb): side 0xff -> ask map [impl+0xf8], else bid map [impl+0x100]; starts at the best level
([map+0x38]), calls cb(level) per level moving outward, stops when cb returns nonzero. ZZHK's callbacks return 0, so
EVERY level of the side is visited: count += 1, push_back level qty (+0x08) and level price (+0x00).
0x89970(ob) = best ASK price (map +0xf8; levels with price 1e-6 or qty 0 skipped), 0x89a50(ob) = best BID price
(map +0x100); NaN when empty.

## Slot 7 (outputs)
Before the open -> 0. Walk 1 = ASK (side 0xffffffff): count c_a [rsp+0x4c], qty vector [rsp+0xb0]. Walk 2 = BID (side 1):
count c_b [rsp+0x48], qty vector [rsp+0x90]. Counts clipped: if lvlId > 0, c = min(c, lvlId) (0xeccb6..0xecce0).
If hl > 0 (0xecdab -> 0xed308): Ema@0x108.push(clk, (double) c_a), Ema@0x138.push(clk, (double) c_b) (0x1329d0);
n_a = (int) round(Ema@0x108 mean), n_b = (int) round(Ema@0x138 mean) (0xed34b..0xed3d5; weight 0 -> 0).
Else n = the clipped counts.
S_ask = [rsp+0x8] = sum of the first n_a entries of the ASK qty vector; S_bid = [rsp+0x10] = the same for BID with n_b
(0xece04..0xecec0).
- out[0] = (S_bid - S_ask) / (S_bid + S_ask) (0xed07a..0xed0a7; NaN / DBL_MAX -> 0; stored at [[this+0x40]]).
- argmax: over the BID qty vector (all walked levels), maxsd with first-max-wins (cmova) -> j_b (0xecd4f..0xecda3);
  over the ASK qty vector -> j_a (0xecd11..0xecd43).
- out[3] = log(P_bid[j_b] / best_ask) (best ask at [rsp+0x28], 0xed019 / 0xed025; bid px at 0xed152, divsd 0xed186,
  log 0xed193; skipped when either is NaN / not finite: 0xed158..0xed180); stored at out+0x18 (0xed1a2).
- out[2] = log(P_ask[j_a] / X) (0xed0f9..0xed130).
- out[1] = (S18 - S20) / (S18 + S20); out[4] = (S10 - S18) / (S10 + S18); out[5] = (S20 - S8) / (S20 + S8) over the
  stack sums S8..S28.
So zzhk.d = log(price of the largest-qty bid level / best ask). The depth / EMA-count rules do not affect out[3].

## PM quirks kept
One-sided book (PM_QUIRKS 28): when out[3] is skipped it keeps its previous value.

## Open (not needed for the model column)
1. X in out[2] (loaded before 0xed0e2; most likely the best bid).
2. Whether S18 / S20 / S28 are counts or notional; the exact forms of out[1], out[4], out[5].
