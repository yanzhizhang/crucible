# ZZAG (cte::TermZZAG)

Status: spec. Latest grade J (532d56c, 1202, before the side / clock fix below): zzag2.a exact .393, zzag.a .416.
Source: slot 7 0xc3c70..0xc44e9, lambda invokers 0xc2a40 / 0xc2c00 (managers 0xc2bc0 / 0xc2d80).
Stateless across records: only slot 7 has own code.

## Config
Two terms (zzag, zzag2). cfg lvlId -> DWORD [0x190] (< 0 = all levels, INT_MAX via cmovs). The model uses zzag2.a / c / e / f.
Book = [this+0xf8]: the per-order queue book. Side vectors at book+0x10 = ASKS and book+0x28 = BIDS; levels 0x30 bytes,
each holding an order vector (orders 0x20 bytes, order time at [+0x10]).

## Slot 7 (outputs a..f)
Args: first double -> 0x132aa0 (clk). clk <= 0 and BYTE [0x194] == 0 -> memset the six outputs to 0 (0xc429e).
Second double -> [rsp+0x38], captured by both lambdas. The band loop (0xc3f9d / 0xc404d) takes age from the first double ([rsp]).
Age = raw now - raw arrival = local wall seconds (lunch included); 0x132aa0 only gates the call.
Three stat blocks, each {min, max, mean, n, var, S2}, at 0x100 / 0x130 / 0x160, zeroed at every call (0xc3cc2..0xc3d33).
- lambda 0xc2a40 (all levels of book+0x10, asks): x = t2 - o[+0x10] -> blocks 0x100 and 0x130.
- lambda 0xc2c00 (all levels of book+0x28, bids): same x -> blocks 0x100 and 0x160.
Update (no weight): n += 1; mean = (1 - 1/n) mean + x / n; S2 += x^2; var = S2 / n - mean^2; min / max tracked.
So block 0x100 = all orders, 0x130 = asks, 0x160 = bids.
ss(v) = sign-preserving sqrt: v < 0 -> -sqrt(|v|); 0 -> 0.
Path select (0xc3ec1): ebx = lvlId; == 0 -> 0xc41c9; < 0 -> INT_MAX.
- lvlId == 0: out = (mean_0x100, ss(var_0x100), mean_0x130, ss(var_0x130), mean_0x160, ss(var_0x160)),
  i.e. (mean, sd) of order age for all, asks, bids.
- otherwise: sd = ss(var_0x100), lo = mean_0x100 - sd, hi = mean_0x100 + sd. Over the first lvlId levels of each side
  count orders: age > hi -> old, age < lo -> young, else mid (book+0x10: xmm4 / xmm9 / xmm8; book+0x28: xmm3 / xmm6 / xmm7).
  out[0] = (old_bids - old_asks) / (old_asks + old_bids), out[1] = the same for mid, out[2] = for young; 0 when both
  counts are 0. out[3..5] are not written on this path (stay 0).

## Engine
Walk asks first; (mean, sd) order = all, asks, bids; band imbalance = (bids - asks) / (...); age on the wall clock
recovered from the lunch-free clock (x <= 7200 -> x, else x + 5400).

## Open
1. The engine fix above (asks first, wall-clock age) has no grade recorded here.
