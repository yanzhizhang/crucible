# run_s plugin builds -- inventory, config keys, the `prod` switch, build differences

The binaries of PM's run_s strategy plugin (libcatchRun.so): which builds exist, what they contain, which config keys
they read. Names and structure only: no config values. Third-party code inside the plugins (JSON, msgpack, formatting /
logging, the standard library) is not covered. "read" = seen in the binary or the file; "inferred" = not traced.

Overview: docs/RUN_S.md. The decision code: docs/specs/RUN_S_ALG.md ("ALG"). Key -> meaning -> our code:
docs/specs/PARAM_AUDIT_STRATEGY.md.

## 1. Where the builds are

| place | what |
|---|---|
| 97 `/work/plugins.20261204` | the 2026-12-04 build, NOT stripped: the symbol map of the decode; with its `config2_HS300.json` and `sc.p3.json` |
| 97 `/work/plugins.latest` | a later build, stripped; the same two config files |
| 97 `/work/plugins.20261210` | a newer plugin copied from the production box (noted 2026-12-10); stripped; 36,917 FDEs; md5 differs from plugins.latest. Not read yet |
| 97 `/work/plugins.20261119` | empty |
| 224 `/tmp/zyq/sht-stg-lib/plugins/` | the plugin as deployed |
| 224 `/tmp/o/executor/chrono_runtime/plugins`, `plugins.*` | earlier builds; one comes with a static archive (`.a`), members not listed |

## 2. The builds compared

| | `plugins.20261204/libcatchRun.so` | `plugins.latest/libcatchRun.so` | `plugins.20261210` |
|---|---|---|---|
| size | 59.5 MB | 29.8 MB | not recorded |
| symbols | not stripped, with debug sections (54,947 functions in the symbol table) | stripped; the only PM export is `chrono_plugin` | stripped |
| code | unoptimized (frame-pointer prologues, every call kept; `setInProd` an empty function) | optimized (inlined, larger functions) | not read |
| functions (FDEs) | 47,906 | 36,919 | 36,917 |
| needs | libstdc++, libm, libgcc_s, libc | the same | not read |
| compiler | GCC 11 | the same family | not read |
| config beside it | config2_HS300.json with `prod` at the root; sc.p3.json | config2_HS300.json with `trader.prod`; the same sc.p3.json (equal md5) | not read |

The plugin: a chrono strategy plugin, type `runS`, class `cts::qlive::runS`, exported through the data symbol
`chrono_plugin` (`describe<cts::qlive::runS>`). Its vtable has 12 words in the order of chrono's `strategy.hpp`
(initialize, on_lv2, on_signal, on_trade_event, on_order_changed, on_error_cancel, on_position, ...). It is built
against chrono's own headers: its log overflow text is chrono's `log_sink` "plugin log line dropped: args exceed {}
bytes". The build probed in November (so_probe stage 1) was gcc 11.5 -O3, C++17, with no DWARF for PM's code.

Which build the decode follows: 224's run of 2026-12-04 used the 2026-12-04 source -- its decision-log lines carry the
source sites alg.cpp:157, :216, :260 and :261, exactly that build's; no "exit 1 / 2 / 3" line and no recvTs field
appears. ALG and the rewrite's `size_mode: "pm"` copy that build.

## 3. Config files (key paths only)

- `sc.p3.json`: top level `ahubs` (a list, one entry per alpha: `tqub`, `nmvcst`, `tpub`, `adur`, `vpen`, `rvts`, `asf`,
  `neg_nmvcst`); 9 key paths.
- `config2_HS300.json`, 20261204: top level `NumLevels, dataPath, date, prod, streams, trader, univ`.
- `config2_HS300.json`, latest: top level `NumLevels, dataPath, date, streams, trader, univ`; `prod` sits under
  `trader` (`trader.prod`). The other 20 key paths are identical between the two.
- `sim_st`, `sim_et`, `rvts` are HHMMSSmmm ints.

## 4. Config keys the plugin reads (2026-12-04 build)

Every key is read through a virtual getter of `misc::JsonConfig`. Getters with a default: GetInt64WithDefault,
GetFloat64WithDefault, GetBoolWithDefault, GetStringWithDefault. Without one: GetInt64, GetFloat64, GetBool, GetString,
GetListOf{Int64,Float64,String,Config}, GetConfig; HasKey exists too. A missing key read without a default presumably
raises (inferred). Section = the object the getter runs on; "inferred" where it follows from the GetConfig / list reads
before it and from where the file has the key. What each key means: PARAM_AUDIT_STRATEGY.md table 1.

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
| ttHold | LiveEs ctor | GetFloat64WithDefault (built-in 6.0) | trader | NO (defaulted) | NO (defaulted) |
| fan | qAlpEngine ctor, sTrader::loadCfgs | GetListOfString | trader | yes | yes |
| faw | qAlpEngine ctor, sTrader::loadCfgs | GetListOfFloat64 | trader | yes | yes |
| fac | qAlpEngine ctor, sTrader::loadCfgs | GetListOfConfig | trader | yes | yes |
| alpha_name | qAlpEngine ctor, pqAlpha ctor | GetString | trader.fac[i] | yes | yes |
| alpha_dur | qAlpEngine ctor | GetFloat64, no default | trader.fac[i] (inferred) | NO | NO |
| alg_cfg | AlgW::loadCfgs | GetString, no default | not traced | NO | NO |
| ahubs | AlgW::loadCfgs | GetListOfConfig | root of sc.p3.json | yes | yes |
| tqub, rvts | sol::Alg ctor | GetInt64 | ahubs[i] | yes | yes |
| nmvcst, vpen, adur | sol::Alg ctor | GetFloat64 | ahubs[i] | yes | yes |
| asf | sol::Alg ctor | GetFloat64WithDefault (0) | ahubs[i] | yes | yes |
| alpha_alias, epoch_name, alpha_path | pqAlpha ctor | not resolved | not traced | NO | NO |

Not config keys: mb / vr / msr name the loaders `GlobalConfig::Lmb / Lvr / Lmsr` (qTrader ctor, testObs).

Findings:
- Silently defaulted: `prod` in the 20261204 file (section 5); `ttHold` in BOTH files -- the plugin always runs with
  LiveEs's built-in ttHold.
- Present in a file and read by no code (no reference to the literal anywhere in the build): `ahubs[i].tpub` and
  `ahubs[i].neg_nmvcst`. Editing them changes nothing.
- Absent and read WITHOUT a default: `alpha_dur` (qAlpEngine ctor) and `alg_cfg` (AlgW::loadCfgs); `alpha_alias` /
  `epoch_name` / `alpha_path` (pqAlpha) unless their getter has a default. Since the run works, either the key comes
  from another config or a guard precedes the read (no HasKey was seen right before the `alpha_dur` read). The
  2026-11-16 `config2_HS300.json` on 97 did carry `alg_cfg` and `fac[i].alpha_dur`. Open.

## 5. The `prod` switch (2026-12-04 build)

Where it is set:
- The literal `prod` is referenced at exactly ONE site: the `qTrader` constructor, which reads it from its own config
  object -- the `trader` section -- and calls `GlobalConfig::setProd`. `setProd` stores one byte at `GlobalConfig + 0x88`.
- The get has a default; the only immediate before the call is a zero, consistent with a default of false (inferred).
- `setProd`'s only other caller is the `testObs` constructor.
- Consequence: with `prod` at the top level of the config (the 20261204 file) the constructor never sees it and the
  byte keeps its default although the file says prod. With `trader.prod` (the latest file) the switch is applied. No
  error or log line distinguishes the two in this build.

What it changes: prod ADDS input checks that drop messages, and nothing else. No config key or file is read on only one
side of a branch; no reader calls an order function (the order site is `LiveEs::Po` -> `LiveEs::PlaceExOrd`, with no
prod read). The four readers, each right after `GlobalConfig::Instance()`; offsets are function-relative; the rules
themselves are in ALG sections 6 and 21.

| reader | read / branch | prod on | prod off |
|---|---|---|---|
| `cts::sol::AlgW::onInnerMsg(FBB<SExt> const*, ExtraInfo*)` | +0x314 / +0x31d | `cts::data::sBook::IsInTrading()` at +0x326; false -> warn "book->IsInTrading() is false" (sol/w.cpp), message dropped | no check (+0x35b) |
| `cts::qlive::Engine::toAlg(int, ExtraInfo*)` | +0x71 / +0x7a | msg->OurEpoch against lastTs[sidIdx] + EPS; not newer -> warn "Engine::toAlgo msg->OurEpoch {} <= lastTs[sidIdx {}] {} + EPS {}" (qlive/engine.cpp), dropped | straight to the shared tail +0x11c (updates lastTs, info log, the indirect call into the algorithm) |
| `cts::qlive::qAlpEngine::Check(int) const` (under a shared lock) | +0x3b / +0x47 | four checks in order, each failure warns and returns false (qlive/alpha.cpp): (a) "qAlpEngine::Check {} <= 0"; (b) "qAlpEngine::Check std::abs({} - {}) > 5"; (c) per qAlp, "{} < {} - EPS"; (d) "{} > {} + EPS" | returns true at once |
| `cts::sol::AlgW::loadCfgs()` | +0x76d / +0x776 | calls `cts::sol::AlgW::setInProd()`, EMPTY in this build | skips it |

Callers: toAlg <- Engine::Manage, Engine::onAlpEvent, Engine::onMdMsg. Check <- Engine::onAlpEvent and Engine::onMdMsg,
both skipping toAlg on false. AlgW::onInnerMsg <- AlgW::OnMsg.

So with `prod` off a run has none of these guards: a clock gap over 5 s, a stale message, a book not in trading, or an
alpha outside its book's window all reach the algorithm, and every book and every alpha runs the decision.

## 6. 20261204 -> latest (the latest build is stripped: compared by anchors -- string literals, offsets)

No PM function is byte-identical between the builds (0 of 591): they differ in optimization level, so the comparison is
by meaning.

- `qTrader` constructor: the same reads in the same order (`trader`, `univ`, `dataPath`, `prod`), and the same store at
  `GlobalConfig + 0x88` (setProd inlined). The latest build logs the switch at start-up ("prod: {}").
- The guards of section 5:
  - `AlgW::onInnerMsg`: the "book->IsInTrading() is false" warning is still there, behind a byte test at an offset 0x88
    (that the object is GlobalConfig is likely, not traced).
  - `Engine::toAlg`: the stale-message check and its warning are still there, but the function reads nothing at +0x88:
    the check is either unconditional now or gated by a copy of prod held elsewhere.
  - `qAlpEngine::Check`: the "{} <= 0" warning is still there, behind one test at an offset 0x88; probably the same guard
    inlined, not proven.
  - `AlgW::loadCfgs` / `setInProd`: cannot be compared -- the keys that function read (`alg_cfg`, `ahubs`) do not occur
    in the latest build at all.
- Config-key literals absent from the latest build: `streams`, `type`, `src`, `alpha_alias`, `epoch_name`, `alpha_path`,
  `alg_cfg`, `ahubs`, `nmvcst` (of sol::Alg's keys only `tqub` remains as a literal). `alpha_name` / `alpha_dur` are still
  read. So nothing in it names `ahubs`: sc.p3.json looks unread by the latest build (how `tqub` is reached is not
  traced).
- Source files named in log / assert paths: 16 in the 20261204 build, 10 in the latest. Gone: data/pq.cpp (pqAlpha),
  pl/pltr.cpp (PLTr), rea/s.cpp and the bundled JSON / msgpack headers. New: qlive/catchRun.hpp. (A path that no longer
  appears is not proof that the code is gone.)
- Log formats: 57 in common. Only in 20261204: "Loading alpha from {}", the "Alg::onInnerMsg seq=..." line without
  recvTs, and the "sidIdx = {}, aIdx = {}, fa = {}, ..., emsOurVol = {}, emsMktVol = {}" decision line. Only in the
  latest: three early-exit lines "Alg::onInnerMsg exit 1 / 2 / 3: sidIdx = {} ..." (the participation, asq < 0 and OVld
  returns of ALG section 1 now log their fields), onInnerMsg's timing line with recvTs, and "prod: {}".
- Constants: the doubles 0.25 (the clamp of the move from the previous close), 90000 / 270000 / 900000 (the per-order
  quantity caps) and 5000000 (the per-order notional cap) are not found as constants in the latest build, and -200 is
  new. Not proven to be a rule change: an optimizing compiler can fold or rewrite constants.
- Message kinds: on 224 the newer plugin's `onInnerMsg` takes a kind with four values: 0 = default, 1 = signal, 2 =
  market-data trigger, 3 = "hold" (meaning unknown; possibly related to `ttHold`, not established).

Reading: the latest build is not the 20261204 build recompiled. The sizing file's loader, the pqAlpha alpha loader and
the P&L tracker are gone or renamed, onInnerMsg logs three early exits, and the stale-message guard no longer hangs on
the prod byte. The decision rules have to be re-checked on the build PM runs, with the 20261204 symbols as a map only.

## 7. The offline trading stack in the 20261204 build (noted 2026-12-10; names only, rules not read)

Besides the live path (runS, Engine, qAlpEngine, AlgW, Alg, LiveEs) the unstripped build contains:

| class | members seen | role (from the names) |
|---|---|---|
| `cts::sTrader` | setup, loadCfgs, setupAlg, setupAlpha, setupEs, setupPLTr, OnSnapUpdate, OnNewOrder | the offline driver: wires alpha, Alg, exchange and P&L per snapshot |
| `cts::es::EE` | NewOrderCallback, FillCallback, OnSnapUpdate | a simulated exchange driven by snapshots |
| `cts::es::eSys` | orders / positions; record structs AF, CF, EF, FF, RF; round100; initPos | the simulated order and position system |
| `cts::data::pqAlpha` | GetAlpha, OnSnapUpdate | alpha read from parquet (keys `alpha_alias`, `epoch_name`, `alpha_path`; log "Loading alpha from {}") |
| `cts::data::sBook` | best / last-level price and size getters, GMid, IsInTrading | the book, shared with the live path (ALG section 19) |
| `cts::pl::PLTr` | OnSnapUpdate, Final | a P&L tracker (reads `cr`, `sim_et`, `depthLevel`, `output_dir`) |
| `cts::testObs` | constructor calls setProd, reads `univ` / `dataPath` | a test observer |

Related readers from section 4: `SimDs` (`streams`, `type`), `misc::ds::newES` (`src`, `depthLevel`).

Reading, from the names only: PM backtests the same decision code (sol::Alg) against a snapshot-driven simulated
exchange. Open: the stream loader (`streams` / `type` / `src`), EE's fill rule, what PLTr writes.

## 8. What the plugin reads at start-up (from one day's chrono log on 224; <D> = the run day)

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
bit (ALG section 10). So the two trees hold the same start-of-day statistics (built from data through D-1), under
different date labels.

## 9. Open

1. plugins.20261210 and plugins.latest: where the sizing parameters now come from (nothing names `ahubs`), what gates
   the stale-message check, whether the missing constants of section 6 are a rule change, message kind 3. Which of the
   two 224 runs today.
2. Where `alpha_dur` and `alg_cfg` come from when the config files lack them (section 4).
3. Start-up: which variable each of GlobalConfig::Lmb / Lvr / Lmsr reads from stats/sod, what index / ex hold, what the
   plugin does when the day's stats/sod file is missing.
4. The offline stack (section 7).
5. 224's plugin directories: files with size / mtime / md5, the static archive's members.

Not pursued: tracing the `prod` getter's default, and a search for other mode literals.
