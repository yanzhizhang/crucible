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

## 5. Work list

1. Every config key the plugin reads, with the section it is read from and whether a default applies -- the same
   audit as `prod`, since a key at the wrong level fails silently.
2. The inventory and the build-to-build diff of section 1.

Not pursued: tracing the getter's default, and a search for other mode literals.
