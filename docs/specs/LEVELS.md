# The snapshot level block L = [rec+0x48] -- layout (settled 2026-12-03 from three read consumers)

L = { int count @+0x00; vector<double> @+0x08; vector<double> @+0x20; vector<double> @+0x38; vector<double> @+0x50 }
(each vector: begin +0, end +8, cap +0x10; 10 levels used).

| offset | meaning  | evidence (all read, 97 listings) |
|---|---|---|
| +0x08 | ASK price, level 0 = best, ascending | ZZWJ slot 7 case split on it uses the ascending (ask) ladder test (levels below the old best) |
| +0x20 | BID price, level 0 = best, descending | ZZWJ slot 7 case split on it uses the descending (bid) ladder test (levels above the old best) |
| +0x38 | ASK qty  | paired with +0x08 in ZZWJ, ZZYG and ZZPZ walks |
| +0x50 | BID qty  | paired with +0x20 in ZZWJ, ZZYG and ZZPZ walks |

Slot-5 copy lines (member row <- L array), read:
- ZZWJ (0x12881f..0x128a63): [0x138] <- +0x08, [0x168] <- +0x38, [0x150] <- +0x20, [0x180] <- +0x50
  (CORRECTION: an earlier ZZWJ note had [0x150] <- +0x50 / [0x180] <- +0x20 from a swapped row register r8 / rdx; re-read at
  0x12881f mov rdx,[rcx+0x180]; 0x12882e mov r8,[rdx+rdi] -> r8 = row of [0x180]; 0x128836/0x128844 rdx = row of [0x150].)
- ZZPZ (0x105313..0x10559e): [0xf8] <- +0x08, [0x128] <- +0x38, [0x110] <- +0x20, [0x140] <- +0x50
- ZZYG (0x1310d7..0x131338): [0xf8] <- +0x08, [0x128] <- +0x38, [0x110] <- +0x20, [0x140] <- +0x50
So in ZZYG / ZZPZ: [0xf8] / [0x128] = ASK px / qty, [0x110] / [0x140] = BID px / qty. The "bid" / "ask" words in the ZZYG and
ZZPZ specs before this date are SWAPPED; their member offsets are right. Read every formula there by member offset:
- ZZYG: V[0x158] is filled from the [0xf8]/[0x128] (ASK) walk, V[0x170] from the [0x110]/[0x140] (BID) walk;
  x1 = (Up(V158) - Up(V170)) / (Up(V158) + Up(V170)) = (askUp - bidUp) / (askUp + bidUp);
  x2 = (Down(V170) - Down(V158)) / (...) = (bidDown - askDown) / (bidDown + askDown).
- ZZPZ: r / ind from V[0x158] = ASK, from V[0x170] = BID; out[2i] = (r_V170 - r_V158) / (r_V170 + r_V158) = (r_bid - r_ask) / (...);
  bank1 <- ind_V170 (BID), bank2 <- ind_V158 (ASK).
- ZZWJ: xmm4 = ASK step OFI (px +0x08, qty +0x38), xmm0 = BID step OFI (px +0x20, qty +0x50); out = (bidOFI - askOFI) / M. No PM quirk.
- ZZBS slot 5 P fallback (0xcbf17..): xmm5 = +0x08[0] = best ASK, xmm4 = +0x20[0] = best BID; comisd ask,bid; jb -> crossed path
  (ask < bid) uses rec+0x58; a normal book (ask >= bid, both valid) takes mid = 0.5 (ask + bid) (0xcc0c0). The ZZBS spec's
  "normal -> rec+0x58, crossed -> mid" is INVERTED; one side empty -> the other side's best stays as written.

## misc::hob book views per family (ctor dynamic_cast targets, 97 2026-12-03, facts)
- misc::hob::lvlPlain (typeinfo 0x1b52c8): ZZOW, ZZXT, ZZRO, ZZAL, ZZAG, ZZAA, ZZPP, ZZIE.
  Layout (update method 0x84120, read): +0x10 = ASK levels (ascending), +0x28 = BID levels (descending), level element 0x30 B:
  +0x00 price, +0x08 qty, +0x10 int order count. Best level first in both vectors.
- misc::hob::BOS (0x1b51f0): ZZHI.   misc::hob::AOS (0x1b5218): ZZUC.  (layouts not read yet)
- No cast found in the ctor window for ZZDW, ZZGH, ZZFB, ZZUI, ZZMH, ZZBO (they do not read a hob view there).
Consequences: ZZRO f0 = level +0 = PRICE, f1 = +8 = QTY (so SA = sum of prices, MA = sum(qty * px) / sum(px) as written in ZZRO.md --
the engine's guess f0 = qty is the opposite); side A (+0x10) = asks, B (+0x28) = bids for every lvlPlain family above
(ZZAL "side 1", ZZAG / ZZAA "side A", ZZPP "side A" questions: A = +0x10 = ASK).
