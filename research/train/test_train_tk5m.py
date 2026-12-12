r"""Tests of the tk5m training skeleton on synthetic data (no real data): layout, routing, ensemble, labels, signal.

uv run python -m pytest research/train/test_train_tk5m.py -q
uv run python research/train/test_train_tk5m.py          # self-runner when pytest is missing
"""

from __future__ import annotations

import atexit
import inspect
import json
import shutil
import sys
import tempfile
import traceback
from pathlib import Path

import lightgbm as lgb
import numpy as np
import polars as pl

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "strategy" / "mock_host"))
import labels as L  # noqa: E402
import predict_tk5m as P  # noqa: E402
import train_tk5m as T  # noqa: E402

N_FEAT = 209
SIGNAL_COL, NAN_COL = 7, 11
DATES = [20260105, 20260106, 20260107, 20260108]
SIDS = [1, 2, 600000, 600001, 300001, 688001]
FAST = {
    "num_iterations": 30,
    "learning_rate": 0.1,
    "num_leaves": 8,
    "max_depth": 3,
    "num_threads": 2,
    "deterministic": 1,
    "force_row_wise": 1,
}


def names() -> list[str]:
    """Return the synthetic featFile's column names."""
    return [f"zz{i}.a" for i in range(N_FEAT)]


def write_featfile(path: Path) -> Path:
    """Write a featFile like PM's: a header line plus one name per line."""
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("name\n" + "".join(f"{n}\n" for n in names()), newline="\n")
    return path


def synth_panel() -> pl.DataFrame:
    """Build days x sids x 30 s rows with a planted signal in one column, NaNs in another, and an index."""
    rng = np.random.default_rng(12345)
    times = np.concatenate([np.arange(34200, 41400, 30), np.arange(46800, 53820, 30)]).astype(
        np.float64
    )
    parts = []
    for d in DATES:
        idx = 3000.0 * np.exp(np.cumsum(rng.normal(0, 3e-4, len(times))))
        for sid in SIDS:
            f = rng.normal(0, 1, (len(times), N_FEAT))
            f[rng.random(len(times)) < 0.3, NAN_COL] = np.nan
            sig = f[:, SIGNAL_COL]
            step = np.concatenate(
                [[0.0], 2e-3 * sig[:-1] + 1e-3 * rng.normal(0, 1, len(times) - 1)]
            )
            step += np.concatenate([[0.0], np.diff(np.log(idx))])  # beta 1 to the index
            mid = 10.0 * np.exp(np.cumsum(step))
            cols = {
                "date": np.full(len(times), d, dtype=np.int64),
                "sid": np.full(len(times), sid, dtype=np.int64),
                "s": times,
                "lsod": times + 0.05,
                "mid": mid,
                "idx_hs300": idx,
            }
            cols |= {n: f[:, i] for i, n in enumerate(names())}
            parts.append(pl.DataFrame(cols))
    return pl.concat(parts).sort("date", "sid", "s")


def config(prefix: str = "mine_fit") -> dict:
    """Return a fast training config on the first three synthetic days."""
    return T.load_config(
        None,
        {
            "window": {"start": DATES[0], "end": DATES[2]},
            "sample": {"min_rows_per_session": 50},
            "fits": {"prefix": prefix},
            "lgb": {"params": FAST},
            "label": {
                "name": "fwd_return",
                "price": "mid",
                "horizon_s": 60,
                "units": "bp",
                "clip": 500,
            },
        },
    )


_STATE: dict = {}


def trained() -> dict:
    """Train once per process into a temporary folder; return paths and the panel."""
    if not _STATE:
        tmp = Path(tempfile.mkdtemp(prefix="tk5m_test_"))
        atexit.register(shutil.rmtree, tmp, True)
        panel = synth_panel()
        panel.write_parquet(tmp / "panel.parquet")
        ff = write_featfile(tmp / "lgb_fn_test_209.csv")
        dst = T.train([tmp / "panel.parquet"], ff, config(), "t1", tmp / "models")
        _STATE.update(tmp=tmp, panel=panel, featfile=ff, dst=dst)
    return _STATE


def test_layout() -> None:
    """The folder has PM's layout, the featFile copy and a manifest with row counts per session and fit."""
    st = trained()
    dst: Path = st["dst"]
    for k in (1, 2, 3):
        for s in ("s1", "s2", "s3", "s4"):
            f = dst / "lgb" / f"mine_fit{k}" / f"model_{s}.txt"
            assert f.exists(), f
    txt = (dst / "lgb" / "mine_fit1" / "model_s1.txt").read_text()
    assert "objective=regression" in txt
    assert "Column_0 Column_1" in txt
    assert f"Column_{N_FEAT - 1}" in txt
    b = lgb.Booster(model_file=str(dst / "lgb" / "mine_fit2" / "model_s3.txt"))
    assert b.num_feature() == N_FEAT
    assert b.num_trees() == FAST["num_iterations"]
    assert (
        "[bagging_seed: 400]" in (dst / "lgb" / "mine_fit2" / "model_s3.txt").read_text()
    )  # PM fit2 seed
    assert (dst / "lgb_fn_test_209.csv").read_bytes() == st["featfile"].read_bytes()
    import json

    meta = json.loads((dst / "manifest.json").read_text())
    assert meta["dates"] == DATES[:3]
    per = meta["rows"]["per_session_fit"]
    assert set(per) == {"s1", "s2", "s3", "s4"}
    assert all(n >= 50 for v in per.values() for n in v.values())
    assert sum(per[s]["mine_fit1"] for s in per) == meta["rows"]["sampled"]
    assert meta["label"]["name"] == "fwd_return"


def test_route_boundaries() -> None:
    """Rows route by exchange time; a row exactly at a cut goes to the EARLIER session (PM's alpha, 1208)."""
    t = np.array(
        [
            34200,
            34799.999,
            34800,
            34800.001,
            35999.5,
            36000,
            36000.5,
            52199.99,
            52200,
            52200.01,
            53819,
            33000.0,
        ]
    )
    assert P.route(t, P.PM_CUTS).tolist() == [0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 0]


def test_mean_equals_manual() -> None:
    """The prediction equals the manual mean of the row's session fits on float32 inputs."""
    st = trained()
    models = P.load_models(st["dst"], "mine_fit")
    sess, cuts = P.sessions_of(models, P.manifest(st["dst"]))
    panel = st["panel"].filter(pl.col("date") == DATES[3])
    pred, which = P.predict_frame(panel, models, names(), sess, cuts)
    X = panel.select(names()).to_numpy().astype(np.float32)
    for i, s in enumerate(sess):
        m = which == i
        b = models[s]
        manual = (b[0].predict(X[m]) + b[1].predict(X[m]) + b[2].predict(X[m])) / 3
        assert np.array_equal(pred[m], manual), s
    assert np.isfinite(pred).all()


def test_float32_inputs() -> None:
    """A value that differs from its float32 cast predicts as the float32 value does."""
    st = trained()
    models = P.load_models(st["dst"], "mine_fit")
    sess, cuts = P.sessions_of(models, {})
    row = st["panel"].filter(pl.col("date") == DATES[3]).head(1)
    p64, _ = P.predict_frame(row, models, names(), sess, cuts)
    row32 = row.with_columns([pl.col(n).cast(pl.Float32).cast(pl.Float64) for n in names()])
    p32, _ = P.predict_frame(row32, models, names(), sess, cuts)
    assert p64[0] == p32[0]


def tiny() -> pl.DataFrame:
    """Hand-checkable rows: one sid across the lunch break and the day end, one at the open."""
    s1 = [41340, 41370, 46800, 46830, 53760, 53790, 53820]
    s2 = [34200, 34230]
    idx = {41340: 100, 41370: 101, 46800: 102, 46830: 103, 53760: 104, 53790: 105, 53820: 106,
           34200: 99, 34230: 98}  # fmt: skip
    return pl.DataFrame(
        {
            "date": [20260105] * 9,
            "sid": [1] * 7 + [2] * 2,
            "s": [float(x) for x in s1 + s2],
            "mid": [10.0, 11, 12, 13, 14, 15, 16, 20, 22],
            "idx": [float(idx[x]) for x in s1 + s2],
        }
    )


def lab(**p: object) -> np.ndarray:
    """Run a label on the tiny frame."""
    return L.compute(tiny(), L.Cols(), {"price": "mid", **p})


def close(a: np.ndarray, b: list[float]) -> bool:
    """Compare with NaN == NaN."""
    return bool(np.allclose(a, np.array(b, dtype=np.float64), equal_nan=True, rtol=0, atol=1e-12))


def test_label_seconds_trading_clock() -> None:
    """60 s on the trading clock spans the break; past 14:57 and at a group end there is no label."""
    nan = np.nan
    y = lab(name="fwd_return", horizon_s=60)
    assert close(
        y, [12 / 10 - 1, 13 / 11 - 1, 13 / 12 - 1, 0.0, 16 / 14 - 1, nan, nan, 22 / 20 - 1, 0.0]
    )
    y = lab(name="fwd_return", horizon_s=60, max_stale_s=30)
    assert close(
        y, [12 / 10 - 1, 13 / 11 - 1, 13 / 12 - 1, nan, 16 / 14 - 1, nan, nan, 22 / 20 - 1, nan]
    )


def test_label_session_clock() -> None:
    """On the session clock a horizon that leaves the morning has no label."""
    nan = np.nan
    y = lab(name="fwd_return", horizon_s=60, clock="session")
    assert close(
        y, [11 / 10 - 1, nan, 13 / 12 - 1, 13 / 13 - 1, 16 / 14 - 1, nan, nan, 22 / 20 - 1, 0.0]
    )


def test_label_rows() -> None:
    """A row horizon stays in its (date, sid) group; the session clock stops it at the break."""
    nan = np.nan
    y = lab(name="fwd_return", horizon_rows=1)
    assert close(y, [11 / 10 - 1, 12 / 11 - 1, 13 / 12 - 1, 14 / 13 - 1, 15 / 14 - 1, 16 / 15 - 1, nan,
                     22 / 20 - 1, nan])  # fmt: skip
    y = lab(name="fwd_return", horizon_rows=1, clock="session")
    assert np.isnan(y[1])
    assert np.isclose(y[0], 0.1)


def test_label_units_clip_hedge() -> None:
    """Units, clip and the two hedges on the first row (stock 10 -> 12, index 100 -> 102)."""
    assert np.isclose(lab(name="fwd_return", horizon_s=60, units="bp")[0], 2000.0)
    assert np.isclose(lab(name="fwd_return", horizon_s=60, units="log")[0], np.log(1.2))
    assert lab(name="fwd_return", horizon_s=60, units="bp", clip=1000)[0] == 1000.0
    assert lab(name="fwd_return", horizon_s=60, units="bp", clip=[-5, 500])[0] == 500.0
    h = lab(name="fwd_return", horizon_s=60, hedge={"index_col": "idx", "method": "diff"})
    assert np.isclose(h[0], 0.2 - 0.02)
    assert np.isclose(h[7], 0.1 - (98 / 99 - 1))
    h = lab(
        name="fwd_return", horizon_s=60, hedge={"index_col": "idx", "method": "beta", "beta": 0.5}
    )
    assert np.isclose(h[0], 0.2 - 0.5 * 0.02)


def test_label_vwap() -> None:
    """VWAP over (t, t + h] from cumulative amount / volume against mid(t); a window with no volume is NaN."""
    p = tiny().with_columns(
        pl.Series("cv", [100.0, 200, 300, 300, 400, 500, 600, 10, 20]),
        pl.Series("ca", [1000.0, 2100, 3300, 3300, 4700, 6200, 7800, 200, 420]),
    )
    spec = {
        "name": "fwd_vwap_return",
        "price": "mid",
        "horizon_s": 60,
        "cum_amount": "ca",
        "cum_volume": "cv",
    }
    y = L.compute(p, L.Cols(), spec)
    assert np.isclose(
        y[0], (3300 - 1000) / (300 - 100) / 10 - 1
    )  # 11:29:00 -> 13:00:00 on the trading clock
    assert np.isnan(y[2])  # 13:00:00 -> 13:01:00 (46830 holds no new volume): no trade, no VWAP
    assert np.isclose(y[7], (420 - 200) / (20 - 10) / 20 - 1)


def test_label_to_close_and_bar() -> None:
    """'to': close = the day end (14:57:00 by default), bar:<s> = the end of the current trading-clock bar."""
    y = lab(name="fwd_return", to="close")
    assert np.isclose(y[4], 16 / 14 - 1)  # 14:56:00 -> the 14:57:00 row
    assert np.isnan(y[6])  # the row at the close has no forward
    y = lab(name="fwd_return", to="bar:300")
    assert np.isclose(y[0], 12 / 10 - 1)  # 11:29:00 (trading 7140) -> bar end 7200 = 13:00:00


def test_label_turnover_horizon() -> None:
    """horizon_turnover: the target is the first row whose cumulative turnover reaches this row's + N, inside the day."""
    p = tiny().with_columns(pl.Series("ca", [1000.0, 2100, 3300, 3300, 4700, 6200, 7800, 200, 420]))
    y = L.compute(
        p,
        L.Cols(),
        {"name": "fwd_return", "price": "mid", "horizon_turnover": 2000, "turnover_col": "ca"},
    )
    assert np.isclose(y[0], 12 / 10 - 1)  # 1000 + 2000 -> first >= 3000 is the 3300 row
    assert np.isclose(y[3], 15 / 13 - 1)  # 3300 + 2000 -> 6200
    assert np.isnan(y[6])  # no turnover left in the day
    assert np.isnan(y[7])  # sid 2: 200 + 2000 never reached
    # activity-scaled: 60-s bucket turnovers of sid 1 are 1100 / 1200 / 2900 / 1600 -> median 1400, N = 1 x 1400
    ya = L.compute(p, L.Cols(), {"name": "fwd_return", "price": "mid", "horizon_turnover_k": 1.0, "turnover_col": "ca"})
    assert np.isclose(ya[0], 12 / 10 - 1)  # 1000 + 1400 -> 3300
    assert np.isclose(ya[3], 14 / 13 - 1)  # 3300 + 1400 -> 4700


def test_label_post_steps() -> None:
    """winsor_mad keeps every value within median +- k MAD of its (date, bucket) cross-section; vol_norm is scale-free."""
    p = synth_panel().filter(pl.col("date") == DATES[0])
    base = {"name": "fwd_return", "price": "mid", "horizon_s": 60}
    y = L.compute(p, L.Cols(), {**base, "winsor_mad": 3})
    raw = L.compute(p, L.Cols(), base)
    df = pl.DataFrame({"s": p["s"], "r": raw, "y": y}).filter(pl.col("r").is_not_nan())
    st = df.group_by("s").agg(
        pl.col("r").median().alias("m"),
        (pl.col("r") - pl.col("r").median()).abs().median().alias("mad"),
        (pl.col("y") - pl.col("r").median()).abs().max().alias("dev"),
    )
    assert (st["dev"] <= 3 * st["mad"] + 1e-15).all()
    v = {**base, "vol_norm": {"price": "mid", "ret_s": 60, "window_s": 600}}
    a = L.compute(p, L.Cols(), v)
    b = L.compute(p.with_columns(pl.col("mid") * 2.0), L.Cols(), v)
    assert np.isfinite(a).sum() > 0
    assert np.allclose(a, b, equal_nan=True, rtol=1e-9, atol=0)


def test_label_mean_and_xs() -> None:
    """The window mean over (t, t + h]; the cross-sectional variant has zero mean per bucket."""
    y = lab(name="fwd_mean_return", horizon_s=60)
    assert np.isclose(y[0], 11.5 / 10 - 1)
    p = synth_panel().filter(pl.col("date") == DATES[0])
    y = L.compute(p, L.Cols(), {"name": "fwd_return_xs", "price": "mid", "horizon_s": 60})
    df = pl.DataFrame({"s": p["s"], "y": y}).filter(pl.col("y").is_not_nan())
    assert df.group_by("s").agg(pl.col("y").mean().abs())["y"].max() < 1e-12


def test_label_ols_hedge() -> None:
    """The ols beta recovers the planted beta of 1 to the index."""
    p = synth_panel().filter(pl.col("date") == DATES[0])
    raw = L.compute(
        p, L.Cols(), {"name": "fwd_return", "price": "mid", "horizon_s": 60, "units": "log"}
    )
    h = {"index_col": "idx_hs300", "method": "beta", "beta": "ols"}
    hed = L.compute(
        p,
        L.Cols(),
        {"name": "fwd_return", "price": "mid", "horizon_s": 60, "units": "log", "hedge": h},
    )
    ok = np.isfinite(raw) & np.isfinite(hed)
    assert np.var(hed[ok]) < np.var(raw[ok])


def test_planted_signal() -> None:
    """Out of sample (day 4) the ensemble predicts the planted label far better than noise."""
    st = trained()
    models = P.load_models(st["dst"], "mine_fit")
    sess, cuts = P.sessions_of(models, P.manifest(st["dst"]))
    panel = st["panel"].filter(pl.col("date") == DATES[3])
    pred, _ = P.predict_frame(panel, models, names(), sess, cuts)
    y = L.compute(panel, L.Cols(), {"name": "fwd_return", "price": "mid", "horizon_s": 60})
    ok = np.isfinite(y)
    r = np.corrcoef(pred[ok], y[ok])[0, 1]
    noise = np.random.default_rng(0).normal(size=ok.sum())
    print(f"planted signal: out-of-sample corr {r:.3f} over {int(ok.sum())} rows")
    assert r > 0.3, r
    assert abs(np.corrcoef(noise, y[ok])[0, 1]) < 0.1


def test_pm_layout_roundtrip(tmp_path: Path) -> None:
    """Our fits copied into PM's exact layout and names load through the same loader and predict identically."""
    st = trained()
    root = tmp_path / "models"
    month = root / "tk5m" / "202609"
    for k in (1, 2, 3):
        shutil.copytree(st["dst"] / "lgb" / f"mine_fit{k}", month / "lgb" / f"livev1_fit{k}")
    shutil.copytree(
        st["dst"] / "lgb" / "mine_fit1", month / "lgb" / "other_fit1"
    )  # not picked by the prefix
    ff = write_featfile(root / "lgb_fn_v1_209_cte.csv")
    pm = P.load_models(month, "livev1_fit")
    assert {s: len(v) for s, v in pm.items()} == {"s1": 3, "s2": 3, "s3": 3, "s4": 3}
    assert P.manifest(month) == {}
    sess, cuts = P.sessions_of(pm, P.manifest(month))
    assert cuts == list(P.PM_CUTS)
    panel = st["panel"].filter(pl.col("date") == DATES[3])
    a, _ = P.predict_frame(panel, pm, P.feature_names(ff), sess, cuts)
    ours = P.load_models(st["dst"], "mine_fit")
    b, _ = P.predict_frame(panel, ours, names(), *P.sessions_of(ours, P.manifest(st["dst"])))
    assert np.array_equal(a, b)
    out = tmp_path / "alpha.parquet"
    P.main(["--panel", str(st["tmp"] / "panel.parquet"), "--models", str(month), "--featfile", str(ff),
            "--dates", str(DATES[3]), "--out", str(out)])  # fmt: skip
    assert np.array_equal(pl.read_parquet(out)["alpha"].to_numpy(), a)


def test_predict_cli_deterministic(tmp_path: Path) -> None:
    """The CLI writes PM's alpha shape, twice identically, and the mock host's converter reads it."""
    st = trained()
    outs = []
    for i in (1, 2):
        out = tmp_path / f"alpha{i}.parquet"
        P.main(["--panel", str(st["tmp"] / "panel.parquet"), "--models", str(st["dst"]), "--prefix", "mine_fit",
                "--dates", str(DATES[3]), "--out", str(out)])  # fmt: skip
        outs.append(pl.read_parquet(out))
    assert outs[0].equals(outs[1])
    a = outs[0]
    assert a.schema == pl.Schema(
        {
            "sid": pl.Int64,
            "date": pl.Int64,
            "src_epoch": pl.Float64,
            "rec_epoch": pl.Float64,
            "alpha": pl.Float64,
        }
    )
    first = a.filter(pl.col("sid") == SIDS[0]).row(0, named=True)
    assert first["src_epoch"] == 1767835800.0  # 2026-01-08 09:30:00 Beijing
    assert np.isclose(first["rec_epoch"] - first["src_epoch"], 0.05)
    import lake_to_md

    n, dropped = lake_to_md.convert_signals(tmp_path / "alpha1.parquet", str(DATES[3]), tmp_path / "sig.bin",
                                            "sid", "rec_epoch", "src_epoch", "alpha", "date", "s", 0, "alpha",
                                            1.0)  # fmt: skip
    assert (n, dropped) == (a.height, 0)


def test_window_and_subsample() -> None:
    """Date selection by range / asof + days with skips; the min-rows guard raises."""
    days = DATES
    assert T.select_dates(days, {"asof": 20260108, "days": 2}) == [20260106, 20260107]
    assert T.select_dates(days, {"asof": 20260108, "days": 2, "skip": [20260107]}) == [
        20260105,
        20260106,
    ]
    assert T.select_dates(days, {"start": 20260106, "end": 20260107}) == [20260106, 20260107]
    st = trained()
    cfg = config()
    cfg["sample"]["min_rows_per_session"] = 10**6
    msg = ""
    try:
        T.train([st["tmp"] / "panel.parquet"], st["featfile"], cfg, "big", st["tmp"] / "models")
    except SystemExit as e:
        msg = str(e)
    assert "min_rows_per_session" in msg


def test_per_session_label_and_subsample() -> None:
    """[label.session.<s>] overrides the label for that session only; [sample.session_subsample] thins one session."""
    st = trained()
    cfg = config()
    cfg["label"]["session"] = {"s4": {"horizon_s": 120}}
    cfg["sample"]["session_subsample"] = {"s3": 0.5}
    specs = T.session_labels(cfg)
    assert specs["s4"]["horizon_s"] == 120
    assert specs["s1"]["horizon_s"] == 60
    assert "session" not in specs["s1"]
    assert T.session_subsample(cfg) == {"s1": 1.0, "s2": 1.0, "s3": 0.5, "s4": 1.0}
    dst = T.train([st["tmp"] / "panel.parquet"], st["featfile"], cfg, "ps", st["tmp"] / "models")
    meta = json.loads((dst / "manifest.json").read_text())
    base = json.loads((st["dst"] / "manifest.json").read_text())["rows"]["per_session_fit"]
    got = meta["rows"]["per_session_fit"]
    f = next(iter(got["s3"]))
    assert 0.35 * base["s3"][f] < got["s3"][f] < 0.65 * base["s3"][f]  # about half of s3's rows
    assert got["s1"][f] == base["s1"][f]  # s1: same label, no thinning
    assert meta["label_per_session"]["s4"]["horizon_s"] == 120


def test_members_filter() -> None:
    """[sample] members keeps only the rows whose (date, sid) is in the membership table."""
    st = trained()
    panel = st["panel"]
    sids = sorted(panel["sid"].unique().to_list())
    keep_sid = sids[: max(1, len(sids) // 2)]  # half the stocks, on every window day
    mem = st["tmp"] / "members.parquet"
    pl.DataFrame({"date": [d for d in DATES[:3] for _ in keep_sid], "sid": keep_sid * 3}).write_parquet(mem)
    cfg = config()
    cfg["sample"]["members"] = str(mem)
    dst = T.train([st["tmp"] / "panel.parquet"], st["featfile"], cfg, "mem", st["tmp"] / "models")
    got = json.loads((dst / "manifest.json").read_text())["rows"]["sampled"]
    base = json.loads((st["dst"] / "manifest.json").read_text())["rows"]["sampled"]
    assert 0 < got < base
    m = T.member_mask(panel, cfg["columns"], mem)
    assert m.sum() == panel.filter(pl.col("sid").is_in(keep_sid) & pl.col("date").is_in(DATES[:3])).height


def _run_all() -> int:
    """Self-runner: every test_ function, tmp_path from tempfile; return the failure count."""
    failed = 0
    tests = [(n, f) for n, f in globals().items() if n.startswith("test_") and callable(f)]
    for n, f in tests:
        try:
            if "tmp_path" in inspect.signature(f).parameters:
                f(Path(tempfile.mkdtemp(prefix="tk5m_")))
            else:
                f()
            print(f"ok   {n}")
        except Exception:
            failed += 1
            print(f"FAIL {n}")
            traceback.print_exc()
    print(f"{len(tests) - failed} passed, {failed} failed")
    return failed


if __name__ == "__main__":
    sys.exit(1 if _run_all() else 0)
