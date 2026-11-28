# PM runtime logic config (cfg.json + signal_cfg): structure decoded on 97 (key / type trees only, no values)

Sources: relay transcripts of 2026-11-29 (97 /work/pmrun/20261127/exec/cfg.json and the signal_cfg file). Values stay on 97.
Status: part 1 (trees); open: the lgbm_config file, the reader classes and what they do (eHms schedule, blend, any threshold /
top-N / position logic).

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
