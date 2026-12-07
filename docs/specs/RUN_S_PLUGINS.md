# run_s plugin builds -- inventory and the `prod` switch

Base for decoding PM's run_s strategy plugin (docs/RUN_S.md is the earlier research record; the rewrite lives in sht-demo
`chrono/cpp/strategy_plugins/run_s/`). Names and structure only: no config values. Third-party packages inside the
plugins are not covered. "read" = seen in the binary or the file; "inferred" = not traced.

## 1. Where the builds are

| place | what |
|---|---|
| 97 `/work/plugins.20261204` | the 2026-12-04 build with symbols, with its `config2_HS300.json` and `sc.p3.json` |
| 97 `/work/plugins.latest` | the latest build, same two config files |
| 224 `/tmp/zyq/sht-stg-lib/plugins/` | the latest plugin as deployed (debug info probably stripped) |
| 224 `/tmp/o/executor/chrono_runtime/plugins`, `plugins.*` | earlier builds; one comes with a static archive (`.a`) |

Still to list: every file with size / mtime / md5 / stripped or not, the exported symbols, the archive's members, and
which PM functions differ between builds.

## 2. Config files (key paths only)

- `sc.p3.json`: the same file in both directories (equal md5); top level `ahubs`, 9 key paths.
- `config2_HS300.json`, 20261204: top level `NumLevels, dataPath, date, prod, streams, trader, univ`.
- `config2_HS300.json`, latest: top level `NumLevels, dataPath, date, streams, trader, univ`; `prod` sits under
  `trader` (`trader.prod`).
- The other 20 key paths are identical between the two.

## 3. The `prod` switch (read, 2026-12-04 build)

- The literal `prod` is referenced at exactly ONE site: the `qTrader` constructor, which reads it from its own config
  object -- the `trader` section -- and calls `GlobalConfig::setProd`. `setProd` stores one byte at `GlobalConfig + 0x88`.
- The get has a default; the only immediate before the call is a zero, consistent with a default of false (inferred).
- `setProd`'s only other caller is the `testObs` constructor.
- Readers of the byte (through `GlobalConfig::Instance()`):
  - `cts::qlive::qAlpEngine::Check(int) const`
  - `cts::qlive::Engine::toAlg(int, ExtraInfo*)`
  - `cts::sol::AlgW::loadCfgs()`
  - `cts::sol::AlgW::onInnerMsg(FBB<SExt> const*, ExtraInfo*)`
- Consequence: with `prod` at the top level of the config (the 20261204 file) the constructor never sees it, the byte
  keeps its default, and all four readers take the non-prod path although the file says prod. With `trader.prod` (the
  latest file) the switch is applied. No error or log line distinguishes the two. Section 4 says what that path is.

## 4. What prod changes (read, 2026-12-04 build)

prod ADDS input checks that drop messages, and nothing else. With prod off -- what a top-level `prod` gives -- every check
is skipped. No reader touches order placement. All four read the byte right after `GlobalConfig::Instance()` and branch
on it; offsets are function-relative.

- `cts::sol::AlgW::onInnerMsg(FBB<SExt> const*, ExtraInfo*)`: read +0x314, branch +0x31d.
  - prod off: no check (+0x35b).
  - prod on: `cts::data::sBook::IsInTrading()` (+0x326). False -> warn "book->IsInTrading() is false" (sol/w.cpp) and
    return: the message is dropped. True -> continues at +0x35b.
  - PM calls on both sides: EpochToExTimeInt, the sBook constructor / Update, IsInTrading, GMktVolPool, MktVolPool. No
    order call. Caller: `cts::sol::AlgW::OnMsg`.
- `cts::qlive::Engine::toAlg(int, ExtraInfo*)`: read +0x71, branch +0x7a.
  - prod off: straight to +0x11c.
  - prod on: compares msg->OurEpoch with lastTs[sidIdx] + EPS. A message that is not newer -> warn "Engine::toAlgo
    msg->OurEpoch {} <= lastTs[sidIdx {}] {} + EPS {}" (qlive/engine.cpp) and exit: stale or out-of-order messages are
    dropped. Newer -> +0x11c.
  - Shared tail (+0x11c): updates lastTs, info log, the indirect call into the algorithm.
  - Callers: Engine::Manage, Engine::onAlpEvent, Engine::onMdMsg.
- `cts::qlive::qAlpEngine::Check(int) const` (under a shared lock): read +0x3b, branch +0x47.
  - prod off: returns true at once.
  - prod on: four checks in order, each failure warns and returns false (qlive/alpha.cpp):
    (a) a value <= 0: "qAlpEngine::Check {} <= 0";
    (b) the gap to the system clock over 5 s: "qAlpEngine::Check std::abs({} - {}) > 5";
    (c) per qAlp in the engine's list, its AlpInfo value below the reference - EPS: "{} < {} - EPS";
    (d) above the reference + EPS: "{} > {} + EPS".
  - Callers: Engine::onAlpEvent and Engine::onMdMsg, both skipping the rest on false. In onMdMsg the skip goes past the
    toAlg call, so a failed Check means the algorithm never sees that market-data message. In onAlpEvent Check comes
    before toAlg; the skip target is not read.
- `cts::sol::AlgW::loadCfgs()`: read +0x76d, branch +0x776.
  - prod on: calls `cts::sol::AlgW::setInProd()`, which in this build is EMPTY. prod off: skips it. No effect either way.
- Orders: none of the four functions, on either side, calls an order function. The order site found by name is
  `cts::qlive::LiveEs::Po` -> `LiveEs::PlaceExOrd`, with no prod read. prod reaches orders only indirectly: a dropped
  message produces no algorithm step.
- Logging: prod on adds only the five warn lines above, and only when a check fails. prod off logs nothing about it.
- No config key or file is read on only one side of any of the four branches.

Consequence: with `prod` at the top level (off), a run has none of these guards -- a clock gap over 5 s, a stale message,
a book not in trading, or an AlpInfo outside the band all go through to the algorithm.

## 5. Config keys the plugin reads (read, 2026-12-04 build)

Every key is read through a virtual getter of `misc::JsonConfig`. Getters with a default: GetInt64WithDefault,
GetFloat64WithDefault, GetBoolWithDefault, GetStringWithDefault. Without one: GetInt64, GetFloat64, GetBool, GetString,
GetListOf{Int64,Float64,String,Config}, GetConfig; HasKey exists too. A missing key read without a default presumably
raises (inferred). Section = the object the getter runs on; "inferred" where it follows from the GetConfig / list reads
before it and from where the file has the key.

| key | read by | getter | section | in the 20261204 file | in the latest file |
|---|---|---|---|---|---|
| trader | qTrader, EE, LiveEs, sTrader constructors | GetConfig | root | yes | yes |
| univ | qTrader ctor (also testObs) | GetString | root (inferred) | yes | yes |
| dataPath | qTrader ctor (also testObs) | GetString | root (inferred) | yes | yes |
| prod | qTrader ctor | GetBoolWithDefault | trader | NO (it is at the root: defaulted) | yes |
| date | runS::initialize | GetString | root | yes | yes |
| NumLevels | runS::initialize | GetInt64 | root | yes | yes |
| streams | SimDs ctor | GetListOfConfig | root | yes | yes |
| type | SimDs ctor | GetString | streams[i] | yes | yes |
| src, depthLevel | misc::ds::newES | not resolved | streams[i] (inferred) | yes | yes |
| output_dir | EE, eSys, PLTr constructors, sTrader::loadCfgs, AlgW::loadCfgs | GetString | trader | yes | yes |
| depthLevel | EE, PLTr constructors, AlgW::loadCfgs | GetInt64 | trader | yes | yes |
| sim_et | EE, PLTr constructors (with default); AlgW::loadCfgs (without) | GetInt64[WithDefault] | trader | yes | yes |
| sim_st | AlgW::loadCfgs | GetInt64 | trader (inferred) | yes | yes |
| cr | PLTr ctor, AlgW::loadCfgs | GetFloat64 | trader | yes | yes |
| ttHold | LiveEs ctor | GetFloat64WithDefault | trader | NO (defaulted) | NO (defaulted) |
| fan | qAlpEngine ctor, sTrader::loadCfgs | GetListOfString | trader | yes | yes |
| faw | qAlpEngine ctor, sTrader::loadCfgs | GetListOfFloat64 | trader | yes | yes |
| fac | qAlpEngine ctor, sTrader::loadCfgs | GetListOfConfig | trader | yes | yes |
| alpha_name | qAlpEngine ctor, pqAlpha ctor | GetString | trader.fac[i] | yes | yes |
| alpha_dur | qAlpEngine ctor | GetFloat64, no default | trader.fac[i] (inferred) | NO | NO |
| alg_cfg | AlgW::loadCfgs | GetString, no default | not traced | NO | NO |
| ahubs | AlgW::loadCfgs | GetListOfConfig | root of sc.p3.json | yes | yes |
| tqub, rvts | sol::Alg ctor | GetInt64 | ahubs[i] | yes | yes |
| nmvcst, vpen, adur | sol::Alg ctor | GetFloat64 | ahubs[i] | yes | yes |
| asf | sol::Alg ctor | GetFloat64WithDefault | ahubs[i] | yes | yes |
| alpha_alias, epoch_name, alpha_path | pqAlpha ctor | not resolved | not traced | NO | NO |

Not config keys: mb / vr / msr name the loaders `GlobalConfig::Lmb / Lvr / Lmsr` (qTrader ctor, testObs).

Findings:
- Silently defaulted (read with a default, absent at the read path): `prod` in the 20261204 file; `ttHold` (LiveEs, under
  `trader`) in BOTH files -- the plugin always runs with LiveEs's built-in ttHold.
- Present in a file and read by no code (no reference to the literal anywhere in the build): `ahubs[i].tpub` and
  `ahubs[i].neg_mmvcst` in sc.p3.json. Editing them changes nothing.
- Absent and read WITHOUT a default: `alpha_dur` (qAlpEngine ctor) and `alg_cfg` (AlgW::loadCfgs); `alpha_alias` /
  `epoch_name` / `alpha_path` (pqAlpha) unless their getter has a default. Since the run works, either these code paths do
  not run with these files or the key comes from another config. Open: which of qAlpEngine / AlgW run on a run_s day,
  and whether a HasKey guard precedes the `alpha_dur` read (none was seen right before it).

## 6. The two builds (read)

| | `/work/plugins.20261204/libcatchRun.so` | `/work/plugins.latest/libcatchRun.so` |
|---|---|---|
| size | 59.5 MB | 29.8 MB |
| symbols | not stripped, with debug sections (54,947 functions in the symbol table) | stripped; the only PM export is `chrono_plugin` |
| code | unoptimized (frame-pointer prologues, every call kept; `setInProd` an empty function) | optimized (inlined, larger functions) |
| functions (FDEs) | 47,906 | 36,919 |
| needs | libstdc++, libm, libgcc_s, libc | the same |
| compiler | GCC 11 | the same family |
| config beside it | config2_HS300.json with `prod` at the root; sc.p3.json | config2_HS300.json with `trader.prod`; the same sc.p3.json |

`/work/plugins.20261119` is empty; neither directory has a static archive. Third-party code inside (JSON, msgpack,
formatting / logging, the standard library) is not covered.

## 7. 20261204 -> latest (read; the latest build is stripped, so it is compared by anchors: string literals, offsets)

No PM function is byte-identical between the builds (0 of 591): they differ in optimization level, so the comparison is
by meaning.

- `qTrader` constructor: the same reads in the same order (`trader`, `univ`, `dataPath`, `prod`), and the same store at
  `GlobalConfig + 0x88` (setProd inlined). Which object the prod getter runs on is not traced in either build; the read
  order and the latest config's `trader.prod` agree with "read under trader".
- The latest build logs the switch at start-up ("prod: {}"); the 20261204 build never did.
- The four guards of section 4:
  - `AlgW::onInnerMsg`: the "book->IsInTrading() is false" warning is still there, behind a byte test at an offset 0x88
    (that the object is GlobalConfig is likely, not traced).
  - `Engine::toAlg`: the stale-message check and its warning are still there, but the function reads nothing at +0x88:
    the check is either unconditional now or gated by a copy of prod held elsewhere. It is no longer a direct test of
    the prod byte.
  - `qAlpEngine::Check`: the "{} <= 0" warning is still there, behind one test at an offset 0x88; probably the same guard
    inlined, not proven.
  - `AlgW::loadCfgs` / `setInProd`: cannot be compared -- the keys that function read (`alg_cfg`, `ahubs`) do not occur
    in the latest build at all.
- Config-key literals absent from the latest build: `streams`, `type`, `src`, `alpha_alias`, `epoch_name`, `alpha_path`,
  `alg_cfg`, `ahubs` (and sol::Alg's `nmvcst`; only `tqub` remains as a literal). `alpha_name` / `alpha_dur` are still
  read. In neither build: `tpub`, `neg_mmvcst`. So the latest build no longer reads `streams` or the pqAlpha keys under
  those names, and nothing in it names `ahubs`: sc.p3.json looks unread by the latest build (how `tqub` is reached is
  not traced).
- Source files named in log / assert paths: 16 in the 20261204 build, 10 in the latest. Gone: data/pq.cpp (pqAlpha),
  pl/pltr.cpp (PLTr), rea/s.cpp and the bundled JSON / msgpack headers. New: qlive/catchRun.hpp. (A path that no longer
  appears is not proof that the code is gone.)
- Log formats: 57 in common. Only in 20261204: "Loading alpha from {}", the old "Alg::onInnerMsg seq=..." line without
  recvTs, and the "sidIdx = {}, aIdx = {}, fa = {}, ..., emsOurVol = {}, emsMktVol = {}" decision line. Only in the latest:
  three early-exit lines "Alg::onInnerMsg exit 1 / 2 / 3: sidIdx = {} ...", onInnerMsg with recvTs, and "prod: {}".

Reading: the latest build is not the 20261204 build recompiled. The sizing-parameter file's loader, the pqAlpha alpha
loader and the P&L tracker are gone or renamed, onInnerMsg has three new early exits, and the stale-message guard no
longer hangs on the prod byte. The decode has to be done on the latest build, with the 20261204 symbols as a map only.

## 8. What the rewrite carries (sht-demo `chrono/cpp/strategy_plugins/run_s/run_s.cpp`)

Findings above that are in the rewrite's code:

| finding | in the rewrite |
|---|---|
| prod = input guards only (section 4) | param `prod`, default ON, accepted at the top level or under `trader` (`trader` wins), logged at start-up as "prod: ..." |
| stale / out-of-order message dropped (Engine::toAlg) | `signal_ok`: a prediction whose stamp is not newer than the stock's last one is dropped |
| clock gap over 5 s dropped (qAlpEngine::Check b) | `signal_ok`: \|chrono's receive time - the stamp\| above `max_signal_lag_ms` (default 5000) is dropped |
| non-positive value dropped (qAlpEngine::Check a) | `signal_ok`: a stamp <= 0 is dropped |
| book not in trading dropped (AlgW::onInnerMsg) | already there: the trading window and the valid-book test in `decide` |
| dropped messages warned | the first 20 drops and every 1000th are warned with the reason and the stamps; the count is kept |
| sc.p3 keys nobody reads (tpub, neg_nmvcst) | the comment on the alg_cfg fields says which keys PM's code reads and which it does not |

Not in the rewrite: the alpha-band check (qAlpEngine::Check c / d: its reference and EPS are unread) and LiveEs's
`ttHold` (its meaning and built-in default are unread). The stamp used is the emitter's receive time of the market data
the signal was built on, falling back to its exchange time; PM's own stamp for these checks is the message's OurEpoch.

## 9. Work list

1. In the latest build: where the sizing parameters now come from (nothing names `ahubs`), what the three new early
   exits of `onInnerMsg` test, and what gates the stale-message check.
2. Which of qAlpEngine / AlgW run on a run_s day, and where `alpha_dur` comes from (section 5).

Not pursued: tracing the getter's default, and a search for other mode literals.

## 10. What the plugin reads at start-up (from one day's chrono log on 224; <D> = the run day)

Order of the start-up section, by logging site:

| step | site | what |
|---|---|---|
| 1 | chrono (chrono_policy) | chrono's config for the day, `/tmp/o/executor/<D>/cfg/chrono_run_s.json5` |
| 2 | chrono (book) | premarket price limits per symbol, `/tmp/o/executor/<D>/sod.csv` |
| 3 | chrono (strategy_manager) | the strategy's own start position, `/tmp/o/executor/<D>/holding/holding_runS_a_<D>_sod.csv` (total / yesterday / sellable per stock) |
| 4 | catchRun.hpp / catchRun.cpp | "runS constructor", then "runS initialize, waiting for attach" |
| 5 | trd.cpp:45 | "Loading data from" `<dataPath>/index/index-<D>.xr` |
| 6 | trd.cpp:50 | `<dataPath>/ex/ex-<D>.xr` |
| 7 | trd.cpp:54 | `<dataPath>/sid2symbol/<D>.json` |
| 8 | trd.cpp:59 | `<dataPath>/stats/sod/<D>.xr` -- the per-stock mb / vr / msr |
| 9 | alpha.cpp, trd.cpp, es.cpp, w.cpp | "alpha adur", "alg to es", "alpha to alg", "Es are ready!", "start:" |
| 10 | catchRun.cpp:196 | one line per stock: total, yesterday and sellable quantity of the start position |

Steps 5-8 come 2 s after step 4 (the plugin's sleep while it waits for the host to attach). Until the first accepted
message, Engine::toAlg warns "invalid msg" for every message (tens of thousands of lines before the open).

Daily inputs of the plugin, in all: the four files under dataPath (index, ex, sid2symbol, stats/sod), chrono's premarket
file, the strategy's holding file, chrono's config, and the plugin's own two config files.

Dates: `stats/sod/<D>.xr` is named by the day it is USED; its vr equals the hstats ZZDS samplerS table dated D-1 bit for
bit. So the two trees hold the same start-of-day statistics (built from data through D-1), under different date labels.
Open: which variable each of GlobalConfig::Lmb / Lvr / Lmsr reads from that file, what index / ex hold, and whether the
position object's asq is the sellable quantity of step 10.

## 11. Which build the decode follows

- 224's run of 2026-12-04 used the 2026-12-04 source: its decision-log lines carry the source sites alg.cpp:157, :216,
  :260 and :261, exactly that build's; no "exit 1 / 2 / 3" line and no recvTs field appears. The rewrite (sht-demo
  run_s, `size_mode: "pm"`) copies that build, read function by function (docs/specs/RUN_S_ALG.md) and checked against
  that day's log.
- The latest build (stripped, optimized, PM's classes inlined) differs at least in logging: the three early returns of
  Alg::onInnerMsg (participation, asq < 0, the stale-alpha test) now log "exit 1 / 2 / 3" with those branches' fields,
  the last timing line gains recvTs, and "prod: {}" is printed at start-up.
- Possibly more: the doubles 0.25 (the clamp of the move from the previous close), 90000 / 270000 / 900000 (the per-order
  quantity caps) and 5000000 (the per-order notional cap) are not found as constants in the latest build, and -200 is new.
  Not proven: an optimizing compiler can fold or rewrite constants. To read when PM runs that build; its three exit lines
  will make the check against a log easier.
