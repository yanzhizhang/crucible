# ZZKO (cte::TermZZKO): output (state partial)

Sources: relay 2026-11-30 (slot 7 0xf6d60, 81 rows); slot 3 (116 rows, trades) not paged. Status: **partial**.
Slot 7: zero before the open / outside the 5-s guard bands. V = [0x130] (Ema value), t0 = [0x138], hl = [0x120]:
out = V * exp(-ln2 * (t - t0) / hl) for 0 < (t - t0) / hl < 20, V when t <= t0, 0 beyond 20 half-lives.
Slot 3 (per trade; session windows; filtered read): 60-second bins (clk / 60, K 17af80 = 60.0). Running notional per side:
amount a = rec+0x38 * rec+0x40 (price * qty), side BYTE rec+0x50; [0x108] / [0x110] accumulate per side (a 16-byte
pair updated together). On each trade x = (S1 - S0) / (S1 + S0) (NaN / DBL_MAX masked) is clipped to
[K 17af70, K 17ca10] and pushed into Ema@0x118 with the trade's clock. So out = decayed EMA of the cumulative buy/sell
notional imbalance. Open: the two clip constants and whether the sums reset per 6-s bin.

## Corrections 2026-12-02
K 17af80 = 60.0: the bins are 60 s (not 6 s). Clip constants: K 17af70 = -3.0, K 17ca10 = 3.0 (x clipped to [-3, 3]).
cfg keys: type, fxs, hl. Open: whether the per-side sums reset per 60-s bin (slot 3).
