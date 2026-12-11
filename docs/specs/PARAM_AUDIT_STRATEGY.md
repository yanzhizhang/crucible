# run_s parameters: name -> meaning -> where our plugin reads it

State 2026-12-10. Our side: sht-demo branch `feat/run-s-pm` at 5815e72, `chrono/cpp/strategy_plugins/run_s/`
(`run_s.cpp`, `alg.hpp`, `live_es.hpp`); line numbers are of that commit. PM's side: the 2026-12-04 build. Who reads a
key in PM's binary, with which getter and in which section: docs/specs/RUN_S_PLUGINS.md section 4 (not repeated here).
The rules: docs/specs/RUN_S_ALG.md ("ALG", section numbers).

No config values are printed. Constants of PM's binary are. "pm" = `size_mode: "pm"` (PM's code: alg.hpp + live_es.hpp);
"fit" = `size_mode: "fit"` / `"bang"`, the earlier rule fitted on logs -- still the code's default, refuted by the
decode where the tables say so.

## Table 1 -- PM's config keys

| key (file) | meaning | PM when absent | run_s.cpp reads | pm uses | note |
|---|---|---|---|---|---|
| `date`, `univ`, `dataPath` (config2 root) | run day; universe; root of PM's daily files (index, ex, sid2symbol, stats/sod) | fails (no default) | :483-485 | logged only | the statistics come from `daily_csv` instead |
| `NumLevels` (root) | book depth of the plugin shell | fails | :486 | logged only | |
| `streams[i].type / src / depthLevel` (root) | data streams of the offline stack (SimDs) | fails / unknown | not read | no | chrono feeds the book |
| `trader.prod` | input guards: once-per-book dispatch, 5 s freshness, alpha-in-book-window, in-trading (ALG 6, 21) | off | :489 (root), :492 (`trader`, wins); default ON :147 | :852, :864 | default differs on purpose; PM ignores the root position |
| `trader.output_dir` | PM's output folder | fails | :498 | logged only | |
| `trader.depthLevel` | minimum depth for a book to be forwarded (ALG 21 book2msg) | fails | :497 | logged only | depth test NOT applied |
| `trader.sim_st` | start of the decision window (HHMMSSmmm; 0 = no lower gate beyond 09:30) | fails | :456 (root), :493 | :931; REQUIRED (:174) | |
| `trader.sim_et` | end of session: hours gate, `end` of the ramps and of the 60 / 30 s states | fails in AlgW (EE / PLTr have a default) | :457, :494 | :797, :931; REQUIRED | |
| `trader.cr` | cost rate -> Alg[80]: GTp cost (hs + cr) / 1.5, entry test cr + hs + lthr, ramp end -(cr + msr / 2) | fails | :495 | :835; REQUIRED | fit: logged only |
| `trader.ttHold` | order lifetime before the first auto-cancel, from its book's time | built-in 6.0 s | :496 | :796 (6.0 when absent) | in neither of PM's files |
| `trader.fan`, `trader.faw` | alpha source names and their weights in fa (GAlpha) | fails | not read | no | one source, weight 1.0 hard-coded (:958) |
| `trader.fac[i].alpha_name` | which signal stream feeds source i | fails | :502 / :505, first entry | logged only | signals are not filtered by name |
| `trader.fac[i].alpha_dur` | `dur`: width of the window in which an alpha belongs to a book (Check) | fails; absent from PM's files (PLUGINS 4, open) | :503 / :506, first entry | :847 (`pm_dur`), :857, :918; absent = 0 with a WARN (:818) | key-to-`dur` mapping ASSUMED; also used as Engine's aDur (the deferred-run delay), whose own key is unknown |
| `alg_cfg` | path of the sizing file | fails; absent from PM's files (open) | :487 (root), :499 | :238-239: else `sc.p3.json` beside the params file | |
| `alpha_alias`, `epoch_name`, `alpha_path` | pqAlpha, the offline parquet alpha loader | unknown | not read | no | chrono delivers signals |
| `ahubs[0].tqub` (sc.p3) | cap of the per-stock position limit poscst, shares (ALG 7) | fails | :514 | :840; REQUIRED | fit uses it as a daily traded-share cap (:526): refuted |
| `ahubs[0].nmvcst` | cap on the book's net market value; scales buys in cFtp (ALG 4) | fails | :515 | :831; REQUIRED | fit reads it as a cap on today's net fill value (:528): not PM's meaning |
| `ahubs[0].vpen` | inventory penalty until rvts (GTp risk price 2 vpen (vr / 3) mid; GVpen ramps it after) | fails | :513 | :964; REQUIRED | "bang" uses it as an abs(fa) cut (:577): not PM's meaning |
| `ahubs[0].rvts` | T: start of the threshold ramp and of the vpen ramp; the send gate's "before T" | fails | :518 | :798; REQUIRED | |
| `ahubs[0].adur` | how old (seconds, against the book's time) an alpha may be and still count in fa | fails | :517 | :958; REQUIRED | |
| `ahubs[0].asf` | scale on the alpha in cOrd (fs = fa asf): entry test and pending-against-signal test | 0 | :512 | :832; absent = 0 with a WARN (:792-795) | with 0 no state-0 order passes; fit keeps a non-zero fallback (:93) |
| `ahubs[0].tpub`, `ahubs[0].neg_nmvcst` | nothing: read by no code in PM's build | n/a | :516, :519 | logged only | dead keys |

REQUIRED: with `size_mode: "pm"` the eight keys PM reads without a default must be present (`kPmRequired`, :173-177;
`pm_keys_ok`, :774-788). For each missing one the plugin logs an ERROR, then `REFUSED TO START`, and `initialize()`
returns false (:255-258). A key counts as present anywhere this rewrite accepts it (root aliases included). The fit path
keeps built-in fallbacks for all of them.

## Table 2 -- run_s's own knobs (not PM keys; all at the root of the inline params or the params file)

| knob | run_s.cpp | path | PM's counterpart |
|---|---|---|---|
| `size_mode` | :469, default "fit" (:125) | selects fit / bang / pm | none |
| `daily_csv` | :481, loaded :799-814 | pm: per-stock `symbol,mb,vr,msr` | `<dataPath>/stats/sod/<D>.xr`; written by `research/pm_daily/run_s_daily.py` |
| `report_every_signals` | :480 | both: counter log interval | none |
| root aliases of `sim_st`, `sim_et`, `prod`, sc.p3 keys, `ahubs` | :456-457, :467-468, :489 | both | PM reads them only under `trader` / in sc.p3.json |
| `part` | :459 | fit | literal 0.15 / 0.85 (pm hard-codes them) |
| `ems_tau_s` | :460 | fit: e-folding time of one window | half-life 300 s decayed sum (ALG 20) |
| `lthr_a`, `lthr_b`, `open_free_ms` | :461-463 | fit: threshold a + b hs, 0 in the first minute | refuted: lthr is a time ramp, hs does not enter it (ALG 1) |
| `gap_frac`, `gap_min_lots` | :464-465 | fit: position cap from base | poscst = min(5 mb, tqub) (ALG 7) |
| `k_gap`, `k_alpha` | :470-471 | fit: size regression | GTp / cFtp / cOrd |
| `cross_k` | :472 | fit: cross / join price split | refuted: always the far touch (ALG 5) |
| `lot` | :475 | fit | roundBy(q, 100) literal |
| `cancel_ms`, `replace_ms`, `replace_mode` | :473-474, :476 | fit: cancel age, re-place chain | ttHold from the book's time; PM has no re-place rule, a new decision simply runs |
| `min_order_gap_ms` | :477 | fit: one decision per stock per interval | none: PM has no per-stock send interval (ALG 12) |
| `unwind_from` | :458 | fit: only gap-shrinking trades from here | liid 1 / 2 (last 60 / 30 s) |
| `max_book_age_ms`, `max_signal_lag_ms` | :478-479 | fit guards | literals 10 s (:946) and 5 s (:854) in pm |

## Table 3 -- PM's rules in our code

| rule (ALG section) | code |
|---|---|
| roundBy, onWins 5,000,000, oqWins 200 / 90,000 / 270,000 / 900,000 (2) | alg.hpp:18-31 |
| L = 0.09 literal; board flags 688 / 689 -> a0, 30 -> a1 (2, 7) | alg.hpp:39, :48-52 |
| poscst = trunc(max(0, min(roundBy(5 roundBy(mb, 10), 100), tqub))) (7) | alg.hpp:55-60; run_s.cpp:840 |
| [50] = 0.5 msr; [48] = vr (7, 10) | run_s.cpp:838-839 |
| GS half spread, GMid, hs = GS / mid, skip when either is 0 (19, 6 step 8) | alg.hpp:63-71; run_s.cpp:948-949 |
| TimeInt2SecSinceOpen 34200 / 41400 / 39600 / 54000 / 14400 (19) | alg.hpp:76-83 |
| x3 guard: NaN, inf, abs > 0.25 -> 0 (6 step 8) | alg.hpp:86-91 |
| hours gate 92999999 / 113000000 / 129999999 / sim_st / sim_et (6 step 2) | alg.hpp:94-98; run_s.cpp:929-931 |
| exchange epoch -> HHMMSSmmm as UTC + 8 h (EpochToExTimeInt: named, not read -- ASSUMED) | run_s.cpp:58, :67-70 |
| GTp (3) | alg.hpp:114-133 |
| cFtp (4) | alg.hpp:136-144 |
| order tail: far touch, touch size, multiple of 100 (5) | alg.hpp:147-161 |
| cOrd: pending against signal, winsdQty cut by asq, liid 3 / 1 / 2 / 0 branches, entry test (5) | alg.hpp:164-198 |
| GVpen (20) | alg.hpp:201-210; run_s.cpp:964 |
| EMS: half-life 300 s, ln 2, > 20 half-lives -> 0, abs < 1e-10 -> 0 (20) | alg.hpp:214-230 |
| MktVs / Estitp: HandleSpf, SyncP, Calc, SyncBs (20) | alg.hpp:234-274; run_s.cpp:973, :986 |
| onInnerMsg: 0.15 / 0.85 gate, asq < 0, last 60 s, 1e-6, liid, send gate, lthr ramp, STAR clamp 199 / 100,000 (1) | alg.hpp:303-345 |
| OnPosM, and the position_view mapping (11) | live_es.hpp:61-71; run_s.cpp:824-830 |
| PlaceExOrd booking at send; ttl = ttHold; order time = the book's time (15, 18) | live_es.hpp:74-90; run_s.cpp:979-985 |
| OnEOM: cumulative fill, statuses 3 / 4 (16) | live_es.hpp:15-16, :94-115; run_s.cpp:995, :1008 |
| OnECM: implied fill, cq shrunk, sell returns cq to asq (14) | live_es.hpp:119-147; run_s.cpp:1003 |
| OnFCM back-off 2 / 10 / 20 s (17) | live_es.hpp:151-160; run_s.cpp:418 |
| OnFOM: the sent quantity given back (13) | live_es.hpp:163-178; run_s.cpp:1006 |
| autoCxl once a second, strict age > ttl, after every market-data event (18) | live_es.hpp:183-193; run_s.cpp:920-923 |
| Check: 5 s freshness, alpha time in [t0 - 1e-5, t0 + dur + 1e-5] (21) | run_s.cpp:851-859 |
| toAlg: once per book (21) | run_s.cpp:862-867 |
| deferred run at book time + aDur, on the stock's current book (21) | run_s.cpp:871-882, :918 |
| signal2alpha: alpha time = md_recv_ts_ns; book2msg: book time = local_ts, hours on exchange_ts (21) | run_s.cpp:894-896, :907-909, :929 |
| sBook::Update: backwards book dropped; first positive pre-close; interval volume from 09:25, > 1e-6 (19) | run_s.cpp:933-943 |
| GEeMktVol = value cached at the last Update (20) | run_s.cpp:943, :960 |
| stale book: epoch - srcEpoch > 10 s, mapped to local_ts - exchange_ts (6 step 6; srcEpoch mapping ASSUMED) | run_s.cpp:946 |
| GAlpha, one source of weight 1 (2) | run_s.cpp:958 |
| after a hand-on: SyncP with the new pos + pp, our window += the order's quantity (1 step 17) | run_s.cpp:986-988 |
| the Alg order's seq goes with the order call (15) | run_s.cpp:979-980 |

Which of these a PM log has confirmed, and which no log row reaches: ALG section 9.

## Table 4 -- inputs that act like parameters

| input | what run_s (pm) does with it | open |
|---|---|---|
| `mb`, `vr`, `msr` per stock, daily (`daily_csv`) | poscst, GTp's risk price, the ramp end (run_s.cpp:836-841). No line for a stock: vr 0 and poscst 0, the target is clamped to 0 | the daily values' definition (docs/specs/STATIC_INPUTS.md); mb never checked against a log |
| which day's table | `run_s_daily.py --date D`: nanmedian of the last 22 daily files before D; `--check` compares with PM's table | stocks PM logs that are outside the HS300 table |
| position message (`on_position`, once per held or base symbol at boot) | pos = (yesterday - base) - frozen, pp = 0, asq = sellable - frozen; the stock's Alg is built here (:824-843). A second message for a stock is ignored (:827). A stock with no position message is never decided | `today_qty` is not in pos |
| asset message (`on_asset`) | ignored (:291); PM's decision has no cash input (nmvcst is the only money cap) | |
| alpha `prediction`, `md_recv_ts_ns`, `seq` | fa; the alpha's time for Check and for the adur age; passed back with the order (:894-896, :980) | Check's lower edge across two processes (docs/RUN_S.md section 5) |
| alpha `recv_ts_ns` / `md_ts_ns` | advance the stand-in wall clock only (:889-890) | |
| alpha `name` | not read: every signal of a symbol is the one source | PM selects by `alpha_name` |
| book (lv2) | stored per stock; local_ts = book time, exchange_ts = hours test, volume = interval volume, pre_close = reference price, level 1 = touch (:906-973) | cumulative amount / VWAP not used (PM feeds the window when the interval VWAP != 0) |
| order answers | fill -> OnEOM (cum = filled so far + this fill, status 0); canceled -> OnECM(canceled_qty); rejected -> OnFOM; filled -> OnEOM status 3; any cancel error -> OnFCM (:418, :992-1009) | PM's own mapping of host callbacks is in runS, not read |

## Gaps: PM rules not carried by `size_mode: "pm"`

| rule (ALG section) | state in run_s |
|---|---|
| prod: `book->IsInTrading()` false -> return (6 step 4, 20) | not applied; only the hours gate runs, so books after 15:00:00 up to sim_et are not cut by this test |
| a book with fewer levels than the configured depth is not sent (21) | not applied |
| OVld (2) | `inputs::ovld` exists (alg.hpp:283) and is never set false; in PM it fires only for an unknown stock |
| several alpha sources with weights; Check over every source (2, 21) | one source, weight 1 |
| Check (a), a value <= 0 -> false (PLUGINS 5) | no explicit test; a stock with no alpha yet fails the window test instead |
| status 4 (PTPC) ends an order in OnEOM (16) | never fed: fills pass status 0, the filled terminal report status 3; a cancelled terminal goes through OnECM |
| PlaceExOrd books pp / asq whatever place_order returns (15) | booked only when chrono returns an order idx != 0 (run_s.cpp:985); our volume window is still fed (:988) |
| Po: order id from a per-LiveEs counter, child id = id * 100 + 1; refusal for an unknown stock (12) | chrono's order idx is the id; no refusal path |
| "start-up is not complete" -> return (6 step 2) | not applied (chrono delivers positions before data) |
| MktVs GMV; per-stock filled totals read back (20, 16) | GMV not kept (the decision does not read it); filled totals kept, unread |
| wall clock = system_clock; TimerLoop thread; LiveEs mutex (18, 21) | the latest event time stands in (`pm_wall_`, run_s.cpp:1033); one thread, on purpose |
| is_alpha: decision log lines only when set; error line when a run without an alpha sends (1) | no flag; a deferred run may send, as in PM, without the error line |
| everything the later builds changed (PLUGINS 6) | not read, not implemented |

Stale text in the sht-demo worktree (not behaviour): README.md:7 still says the decision core is fitted, and :134 says a
stock without a daily line has "no position cap" (its poscst is 0: it cannot hold a position); the header comment of run_s.cpp (:3-32),
the comment at :114-118 and the start-up log line "PM keys read, not used yet" (:273) predate the pm path; the header of
alg.hpp (:6-8) lists as unread parts that are now in the same file.
