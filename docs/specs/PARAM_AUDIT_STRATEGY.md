# run_s parameter audit: PM's strategy vs our plugin

Read-only inventory, 2026-12-09. Sources:

- sht-demo, branch `feat/run-s-pm` (read with `git show`), `chrono/cpp/strategy_plugins/run_s/`: `README.md`, `alg.hpp`,
  `live_es.hpp`, `run_s.cpp`, `config2_HS300.example.json`, `sc.p3.example.json`. Line numbers below are of those blobs.
- crucible, branch `feat/pm-repro`: `docs/specs/RUN_S_ALG.md` ("ALG" below, section numbers as in the file),
  `docs/specs/STATIC_INPUTS.md` ("STATIC"), `research/pm_daily/run_s_daily.py`. Where ALG does not name the getter of a
  key, `docs/specs/RUN_S_PLUGINS.md` section 5 ("PLUGINS 5", the key audit of the same 2026-12-04 build) is quoted.

Conventions: values that come only from PM's private config files are NOT printed (the example files hold placeholders
and are not treated as real); where run_s carries such a value as a built-in fallback the line is cited instead.
Constants read from PM's binary are printed. "pm path" = `size_mode: "pm"` (alg.hpp + live_es.hpp); "fit path" = the
default `size_mode: "fit"` / `"bang"` (the earlier rule fitted on logs).

Short answer to "every parameter, one to one?": the pm path carries every constant ALG states for the 2026-12-04 build's
decision and order handling, and every sizing key. Not one to one: the alpha source list (`fan` / `faw`, more than one
`fac`), the depth test, the in-trading test, two defaults (`asf`, `prod`), the alpha-duration key (assumed), and
everything the LATEST PM build changed (unread). See Gaps.

## Table 1 -- config keys

Flags: EX = in an example file but never read by run_s; MISS = read by PM per the spec, not read / not used by run_s;
OURS = read by run_s, not a PM key; DEF = default differs between spec and run_s; LOG = run_s reads it and only logs it.

| # | PM key (file) | read by PM per spec? | PM default when absent | read by run_s? (file:line), name | controls | flags |
|---|---|---|---|---|---|---|
| 1 | `date` (config2, root) | yes, runS::initialize GetString (PLUGINS 5; not in ALG) | none (getter without default) | run_s.cpp:454 `date`; logged :255 | the run day (names PM's daily files) | LOG |
| 2 | `univ` (config2, root) | yes, qTrader ctor GetString (PLUGINS 5) | none | run_s.cpp:455 `univ`; logged | universe name | LOG |
| 3 | `dataPath` (config2, root) | yes, qTrader ctor GetString (PLUGINS 5, 10) | none | run_s.cpp:456 `data_path`; logged | root of PM's daily files (index, ex, sid2symbol, stats/sod) | LOG; run_s takes the statistics from `daily_csv` instead |
| 4 | `NumLevels` (config2, root) | yes, runS::initialize GetInt64 (PLUGINS 5) | none | run_s.cpp:457 `num_levels`; logged | book depth of the plugin shell | LOG |
| 5 | `streams[i].type` (config2, root) | yes, SimDs ctor (PLUGINS 5); latest build no longer names it (PLUGINS 7) | none | not read | data-stream kind | EX |
| 6 | `streams[i].src` (config2) | getter "not resolved" (PLUGINS 5) | unknown | not read | data-stream source | EX |
| 7 | `streams[i].depthLevel` (config2) | getter "not resolved" (PLUGINS 5) | unknown | not read | stream depth | EX |
| 8 | `trader.prod` (config2) | yes, qTrader ctor GetBoolWithDefault; gates of ALG 6 step 4, ALG 21 (toAlg, Check) | false ("consistent with a default of false (inferred)", PLUGINS 4) | run_s.cpp:460 (root) and :463 (`trader`, wins); default true at :147 | input guards: once-per-book dispatch, 5 s freshness, alpha-belongs-to-book, in-trading | DEF (PM off, run_s on, on purpose); run_s also accepts the root position PM ignores |
| 9 | `trader.output_dir` (config2) | yes, EE / eSys / PLTr / loadCfgs GetString (PLUGINS 5) | none | run_s.cpp:469 `output_dir`; logged | PM's output folder | LOG |
| 10 | `trader.depthLevel` (config2) | yes, GetInt64 (PLUGINS 5); ALG 21: "A book with fewer levels than the configured depth is not sent at all" | none | run_s.cpp:468 `depth_level`; logged | minimum book depth for a book to be forwarded | LOG; MISS (the depth test is not applied) |
| 11 | `trader.sim_st` (config2) | yes, AlgW::loadCfgs GetInt64; ALG 6 step 2 | none | run_s.cpp:426 (root), :464 (`trader`); fallback at :88 | start of the decision window (HHMMSSmmm; 0 = no lower gate beyond 09:30) | run_s has a fallback where PM has none |
| 12 | `trader.sim_et` (config2) | yes, GetInt64 in AlgW::loadCfgs, GetInt64WithDefault in EE / PLTr; ALG 6 step 2 and "Times" | AlgW: none; EE / PLTr: a default whose value is not read | run_s.cpp:427, :465; fallback at :89; used :746, :881 | end of the session: hours gate, `end` of the ramp, of GVpen, of the 60 / 30 s states | run_s has a fallback where PM's Alg read has none |
| 13 | `trader.cr` (config2) | yes, AlgW::loadCfgs GetFloat64 -> Alg[80] (ALG 7) | none | run_s.cpp:466 `cr`; NaN when absent -> 0 with a WARN (:767, :785) | cost rate: GTp cost (hs + cr) / 1.5, entry test cr + hs + lthr, ramp end -(cr + msr / 2) | DEF (PM would fail on a missing key; run_s runs with 0) |
| 14 | `trader.ttHold` (neither file: default only) | yes, LiveEs ctor GetFloat64WithDefault (ALG 18) | 6.0 s ("read with the built-in default 6.0") | run_s.cpp:467 `tt_hold`; 6.0 at :745 and live_es.hpp:199 | order lifetime before the first auto-cancel, counted from the book it was decided on | same default |
| 15 | `trader.fan` (config2) | yes, qAlpEngine ctor GetListOfString (PLUGINS 5); the sources of GAlpha (ALG 2) | none | not read | alpha source names | EX; MISS (one source hard-coded, run_s.cpp:908) |
| 16 | `trader.faw` (config2) | yes, GetListOfFloat64 (PLUGINS 5); the weights of GAlpha (ALG 2) | none | not read | weight of each alpha source in fa | EX; MISS (weight 1.0 hard-coded, run_s.cpp:908) |
| 17 | `trader.fac[i].alpha_name` (config2) | yes, qAlpEngine / pqAlpha GetString (PLUGINS 5) | none | run_s.cpp:473 / :476, first entry only; logged | which signal stream feeds source i | LOG; signals are not filtered by name |
| 18 | `trader.fac[i].alpha_dur` (example file only; absent from both of PM's real files per PLUGINS 5) | yes, qAlpEngine ctor GetFloat64 "no default"; ALG 21 `dur` (per source) -- "Open: the config keys behind dur (per source) and aDur" | none; how PM runs without it is open (PLUGINS 5) | run_s.cpp:474 / :477 `alpha_dur`, first entry only; NaN -> 0 (:797) with a WARN (:768) | width of the window in which an alpha belongs to a book (Check); in run_s also the deferred-run delay | key-to-`dur` mapping ASSUMED; PM takes the largest over sources (run_s.cpp:795 comment), run_s the first |
| 19 | `aDur` of Engine (key unknown; neither file) | yes, ALG 21 ("queue a deferred re-run at msg[18] + aDur") | unknown: key open (ALG 21) | no own key: `pm_dur()` = `alpha_dur` (run_s.cpp:797, :868) | delay of the run without an alpha | MISS as a separate key; ASSUMED equal to #18 |
| 20 | `alg_cfg` (neither file) | yes, AlgW::loadCfgs GetString "no default" (PLUGINS 5) | none; how PM finds sc.p3.json without it is open | run_s.cpp:458 (root), :470 (`trader`); else `sc.p3.json` beside the params file (:226) | path of the sizing file | run_s adds a fallback path |
| 21 | `alpha_alias`, `epoch_name`, `alpha_path` (neither file) | pqAlpha ctor, getter "not resolved" (PLUGINS 5); gone in the latest build | unknown | not read | PM's file-based alpha loader | MISS (not needed: chrono delivers signals) |
| 22 | `ahubs[0].tqub` (sc.p3) | yes, sol::Alg ctor GetInt64 -> [68] (ALG 2, 7) | none | run_s.cpp:485; fallback at :112; pm use :790 | cap of the per-stock position limit poscst (shares) | fit path uses it as a daily traded-share cap (:497), which ALG 7 refutes |
| 23 | `ahubs[0].nmvcst` (sc.p3) | yes, GetFloat64 -> [70] (ALG 2, 4) | none | run_s.cpp:486; fallback at :113; pm use :781 | cap on the book's net market value; scales buys in cFtp | fit path reads it as an abs cap on today's net fill value (:499); `nmvcst_pm` (:163) is declared and never used |
| 24 | `ahubs[0].tpub` (sc.p3) | NO: "read by no code in PM's build" (PLUGINS 5) | n/a | run_s.cpp:487; logged :251 | nothing | LOG (dead key on both sides) |
| 25 | `ahubs[0].adur` (sc.p3) | yes, GetFloat64 -> [60] (ALG 2 GAlpha) | none | run_s.cpp:488; fallback at :120; pm use :908 | how old (seconds, against the book's time) an alpha may be and still count in fa | README key table says "logged"; the code uses it |
| 26 | `ahubs[0].vpen` (sc.p3) | yes, GetFloat64 -> [98], PosClzer (ALG 2, 20) | none | run_s.cpp:484; fallback at :108; pm use :914 | inventory penalty until rvts (risk price 2 x vpen x vr / 3 x mid in GTp) | fit path "bang" uses it as an abs(fa) cut (:548), not PM's meaning |
| 27 | `ahubs[0].rvts` (sc.p3) | yes, GetInt64 -> [88] via TimeInt2SecSinceOpen (ALG 2) | none | run_s.cpp:489; fallback at :121; pm use :747 | T: start of the threshold ramp and of the vpen ramp; the send gate's "before T" | README key table says "logged"; the code uses it |
| 28 | `ahubs[0].asf` (sc.p3) | yes, GetFloat64WithDefault -> [90] (ALG 2) | 0 ("asf" -> [90] (default 0)) | run_s.cpp:430 (root), :483; default at :93 is non-zero; pm use :782 | scale on the alpha in cOrd (fs = fa x asf): the entry test and the pending-against-signal test | DEF: PM 0 (no state-0 order ever passes fs > 0 / < 0), run_s a non-zero fallback (alg.hpp:36 itself keeps 0) |
| 29 | `ahubs[0].neg_nmvcst` (sc.p3) | NO: read by no code (PLUGINS 5, which spells it `neg_mmvcst`) | n/a | run_s.cpp:490; logged :251 | nothing | LOG (dead key) |
| 30 | -- (run_s only) `size_mode` | no | -- | run_s.cpp:440; default "fit" (:125) | which decision path runs: fit / bang / pm | OURS |
| 31 | -- `daily_csv` | no (PM: `<dataPath>/stats/sod/<D>.xr`, PLUGINS 10) | -- | run_s.cpp:452, loaded :748-766 | file of per-stock mb / vr / msr | OURS (stand-in for PM's file) |
| 32 | -- `unwind_from` | no | -- | run_s.cpp:428; default :90 | fit path: from here only gap-shrinking trades | OURS; unused by pm path |
| 33 | -- `part` | no (PM: literal 0.15, ALG 1 step 4) | -- | run_s.cpp:429; default 0.15 (:92) | fit path participation share | OURS; pm path hard-codes 0.15 / 0.85 |
| 34 | -- `ems_tau_s` | no (PM: literal span 300, half-life, ALG 2 / 20) | -- | run_s.cpp:431; default 60 (:94), an e-folding time | fit path volume-window decay | OURS; DEF vs PM's 300 s half-life; unused by pm path |
| 35 | -- `lthr_a`, `lthr_b` | no | -- | run_s.cpp:432-433; defaults :96-97 (fitted on logs) | fit path entry threshold a + b x hs | OURS; ALG 1 "What this settles" refutes the form (hs does not enter lthr) |
| 36 | -- `open_free_ms` | no | -- | run_s.cpp:434; default 60000 (:98) | fit path: lthr = 0 in the first minute | OURS |
| 37 | -- `gap_frac`, `gap_min_lots` | no (PM: poscst = min(5 x mb, tqub)) | -- | run_s.cpp:435-436; defaults :101-102 | fit path position cap as a fraction of base | OURS (marked GUESS in the code) |
| 38 | -- `k_gap`, `k_alpha` | no | -- | run_s.cpp:441-442; defaults :126-127 | fit path size regression | OURS |
| 39 | -- `cross_k` | no (PM: always the far touch, ALG 5) | -- | run_s.cpp:443; default :130 | fit path cross / join price split | OURS; refuted by ALG 5 |
| 40 | -- `lot` | no (PM: roundBy(q, 100) literal) | -- | run_s.cpp:446; default 100 (:132) | fit path lot size | OURS; pm path hard-codes 100 |
| 41 | -- `cancel_ms` | no (PM: ttHold, default 6.0 s) | -- | run_s.cpp:447; default 5300 (:133) | fit path order age before cancel | OURS; DEF vs PM's 6.0 s |
| 42 | -- `replace_ms`, `replace_mode` | no (ALG has no re-place rule: a new decision simply runs) | -- | run_s.cpp:444-445; defaults :134, :139 | fit path re-place after a cancel | OURS |
| 43 | -- `min_order_gap_ms` | no (ALG 12: PM has no per-stock send interval) | -- | run_s.cpp:448; default 3000 (:140) | fit path: one decision per stock per interval | OURS (GUESS) |
| 44 | -- `max_book_age_ms` | no (PM: literal 10 s, ALG 6 step 6) | -- | run_s.cpp:449; default 10000 (:142) | fit path stale-book cut | OURS; pm path hard-codes 10.0 (:896) |
| 45 | -- `max_signal_lag_ms` | no (PM: literal 5 s, ALG 21 Check) | -- | run_s.cpp:450; default 5000 (:148) | fit path signal clock-gap guard | OURS; pm path hard-codes 5.0 (:804) |
| 46 | -- `report_every_signals` | no | -- | run_s.cpp:451; default 300 (:149) | counter log interval (both paths) | OURS |
| 47 | -- root-level copies of `sim_st`, `sim_et`, `prod`, `asf`, `vpen`, `tqub`, `nmvcst`, `tpub`, `adur`, `rvts`, `neg_nmvcst`, and `ahubs` inside the params file | no: PM reads them only under `trader` / in sc.p3.json | -- | run_s.cpp:426-439, :460 | convenience aliases | OURS; later sources override (inline params, params file, sc.p3.json) |

47 rows.

## Table 2 -- hard-coded in PM's binary (no config key)

Evidence words are ALG's own. "read in full" = the function was read completely; "checked" = ALG 9 / 10 against PM's
decision log of one day; "not exercised" = ALG 9: no log row reaches it.

| # | value / rule | what it is | plugin file:line | ALG section | evidence status |
|---|---|---|---|---|---|
| 1 | floor(x / n) x n | roundBy | alg.hpp:18 | 2 | read in full |
| 2 | 5,000,000 | onWins: notional cap per order | alg.hpp:21 | 2 | read in full; quantity formula checked on 3 orders (9) |
| 3 | under 200 -> 0; over 90,000 -> 90,000 | oqWins on a STAR stock | alg.hpp:26-27 | 2, 7 | read in full; not exercised |
| 4 | 270,000 | oqWins cap, ChiNext | alg.hpp:29 | 2, 7 | read in full; not exercised |
| 5 | 900,000 | oqWins cap, other boards | alg.hpp:30 | 2 | read in full; not exercised |
| 6 | 0.09 | L: move from the previous close beyond which a position against it is state liid 3 | alg.hpp:39, :321 | 2 ("the literal 0.09"), 1 step 10 | read in full; liid 3 not exercised |
| 7 | code starts 688 / 689 -> a0; else starts 30 -> a1 | board flags | alg.hpp:48-52 | 7 (AlgW::describeSid) | read ("the only writers of the two bytes") |
| 8 | poscst = trunc(max(0, min(roundBy(5 x roundBy(mb, 10), 100), tqub))); 0 when not finite | position cap: 5 x mb | alg.hpp:55-60 | 7 (loadDaily, setPosLimit) | read; the clamp at poscst not exercised |
| 9 | 0.5 x msr | [50], the msr part of the ramp end | run_s.cpp:789; alg.hpp:40, :329 | 7, 10 | read; checked: solved value = 0.998 x (0.5 x msr), "within the jitter of the log's time stamp" |
| 10 | (ask - bid) / 2 when both > 0, else 0 | GS: the HALF spread | alg.hpp:63 | 19 | read |
| 11 | (ask + bid) / 2, else the one side present, else 0 | GMid | alg.hpp:66-68 | 19 | read |
| 12 | hs = GS / mid; skip when GS == 0 or mid == 0 | relative half spread; no decision on a locked / one-sided book | alg.hpp:71; run_s.cpp:899 | 6 step 8 | read in full |
| 13 | 34200 / 41400 / 39600 / 54000 / 14400 | TimeInt2SecSinceOpen: lunch removed, 0 before 09:30, 14400 after 15:00 | alg.hpp:76-83 | 19 | read (ALG 10 still lists "whether TimeInt2SecSinceOpen removes lunch" as open from the log side; ALG 19 answers it from the code) |
| 14 | abs(x3) > 0.25, NaN, inf -> 0 | guard on the move from the reference price | alg.hpp:86-91 | 6 step 8 | read in full |
| 15 | exT <= 92999999; 113000000 < exT <= 129999999; exT > sim_et; sim_st > 0 and sim_st > exT | time-of-day gates of the caller | alg.hpp:94-98; run_s.cpp:881 | 6 step 2 | read in full |
| 16 | hs / 1.5, cr / 1.5, vr / 3, 2 x vpen | GTp: cost and risk price of the no-trade band | alg.hpp:115-123 | 3 | read in full; checked bit-equal (12 buy rows via the implied cr, 10 sell rows) |
| 17 | clamp to +-poscst; move at most asq (buys: asq - cpos) | GTp clamps | alg.hpp:126-131 | 3 | read in full; "not exercised: the clamps at +-poscst and by asq" |
| 18 | buys only: nmv > nmvcst -> 0; else scale by ((nmvcst - nmv) - sp) / bp when bp + sp > nmvcst - nmv | cFtp | alg.hpp:136-144 | 4 | read in full; scaling not exercised |
| 19 | price = far touch (buy at ask, sell at bid), no tick offset; qty <= touch size; multiple of 100 | order tail of cOrd | alg.hpp:147-160 | 5 | read in full; side / price / qty checked on 3 orders; touch-size cap not exercised |
| 20 | no order when 0 > pp x fs | a pending order against the signal blocks | alg.hpp:167 | 5 | read in full |
| 21 | if p > executp: winsdQty = min(winsdQty, asq) | sell-side participation cut by asq | alg.hpp:169 | 5 | read in full; checked on the 3 orders |
| 22 | liid 3 branch (flatten against a move), liid 1 / 2 branches (close against-signal positions; liid 2 flattens) | end-of-day and adverse-move orders | alg.hpp:170-192 | 5 | read in full; liid 1 / 2 / 3 not exercised |
| 23 | abs(fa x asf) >= (cr + hs) + lthr | state-0 entry test | alg.hpp:193 | 5, 7 | read in full; send-or-not checked on 20 rows |
| 24 | (1 - s) x vpen + s x 0.001, s = sqrt(min((now - T) / (end - T), 1)) | GVpen: afternoon ramp of the penalty to 0.001 | alg.hpp:201-209 | 20 | read |
| 25 | span 300 s as a HALF-LIFE; ln 2 = 0.6931471805599453; more than 20 half-lives -> 0; abs(S) < 1e-10 -> 0; time never goes back; sum never normalised | EMS: both volume windows | alg.hpp:214-230 | 2 (AEeMktVol(aIdx, 300), EMS({300})), 20 | read |
| 26 | 0.15 and 0.85 | participation gate and winsdQty = (0.15 x mkt - ours) / 0.85; return when mkt == 0 | alg.hpp:306-309 | 1 step 4 | read in full |
| 27 | asq < 0 -> return | position gate | alg.hpp:312 | 1 step 5 | read in full |
| 28 | now > end - 60 -> target 0, GTp not called | last 60 s | alg.hpp:316 | 1 step 7 | read in full; not exercised |
| 29 | abs(tp - cpos) > 1e-6 | tolerance before cFtp | alg.hpp:318 | 1 step 9 | read in full |
| 30 | 30 s / 60 s before end -> liid 2 / 1 | end-of-day states | alg.hpp:322-323 | 1 step 10 | read in full; not exercised |
| 31 | liid <= 0 and executp == cpos and now <= T -> no order | send gate | alg.hpp:326 | 1 step 11 | read in full; checked (20 rows) |
| 32 | lthr = 0 x (1 - frac) + (-frac) x (cr + [50]), frac = (now - T) / (end - T) | threshold ramp: start value literal 0, end -(cr + msr / 2) | alg.hpp:327-331 | 1 step 12, 7 | read in full; "the ramp's slope" not solvable from the log (9); ratio constant over the afternoon (10) |
| 33 | qty <= 199 -> no order; qty > 100,000 -> 100,000, only with [a0] | onInnerMsg clamp (STAR) | alg.hpp:335-342 | 1 step 15 | read in full; not exercised |
| 34 | status 3 ("F") or 4 ("PTPC"), or filled + cancelled >= sent | what ends an order in the fill handler | live_es.hpp:15-16, :112-113 | 16 | read in full |
| 35 | 6.0 s | ttHold built-in | live_es.hpp:199; run_s.cpp:745 | 18 | read ("read with the built-in default 6.0") |
| 36 | reserve > 0 reduces target / current / avl (floor 0); pos = current - target; pp += open; asq += avl on EVERY message | OnPosM | live_es.hpp:61-71 | 11 | read in full |
| 37 | current = yesterday_qty - base_qty, avl = sellable_qty, reserve = frozen_qty, target 0, open 0 | position_view -> PosM mapping | run_s.cpp:779-780 | 11 | read |
| 38 | buy: pp += q; sell: pp -= q and asq -= q; ttl = ttHold; order time = the book's time | PlaceExOrd booking at send | live_es.hpp:74-90; run_s.cpp:935 | 15, 18 | read in full |
| 39 | cumQty > sent -> sent; d = cumQty - filled; d <= 0 returns BEFORE the erase test | OnEOM (fill from the cumulative quantity) | live_es.hpp:94-115 | 16 | read in full |
| 40 | implied fill when sent - cq > filled; cq shrunk when sent - cq < filled; sell returns cq to asq | OnECM | live_es.hpp:119-147 | 14 | read in full |
| 41 | ttl += 2 while fails <= 9, += 10 while <= 19, += 20 after; in-flight cleared | OnFCM back-off | live_es.hpp:151-160 | 17 | read in full |
| 42 | returns the quantity SENT (not the remainder); sell returns it to asq | OnFOM | live_es.hpp:163-178 | 13 | read in full |
| 43 | at most once per 1 s (now - last sweep >= 1); cancel when (now - order time) > ttl (strict) and no cancel in flight | autoCxl / cancelExOrd | live_es.hpp:182-193 | 18 | read in full |
| 44 | autoCxl after EVERY market-data event, never without one | where the sweep is called | run_s.cpp:870-873 | 18 | read |
| 45 | abs(wall clock - t0) > 5 s -> no dispatch (prod) | Check: book freshness | run_s.cpp:804 | 21 | read |
| 46 | alpha time in [t0 - 1e-5, t0 + dur + 1e-5] (prod) | Check: alpha belongs to the book | run_s.cpp:805-807 | 21 | read; the key behind dur open |
| 47 | book time not above the last dispatched + 1e-5 -> dropped (prod) | toAlg: once per book | run_s.cpp:814 | 21 | read |
| 48 | due = book time + aDur; run on the stock's CURRENT book if nothing newer was dispatched, is_alpha = 0 | deferred run | run_s.cpp:821-832, :868 | 21 | read; the key behind aDur open; the timer's consumer was first "not read yet", then read at the end of 21 |
| 49 | a book going backwards in time or in cumulative volume is dropped | sBook::Update | run_s.cpp:883-884 | 19 | read in full |
| 50 | first positive pre-close of the day, set once | reference price of x3 / liid 3 | run_s.cpp:889 | 19 | read in full |
| 51 | interval volume only from 09:25:00 and when the increase is above 1e-6 | feed of the market-volume window | run_s.cpp:891 | 19, 6 step 5 | read in full (PM tests the interval VWAP != 0; run_s tests the volume increase) |
| 52 | GEeMktVol = value cached at the last Update, NOT decayed to now | market window read | run_s.cpp:893, :910 | 20 | read |
| 53 | book epoch - srcEpoch > 10 s -> skip | stale-book gate | run_s.cpp:896 | 6 step 6 | read in full; run_s maps it to local_ts - exchange_ts (the mapping of srcEpoch is not stated in ALG) |
| 54 | fa = sum of weight x value over sources with adur > book time - alpha time | GAlpha | run_s.cpp:908 (one source, weight 1.0) | 2 | read in full; run_s simplified |
| 55 | our window += the order's quantity at the hand-on (sent, not filled) | EMS update | run_s.cpp:938 | 1 step 17 | read in full |
| 56 | SyncP before the decision and again after a hand-on; HandleSpf(mid) before the Alg; Calc(tp) | net-value bookkeeping (MktVs / Estitp) | alg.hpp:234-274, :313, :317; run_s.cpp:923, :936 | 20, 1 steps 6 / 9 / 17 | read; "Open: the Estitp / MktVs constructors" (21) |
| 57 | alpha time = signal.md_recv_ts_ns / 1e9; book time = lv2.local_ts / 1e9; hours test on lv2.exchange_ts | the two converters | run_s.cpp:845, :857-859, :879 | 21 | read |
| 58 | the Alg order's seq goes with the order call | PlaceExOrd -> place_order | run_s.cpp:929-930 | 15 | read in full |
| 59 | UTC + 8 h | exchange epoch -> HHMMSSmmm (PM EpochToExTimeInt) | run_s.cpp:58, :67-70 | 6 step 1 (named, not read) | assumed (ours) |

59 rows.

Stated in ALG as a fixed rule and NOT implemented by the plugin:

| # | rule | ALG section | state in run_s |
|---|---|---|---|
| a | prod: `book->IsInTrading()` false -> return; data::InTrading = exchange time in (09:29:59.999, 11:30:00.000] or (12:59:59.999, 15:00:00.000] | 6 step 4, 20 | not applied (README stand-in table); only the hours gate of step 2 runs, so books after 15:00:00 up to sim_et are not cut by this test |
| b | a book with fewer levels than the configured depth is not sent | 21 (book2msg) | not applied; `depthLevel` only logged |
| c | OVld: no decision while the alpha's time is older than that of the last refused hand-on ([c0]) | 2, 12 | `inputs::ovld` exists (alg.hpp:283) and is never set by run_s.cpp (always true). In PM it fires only for an unknown stock |
| d | several alpha sources with weights (fan / faw / fac list), Check over "every alpha source" | 2, 21 | one source, weight 1 |
| e | status 4 (PTPC) ends an order in OnEOM | 16 | the constant exists; run_s.cpp:945 always passes status 0 for fills and :958 status 3 for a filled terminal report, so 4 is never fed (the cancelled terminal goes through OnECM instead) |
| f | Po: order id from a per-LiveEs counter, child id = id x 100 + 1; refusal for a stock not in the universe | 12 | chrono's order idx is the id; no refusal path. No effect on decisions |
| g | "start-up is not complete" -> return | 6 step 2 | not applied (chrono delivers positions before data) |
| h | OnECM "the order's cancelled quantity += cq" | 14 | live_es.hpp:139 assigns (`o.c_q = cq`); same result because the record is erased |
| i | MktVs GMV (gross value), per-stock filled totals read back | 20, 16 | GMV not kept (nothing in the decision reads it); filled totals kept, unread |
| j | wall clock = system_clock; TimerLoop on its own thread; LiveEs under a mutex | 18, 21 | the latest event time stands in (run_s.cpp:980); one thread (on purpose) |
| k | is_alpha flag: decision log lines only when set; error line when an order comes out of a run without an alpha | 1 steps 3 / 8 / 14 / 17 | no flag; a deferred run may send an order, as in PM, without the error line |
| l | the three new early exits of onInnerMsg and the changed prod gating of the LATEST build | not in ALG (PLUGINS 7, 9) | not read, not implemented: run_s copies the 2026-12-04 build |

## Table 3 -- inputs that act like parameters

| # | input | who produces it | what run_s does with it | unknown / open |
|---|---|---|---|---|
| 1 | `mb` (per stock, daily) | PM: `<dataPath>/stats/sod/<D>.xr` via GlobalConfig sid2mb = ZZDS samplerS `mb` of the table dated D-1 = median over the 22 trading days up to D-1 of the daily ZZDS sampler.nc's 15:00 row (STATIC 0). Ours: `run_s_daily.py --date D` -> `daily_csv` | pm path: poscst = min(roundBy(5 x roundBy(mb, 10), 100), tqub) (run_s.cpp:790). No line for a stock -> poscst 0 -> the target is clamped to 0 | the DAILY value's definition (STATIC: "ms, msr, mb, vr, o are open"), so the script needs PM's daily files; which variable Lmb reads from the .xr (PLUGINS 10); mb itself was not checked against the log (only vr and msr were, ALG 10) |
| 2 | `vr` | same table, field `vr` | Alg[48]: risk price 2 x vpen x (vr / 3) x mid in GTp; vr <= 0 -> no alpha move (run_s.cpp:788) | daily definition open ("a per-stock variance-like daily value"). Checked: bit-equal to the D-1 table on 11 stocks (ALG 10) |
| 3 | `msr` | same table, field `msr` | Alg[50] = 0.5 x msr: the ramp ends at -(cr + msr / 2) (run_s.cpp:789) | daily definition open; checked only to 0.998 x within time jitter, on one stock |
| 4 | which day's table | sod tree: `sod/<D>` is a link to `<D-1>`; the window D-22 .. D-1 includes D-1 itself; a missing stock-day is skipped; mean of the two middle days | `run_s_daily.py`: last 22 daily files before D (`WINDOW = 22`), nanmedian; `--check` compares with PM's table; stops when fewer than 22 files unless `--allow-short` | stocks PM logs that are not in the HS300 table: where their vr / msr / mb come from (ALG 10 open) |
| 5 | position message (`on_position`, once per held or base symbol at boot) | chrono's strategy sub-account (holding csv); PM: runS::on_position -> PosM -> LiveEs::OnPosM | pm path: pos = (yesterday - base) - frozen, pp = 0, asq = sellable - frozen (run_s.cpp:779); the Alg of the stock is built here; a second message for a stock is ignored (:777; PM would add asq again). A stock with no position message is never decided | whether PM's asq equals the sellable of its start-up line (PLUGINS 10 open); `today_qty` is not in pos (only yesterday - base) |
| 6 | asset message (`on_asset`) | chrono sub-account cash | ignored (run_s.cpp:271). PM's decision has no cash input either (nmvcst is the only money cap) | none stated in ALG |
| 7 | alpha `prediction` | the signal emitter (`signal_v1`) | fa of the single source (run_s.cpp:844, :908) | scale / horizon of the alpha is the emitter's; PM's weights and source list not carried |
| 8 | alpha `md_recv_ts_ns` | emitter: receive time of the book the alpha was built on | the alpha's time: Check window against the book's `local_ts`, and the adur age (run_s.cpp:845, :805-807, :908) | must be stamped as the host stamps `local_ts` (README); if the emitter stamps differently Check fails and only deferred runs happen |
| 9 | alpha `recv_ts_ns` / `md_ts_ns` | chrono on arrival / emitter (exchange time) | advances the stand-in wall clock only (run_s.cpp:839-840); fit path: guards | PM's own stamp for these checks is the message's OurEpoch (PLUGINS 8) |
| 10 | alpha `seq` | chrono `signal_source`, per run | passed back with the order (run_s.cpp:846, :930) for log joins | resets on restart |
| 11 | alpha `name` | emitter | not read: every signal of a symbol is taken as the one source | PM selects by `alpha_name` |
| 12 | book message (lv2) | chrono market data | stored per stock; local_ts = book time (t0, both volume windows, order age), exchange_ts = hours test, volume = interval volume, pre_close = reference price, level 1 = touch (run_s.cpp:856-923) | srcEpoch mapping (Table 2 #53); cumulative amount / VWAP not used (PM uses VWAP != 0 as the feed test) |
| 13 | order answers (`on_trade_event`, `on_order_changed`, `on_error_cancel`) | chrono execution layer | fill -> OnEOM with cum = filled so far + this fill, status 0; canceled -> OnECM(canceled_qty); rejected -> OnFOM; filled -> OnEOM status 3; any cancel error -> OnFCM (run_s.cpp:396, :942-959) | PM's own mapping of host callbacks to OnEOM / OnECM / OnFOM / OnFCM is in runS (not in ALG); `not_cancelable` and `timeout` both lengthen the ttl |
| 14 | message kind 0 "default" | PM's newer plugin on 224 (README "PM's message kinds") | nothing specific | what produces it; ALG 18 numbers the Engine events differently (type 0 = market data, type 2 = alpha), from the 2026-12-04 build |
| 15 | message kind 1 "signal" | same | corresponds to `pm_on_signal` (alpha stored, Check, decision on the last book) | mapping by meaning only |
| 16 | message kind 2 "market-data trigger" | same | corresponds to `pm_on_lv2` (book stored, Check or deferred run) | mapping by meaning only |
| 17 | message kind 3 "hold" | same | nothing: "it has nothing for kind 3" (README) | meaning unknown; possibly related to `ttHold`, not established anywhere |
| 18 | PM's other daily files: `index/index-<D>.xr`, `ex/ex-<D>.xr`, `sid2symbol/<D>.json` | PM's data tree (PLUGINS 10) | not read (chrono symbols are used directly) | "what index / ex hold" is open (PLUGINS 10) |

18 rows.

## Gaps

One side only
- PM reads, run_s does not use: `fan`, `faw`, every `fac` entry after the first, `depthLevel` (depth test), `streams`,
  `dataPath` (files replaced by `daily_csv`), `alpha_name` (no filtering), the pqAlpha keys. A separate deferred-run
  delay (`aDur`) has no key in run_s.
- run_s reads, PM does not: all of Table 1 rows 30-47; `tpub` and `neg_nmvcst` are dead on both sides.
- Spec rules not implemented: Table 2 rows a-l (in-trading test, depth test, OVld, multi-source alpha, status 4,
  latest-build exits).

Defaults that disagree
- `asf`: PM 0 when absent; run_s a non-zero fallback (run_s.cpp:93).
- `prod`: PM off; run_s on (on purpose).
- `cr`, `sim_st`, `sim_et`, `tqub`, `nmvcst`, `vpen`, `rvts`, `adur`: PM has no default (key required); run_s falls
  back to built-in values (several copied from PM's file) or to 0 with a WARN (`cr`).
- `ttHold`: 6.0 on both sides.

Open / assumed in the spec
- The config keys behind `dur` and `aDur`; `alpha_dur` is absent from PM's real files and read without a default.
- Estitp / MktVs constructors; EpochToExTimeInt; srcEpoch.
- Daily definition of mb / vr / msr; stocks outside the HS300 table; mb never checked against a log.
- Not exercised by any log row: clamps at poscst and asq, cFtp scaling, touch-size cap, liid 1 / 2 / 3, STAR clamp,
  ramp slope.
- The LATEST PM build (stripped): no `ahubs` literal, three new early exits, changed prod gating -- unread. run_s is a
  copy of the 2026-12-04 build.
- Message kind 3 "hold".

Deliberately different from PM
- No one-live-order-per-stock guard is added ("Not added on purpose": PM has none).
- One thread; event time instead of the wall clock.
- `prod` defaults on and is accepted at the root.
- `replace_mode` "ack" (fit path).
- `size_mode` "pm" is not the default.

Stale text found on the way
- README key table marks `cr`, `ttHold`, `rvts`, `adur`, `alpha_dur` "logged"; the pm path uses them. The start-up log
  line "PM keys read, not used yet" (run_s.cpp:255) and the header comments of run_s.cpp and alg.hpp (:6-8) predate the
  read of those parts. `nmvcst_pm` (run_s.cpp:163) is unused.
