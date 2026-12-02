# ZZHK (cte::TermZZHK): skeleton

Sources: relay 2026-11-30 (slot 7 0xecac0, rows 1-70 of 567). Status: **partial**. One term (one model column).
Slot 7 only (stateless): before the open → 0. Walks the full-depth book (misc::ob, [this+0xf8]) on both sides with
0x89dc0 and three lambdas (invokers 0xed470 / 0xed5b0 / 0xed510) that fill per-side result structs on the stack
(levels, quantities, counts), then combines them (rows 70-567, not read).
Rows 70-532 (arithmetic view):
- Per side, the walk accumulates level sums on the stack: S8 / S10 / S18 / S20 / S28 (qty and count sums of each side
  within the band [best, best ± [0x100]]), tracking the max level qty (maxsd).
- Outputs (each NaN-guarded):
  out[0] = (S8 - S10) / (S8 + S10); out[1] = (S18 - S20) / (S18 + S20);
  out[2] = log(ratio of two level values), out[3] = log(…) (libm log at rows 372 / 395);
  out[4] = (S10 - S18) / (S10 + S18); out[5] = (S20 - S8) / (S20 + S8)  (cross-pair imbalances).
- Then two Emas are pushed with integer counts (Ema@0x108 ← r12d, Ema@0x138 ← ebp: e.g. level counts per side) and
  plt 0x1bd30 is applied to their means ([0x150]/[0x148], [0x120]/[0x118]) for further outputs.
Callbacks 0xed5b0 / 0xed640 (one per side): per walked level, count += 1 and append level+0x08 (qty) and level+0x00
(price) to two per-side vectors; the sums S8..S28 are then taken over those vectors.
Status: **partial** — output shapes known; which sums are qty vs count and the plt 0x1bd30 function open.

## Formula-first block (97 listing 2026-12-03, slot 7 0xecac0 rows 440-567 + store survey)
plt 0x1bd30 = round (symbolised in the 97 listing). cfg: zzhk.hl (both Emas), zzhk.lvlId (band / depth -> [0x100]).
Model column zzhk = out[0] (the term's first output; out[1..5] are stored at out+0x08..+0x28 and unused by the model).
OUTPUT: zzhk = (S8 - S10) / (S8 + S10)  (NaN / DBL_MAX -> 0), S8 / S10 = the bid-side / ask-side level sums (per-level qty,
  level+0x08, appended by callbacks 0xed5b0 / 0xed640; side order bid-first per the book walk -- verify sign).
STATE (stateful despite the "stateless" note above): per call the book walk counts levels per side within the band
  (r12d, ebp); Ema@0x108.push(clk, (double)r12d), Ema@0x138.push(clk, (double)ebp) (0x1329d0); then
  n1 = (int)round([0x150] / [0x148]), n2 = (int)round([0x120] / [0x118]) (EMA means of the level counts, rounded;
  weight 0 -> 0) and the sums S8..S28 are taken over the first n levels of each side (jump back to 0xecdbf / 0xed36b).
  So the depth used adapts to the EMA of the visible level count.
OPEN (not chased): the exact pairing n1 <-> side, S18 / S20 (counts or notional), whether the band test uses [0x100] in
  price ticks or levels, out[0] store row (stored without offset).
INPUTS: runtime-only (full-depth order book; cfg hl, lvlId).

## Confirm reads (97, 2026-12-03; 0x89dc0, callbacks 0xed5b0 / 0xed640, slot 7 rows 1-350) -- facts, supersede the block above
WALK 0x89dc0(ob, side, cb): side 0xff -> ask map [impl+0xf8], else bid map [impl+0x100]; starts at the best level ([map+0x38]),
calls cb(level) per level moving outward, stops when cb returns nonzero. ZZHK's callbacks (0xed5b0 / 0xed640) return 0 (never stop):
count += 1, push_back level qty (+0x08) and level price (+0x00) -> EVERY level of the side is visited (no band in the walk).
Slot 7: walk 1 side = 0xffffffff (ASK): count c_a [rsp+0x4c], qty vector [rsp+0xb0]; walk 2 side = 1 (BID): count c_b [rsp+0x48],
qty vector [rsp+0x90]. Counts clipped: if DWORD [0x168] > 0, c = min(c, [0x168]) (0xeccb6..0xecce0).
If double [0x100] > 0 (comisd 0 < [0x100], 0xecdab -> 0xed308): Ema@0x108.push(clk, (double) c_a), Ema@0x138.push(clk, (double) c_b);
  n_a = (int) round(Ema@0x108 mean), n_b = (int) round(Ema@0x138 mean) (0xed34b..0xed3d5; weight 0 -> 0), then back to the sums.
  Else n = the clipped counts directly.
Sums: S_ask = [rsp+0x8] = sum of the first n_a entries of the ASK qty vector; S_bid = [rsp+0x10] = sum of the first n_b entries of
the BID qty vector (0xece04..0xecec0).
OUTPUT zzhk = out[0] = (S_bid - S_ask) / (S_bid + S_ask)  (0xed07a..0xed0a7; stored at [[this+0x40]]). NOTE the sign: bid minus ask
(the earlier "(S8 - S10)" text had the operands unnamed). Qty = level qty (+0x08), so S is a quantity sum (not counts / notional).
OPEN (not needed for the model column): what [0x100] is (cfg hl of the Emas or a separate double), argmax scans (0xecd11..) for
other outputs.
CTOR BINDINGS (0xf1ff5..0xf2148, facts): double [0x100] = cfg 'hl' (2-char key via the cfg getter, stored 0xf206a) -> the EMA-depth
path runs when hl > 0; DWORD [0x168] = cfg 'lvlId' (key 0x17a38a, stored 0xf2148) -> counts clipped to lvlId when lvlId > 0.

## MODEL COLUMN IS zzhk.d = out[3] (facts, 97 2026-12-03; grade A shows the model column name "zzhk.d")
0x89970(ob) = best ASK price (map +0xf8; levels with price 1e-6 or qty 0 skipped), 0x89a50(ob) = best BID price (map +0x100), NaN when
empty. [rsp+0x28] = best ask (0xed019 / 0xed025).
argmax: over the BID qty vector [rsp+0x90..0x98] (all walked bid levels), maxsd with first-max-wins (cmova) -> index j_b (0xecd4f..
0xecda3); the same over the ASK qty vector [rsp+0xb0..] -> j_a (0xecd11..0xecd43).
out[3] = log(P_bid[j_b] / best_ask)   (xmm0 = [bid px vector + 8 j_b] at 0xed152, xmm2 = [rsp+0x28], divsd 0xed186, log 0xed193;
          skipped (out[3] stays 0) when either is NaN / not finite: 0xed158..0xed180); stored at out+0x18 (0xed1a2).
out[2] = log(P_ask[j_a] / X) (0xed0f9..0xed130; X loaded before 0xed0e2 -- most likely best bid; not needed for the model).
So zzhk.d = log(price of the largest-qty bid level / best ask). Depth / EMA-count rules above do not affect out[3] (argmax runs over
all walked levels).
