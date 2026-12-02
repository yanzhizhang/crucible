# ZZOE (cte::TermZZOE): output 

Sources: relay 2026-11-30 (slot 7 0xfe060, 90 rows); slot 2 (135 rows, orders) not paged. Status: **near-complete**.
Slot 7: zero before the open / outside the 5-s guard bands. V = [0x130], t0 = [0x138], hl = [0x120]:
V_now = V * exp(-ln2 * (t - t0) / hl) (0 at >= 20 half-lives; V when t <= t0); out = min(V_now, 5.0) when V_now > K 17cee0
(same cap as ZZRB).
Slot 2 (per order; session windows; decoded): side flag sil = (order side). The order price p = rec+0x38 is compared with
a reference price r from a time-gridded table (cursor DWORD [0x148] advanced along [0x158] to the order's clock; entry
fields +0x18 / +0x28 / +0x30 chosen by DWORD [0x108] (a cfg mode); r > 0 required). If 0 < r < p ... (p beyond r) and the
order's level-count gate DWORD [0x10c] passes, push x = +1.0 (side 1) or -1.0 (side 0xff, K 17a9c8) into the Ema@0x118
with the order's clock. So the Ema is a signed count rate of orders priced beyond the reference -- an aggressive-order
direction indicator, decayed to now and capped at 5 in slot 7.
Open: the reference table / field names behind [0x158] and DWORD [0x108] / [0x10c].

K 17cee0 = -5.0 (97 rodata, 2026-12-02): out = min(V_now, 5.0) when V_now > -5.0, i.e. effectively clip to [-5, 5].
