# PM runtime logic config (cfg.json + signal_cfg): structure decoded on 97 (key / type trees only, no values)

Sources: relay transcripts of 2026-11-29 (97 /work/pmrun/20261127/exec/cfg.json and the signal_cfg file). Values stay on 97.
Status: part 1 (trees); open: the lgbm_config file, the reader classes and what they do (eHms schedule, blend, any threshold /
top-N / position logic).
2026-12-04 update: the runtime never opens cfg's `streams` (.mp); it reads the DataYes shm rings named in BTE_MD.xml, and
cfg `date` must be a string (docs/PM_RUNTIME_RUN.md). The session split behind eHms is confirmed from PM's own rows: each
row's alpha = the mean of its session's 3 fits (SCOREBOARD.md, Alpha check); the eHms parse itself is still unread.
runS decoding is tracked in docs/RUN_S.md. Daily inputs: docs/PM_DAILY_PIPELINE.md.

## cfg.json, non-term keys
prod_root, date, univ, stockid_path (.nc): str | signal_cfg: str (path to a .json) | useOb: bool | md: {} |
streams: list[9] of {type, depthLevel: int, src (.mp)} | dumpCpFile, loadCpFile (.jz): str |
snap_event: {on: list[2] of str} | publish_event: {on: []} |
init_load: list[2] of {type, dayNum: int, interval: int, path (.parquet)} |
sampler: {publish_alpha: bool, out (.parquet), eHms: list[4] of str,
          regressors: list[1] of {model_tag, featFile, colName, models: list[3] of {file, w: float}}} |
term: list[124] of {name, type, <per-term keys>}.

## signal_cfg file
{type: str, address: str, port: int, with_crc: bool, need_connect: bool, lgbm_config: str (path)}.
Reading: transport only (a TCP emitter of the alpha). The model is sampler.regressors: one regressor = the w-weighted blend of
3 LightGBM boosters over the featFile's 209 columns, written as colName; eHms switches the session sub-model.

## Readers (part 2)
- libCtePolicyBTE.so reads only cfg.json's sampler / term side (sampler ctor 0x150000..0x157000): adjust path, dumpCpFile,
  sampler, publish_alpha, optional ratios (vector<double>, must match len(eHms), else "wrong ratios or eHms in sampler_cfg!";
  absent in our cfg), eHms (vector<string>), debug, term, out, regressors (lgb: featFile, colName = "alpha"; "alpha.1" also
  exists), models.
- signal_cfg (type / address / port / with_crc / need_connect / lgbm_config) is NOT read by the factor library: none of its
  strings are there. It belongs to the host (policyserver_bin), so the alpha's transport -- and any downstream logic -- sits
  outside PM's factor code.
Open: how the 4 eHms strings are used (0x1550d0), the blend sum(w_i * lgb_i) and what alpha.1 is.

## Where the trading logic sits (part 3)
- policyserver_bin (vendor host, strings only): generic order-field names, none of the signal_cfg keys, no PM logic keys.
- exec/lib/libregression.so (PM's creg:: module) holds every signal_cfg key: it loads the 3 boosters (LightGBM FastConfig
  single-row prediction; lgbm_config is a LightGBM parameter string, not a file) and sends each signal over TCP / UDP
  "to chrono" (optional CRC).
- The receiver is the user's chrono (sht-demo): the executing plugin (strategy_plugins/hs300) takes side = sign(prediction),
  qty = vol, price = px from each signal_v1 verbatim and cancels after cancel_ms (default 1000 ms); its only params are
  cancel_ms / report_every_signals / verbose_callbacks. So every trading decision (which stock, px, vol, when) is made in
  libregression's send path -- the next decode target.

## Correction (part 4): the decision logic is PM's runS plugin, not libregression
- libregression's frame ("CHRN" v1 + 88-byte signal_v1, 104 bytes) carries only the alpha: prediction = model output,
  name = the column ("alpha.1"), px / vol / confidence = 0. chrono's hs300 plugin (side = sign, qty = vol, px = px) would skip
  such signals; it is not PM's consumer.
- PM's consumer is its own chrono strategy plugin: 97 /data/sht-stg-lib/plugins/libcatchRun.so, class cts::qlive::runS
  (not stripped, with debug info; so_probe stage 1). It turns the alpha into orders: thresholds, participation-capped
  sizing, price choice, cancel / re-place, close unwind. crucible's rewrite is sht-demo chrono run_s; its evidence vs
  guesses are in docs/RUN_S.md. Next: decode runS's open items from its own code (send gate, price rule, size formula,
  tpub / adur / rvts / neg_nmvcst / tqub / nmvcst, vr / poscst, EMS windows, autoCxl, GVpen).
