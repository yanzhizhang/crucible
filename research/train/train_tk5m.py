r"""Train a tk5m-shaped LightGBM ensemble: session sub-models x fits, PM's parameter block, PM's folder layout.

Shape (``docs/PM_DATA.md`` section 7): one sub-model per session of the day by exchange time (PM: s1 09:30-09:40,
s2 to 10:00, s3 to 14:30, s4 to the close), each trained on its own rows; N fits per session with their own seeds
(PM: 3, ``livev1_fit{1,2,3}``); objective regression on the featFile's columns (``Column_i`` = featFile data line i),
float32 inputs, NaN = default branch. Parameters default to PM's block (``research/pm_factors/pm_lgb_params.json``)
with the config's overrides and each fit's seeds on top.

Inputs: a feature panel (parquet file(s) or a directory of them; one row per scored snapshot: date, sid, exchange
second of day, local second of day, the price column(s) the label needs, the featFile's columns) and a TOML config
(keys in ``docs/TRAIN.md``; an example is ``research/train/tk5m_example.toml``). The label is a registered function
(``research/train/labels.py``) computed on the whole window before any time-of-day filter or subsample, so a
forward price can come from a row that is not itself sampled.

Output: ``<out>/<tag>/lgb/<prefix><k>/model_<session>.txt`` (LightGBM text), ``<out>/<tag>/<featFile name>`` (a copy)
and ``<out>/<tag>/manifest.json`` (resolved config, label, dates, session map, row counts per session and fit,
parameters per fit, timings). ``predict_tk5m.py`` reads this folder and PM's alike.

    uv run python research/train/train_tk5m.py --panel /data/panel --featfile /path/lgb_fn_v1_209_cte.csv \
        --config research/train/tk5m_example.toml --tag 202701 --out data/models
"""

from __future__ import annotations

import argparse
import copy
import hashlib
import json
import shutil
import sys
import time
import tomllib
from pathlib import Path
from typing import Any

import lightgbm as lgb
import numpy as np
import polars as pl

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import labels as L  # noqa: E402
from predict_tk5m import PM_CUTS, PM_PREFIX, PM_SESSIONS, feature_names, route  # noqa: E402

PM_PARAMS = HERE.parent / "pm_factors" / "pm_lgb_params.json"
SEED_KEYS = (
    "bagging_seed",
    "feature_fraction_seed",
    "extra_seed",
    "drop_seed",
    "data_random_seed",
    "objective_seed",
)
# LightGBM's boolean parameters: the model file prints them 0 / 1, the parser wants "true" / "false"
BOOL_KEYS = frozenset(
    [
        "linear_tree",
        "deterministic",
        "force_col_wise",
        "force_row_wise",
        "extra_trees",
        "first_metric_only",
        "xgboost_dart_mode",
        "uniform_drop",
        "is_enable_sparse",
        "enable_bundle",
        "use_missing",
        "zero_as_missing",
        "feature_pre_filter",
        "pre_partition",
        "two_round",
        "header",
        "is_unbalance",
        "boost_from_average",
        "reg_sqrt",
        "lambdarank_norm",
    ]
)
DEFAULTS: dict[str, Any] = {
    "columns": {"date": "date", "sid": "sid", "exch": "s", "local": "lsod"},
    "window": {"skip": []},
    "sample": {
        "tod": [[34200.0, 41400.0], [46800.0, 53820.0]],
        "subsample": 1.0,
        "seed": 0,
        "min_rows_per_session": 1000,
    },
    "sessions": {"names": list(PM_SESSIONS), "cuts": list(PM_CUTS)},
    "fits": {"prefix": PM_PREFIX, "seeds": "pm", "row_subsample": 1.0, "row_seeds": []},
    "lgb": {"params_file": "", "params": {}, "save_trees": 0},
    "label": {},
}


def merge(base: dict, over: dict) -> dict:
    """Return ``base`` updated recursively with ``over`` (tables merge, other values replace)."""
    out = copy.deepcopy(base)
    for k, v in over.items():
        out[k] = merge(out[k], v) if isinstance(v, dict) and isinstance(out.get(k), dict) else v
    return out


def load_config(path: Path | None, override: dict | None = None) -> dict:
    """Read the TOML config on top of the defaults, then ``override`` (tests, CLI)."""
    cfg = merge(DEFAULTS, tomllib.loads(path.read_text()) if path else {})
    cfg = merge(cfg, override or {})
    if not cfg["label"].get("name"):
        raise SystemExit(
            "config: [label] name is required (registered: " + ", ".join(sorted(L.LABELS)) + ")"
        )
    s = cfg["sessions"]
    if len(s["cuts"]) != len(s["names"]) - 1 or list(s["cuts"]) != sorted(s["cuts"]):
        raise SystemExit(
            f"config: {len(s['names'])} sessions need {len(s['names']) - 1} increasing cuts"
        )
    return cfg


def session_labels(cfg: dict) -> dict[str, dict]:
    """Label spec per session: [label] with [label.session.<name>] merged on top (absent = the shared spec)."""
    base = {k: v for k, v in cfg["label"].items() if k != "session"}
    over = cfg["label"].get("session") or {}
    horizons = ("horizon_s", "horizon_rows", "to", "horizon_turnover", "horizon_turnover_k")
    out = {}
    for s in cfg["sessions"]["names"]:
        o = over.get(s, {})
        b = {k: v for k, v in base.items() if not (k in horizons and any(h in o for h in horizons))}  # a session horizon replaces the shared one
        out[s] = merge(b, o)
    return out


def session_subsample(cfg: dict) -> dict[str, float]:
    """Row share kept per session: [sample] subsample, or [sample.session_subsample] <name> = share."""
    over = cfg["sample"].get("session_subsample") or {}
    return {s: float(over.get(s, cfg["sample"]["subsample"])) for s in cfg["sessions"]["names"]}


def member_mask(df: pl.DataFrame, c: dict, path: Path) -> np.ndarray:
    """Return True for the rows whose (date, sid) is in the membership table ``path`` (Parquet / CSV with date, sid)."""
    mem = pl.read_parquet(path) if path.suffix == ".parquet" else pl.read_csv(path)
    mem = mem.select(pl.col("date").cast(pl.Int64), pl.col("sid").cast(pl.Int64)).unique().with_columns(pl.lit(True).alias("_m"))
    key = df.select(pl.col(c["date"]).cast(pl.Int64).alias("date"), pl.col(c["sid"]).cast(pl.Int64).alias("sid"))
    return key.join(mem, on=["date", "sid"], how="left", maintain_order="left")["_m"].fill_null(False).to_numpy()


def pm_params() -> dict:
    """Return PM's JSON (parameter block, seeds per fit)."""
    return json.loads(PM_PARAMS.read_text())


def fit_seeds(cfg: dict) -> list[dict[str, int]]:
    """Return one seed dict per fit: ``pm`` (PM's six seeds per fit), ints (LightGBM ``seed``) or 6-int lists."""
    seeds = cfg["fits"]["seeds"]
    if seeds == "pm":
        by = pm_params()["seeds_by_fit"]
        return [
            dict(zip(SEED_KEYS, by[k], strict=True))
            for k in sorted(k for k in by if not k.startswith("_"))
        ]
    out = []
    for s in seeds:
        out.append({"seed": int(s)} if isinstance(s, int) else dict(zip(SEED_KEYS, s, strict=True)))
    return out


def base_params(cfg: dict) -> dict:
    """Return PM's parameter block (or the configured file's) with the config's overrides."""
    f = cfg["lgb"]["params_file"]
    src = json.loads(Path(f).read_text()) if f else pm_params()
    params = dict(src.get("params", src))
    params.update(cfg["lgb"]["params"])
    return {k: (("true" if v else "false") if k in BOOL_KEYS else v) for k, v in params.items()}


def select_dates(available: list[int], w: dict) -> list[int]:
    """Return the training dates: [start, end] or the ``days`` latest before ``asof``, minus ``skip``."""
    skip = {int(d) for d in w.get("skip", [])}
    days = sorted(d for d in available if d not in skip)
    if "asof" in w:
        before = [d for d in days if d < int(w["asof"])]
        n = int(w.get("days", len(before)))
        out = before[-n:] if n > 0 else []
    else:
        lo, hi = int(w.get("start", 0)), int(w.get("end", 99999999))
        out = [d for d in days if lo <= d <= hi]
    if not out:
        raise SystemExit(f"window {w}: no dates among {len(available)} panel dates")
    return out


def tod_mask(t: np.ndarray, ranges: list[list[float]]) -> np.ndarray:
    """Return rows whose exchange second of day is in any [lo, hi) range."""
    m = np.zeros(len(t), dtype=bool)
    for lo, hi in ranges:
        m |= (t >= lo) & (t < hi)
    return m


def read_panel(
    paths: list[Path], cfg: dict, names: list[str]
) -> tuple[pl.DataFrame, list[int], int]:
    """Read the window's rows (needed columns only), sorted by (date, sid, exch); also the dates and all rows."""
    c = cfg["columns"]
    files = [f for p in paths for f in (sorted(p.rglob("*.parquet")) if p.is_dir() else [p])]
    lf = pl.scan_parquet(files)
    have = lf.collect_schema().names()
    need = [c["date"], c["sid"], c["exch"]]
    for lab in session_labels(cfg).values():  # every session's label inputs
        need += [lab[k] for k in ("price", "turnover_col", "cum_amount", "cum_volume") if lab.get(k)]
        hedge = lab.get("hedge") or {}
        need += [hedge["index_col"]] if "index_col" in hedge else []
    need = list(dict.fromkeys(need))
    need += [c["local"]] if c["local"] in have else []
    missing = [k for k in [*need, *names] if k not in have]
    if missing:
        raise SystemExit(f"panel lacks {len(missing)} column(s), e.g. {missing[:5]}")
    total = lf.select(pl.len()).collect().item()
    dates = sorted(
        lf.select(pl.col(c["date"]).unique()).collect().to_series().cast(pl.Int64).to_list()
    )
    win = select_dates(dates, cfg["window"])
    df = (
        lf.filter(pl.col(c["date"]).is_in(win))
        .select(list(dict.fromkeys(need + names)))
        .sort(c["date"], c["sid"], c["exch"], maintain_order=True)
        .collect()
    )
    return df, win, total


def train(
    panel_paths: list[Path], featfile: Path, cfg: dict, tag: str, out: Path, force: bool = False
) -> Path:
    """Train every session x fit, write the folder; return ``<out>/<tag>``."""
    t0 = time.perf_counter()
    timing: dict[str, float] = {}
    dst = out / tag
    if dst.exists():
        if not force:
            raise SystemExit(f"{dst} exists (use --force to replace)")
        shutil.rmtree(dst)
    names = feature_names(featfile)
    c = cfg["columns"]
    cols = L.Cols(c["date"], c["sid"], c["exch"], c["local"])
    df, win, total = read_panel(panel_paths, cfg, names)
    timing["read_s"] = time.perf_counter() - t0

    t1 = time.perf_counter()
    specs = session_labels(cfg)
    ys: dict[str, np.ndarray] = {}  # one label array per distinct spec
    for spec in specs.values():
        key = json.dumps(spec, sort_keys=True, default=str)
        if key not in ys:
            ys[key] = L.compute(df, cols, spec)
    y_of = {s: ys[json.dumps(spec, sort_keys=True, default=str)] for s, spec in specs.items()}
    timing["label_s"] = time.perf_counter() - t1
    t = df[c["exch"]].to_numpy().astype(np.float64)
    smp = cfg["sample"]
    sess_names, cuts = cfg["sessions"]["names"], cfg["sessions"]["cuts"]
    which = route(t, cuts)
    share = session_subsample(cfg)
    draw = np.random.default_rng(int(smp["seed"])).random(len(t))
    in_tod = tod_mask(t, smp["tod"])
    if smp.get("members"):  # only a stock's rows on the days it was a member (e.g. the nine-index union, per day)
        in_tod &= member_mask(df, c, Path(smp["members"]))
    # a row is kept for its own session: that session's label finite, in the tod ranges, under that session's share
    keep = np.zeros(len(t), dtype=bool)
    for i, s in enumerate(sess_names):
        m = (which == i) & np.isfinite(y_of[s]) & in_tod
        keep |= m & (draw < share[s]) if share[s] < 1.0 else m
    y = np.full(len(t), np.nan)
    for i, s in enumerate(sess_names):
        y[which == i] = y_of[s][which == i]
    n_labeled = int(np.isfinite(y).sum())
    X = df.select(names).to_numpy().astype(np.float32)  # PM's models see float32 values
    del df

    params = base_params(cfg)
    seeds = fit_seeds(cfg)
    fits = cfg["fits"]
    row_seeds = list(fits["row_seeds"]) or list(range(1, len(seeds) + 1))
    save_trees = int(cfg["lgb"]["save_trees"]) or None
    rows: dict[str, dict[str, int]] = {}
    per_fit_params: dict[str, dict] = {}
    t2 = time.perf_counter()
    for k, sd in enumerate(seeds, start=1):
        fit_name = f"{fits['prefix']}{k}"
        p = {**params, **sd}
        per_fit_params[fit_name] = sd
        fit_keep = keep
        if fits["row_subsample"] < 1.0:
            r = np.random.default_rng(int(row_seeds[k - 1])).random(len(y))
            fit_keep = keep & (r < float(fits["row_subsample"]))
        (dst / "lgb" / fit_name).mkdir(parents=True, exist_ok=True)
        for i, s in enumerate(sess_names):
            m = fit_keep & (which == i)
            n = int(m.sum())
            rows.setdefault(s, {})[fit_name] = n
            if n < int(smp["min_rows_per_session"]):
                raise SystemExit(
                    f"{fit_name} {s}: {n} rows < min_rows_per_session {smp['min_rows_per_session']}"
                )
            ds = lgb.Dataset(X[m], label=y[m], free_raw_data=True)
            booster = lgb.train(p, ds)
            booster.save_model(
                str(dst / "lgb" / fit_name / f"model_{s}.txt"), num_iteration=save_trees
            )
            timing[f"{fit_name}_{s}_s"] = time.perf_counter() - t2
            t2 = time.perf_counter()
    shutil.copyfile(featfile, dst / featfile.name)
    timing["total_s"] = time.perf_counter() - t0
    meta = {
        "tool": "research/train/train_tk5m.py",
        "tag": tag,
        "lightgbm": lgb.__version__,
        "config": cfg,
        "label": cfg["label"],
        "label_per_session": specs,
        "subsample_per_session": share,
        "featfile": {
            "name": featfile.name,
            "n": len(names),
            "md5": hashlib.md5(featfile.read_bytes()).hexdigest(),
        },
        "dates": win,
        "sessions": {"names": sess_names, "cuts": cuts},
        "rows": {
            "panel_total": total,
            "window": len(y),
            "labeled": n_labeled,
            "sampled": int(keep.sum()),
            "per_session_fit": rows,
        },
        "params": params,
        "seeds_per_fit": per_fit_params,
        "timings": {k: round(v, 3) for k, v in timing.items()},
    }
    (dst / "manifest.json").write_text(json.dumps(meta, indent=1, default=str) + "\n")
    return dst


def main(argv: list[str] | None = None) -> None:
    """Run the CLI (see the module docstring)."""
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument(
        "--panel", type=Path, nargs="+", required=True, help="parquet file(s) or folder(s)"
    )
    ap.add_argument(
        "--featfile", type=Path, required=True, help="column order (Column_i = data line i)"
    )
    ap.add_argument("--config", type=Path, required=True, help="TOML")
    ap.add_argument(
        "--set",
        action="append",
        default=[],
        help="override, e.g. lgb.params.num_threads=8 (TOML value)",
    )
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", type=Path, default=Path("data/models"))
    ap.add_argument("--force", action="store_true", help="replace an existing <out>/<tag>")
    a = ap.parse_args(argv)
    over: dict = {}
    for kv in a.set:
        key, val = kv.split("=", 1)
        node = over
        *path, leaf = key.split(".")
        for part in path:
            node = node.setdefault(part, {})
        node[leaf] = tomllib.loads(f"v = {val}")["v"]
    cfg = load_config(a.config, over)
    dst = train(a.panel, a.featfile, cfg, a.tag, a.out, a.force)
    meta = json.loads((dst / "manifest.json").read_text())
    print(
        f"-> {dst}: dates {meta['dates'][0]}..{meta['dates'][-1]} ({len(meta['dates'])}), rows {meta['rows']}"
    )
    print(f"timings {meta['timings']['total_s']} s")


if __name__ == "__main__":
    main()
