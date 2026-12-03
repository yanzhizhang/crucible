# ZZOW (cte::TermZZOW): engine spec decoded from the runtime (complete, cfg key of the mode byte to name)

Sources: relay 2026-11-30 (slot 7 0xfdd30, 34 rows); 97 listing 2026-12-02 slot 5 0xff310 (395 instr, rows 1-100 paged).
plt 0x1bc20 = log1p (R_X86_64_JUMP_SLOT log1p@GLIBC_2.2.5, GOT 0x1b7610). Status: **complete**; open only the cfg key
that sets BYTE [0x158] (read it from the ctor field binding).

## Slot 5 (snapshot)
Book: copies the level vectors of both sides into two temporaries (levels 0x30 bytes: +0 price, +8 qty, +0x10 int
order count). V_A = side at book+0x10 (bids), V_B = side at book+0x28 (asks), in book order (i = 1 is the best level).
Mode BYTE [0x158]:
- 0: S = sum_{i=1..n} count_i / i      (cvtsi2sd of level+0x10)
- 1: S = sum_{i=1..n} log1p(qty_i) / i  (level+8)
x = (S_B - S_A) / (S_A + S_B) = (S_ask - S_bid) / (S_bid + S_ask); Ema@0x128.push(clk, x) (tail 0x1329d0).
A side with no levels skips its loop (S = 0), so one empty side gives x = +-1; both empty -> 0/0 = NaN, which 0x1329d0
sends to its NaN branch 0x132a98 (not paged; check what the Ema does with NaN).
Another path (ff905..ff91b) pushes x = 0 into Ema@0x128 (the pre-open / empty-book branch).

## Slot 7 (output)
Zero before the open. out = [0x140] / [0x138] (Ema mean; 0 when the weight is 0).
Reading: EMA of a depth-weighted (1 / level) order-count (or log-qty) imbalance, positive when the ask side is heavier.
Caution: the A = bids / B = asks assignment follows the copy order (book+0x10 first); check the sign against the capture.
MODE BYTE READ (ctor 0xfed1f..0xfed66, 2026-12-03, facts): WORD [0x158] = 0 (0xfec1c); then BYTE [0x158] = (cfg 'dir' == "s")
(compare with the string at 0x17656f = "s", sete). cfg: zzow dir = "s" -> mode 1 = log1p(qty) / i; zzow2 dir = "ns" -> mode 0 =
order count / i. cfg keys read: 'ls', 'hl' (-> [0x150]), 'dir', 'name'.
BOOK WRAPPER TYPE (fact): ctor 0xfeb9b..0xfebb3: [this+0xf8] = dynamic_cast<misc::hob::lvlPlain*>(misc::hob::IOb*) (typeinfo 0x1b52c8
= N4misc3hob8lvlPlainE, source 0x1b5208 = N4misc3hob3IObE). So ZZOW's level vectors +0x10 / +0x28 are misc::hob::lvlPlain's.
lvlPlain SIDES READ (vtable 0x1b1b68, update method 0x84120, facts): per book record entry r12 (stride 0x20, from [impl+0xf0]+0xd8..0xe0):
side byte [r12+8] == 1 (BUY) -> jump 0x84407 -> level vector at +0x28 (binary search descending, comisd / ja); otherwise (SELL) -> level
vector at +0x10 (ascending). Level element 0x30 bytes: +0x00 price, +0x08 qty, +0x10 int order count (+ more).
=> lvlPlain +0x10 = ASK levels, +0x28 = BID levels (best first).
ZZOW CORRECTION: V_A = +0x10 = ASKS, V_B = +0x28 = BIDS, so x = (S_B - S_A) / (S_A + S_B) = (S_bid - S_ask) / (S_bid + S_ask)
(the earlier "A = bids" reading was inverted).
