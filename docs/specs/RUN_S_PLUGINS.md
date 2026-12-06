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
  latest file) the switch is applied. No error or log line distinguishes the two.

## 4. Open

1. What each of the four readers does on the prod and the non-prod path (the decode proper): which checks, which
   config reads and which order path differ.
2. Whether the default is false, by tracing the getter.
3. Other mode switches: literals such as sim / live / test / debug / mock / replay and where they are compared.
4. Every config key the plugin reads, with the section it is read from and whether a default applies -- the same
   audit as `prod`, since a key at the wrong level fails silently.
5. The inventory and the build-to-build diff of section 1.
