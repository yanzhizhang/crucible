# ZZAG (cte::TermZZAG)

Source: slot 7 0xc3c70..0xc44e9, lambda invokers 0xc2a40 / 0xc2c00 (managers 0xc2bc0 / 0xc2d80).
Engine: families/zzag.hpp.
Stateless across records: only slot 7 has own code.

## Config
Two terms (zzag, zzag2). Key lvlId -> DWORD [0x190] (< 0 = all levels, INT_MAX via cmovs).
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
So block 0x100 = all orders (asks walked first, then bids), 0x130 = asks, 0x160 = bids.
ss(v) = sign-preserving sqrt (0xc4326): v < 0 -> -sqrt(|v|); 0 -> 0.
Path select (0xc3ec1): ebx = lvlId; == 0 -> 0xc41c9; < 0 -> INT_MAX.
- lvlId == 0: out = (mean_0x100, ss(var_0x100), mean_0x130, ss(var_0x130), mean_0x160, ss(var_0x160)),
  i.e. (mean, sd) of order age for all, asks, bids.
- otherwise: sd = ss(var_0x100), lo = mean_0x100 - sd, hi = mean_0x100 + sd. Over the first lvlId levels of each side
  count orders: age > hi -> old, age < lo -> young, else mid (book+0x10: xmm4 / xmm9 / xmm8; book+0x28: xmm3 / xmm6 / xmm7).
  out[0] = (old_bids - old_asks) / (old_asks + old_bids), out[1] = the same for mid, out[2] = for young (0xc40be..);
  0 when both counts are 0. out[3..5] are not written on this path (stay 0).

## The two times (PM_QUIRKS 23)
Slot 7's two double arguments are two different clocks:
- the SECOND (captured by the two lambdas: the moments) is the row's LOCAL receive time;
- the FIRST (the 0x132aa0 gate, and the band loop's ages) is the snapshot's own EXCHANGE time.
An order's arrival time is local in both.
So the band (mean +- sd) is built from local-now ages, and the orders are counted against it with exchange-now ages,
shorter by the snapshot's receive lag.
On the band path the zero gate is also on the exchange clock (0 on the 09:30:00 row).

## Open
1. zzag.c misses a few rows in 10,000; cause not found.
