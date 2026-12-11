# PM runtime logic config (cfg.json + signal_cfg): structure (key / type trees only, no values)

Read on 97 from a replay copy's cfg.json and the signal_cfg file. Values stay on 97. Per-family keys: docs/specs/PARAMS.md.
How cfg is set for a replay (date as a string, paths): docs/PM_RUNTIME_RUN.md. Daily inputs: docs/PM_DAILY_PIPELINE.md.

## cfg.json, non-term keys
prod_root, date, univ, stockid_path (.nc): str | signal_cfg: str (path to a .json) | useOb: bool | md: {} |
streams: list[9] of {type, depthLevel: int, src (.mp)} | dumpCpFile, loadCpFile (.jz): str |
snap_event: {on: list[2] of str} | publish_event: {on: []} |
init_load: list[2] of {type, dayNum: int, interval: int, path (.parquet)} |
sampler: {publish_alpha: bool, out (.parquet), eHms: list[4] of str,
          regressors: list[1] of {model_tag, featFile, colName, models: list[3] of {file, w: float}}} |
term: list[124] of {name, type, <per-term keys>}.

`streams` (.mp) is never opened by the runtime: it reads the DataYes shm rings named in BTE_MD.xml.

## signal_cfg file
{type: str, address: str, port: int, with_crc: bool, need_connect: bool, lgbm_config: str}.
Transport only: a TCP / UDP emitter of the alpha. lgbm_config is a LightGBM parameter string, not a file.

## The model
sampler.regressors: one regressor = the w-weighted blend of 3 LightGBM boosters over the featFile's 209 columns, written
as colName. eHms switches the session sub-model: each row's alpha = the mean of its session's 3 fits (confirmed from PM's
own rows, SCOREBOARD.md; session map in PM_DATA.md section 7).

## Readers
- libCtePolicyBTE.so reads only cfg.json's sampler / term side (sampler ctor 0x150000..0x157000): adjust path, dumpCpFile,
  sampler, publish_alpha, optional ratios (vector<double>, must match len(eHms), else "wrong ratios or eHms in sampler_cfg!";
  absent in our cfg), eHms (vector<string>), debug, term, out, regressors (lgb: featFile, colName = "alpha"; "alpha.1" also
  exists), models.
- `ratios` feeds the per-time-bin random row sampler (mt19937_64 engines built through a seed_seq by 0xb1a90..0xb21f9,
  called from the sampler ctor at 0x153f0b; seed = an int parsed from a global day string). Off in production (key
  absent). Static read of the binary, not yet verified at runtime (docs/specs/STATIC_INPUTS.md section 0).
- A term's `dump` key sets the byte at term+0x88 and selects the per-term dump path (vtable slot +0x48). False in
  production. Same caveat: static read, runtime check pending.
- Per-term `loadCp` / `dumpCp` pair with loadCpFile / dumpCpFile; a missing key reads false (PM_DAILY_PIPELINE.md S8).
- signal_cfg is NOT read by the factor library: none of its strings are there. exec/lib/libregression.so (PM's creg::
  module) holds every signal_cfg key: it loads the 3 boosters and sends each signal over TCP / UDP "to chrono" (optional
  CRC). policyserver_bin (vendor host) holds none of these keys and no PM logic keys.
Open: how the 4 eHms strings are parsed (0x1550d0), the blend sum(w_i * lgb_i) in code, and what alpha.1 is.

## Where the trading logic sits
- libregression's frame ("CHRN" v1 + 88-byte signal_v1, 104 bytes) carries only the alpha: prediction = model output,
  name = the column ("alpha.1"), px / vol / confidence = 0. No trading decision is made in the factor library or in
  libregression.
- The consumer is PM's own chrono strategy plugin: 97 /data/sht-stg-lib/plugins/libcatchRun.so, class cts::qlive::runS
  (not stripped, with debug info). It turns the alpha into orders: thresholds, participation-capped sizing, price choice,
  cancel / re-place, close unwind. Decoded in docs/RUN_S.md and docs/specs/RUN_S_ALG.md; the production rewrite is
  sht-demo chrono run_s.
