r"""Predict with a tk5m-shaped LightGBM folder (ours from train_tk5m.py, or PM's real one) -> an alpha parquet.

Folder layout (PM's): ``<models>/lgb/<prefix><k>/model_<session>.txt``, e.g. PM's
``models/tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}/model_s{1..4}.txt``. ``--models`` is the folder holding ``lgb/`` (or the
``lgb`` folder itself); ``--prefix`` picks the fit folders (default ``livev1_fit``, PM's); fits are ordered by their
numeric suffix. featFile: ``--featfile`` (PM's ``models/lgb_fn_v1_209_cte.csv``: a header plus one line per column,
``Column_i`` = data line i), else the one csv next to ``lgb/`` (our folders carry a copy).

Per row: the session is chosen by exchange time of day (cuts from our manifest.json, else PM's 09:40 / 10:00 / 14:30;
a row before the first cut goes to the first session); the row's 209 values are cast to float32 as PM does (one
``LGBM_BoosterPredictForMat`` per row and fit on a float32 matrix), and the prediction is the mean of the session's fits,
computed by ``research/pm_capture/alpha_cmp.py``'s ``ens`` (sum in fit order / number of fits). NaN takes the default
branch.

Output, PM's alpha.parquet shape (``docs/PM_RUNTIME_RUN.md``): sid (i64), date (i64), src_epoch (f64, exchange time,
epoch s), rec_epoch (f64, local receive time, epoch s), alpha (f64); ``--with-session`` adds the session name. It is
read by ``alpha_cmp.py --alpha`` and by the mock host's converter::

    uv run python research/strategy/mock_host/lake_to_md.py signals --in alpha.parquet --date D --date-col date \
        --symbol-col sid --local-col rec_epoch --exch-col src_epoch --value-col alpha --time-unit s --out sig.bin

Panel columns (names are arguments): date (YYYYMMDD; derived from src_epoch when absent), sid, exchange second of day
(``s``; derived from src_epoch when absent), local second of day (``lsod``; rec_epoch when present), the featFile's
columns. An engine ``matrix_<D>.parquet`` (sid, src_epoch, s, t, lsod, 209 columns) is such a panel.

    uv run python research/train/predict_tk5m.py --panel matrix_D.parquet --models /path/models/tk5m/202609 \
        --featfile /path/models/lgb_fn_v1_209_cte.csv --out alpha_D.parquet
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

import lightgbm as lgb
import numpy as np
import polars as pl

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "pm_capture"))
sys.path.insert(0, str(HERE.parent / "engine"))
from alpha_cmp import ens  # noqa: E402  -- PM's 3-fit mean, shared with the alpha comparison
from matrix import feature_names  # noqa: E402  -- the featFile reader every PM tool uses

PM_PREFIX = "livev1_fit"
PM_SESSIONS = ("s1", "s2", "s3", "s4")
PM_CUTS = (34800.0, 36000.0, 52200.0)  # 09:40, 10:00, 14:30 exchange time
CST_OFFSET = 28800


def route(exch_sod: np.ndarray, cuts: tuple[float, ...] | list[float]) -> np.ndarray:
    """Return the session index of each row: i such that cuts[i-1] < t <= cuts[i] (by exchange time).

    A row stamped exactly on a cut belongs to the EARLIER session: PM's alpha on 1208 matches within 1e-9 on all 574 cut
    rows that way and on none the other way (relay, 2026-12-12).
    """
    return np.searchsorted(np.asarray(cuts, dtype=np.float64), exch_sod, side="left")


def fit_dirs(lgb_dir: Path, prefix: str) -> list[Path]:
    """Return the fit folders ``<prefix><k>`` under ``lgb_dir``, ordered by k."""
    pat = re.compile(re.escape(prefix) + r"(\d+)$")
    found = [(int(m[1]), p) for p in lgb_dir.iterdir() if p.is_dir() and (m := pat.match(p.name))]
    if not found:
        raise SystemExit(f"{lgb_dir}: no fit folders named {prefix}<k>")
    return [p for _, p in sorted(found)]


def lgb_root(models: Path) -> Path:
    """Return the ``lgb`` folder of a model folder (or the folder itself when it is one)."""
    return models if models.name == "lgb" else models / "lgb"


def load_models(models: Path, prefix: str = PM_PREFIX) -> dict[str, list[lgb.Booster]]:
    """Return session -> its fits' boosters (fit order), from ``<models>/lgb/<prefix><k>/model_<session>.txt``."""
    out: dict[str, list[lgb.Booster]] = {}
    dirs = fit_dirs(lgb_root(models), prefix)
    for d in dirs:
        for m in sorted(d.glob("model_*.txt")):
            out.setdefault(m.stem.removeprefix("model_"), []).append(lgb.Booster(model_file=str(m)))
    bad = {s: len(b) for s, b in out.items() if len(b) != len(dirs)}
    if bad:
        raise SystemExit(f"{models}: sessions missing in some of the {len(dirs)} fits: {bad}")
    return out


def manifest(models: Path) -> dict:
    """Return our manifest.json next to ``lgb/`` ({} for PM's folders, which have none)."""
    f = lgb_root(models).parent / "manifest.json"
    return json.loads(f.read_text()) if f.exists() else {}


def find_featfile(models: Path, given: Path | None) -> Path:
    """Return the featFile: the given one, else the single csv next to ``lgb/``."""
    if given is not None:
        return given
    csvs = sorted(lgb_root(models).parent.glob("*.csv"))
    if len(csvs) != 1:
        raise SystemExit(f"{models}: give --featfile ({len(csvs)} csv files next to lgb/)")
    return csvs[0]


def sessions_of(models: dict[str, list[lgb.Booster]], meta: dict) -> tuple[list[str], list[float]]:
    """Return (session names in time order, cuts): from the manifest, else PM's map."""
    if "sessions" in meta:
        names, cuts = meta["sessions"]["names"], meta["sessions"]["cuts"]
    else:
        names, cuts = list(PM_SESSIONS), list(PM_CUTS)
    if sorted(names) != sorted(models):
        raise SystemExit(f"model sessions {sorted(models)} != session map {names}")
    if len(cuts) != len(names) - 1:
        raise SystemExit(f"{len(names)} sessions need {len(names) - 1} cuts, got {cuts}")
    return names, cuts


def prepare(panel: pl.DataFrame, date: str, sid: str, exch: str, local: str) -> pl.DataFrame:
    """Add the missing date / exchange / local columns from src_epoch / rec_epoch where the panel lacks them."""
    cst = pl.col("src_epoch") + CST_OFFSET
    add = []
    if date not in panel.columns:
        if "src_epoch" not in panel.columns:
            raise SystemExit(f"panel has neither {date!r} nor src_epoch")
        day = (cst // 86400).cast(pl.Int32).cast(pl.Date).dt.strftime("%Y%m%d").cast(pl.Int64)
        add.append(day.alias(date))
    if exch not in panel.columns:
        if "src_epoch" not in panel.columns:
            raise SystemExit(f"panel has neither {exch!r} nor src_epoch")
        add.append((cst % 86400).alias(exch))
    if local not in panel.columns and "rec_epoch" in panel.columns:
        add.append(((pl.col("rec_epoch") + CST_OFFSET) % 86400).alias(local))
    if sid not in panel.columns:
        raise SystemExit(f"panel has no {sid!r} column")
    return panel.with_columns(add) if add else panel


def midnight(dates: pl.Expr) -> pl.Expr:
    """Return epoch seconds of 00:00 Beijing on YYYYMMDD dates."""
    d = dates.cast(pl.String).str.strptime(pl.Date, "%Y%m%d")
    return d.cast(pl.Int32).cast(pl.Float64) * 86400.0 - CST_OFFSET


def predict_frame(
    panel: pl.DataFrame,
    models: dict[str, list[lgb.Booster]],
    names: list[str],
    sessions: list[str],
    cuts: list[float],
    exch: str = "s",
) -> tuple[np.ndarray, np.ndarray]:
    """Return (prediction, session index) per row: float32 inputs, the row's session, mean of its fits."""
    missing = [n for n in names if n not in panel.columns]
    if missing:
        raise SystemExit(f"panel lacks {len(missing)} featFile columns, e.g. {missing[:5]}")
    nf = {b.num_feature() for v in models.values() for b in v}
    if nf != {len(names)}:
        raise SystemExit(f"models take {nf} features, the featFile has {len(names)}")
    X = panel.select(names).to_numpy().astype(np.float32)  # PM feeds LightGBM float32
    which = route(panel[exch].to_numpy().astype(np.float64), cuts)
    pred = np.full(panel.height, np.nan)
    for i, s in enumerate(sessions):
        m = which == i
        if m.any():
            pred[m] = ens(models[s], X[m])
    return pred, which


def alpha_frame(
    panel: pl.DataFrame,
    pred: np.ndarray,
    which: np.ndarray,
    sessions: list[str],
    cols: tuple[str, str, str, str],
    with_session: bool = False,
) -> pl.DataFrame:
    """Build the alpha parquet frame: sid, date, src_epoch, rec_epoch, alpha (+ session)."""
    date, sid, exch, local = cols
    base = midnight(pl.col(date))
    src = (
        pl.col("src_epoch")
        if "src_epoch" in panel.columns
        else base + pl.col(exch).cast(pl.Float64)
    )
    if "rec_epoch" in panel.columns:
        rec = pl.col("rec_epoch")
    elif local in panel.columns:
        rec = base + pl.col(local).cast(pl.Float64)
    else:
        rec = src
    out = panel.select(
        pl.col(sid).cast(pl.Int64).alias("sid"),
        pl.col(date).cast(pl.Int64).alias("date"),
        src.cast(pl.Float64).alias("src_epoch"),
        rec.cast(pl.Float64).alias("rec_epoch"),
        pl.Series("alpha", pred, dtype=pl.Float64),
    )
    if with_session:
        out = out.with_columns(pl.Series("session", np.asarray(sessions)[which], dtype=pl.String))
    return out


def main(argv: list[str] | None = None) -> None:
    """Run the CLI (see the module docstring)."""
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument("--panel", type=Path, nargs="+", required=True, help="parquet file(s)")
    ap.add_argument(
        "--models", type=Path, required=True, help="folder holding lgb/ (or lgb/ itself)"
    )
    ap.add_argument("--prefix", default=PM_PREFIX, help="fit folder name prefix (PM: livev1_fit)")
    ap.add_argument("--featfile", type=Path, help="default: the csv next to lgb/")
    ap.add_argument("--dates", help="comma list of YYYYMMDD to keep")
    ap.add_argument("--date-col", default="date")
    ap.add_argument("--sid-col", default="sid")
    ap.add_argument("--exch-col", default="s", help="exchange second of day")
    ap.add_argument("--local-col", default="lsod", help="local second of day")
    ap.add_argument("--with-session", action="store_true")
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args(argv)
    models = load_models(a.models, a.prefix)
    names = feature_names(find_featfile(a.models, a.featfile))
    sessions, cuts = sessions_of(models, manifest(a.models))
    panel = prepare(pl.concat([pl.read_parquet(p) for p in a.panel], how="diagonal_relaxed"),
                    a.date_col, a.sid_col, a.exch_col, a.local_col)  # fmt: skip
    if a.dates:
        panel = panel.filter(pl.col(a.date_col).is_in([int(d) for d in a.dates.split(",")]))
    pred, which = predict_frame(panel, models, names, sessions, cuts, a.exch_col)
    cols = (a.date_col, a.sid_col, a.exch_col, a.local_col)
    out = alpha_frame(panel, pred, which, sessions, cols, a.with_session)
    a.out.parent.mkdir(parents=True, exist_ok=True)
    out.write_parquet(a.out)
    per = {s: int((which == i).sum()) for i, s in enumerate(sessions)}
    print(
        f"{out.height:,} rows -> {a.out}; per session {per}; fits {len(next(iter(models.values())))}"
    )


if __name__ == "__main__":
    main()
