# ZZHK (cte::TermZZHK): skeleton

Sources: relay 2026-11-30 (slot 7 0xecac0, rows 1-70 of 567). Status: **skeleton**. One term (one model column).
Slot 7 only (stateless): before the open → 0. Walks the full-depth book (misc::ob, [this+0xf8]) on both sides with
0x89dc0 and three lambdas (invokers 0xed470 / 0xed5b0 / 0xed510) that fill per-side result structs on the stack
(levels, quantities, counts), then combines them (rows 70-567, not read).
Open: everything after the book walks; read the three lambdas and the combination.
