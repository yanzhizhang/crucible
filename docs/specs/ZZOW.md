# ZZOW (cte::TermZZOW): output (state partial)

Sources: relay 2026-11-30 (slot 7 0xfdd30, 34 rows); slot 5 (393 rows) not paged. Status: **partial**.
Slot 7: zero before the open. out = [0x140] / [0x138] (Ema mean; 0 when the weight [0x138] is 0).
Slot 5 (snapshot; filtered read): two temporary vectors are filled from the book levels of each side (pairs of
(int count at level-0x30, level index)); per side S = Σ count_i / i (counts weighted by 1 / level distance, via
cvtsi2sd / divsd), and also per-level terms through plt 0x1bc20 (a libm function; likely log1p or pow). The pushed
value is x = (S_a - S_b) / (S_a + S_b), Ema@….push(clk, x), so out = EMA of a distance-weighted order-count
imbalance. Open: plt 0x1bc20's name and the side order.
