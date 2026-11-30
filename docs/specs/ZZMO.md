# ZZMO (cte::TermZZMO): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 7 0xf8490, 268 rows, compact listing). Status: **spec**; open points at the end.
One term zzmo (one output); stateless (slot 7 only). Book = misc::ob full-depth price book ([this+0xf8] → impl).

## Slot 7 (one output)
- Gate 0x1336f0(t) (session check); outside: out = 0.
- nlvl = DWORD [0x100] (<= 0 → out = 0). Age threshold A = [0x108] (cfg, seconds of trading clock).
- Walk the first nlvl levels of the ask map ([impl+0xf8], from the best price) and of the bid map ([impl+0x100]). For each
  level, iterate its orders (linked list via +0x38; order time o[+0x20], qty o[+0x8]):
  age = clk(now) - clk(o[+0x20]) (both through the trading clock, so lunch is excluded);
  total_side += qty; if age >= A: old_side += qty.
- out = (old_ask + old_bid) / (total_ask + total_bid)? — listing: ((Σ_old) - [rsp+0x30]) / Σ_all, with
  Σ_all = total_ask + total_bid ([rsp+0x30] + [rsp+0x38]); 0 when Σ_all = 0.
Reading: share of resting depth (within nlvl levels) that has rested at least A seconds; uses order-level timestamps.

## Open
1. Exact numerator: (old - x) / total with x = [rsp+0x30] (ask total) suggests out = (Σ_all_old_weighted - total_ask) / total,
   i.e. a signed form; confirm with the first 40 rows of the accumulation (which slot each sum uses).
2. cfg keys behind [0x100] / [0x108].
