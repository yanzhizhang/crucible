# ZZKO (cte::TermZZKO): output (state partial)

Sources: relay 2026-11-30 (slot 7 0xf6d60, 81 rows); slot 3 (116 rows, trades) not paged. Status: **partial**.
Slot 7: zero before the open / outside the 5-s guard bands. V = [0x130] (Ema value), t0 = [0x138], hl = [0x120]:
out = V · exp(-ln2 · (t - t0) / hl) for 0 < (t - t0) / hl < 20, V when t <= t0, 0 beyond 20 half-lives.
Open: what slot 3 pushes into the Ema (a trade-derived quantity).
