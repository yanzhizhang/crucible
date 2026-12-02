# ZZHO (cte::TermZZHO): engine spec decoded from the runtime (near-complete)

Sources: relay transcripts of 2026-11-30 (slot 2 0xedba0, first ~140 of 178 rows, compact). Slots 3 (58), 4 (193),
7 (181) not paged. Status: **partial**. Terms zzho, zzho2 (one output each in the model).

## Slot 2 (per order record; session windows)
side = BYTE rec+0x41 (1 / 0xff), order price p = rec+0x30. For the opposite side of the full-depth book (misc::ob,
[this+0xf8] → impl; 0x86dc0 / 0x86cc0 = best level of each map, 0x86d60 = next level):
- walk levels from the best price while the level price is within [0x158] .. [0x158] + [0x160] of it (cfg tick / band
  parameters) and compare with p; flag BYTE [0x168] = 1 when p reaches such a level (the order is marketable / crosses into
  the band of resting liquidity);
- then push (clk, flag-derived value) into the per-side rolling object: side 1 → [0x120], side 0xff → [0x108]
  (virtual push, as ZZUC's R objects).
Reading: per-side share (or rate) of incoming orders that are aggressive relative to the opposite touch.

## Slot 7 (rows 1-125, decoded)
Trading clock t (if t changed since [0x140]: stored). Each per-side object (R1 = [0x108] for side 0xff, R2 = [0x120] for
side 1) holds two decayed accumulators (value at +0x48 with time +0x50 / hl +0x38, and +0x78 with time +0x80 /
hl +0x68): each is decayed to now, v · exp(-ln2 · (t - t_i) / hl) (0 past 20 half-lives).
- S_side = decayed(+0x48) + decayed(+0x78) per object (rows 70-95: aggressive-flag sum plus total count, or numerator /
  denominator pair).
- out = (S1 - S2) / (S1 + S2) stored at [0x138] and written as the output (0 / NaN-guarded).
Reading: time-decayed imbalance between the two sides' aggressive-order activity.

## Open
1. Slots 3 / 4 (fills / cancels) effect on the accumulators; whether +0x48 / +0x78 are numerator / denominator (then
   S = ratio) or two activity sums (then S = sum) — rows 70-95 add them.
2. cfg meaning of [0x158] / [0x160].

## 97 listings 2026-12-03 (partial closure)
cfg: zzho.hl only (zzho2.hl). Band [0x158] / [0x160]: NOT cfg -- set in the ctor (0xf1142) from a universe-keyed default
(the ctor's "wrong univ name: {}" string, as ZZWJ); [0x168] = flag byte (0 at ctor).
Per-side object R (buy = [0x120], sell = [0x108]) carries three decayed counters: base +0x30 (hl +0x38, value +0x48,
time +0x50), base +0x60 (hl +0x68, value +0x78, time +0x80), base +0x90 (hl +0x98, value +0xa8, time +0xb0).
Slot 3 (trade, 0xec440, 75 instr): inside the session tod windows, side BYTE rec+0x50 == 1 -> R = [0x120], 0xff -> R =
[0x108]; clk = trading clock; tail call R+0x90 -> push(clk, 1.0) (K 17c3e0): a decayed TRADE COUNT per side.
Slot 4 (cancel, 0xed860): side rec+0x50, clk, the same opposite-book band walk as the order slot (best level 0x86cc0 /
0x86dc0, next 0x86d60, band [0x158] .. [0x158] + [0x160], flag [0x168]) and virtual pushes into the side object.
Slot 7 reads the +0x48 and +0x78 counters (orders-in-band / all orders as before); the +0x90 trade counter is not in the
decoded slot-7 rows -- re-check rows 70-95 for a third term. OPEN: slot 2 / 4 push targets (+0x30 vs +0x60) and values,
the band values for HS300.

## Formula-first block (97 listing 2026-12-03, slot 2 / 4 push sites)
Model columns: zzho, zzho2 (cfg hl each). Per side object R (sell [0x108], buy [0x120]) has three decayed counters:
  R+0x30 <- slot 2 (new order, inside the band walk): push(clk, K 17aa20) -- K value not yet printed (an order count if 1.0);
  R+0x60 <- slot 4 (cancel): after the band test (price - [0x158] vs [0x160], sets flag BYTE [0x168]) push(clk, v), v = a
           value saved at [rsp+8] (cancel qty or 1.0 -- OPEN);
  R+0x90 <- slot 3 (trade): push(clk, 1.0).
OUTPUT (slot 7): S_side = decayed(R+0x30 value +0x48) + decayed(R+0x60 value +0x78); out = (S_sell - S_buy) / (S_sell + S_buy)
  (R1 = [0x108] first; NaN-guarded), each decayed v * 2^(-(t - t_i) / hl), 0 past 20 half-lives. The +0x90 trade counter
  is not read by the decoded slot 7 rows.
INPUTS: runtime-only order book + band [0x158] / [0x160] (universe-keyed default, values OPEN).
OPEN (not chased): K 17aa20, slot-4 pushed value, band values, side order of S1 / S2.
K 17aa20 = NaN (97 rodata). Slot 2's push(clk, K 17aa20) pushes NaN into R+0x30 on that path: either a decay-only touch (if the
counter's push treats NaN as "advance time, add nothing", as 0x1329d0's NaN branch 0x132a98 may) or a default overwritten
on the band-walk path (0xede89 also loads it before jmp 0xedd63). OPEN -- check the R object's push for NaN handling.
Slot 4 (cancel) read (rows 60-180, 2026-12-03): side BYTE rec+0x50: 1 -> R = [0x120] (buy), 0xff -> R = [0x108] (sell).
Pushed value defaults to NaN (K 17aa20) and is set to 1.0 (K 17c3e0) only when the band test passes: walking the side's levels
from the best (0x86cc0 / 0x86dc0 best, 0x86d60 next) until the level price reaches the record's price, x - [0x158] <= [0x160]
(x = the walked position / distance; [0x158] = band start, [0x160] = band width; flag BYTE [0x168] = 1 when inside).
So R+0x60 = decayed count of cancels inside the band (NaN push = decay-only touch, to verify). Slot 2 is the same with R+0x30
(new orders inside the band). Band shape: offset + width in walked LEVELS or price distance from the best (OPEN) -- private
constants to fit.
BAND CONSTANTS (ctor 0xf1190..0xf11e0, facts): [0x160] = K 17c3e8 = 0.1 (8-byte load -> mov [rbp+0x160],rax at 0xf11b4);
movapd xmm0,[17c3e0] (16 bytes: 1.0, 0.1) -> movups [rbp+0x150] at 0xf11e0, so [0x150] = 1.0 and [0x158] = 0.1.
Band test x - [0x158] <= [0x160] therefore uses start 0.1, width 0.1 (units of x still UNREAD: walked distance in price vs levels);
[0x150] = 1.0 role UNREAD. No cfg / universe table involved (cfg has hl only).
