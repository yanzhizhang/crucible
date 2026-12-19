# Engine knobs (CRUCIBLE_* environment names)

The registry is `research/engine/cpp/knobs.hpp`; this table is a copy of it, one row per name, same order. At load the
engine stops (exit 3) on a `CRUCIBLE_*` name in its environment, or a K inside a `CRUCIBLE_VARIANTS` entry, that the
registry does not list. `CRUCIBLE_PARAM_CHECK=warn` prints the lines and goes on, `=off` skips the check (the same
switch as the config-key check in param_check.hpp). Unset = PM's behaviour everywhere; every grade runs with the defaults.

Kinds: infra (inputs, rows, checks), quirk (a PM behaviour reproduced by default; the knob turns it off or picks the old
form -- PM_QUIRKS.md), probe (a column still under investigation), trace (dumps), perf (no effect on any output),
python (read only by research/**.py; listed so the check passes them through).

| Name | Kind | Meaning |
|---|---|---|
| CRUCIBLE_RUNTIME_CONSTS | infra | private constants file of the decoded family (kept off git) |
| CRUCIBLE_PARAM_CHECK | infra | warn / off: relax the config-key check and this knob check |
| CRUCIBLE_IMPROVE | infra | name,... or all: PM_QUIRKS improvements on (unset = PM's behaviour) |
| CRUCIBLE_VARIANTS | infra | fam@tag:K=V[,K=V];...: extra instances of a family with knobs overridden |
| CRUCIBLE_UNHOLD | infra | 1: held families are output too (every grade sets it) |
| CRUCIBLE_ALLCOLS | infra | 1: every column, not only cols.txt's |
| CRUCIBLE_ROW_ALL | infra | 1: a row on every snapshot, not only the scored grid |
| CRUCIBLE_ROW_L1PX | probe | 1: a moved bid1 / ask1 price also makes a snapshot scored (refuted, kc4) |
| CRUCIBLE_ROW_DEDUP | infra | 1: one row per stock and second |
| CRUCIBLE_ROW_REF | probe | scored[,px][,lv]: the row rule compares a snapshot against the last SCORED snapshot instead of the previous one (px: also bid1 / ask1 price; lv: also any of the 10 levels) |
| CRUCIBLE_ROW_GRID | infra | 0..3: which clock the 3-second row grid is on |
| CRUCIBLE_NOSEED | infra | sid,...: these stocks start without carried state |
| CRUCIBLE_NOSEED_CHAN | infra | 1: with CRUCIBLE_NOSEED, the channel and band seeds too |
| CRUCIBLE_SEED_SCALE | infra | sid:ratio:key\|key*;...: scale a stock's carried keys |
| CRUCIBLE_DAY_RESET | infra | 1: only for grading against 224's .jz |
| CRUCIBLE_END_SNAP | infra | 1: the end-of-day cut applies to snapshots too |
| CRUCIBLE_BOOK_AHEAD | quirk | Default (cont, since 2026-12-12): on a trade-record fill PM drops the queue ahead of the named order in its own level (PM_QUIRKS 24), and, when the trade is in the continuous session (exchange 09:30:00-14:57:00) and prints at a price other than the order's resting price, also in the TRADE price's level (the whole level when the order is not in it; PM_QUIRKS 34). own: own level only (the old default, base1212l); off: no drop. Probes: px = own level only when the price differs; trade = trade level instead of own; both = both levels at any time (breaks the 09:30 auction prints); bo = the trade level only for a best-own maker (grades the same as cont on 7 days). |
| CRUCIBLE_BESTOWN_SNAP | probe | 1: a best-own (U) order takes its own side's best price from the latest snapshot (bid1 / ask1) instead of the book (002384 1201, 300122 1208: zzqo / zzuc break at a U sell the book priced a tick high); REFUTED 2026-12-12 (5.6-10.2M missed cells a day: the snapshot best is wrong for the bulk of U orders) |
| CRUCIBLE_MKT | probe | REFUTED 2026-12-12: defer 6.2-7.0M, touch 5.9-6.7M (QUIET barely changes either), phantom 3.3-3.7M, lazy 2.5-3.1M misses a day on 1201 / 1204 / 1208 vs 7-24k base; defer / touch move which limit orders are in the table when their cancels come, phantom / lazy shift later crosses from 09:30:03. PM's table, stats and crosses follow the full sweep; the exchange (not PM) rests ~1.1k counterparty-best remainders a day (MKTX: our sweep over-sweeps 99.5 % of the rested class). lazy: as phantom, but the remainder enters the levels only when a later trade record first names it (the stream's proof that it rests), at that trade's price, with that fill taken off; a cancel record first means it never shows. phantom: the order-time cross is the full sweep as today (order table, h2, all stats unchanged); what the order's own trade records leave unfilled, with no cancel record, rests at its last trade price in the price levels only (out of aos and the cancel stats). touch: a market order crosses only the opposite best level at arrival, the remainder is held as in defer (rests at its last trade price, the first level by default, unless a cancel record comes first); defer: a market order does not cross at arrival; its own trade records take the makers, and the remainder rests at its last trade price when the next unrelated record arrives, unless a cancel record for it comes first (stream-decidable counterparty-best; 002384 1201 12269882, 300122 1208 20408978) |
| CRUCIBLE_MKT_QUIET | probe | 1: with CRUCIBLE_MKT=defer / touch, a rested market-order remainder sits in the price levels (so own-best pricing sees it) but stays out of the rest-size sums (aos, zzuc) and the cancel stats (cx_*, zzaa / zzop / zzbo); both arms without it broke ~300k cells a column, consistent with PM not counting these orders |
| CRUCIBLE_REST_EDIT | probe | <no>:x or <no>:c[:qty], comma-separated: change how ONE order arrival is counted in the rest views (aff for zzqo / zzoe / zzyg, aos for zzuc), nothing else. x = its rest is not counted; c = a fully crossed order is counted as resting qty (default its order qty) at its price. Names the single record behind a one-off zzqo.c step (002384 1201 09:52:57, 300122 1208 11:12:03) |
| CRUCIBLE_ZZBS_B | quirk | Default since 2026-12-12: zzbs / zzbs2 b = log(P / D[argmax V]) whenever D[argmax V] != 0, even with no notional in any cell yet. guard = the old rule (a and b only with a nonzero least-traded cell). |
| CRUCIBLE_ZZBS_Y | quirk | Default since 2026-12-12: a trade-notional bin with no value (before the first trade) counts as 0 in the cell sums V. nan = the old NaN, which poisoned the argmin / argmax (601186 1209 zzbs2.b 1461 -> 0, all stocks 1631 -> 98; 1208 181 -> 100; nothing worse). |
| CRUCIBLE_ZZBO_NEG | probe | REFUTED 2026-12-12: every arm breaks zzbo.a (exact with the signed cbrt; negative sell-side ratios are common), so PM takes the signed cube root. pow, zero or abs: what zzbo does with a negative S / D before the cube root (default: signed cbrt). pow = pow(x, 1/3) = NaN, so that bin skips its Ema push; zero = 0; abs = cbrt(abs(x)). 300394 1209: the first bin with S_b < 0 is the first zzbo.c miss |
| CRUCIBLE_TRACE_MKT | trace | 1: one stderr MKTX line per market order order-time cross: levels crossed, qty taken, last price, remainder (honours CRUCIBLE_TRACE_SIDS) |
| CRUCIBLE_BOOK_PURGE | quirk | off / trade: the purge of emptied levels (PM_QUIRKS 22) |
| CRUCIBLE_END_SH | quirk | second of day: PM's Shanghai end-of-day cut (PM_QUIRKS 26) |
| CRUCIBLE_END_SZ | quirk | second of day: PM's Shenzhen end-of-day cut (PM_QUIRKS 26) |
| CRUCIBLE_EXR | quirk | 0: no ex-rights rescale of the carried state (PM_QUIRKS 27) |
| CRUCIBLE_EXR_CHAN | quirk | 0: the previous days' channel is not rescaled on an ex-rights day |
| CRUCIBLE_EXR_KEYS | quirk | patterns separated by a vertical bar: extra carried keys (exact or prefix*) the ex-rights rescale touches (a pattern may start with sq: for x r^2, log: for + log r, or logw: for + wgt x log r on the .sum of an Ema of log price) |
| CRUCIBLE_EXR_PREV | probe | rule,rule,... (exact or prefix*): on an ex-rights day also rescale the prev.bin Ema seeds of these rules (sum x r; the tagged 'c0' rules seed from prev.bin) |
| CRUCIBLE_ONE_SIDE | quirk | 0: the engine's old one-sided book handling (PM_QUIRKS 28) |
| CRUCIBLE_ZZHO | quirk | cx1 / mkt_cx1 / probes: zzho cancel handling. cx1: a cancel with no price pushes the old 1.0 instead of 0.9 (PM_QUIRKS 29). mkt_cx1: the cancel of a market order whose record carried a price > 0 pushes the old 1.0 instead of 0.9 (PM_QUIRKS 35; the default since 2026-12-12). |
| CRUCIBLE_SH_SEQ | probe | 0: ring_export keeps the receive order of SH L3 records of one exchange time (default: biz_index order) |
| CRUCIBLE_SNAP_HOLD | probe | <ms>,<sh / sz / all>[,first][,clk][,open] (open = only the snapshot stamped 09:30:00): ring_export moves a snapshot stamped X after the L3 records with exch < X+1 arriving within <ms> (first = stop at the first record with exch >= X+1; clk = the snapshot takes their clocks) |
| CRUCIBLE_L3_SHIFT | probe | <sh_ms>,<sz_ms>: ring_export moves the L3 records receive stamp by that many ms (signed, + = later) for the merge only; clocks unchanged |
| CRUCIBLE_PEEK | probe | <ms>,<sh / sz / all>: at a scored row X the outputs read a book that ran ahead over the L3 records with exch < X+1 arriving within <ms> (event hooks, clocks and the main book keep arrival order) |
| CRUCIBLE_RING_END | probe | <exch second of day>[:fam,...]: the morning bound of the zzyg / zzpz / zzwj ring_gate (default 41551 since 2026-12-13, re51a: 52,217 -> 40,971, 0 columns worse; the 11:31:30 and 11:32:30 lunch heartbeats both enter, PM_QUIRKS 36); 41401 REFUTED 2026-12-12 (breaks about 5 min after 13:00) |
| CRUCIBLE_OPEN_ROW | probe | <ms>[,all][,snap][,l3n=N] (trigger: default the first L3 record with exch >= 09:30:01; snap = only the next snapshot; l3n=N = after the stock's Nth L3 record): the row of the snapshot stamped 09:30:00 is computed just before the stock's first L3 record with exch >= 09:30:01 (or the next snapshot, or <ms>), while the snapshot itself is applied on arrival (SH only unless all) |
| CRUCIBLE_TABSEEK | quirk | local: every family seeks its prior-day tables on the local second (the old rule); exch:fam,... or exch:all replaces the list of families on the exchange second (default zzwa, zzal, zzxc, zzqo, zzts; zzdw, zzhi, zzfq, zzuc stay local) |
| CRUCIBLE_SNAPGATE | quirk | local: the zzht, zzeu, zzfe rings admit snapshots by the local second (the old rule); exch:eu,ht,fe picks which rings use the exchange second (default: all three) |
| CRUCIBLE_TIE | quirk | snap: a snapshot sorts before the tick records of its receive stamp (also read by export.py / lake.py) |
| CRUCIBLE_SZ_TIE | probe | NO EFFECT 2026-12-13: 7 days of rings have no same-ns L3 pairs of one stock; the grade moved 0 cells. all: SH trade / order records by biz_index as well. seq: SZ trade / order / cancel records of one stock with the same receive ns sort by ApplSeqNum instead of kind (trade first). 300394 1209 34342.1389: a trade sorted before its own order, whose arrival cross took the 100 shares again; one bid was 100 short until zzbo.c (2,881 cells), zzro / zzro2 and an 11-cell group read it |
| CRUCIBLE_H3 | quirk | DEFAULT net since 2026-12-13 (7 days: 55,901 -> 52,260, all on 1209: zzbo.c 2,881 -> 0, zzro2.c 227 -> 0, zzro.e 409 -> 98, the 11-cell group; 0 cells worse, golden15 kept); off restores base1212o. net (SZ records only, early cancels too; on SH it broke every day, 195.6M misses, because an SH taker's A record follows its own trades by design and carries only the remainder: on SH a trade before its order is normal, so neither netting nor a sequence re-sort may treat it as early): a fill or cancel that names an order not yet seen is remembered, and when that order arrives it crosses / rests only orderQty minus those fills (it does not re-take from the resting side). 300394 1209: a fill 954 ns ahead of its order, the only such record in 7 days of rings, left a bid 100 short (zzbo.c 2,881, zzro / zzro2, an 11-cell group) |
| CRUCIBLE_MKT_PRICED | probe | REFUTED 2026-12-13 (empty too: it breaks exactly like norest, zzaa.b / zzqo.c / zzuc.* ~2,800 on 1201 and 1202, so PM DOES rest the empty-side priced orders; the 000988 zzso miss is in zzso's mid helper). empty_all: as empty, zero-price market orders too (97 census 1201 / 1202 / 1209: with the opposite side empty the exchange cancels every market order at once, priced or not, never rests). empty: only a priced market order that finds the OPPOSITE SIDE EMPTY at arrival (nothing to cross; the exchange cancels its remainder at once whatever the subtype) does not rest. norest (REFUTED 2026-12-13: ~75 % of priced remainders rest and later trade as maker; 1201 / 1202 rose to ~19k / 18k, golden15 failed; quirk 35 is not subsumed): a market order whose record carries a price > 0 does not rest its remainder (it is not entered at the 1e6 / tick market price). 000002 1201 (zzho: PM's cancel of it finds nothing, PM_QUIRKS 35) and 000988 1202 (zzso: PM's post-order mid ignores it, ours read 1e6): both priced market buys at the limit with the ask side empty. If it holds, PM_QUIRKS 35's zzho rule follows from it (a cancel that finds nothing pushes 0.9) |
| CRUCIBLE_MKT_REST | probe | REFUTED 2026-12-13: record fixes zzso but breaks zzqo.e on every empty-side market buy (PM's zzqo weights it at 1e6, so PM's book holds it at 1e6 like ours); the fix is in zzso's mid (CRUCIBLE_ZZSO_MID). record or bottom: where a PRICED SZ market order's remainder rests after its cross. Ours: the market price (buy 1e6, sell 1 tick), i.e. the top of its own side, so a post-order mid reads it (000988 1202 zzso). record = its record price; bottom = the far end of its side (buy 1 tick, sell 1e6), out of every best / mid read. PM must rest it somewhere (MKT_PRICED refuted) |
| CRUCIBLE_ZZSO_MID | quirk | DEFAULT skipmkt since 2026-12-13 (1202 zzso 43 -> 0, nothing else moved, golden16 kept); first = the old first-level read. skipmkt: zzso's book mid takes each side's best past a level at the market price (a bid at 1e6, an ask at 1 tick), where a market order's remainder rests. 000988 1202: PM's book holds a priced market buy at 1e6 like ours (zzqo.e weights it there) but PM's zzso mid ignored it |
| CRUCIBLE_DECAY_T | probe | floor / ceil / round / floor1: the time the Ema read-out decays to |
| CRUCIBLE_ZZIE | probe | zzie probes (open) |
| CRUCIBLE_ZZXC | probe | zzxc probes (open: zzxc e / f) |
| CRUCIBLE_ZZPK_D | probe | pc: zzpk D on the pre close (open: zzpk [0x150]) |
| CRUCIBLE_ZZPK_PRE | probe | 1: zzpk pre-open handling (open) |
| CRUCIBLE_ZZPK_SEED | probe | all / nod / ema / 0: what zzpk restores from the .jz (open) |
| CRUCIBLE_ZZYJ | probe | prior / lunch: zzyj probes (open: the 11:30 row) |
| CRUCIBLE_ZZUC_DUMP | probe | 1: zzuc.a..c = day-so-far mean rested order size (both / asks / bids), d..f = sd |
| CRUCIBLE_AOS_GATE | probe | pm (default): the zzuc resting-size view (AOS) counts orders resting at local 09:30-11:30 / 13:00-14:57; day = always on; auction = also from 09:15; exch = the pm windows on the exchange second (ZZUG table dumps) |
| CRUCIBLE_AOS_SIZE | probe | rem (default): the zzuc resting-size view counts the remainder that rests; qty = the order's full size; all = qty, and fully crossed orders count too; lvl1 = qty less only its first-level cross; multi = qty when it crossed more than one level, else rem (ZZUG table dumps, SZ gap: PM sits ~35-45 % of the way from rem to qty) |
| CRUCIBLE_AOS_INT32 | quirk | 0 keeps the 64-bit sum; default 1: the zzuc resting-size sum (aos_s) wraps as an int32 at 2^31, as PM's does (000002 1201: zzuc.d wrong from 13:09 and .c / .f from 13:41, exactly where the sums cross 2^31) |
| CRUCIBLE_ZZFQ_DUMP | probe | 1: zzfq outputs = the raw V sums (ZZGW field candidates), no table / divisor |
| CRUCIBLE_ZZFQ_HL | probe | seconds: zzfq half-life for the ZZGW table dump (with ZZFQ_DUMP=1 only; PM's producer: 300); unset = the cfg zzfq.hl |
| CRUCIBLE_ZZHI_DUMP | probe | 1: zzhi a..f = raw mean / median resting size (both / asks / bids; ZZVC ab a b / ef e f), g..i = sd (ddof 0) over ALL resting orders of the side (ZZVC cd c d, solved 0930), j..l = p75 - p25 of the lvlId-level sizes (both / asks / bids); 2: g..i = sd over the lvlId levels only, j..l = order count n (both / asks / bids); 3: a..c sd over ALL resting orders, d..f sd over 2 x lvlId levels, g..i qty-weighted sd over lvlId levels, j..l n of a..c (each both / asks / bids), zzpp a..c = raw level order counts; rest 0 |
| CRUCIBLE_ZZWA_DUMP | probe | 1: zzwa a..d = ask_q / Q, bid_q / Q, ask_q / (fs - Q), bid_q / (fs - Q); e..k = ask_q, bid_q, Q, fs, ask amount, bid amount, A |
| CRUCIBLE_ZZAL_DUMP | probe | 1: zzal a..n = ask / bid resting amount, with sentinel levels, within +-10 % of pref, then tape vol_all amt_all vol_o amt_o vol_loc amt_loc vol amt, o..t = resting qty per side plain / with sentinels / in band (ZZAL an bn, ZZMS q n candidates) |
| CRUCIBLE_ZZDW_DUMP | probe | 1: zzdw = the raw total resting bid order count at the latest bin |
| CRUCIBLE_ZZIE_DUMP | probe | 1: zzie terms a / b / c = mean / median / sd of resting-order ages (s) in their levels, both sides pooled; 2: p25 / p50 / p75; 3: p10 / p90 / p95; 4 / 5 / 6: a / b / c = both sides / asks / bids (PM's table order) of the mean (4: ZZQI ab a b), the sd (5: cd c d) or a percentile (6: p90 = ZZQI m; CRUCIBLE_ZZIE_DUMP_Q sets another), local clock |
| CRUCIBLE_ZZIE_DUMP_Q | probe | the percentile (default 90) CRUCIBLE_ZZIE_DUMP=6 takes; 10 gives ZZQI s, 90 gives m |
| CRUCIBLE_ZZIE_DUMP_PIDX | probe | which order statistic dump 6 takes of n sorted ages: lower (default, floor(q (n - 1))), upper (ceil), rank (ceil(q n) - 1), interp (linear), floorn (floor(q n)), round (round(q (n - 1))) |
| CRUCIBLE_ZZQO_DUMP | probe | 1: zzqo.a = PM's dump value [0x148] (rested qty since the last output), b..f = 0 |
| CRUCIBLE_ZZQO_TRACE | trace | <sid>:<lsod0>:<lsod1>: one stderr line per order record of that stock in the local window (rested qty, zzqo.c day counts) |
| CRUCIBLE_ZZOR_GATE | probe | <exch second of day>: zzor counts order sizes from this exchange second instead of from trading clock >= 0 (the end stays t_max) |
| CRUCIBLE_ZZOR_EMPTY | quirk | nan: zzor with no order counted uses the NaN band (every order inside, output 0), the engine's old rule; default zero (mean 0, var 0: every resting order above) |
| CRUCIBLE_EMPTY_STATS | quirk | nan / zugss: the old empty-stats rule for zzor and zzyj when their own knob is unset; default zero |
| CRUCIBLE_ZZYJ_EMPTY | quirk | zugss: a zzyj live-band term with no weight yet uses ZZUG's band, the old rule; default the band 0 +- 0 |
| CRUCIBLE_ZZYJ_EMPTY0 | quirk | Default 1 since 2026-12-16: a zzyj live-band term (hl > 0) whose band has no weight yet writes 0 for all four outputs, the band-free "all" too. PM's 09:30:00 row is 0 for zzyj.d / zzyj2.a where the band 0 +- 0 gave the ages' imbalance (22-34 cells per day, one per stock); with it zzyj.d / zzyj2.a are exact on 1202 / 1208 / 1210 / 1211, golden kept. 0 = the band 0 +- 0 outputs. |
| CRUCIBLE_ZZYJ_AGE | quirk | clamp / exch / local (default): how zzyj ages an order that arrived during the break; unset = CRUCIBLE_BREAK_AGE |
| CRUCIBLE_ZZAG_AGE | quirk | clamp / exch / local (default): how zzag ages an order that arrived during the break; unset = CRUCIBLE_BREAK_AGE |
| CRUCIBLE_BREAK_AGE | quirk | clamp / exch / local (default): an order that arrived during the break is aged from its true local arrival (zzyj, zzag, zzie; PM does this, the clamp was the engine's); clamp = from 11:30:00.000, the engine's earlier rule |
| CRUCIBLE_ZZIE_AGE | quirk | clamp / exch / local (default): how zzie ages an order that arrived during the break; unset = CRUCIBLE_BREAK_AGE |
| CRUCIBLE_TRACE_OUT | trace | file: one line per Ema push of the traced families |
| CRUCIBLE_TRACE_SIDS | trace | sid,...: the stocks traced |
| CRUCIBLE_TRACE_NO | trace | no,...: a stderr line per fill / cancel of these order numbers (table, book, rem, h2) |
| CRUCIBLE_TRACE_UNMATCHED | trace | 1 or a price: a stderr line per fill whose number is in neither the order table nor h2 (price = only fills at it; CRUCIBLE_TRACE_SIDS limits the stocks) |
| CRUCIBLE_TRACE_XC | trace | <dir>: one line per arrival-cross take of every stock to <dir>/<pid>.xc: sid, aggressor no, maker no, price, qty taken, maker exch s, aggressor exch s, aggressor type, maker remainder BEFORE the take, aggressor order qty. Compared with the exchange trade records' makers, it gives the arrival-cross census (2026-12-13: 1.2-1.5 % of SZ crosses take a different maker set) |
| CRUCIBLE_TRACE_AOS | trace | <shares>: a stderr line per order that comes to rest with at least that many shares (sid, exchange second, number, price, qty, remainder, side, type); CRUCIBLE_TRACE_SIDS limits the stocks |
| CRUCIBLE_BOOK_DUMP | trace | sid:exch_sod,...: our top 10 levels per side at that stock's first snapshot >= the time (stderr) |
| CRUCIBLE_TRACE_PX | trace | all / price: book level trace |
| CRUCIBLE_TRACE_T0 | trace | trading clock: trace from |
| CRUCIBLE_TRACE_T1 | trace | trading clock: trace until |
| CRUCIBLE_ZZGH_BINS_T | trace | trading clock: dump zzgh's bins at the first output call at or after it |
| CRUCIBLE_ZZPP_DBG | trace | sid: zzhi / zzpp debug rows |
| CRUCIBLE_PROFILE | perf | 1: per-family time |
| CRUCIBLE_LAT | perf | 1: per-event latency |
| CRUCIBLE_PIN | perf | 1: pin worker threads |
| CRUCIBLE_PREFAULT | perf | 1: prefault the book and buffers |
| CRUCIBLE_FLAT_INC | perf | 0: rebuild the row's flat book in full (default: unchanged levels copied, same result) |
| CRUCIBLE_CHAN_ADJ | python | 0: lake.prev_channel leaves the bars unscaled |
| CRUCIBLE_CED_STORE | python | path of our research/ced store (<dataset>/date=YYYYMMDD/part.parquet): sod.py reads it instead of PM's CEDxr4d netCDF. Mapping (CED's read rule): sod/barra {D}_stats / _exp = barra_stats / barra_exp of the previous trading day; daily/{D}_SOD = daily_sod of D; daily/p{k}/{D}_SOD / _EOD = daily_sod / daily_eod k trading days before D; index/daily_eod/p{k} = index_eod k days before. The store's partitions are the calendar. Values must match PM's field for field (research/compare_ced.py) before a grade relies on it. 1min_src (ZZZL / ZZJA minutes) is not CED and still comes from the prod root |
| CRUCIBLE_EG_OPEN | python | 0 switches it off (default 1, since 2026-12-12: 601816 1204 zzeg 1756 -> 0, no other stock moves): run_cpp writes egopen.bin (lake.eg_open) and passes --eg-open: the day after an ex-date the zzeg channel opens at min / max(seed, yesterday's exchange high / low x r), PM's double adjustment |
| CRUCIBLE_ROW_FORCE | probe | <file of "sid exch_sod" lines, one per snapshot>: those snapshots are scored besides the row rule. Oracle for PM-only rows (PM_QUIRKS 21): 600519 1209 41110 is a PM-only row and the zzpz / zzwj misses start 3 s later |
| CRUCIBLE_EG_OPEN2 | quirk | default 1 (since 2026-12-13): the day after an ex-date zzeg2's channel (chan.bin) is widened (min / max) by the eg-open bar; 601816 1204 zzeg2 1,726 -> 119, 1209 and 1201 flat. 2 = replace: same on 1204 but 1201 zzeg2 10 -> 1,386 (base1213a), refuted. 0 = off |
| CRUCIBLE_ENGINE_BUILD | python | pyengine's build directory |
| CRUCIBLE_DUCKDB_MEM | python | duckdb memory limit |
| CRUCIBLE_DUCKDB_THREADS | python | duckdb threads |
| CRUCIBLE_EG_OPEN_SRC | python | snap (default) / ced / both: eg_open from two days of lake snapshots or from the CED EOD rows (lake.eg_open_ced); both = compute both, print the difference, use snap |
| CRUCIBLE_LAKE_CACHE | python | the lake's derived per-day cache dir (default <lake>_derived; keyed by input file stat); off = none |
| CRUCIBLE_FILL_THREADS | python | threads of lake._assemble (default 8; the same bytes as one thread) |
| CRUCIBLE_DUCKDB_TMP | python | duckdb temp directory |
| CRUCIBLE_DATA | python | data root |
| CRUCIBLE_SOURCE | python | market data source |
| CRUCIBLE_TRADING_DAYS | python | trading calendar file |
| CRUCIBLE_SHTCOMMON | python | shtcommon checkout |
| CRUCIBLE_BARRA_REPO | python | Barra files |
| CRUCIBLE_DB_USER | python | database user |
| CRUCIBLE_DB_PASSWORD | python | database password |
| CRUCIBLE_WIND_URL | python | Wind database URL |
| CRUCIBLE_JY_URL | python | JY database URL |
| CRUCIBLE_ZY_URL | python | ZY database URL |

`CRUCIBLE_HOB_FLAT` / `CRUCIBLE_HOB_NODE` are compile-time macros (`-D`), not environment names.

Probe knobs removed on 2026-12-10 (12b9805, 13f8c5f): 36 old-behaviour toggles and refuted probes; the list is in those
commits. A spec that still names a knob not in this table is stale.
