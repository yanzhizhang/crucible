# ZZWJ (cte::TermZZWJ)

Status: spec complete in the code read; one layout question open. One term; own slots 5 (snapshot) and 7 (outputs).
Model columns: zzwj.a, .b, .c, .d = out[0..3].

Source: vtable 0x1b4be8; slot 5 0x128790..0x128cbd, slot 7 0x129440..0x129c60, ctor 0x12d75c...

## Ctor
- The PM cfg entry for zzwj has only name / type. The ctor's only strings are "wrong univ name: {}" (0x179a8e) and the
  "{}.{}.{}" key format.
- Lookbacks L = int vector at [0xf8..0x108] (zero-initialised at 0x12d7bc), filled through a virtual cfg / default
  getter (call r15 at 0x12d8b3, key built by 0x161de0). The default list is 4 x int32 at rodata 0x17e720 (movdqa at
  0x12d827 -> 0x144da0). Private keys zzwj.lb.0 .. zzwj.lb.3 (outputs a..d in that order). This is the only literal-block
  load in the ctor besides the 2.0 constants.
- Ring size N = DWORD [0x110] = max(L) + 1 (loop 0x12ded0..0x12df05).
- For each lookback: 0x133a70(obj, esi = 0x3c = 60) appends a 0x38-byte rolling-window object to [0x118..0x128]
  (capacity 60, fixed, not the lookback). Outputs registered by name with 0xf16d0 and suffix chars 'a', 'b', ...
  (BYTE [rsp+0x4f] = 0x61, 0x62, ...). 0x1354c0 is a duplicate-name check (throws when found) on a sampler registry.

## Slot 5 (snapshot)
- time = rec+0x20; tod < 34199.99999 -> return, then the 41550 / afternoon tests (0x1287e6..0x128a1e): the ring write
  is gated by the session tod windows.
- c = DWORD [0x198] read at 0x128806; row c written; [0x198] = (c + 1) mod N at 0x128cb7 (end).
- Copy (level object L = [rec+0x48], 10 levels, zero-filled beyond the record's level count DWORD [L]):
  [0x138] row <- L+0x08, [0x168] row <- L+0x38, [0x180] row <- L+0x20, [0x150] row <- L+0x50.

## Slot 7 (outputs)
1. The output vector [this+0x40..0x48] is memset to 0. Session tod windows tested on slot 7's time argument
   (K 17a998 / 17a9a0 ...); outside -> return 0x129c60 with all outputs 0, no ring push.
2. r15 = K 174a08 = 0.0 (0x12950f): M's start value and the NaN / DBL_MAX replacement.
3. Per output k (index r14; L_k = DWORD [0xf8][k]; window object r12 = [0x118] + 0x38 k):
   now = (c + N - 1) mod N (0x12954e..0x129555; the latest written snapshot); then = (now - L_k + N) mod N
   (0x129555..0x12955e).
   ecx runs from then .. then + L_k; each iteration compares the consecutive pair (ecx mod N, (ecx+1) mod N)
   (0x129614..0x129631). So the sums run over the last L_k consecutive snapshot steps.
4. Per step (old = earlier row, new = later row), over levels j = 0..4 (equality = ucomisd ZF without PF; ordering =
   comisd ja / jbe):
   - xmm4 (compares [0x138] = L+0x08, adds [0x168] = L+0x38), ask convention:
     P_old[0] == P_new[0]: + (Q_new[0] - Q_old[0]);
     P_old[0] > P_new[0]: + Q_new[j] for new levels with P_new[j] < P_old[0]; at P_new[j] == P_old[0]:
     + (Q_new[j] - Q_old[0]);
     P_new[0] > P_old[0]: - Q_old[j] for old levels with P_old[j] < P_new[0]; at P_old[j] == P_new[0]:
     + (Q_new[0] - Q_old[j]).
   - xmm0 (compares [0x150] = L+0x50, adds [0x180] = L+0x20), bid convention:
     X_old[0] == X_new[0]: + (Y_new[0] - Y_old[0]);
     X_new[0] > X_old[0]: + Y_new[j] for new levels with X_new[j] > X_old[0]; at X_new[j] == X_old[0]:
     + (Y_new[j] - Y_old[0]);
     X_old[0] > X_new[0]: - Y_old[j] for old levels with X_old[j] > X_new[0]; at X_old[j] == X_new[0]:
     + (Y_new[0] - Y_old[j]).
5. v = |xmm4| + |xmm0| (0x1297dd / 0x1297e5 andpd abs, 0x1297ed addsd); NaN / > DBL_MAX -> skip (0x129c48).
6. Ring (cap 60): old = buf[cur]; buf[cur] = v; (sum, sumsq) += (v, v^2) - (old, old^2); count = min(count + 1, cap);
   cur = (cur + 1) mod cap (idiv). sum / sumsq are not read on the output path.
7. M = max(0.0, max over a copy of the ring) (maxsd loop 0x129900..; raw values, no abs).
8. out[k] = (xmm0 - xmm4) / M ([rsp+0x10] = xmm4, [rsp+8] = xmm0 saved at 0x12989e / 0x1298a4 and reloaded after the
   copy); NaN / |.| > DBL_MAX -> 0.0.

## Open
1. Layout of the rec+0x48 level arrays. These reads treat L+0x50 as a bid price and L+0x20 as a bid qty (L+0x08 /
   L+0x38 = ask px / ask qty), because ordering tests only make sense on prices. If another spec reads L+0x20 = bid px
   and L+0x50 = bid qty, one of the two is wrong; re-check before coding a "PM quirk".
