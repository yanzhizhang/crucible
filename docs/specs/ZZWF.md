# ZZWF (cte::TermZZWF): output (state partial)

Sources: relay 2026-11-30 (slot 7 0x123b50, 90 rows); slot 3 (486 rows, trades) not paged. Status: **partial**.
Slot 7: zero before the open / outside the 5-s guard bands. V = [0x138], t0 = [0x130], hl = [0x120]:
V_now = V · exp(-ln2 · (t - t0) / hl) (0 at >= 20 half-lives, V when t <= t0); out = min(V_now, 5.0) when
V_now > K 17cee0 (the same capped decayed-EMA output as ZZRB / ZZOE).
Open: slot 3 (what trade-derived value the Ema receives).
