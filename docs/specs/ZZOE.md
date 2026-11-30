# ZZOE (cte::TermZZOE): output (state partial)

Sources: relay 2026-11-30 (slot 7 0xfe060, 90 rows); slot 2 (135 rows, orders) not paged. Status: **partial**.
Slot 7: zero before the open / outside the 5-s guard bands. V = [0x130], t0 = [0x138], hl = [0x120]:
V_now = V · exp(-ln2 · (t - t0) / hl) (0 at >= 20 half-lives; V when t <= t0); out = min(V_now, 5.0) when V_now > K 17cee0
(same cap as ZZRB).
Open: what slot 2 (orders) pushes into the Ema.
