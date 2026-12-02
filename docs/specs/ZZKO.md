# ZZKO (cte::TermZZKO): engine spec decoded from the runtime (complete)

Sources: relay 2026-11-30 (slot 7 0xf6d60, 81 rows); 97 listing 2026-12-02 slot 3 0xf6850 (118 instr). Status: **complete**.
Slot 7: zero before the open / outside the 5-s guard bands. V = [0x130] (Ema value), t0 = [0x138], hl = [0x120]:
out = V * exp(-ln2 * (t - t0) / hl) for 0 < (t - t0) / hl < 20, V when t <= t0, 0 beyond 20 half-lives.
Slot 3 (per trade; session windows; filtered read): 60-second bins (clk / 60, K 17af80 = 60.0). Running notional per side:
amount a = rec+0x38 * rec+0x40 (price * qty), side BYTE rec+0x50; [0x108] / [0x110] accumulate per side (a 16-byte
pair updated together). On each trade x = (S1 - S0) / (S1 + S0) (NaN / DBL_MAX masked) is clipped to
[K 17af70, K 17ca10] and pushed into Ema@0x118 with the trade's clock. So out = decayed EMA of the cumulative buy/sell
notional imbalance. Open: the two clip constants and whether the sums reset per 6-s bin.

## Corrections 2026-12-02
K 17af80 = 60.0: the bins are 60 s (not 6 s). Clip constants: K 17af70 = -3.0, K 17ca10 = 3.0 (x clipped to [-3, 3]).
cfg keys: type, fxs, hl. fxs -> [0xf8] (seconds into the minute).

## Slot 3 exact (97 listing, supersedes the summary above)
1. Same tod windows as the other terms (K 17a998 / 17a9a0 / 17a9a8 / 17a9b0). clk = lunch-free clock from
   u = fmod(t, 86400) (K 17a980 / 988 / 990).
2. r = fmod(t, 60.0) (K 17af80). If r > fxs ([0xf8]): [0x108] = [0x110] = 0 (movups of a zero pair) and RETURN -- the
   trade is not counted and nothing is pushed.
   So only trades in the first fxs seconds of each minute are counted; the first trade after second fxs of a minute
   clears the sums (if no trade lands after fxs, the sums carry into the next minute).
3. a = rec+0x38 * rec+0x40. BYTE rec+0x50 == 1: S1 = [0x110] += a; == 0xff (-1): S0 = [0x108] += a; other: no add.
4. x = (S1 - S0) / (S1 + S0); NaN or |x| > DBL_MAX (K 174a10) -> 0; then clip to [-3, 3] (a no-op for finite x).
5. Ema@0x118.push(clk, x) (tail call 0x1329d0) -- on every counted trade, including side codes other than +-1.
