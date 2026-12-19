r"""ABL: which factor families carry PM's alpha. Model side only: PM's own input rows -> PM's LightGBM ensemble.

Our model reproduces PM's alpha from PM's inputs to 1e-13, so everything here is exact on PM's side; no engine family is
involved.

A0  IC of PM's alpha vs forward returns from the lake snapshots: mid(t+h)/mid(t)-1 and VWAP over (t, t+h] / mid(t)-1,
    h in --horizons (seconds of exchange time, the 11:30-13:00 break removed; a target past 14:57 is NaN). IC = mean
    over 3 s marks of the cross-sectional Pearson / Spearman (>= 30 names), plus pooled Pearson. The peak horizon is the
    label guess (FITTED_CONSTANTS E17-E19 are the retrain tests; this is the cheap prior).
A1  leave one family out: the family's columns -> the per-(day, mark) cross-sectional median (a ratio feature centred on 1
    set to 0 would test the fill, not the information), re-predict, IC drop vs A0 at --ref-h.
A2  one family alone: every OTHER column median-filled, IC of the result.
A3  TreeSHAP (pred_contrib) per row, summed per family: share of sum |contrib| and of contribution variance.

    uv run python research/pm_daily/abl.py --pm cap_D.pm.parquet --alpha alpha_D.parquet --models .../tk5m/YYYYMM/lgb \
        --feature-csv .../lgb_fn_v1_209_cte.csv --lake /work/tickaudit_lake_xtp --date D --out abl_D

Writes <out>_ic.parquet (A0), <out>_fam.parquet (A1 A2 A3 per family) and prints the ranked table.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

import duckdb
import numpy as np
import polars as pl

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "pm_capture"))
sys.path.insert(0, str(HERE.parent / "engine"))
from alpha_cmp import ens, feature_names, load_models  # noqa: E402
import lake as LK  # noqa: E402

MORN0, MORN1, AFT0, DAY_END = 34200.0, 41400.0, 46800.0, 53820.0
CST = 28800


def tclock(s: np.ndarray) -> np.ndarray:
    """Exchange second of day -> seconds since 09:30 with the lunch break removed."""
    return np.where(s <= MORN1, s - MORN0, np.where(s < AFT0, MORN1 - MORN0, s - AFT0 + (MORN1 - MORN0)))


def snaps(lake: Path, date: int, sids: list[int], src: str) -> pl.DataFrame:
    """sid, s (exchange sod), mid, cum value, cum volume from the lake's snapshot streams, continuous session only."""
    out = []
    for tab, mkt in (("sse_snap", LK.SSE), ("szse_snap", LK.SZSE)):
        p = LK.snap(tab, date, src, lake)
        if not p.exists():
            continue
        ps, qs, val = (1e3, 1e3, 1e5) if mkt == LK.SSE else (1e6, 1e2, 1e4)
        have = set(duckdb.sql(f"DESCRIBE SELECT * FROM read_parquet('{p}')").pl()["column_name"].to_list())
        cq = LK.f("totalVolume", qs) if "totalVolume" in have else "NULL::DOUBLE"  # no volume -> no VWAP label
        q = (f"SELECT securityId::INT AS sid, {LK.sod('timeNs')}::DOUBLE AS s, "
             f"{LK.f('bid1_price', ps)} AS b, {LK.f('ask1_price', ps)} AS a, "
             f"{LK.f('totalValue', val)} AS cv, {cq} AS cq "
             f"FROM read_parquet('{p}') WHERE stream LIKE '%_stock'")
        out.append(duckdb.sql(q).pl())
    df = pl.concat(out).filter(pl.col("sid").is_in(sids) & (pl.col("s") >= MORN0) & (pl.col("s") <= DAY_END))
    df = df.with_columns(pl.when((pl.col("b") > 0) & (pl.col("a") > 0)).then((pl.col("a") + pl.col("b")) / 2)
                         .otherwise(None).alias("mid"))
    df = df.with_columns(pl.Series("c", tclock(df["s"].to_numpy())))
    return df.sort("sid", "c")


def asof(snap: pl.DataFrame, sid: np.ndarray, c: np.ndarray, col: str) -> np.ndarray:
    q = pl.DataFrame({"sid": sid.astype(np.int32), "c": c, "_i": np.arange(len(c))}).sort("sid", "c")
    j = q.join_asof(snap.select("sid", "c", col), on="c", by="sid", strategy="backward")
    return j.sort("_i")[col].to_numpy().astype(np.float64)


def ic(mark: np.ndarray, x: np.ndarray, y: np.ndarray, min_n: int = 30) -> tuple[float, float, float]:
    """mean per-mark Pearson, mean per-mark Spearman, pooled Pearson."""
    ok = np.isfinite(x) & np.isfinite(y)
    df = pl.DataFrame({"m": mark[ok], "x": x[ok], "y": y[ok]})
    pooled = float(np.corrcoef(x[ok], y[ok])[0, 1]) if ok.sum() > 2 else float("nan")
    g = df.group_by("m").agg(pl.len().alias("n"), pl.corr("x", "y").alias("p"),
                             pl.corr("x", "y", method="spearman").alias("r")).filter(pl.col("n") >= min_n)
    # a mark where x (or y) is constant has no correlation: it carries no ranking information, count it as 0
    g = g.with_columns(pl.col("p").fill_nan(0.0).fill_null(0.0), pl.col("r").fill_nan(0.0).fill_null(0.0))
    if g.height == 0:
        return float("nan"), float("nan"), pooled
    return float(g["p"].mean()), float(g["r"].mean()), pooled


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--pm", type=Path, required=True, help="PM's captured input rows (sid, src_epoch, model columns)")
    ap.add_argument("--alpha", type=Path, required=True)
    ap.add_argument("--models", type=Path, required=True)
    ap.add_argument("--feature-csv", type=Path, required=True)
    ap.add_argument("--lake", type=Path, default=Path("/work/tickaudit_lake_xtp"))
    ap.add_argument("--snap-source", default="xtp")
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--horizons", default="3,10,30,60,120,300,600,1800")
    ap.add_argument("--ref-h", type=float, default=60.0, help="horizon for A1 / A2 (also reported at the A0 peak)")
    ap.add_argument("--every", type=int, default=10, help="keep every k-th 3 s mark (whole cross-sections)")
    ap.add_argument("--shap-rows", type=int, default=200000)
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()

    names = feature_names(a.feature_csv)
    fam = [re.match(r"[a-z]+", n).group(0) for n in names]
    fams = sorted(set(fam))
    models = load_models(a.models)
    sess = sorted(models)

    key = [(pl.col("src_epoch") * 1e5).round().cast(pl.Int64).alias("_k"), pl.col("sid").cast(pl.Int64)]
    al = pl.read_parquet(a.alpha, columns=["sid", "src_epoch", "alpha"]).with_columns(key).select("sid", "_k", "alpha")
    pm = pl.read_parquet(a.pm, columns=["sid", "src_epoch"] + names).with_columns(key)
    pm = pm.with_columns((pl.col("src_epoch") // 3).cast(pl.Int64).alias("_m")).filter(pl.col("_m") % a.every == 0)
    pm = pm.join(al, on=["sid", "_k"], how="inner").unique(["sid", "_k"], keep="first").sort("_m", "sid")
    sid = pm["sid"].to_numpy()
    s = (pm["src_epoch"].to_numpy() + CST) % 86400
    mark = pm["_m"].to_numpy()
    alpha = pm["alpha"].to_numpy()
    X = pm.select(names).to_numpy().astype(np.float32)
    print(f"{a.date}: rows {len(pm)}, marks {len(np.unique(mark))}, sessions {sess}, families {len(fams)}")

    # the session of each row: the one whose ensemble equals PM's alpha (PM's own rows reproduce exactly)
    pp = {k: ens(models[k], X) for k in sess}
    which = np.full(len(pm), -1)
    for i, k in enumerate(sess):
        hit = (which < 0) & (np.abs(pp[k] - alpha) <= 1e-12 * np.maximum(1, np.abs(alpha)))
        which[hit] = i
    keep = which >= 0
    print(f"rows reproduced by a session: {keep.mean():.4f}")
    sid, s, mark, alpha, X, which = sid[keep], s[keep], mark[keep], alpha[keep], X[keep], which[keep]

    def predict(Xv: np.ndarray) -> np.ndarray:
        out = np.empty(len(Xv))
        for i, k in enumerate(sess):
            m = which == i
            if m.any():
                out[m] = ens(models[k], Xv[m])
        return out

    # A0: labels from the lake
    sn = snaps(a.lake, a.date, sorted(set(sid.tolist())), a.snap_source)
    c0 = tclock(s)
    mid0 = asof(sn, sid, c0, "mid")
    cv0, cq0 = asof(sn, sid, c0, "cv"), asof(sn, sid, c0, "cq")
    end_c = tclock(np.array([DAY_END]))[0]
    hs = [float(h) for h in a.horizons.split(",")]
    labels: dict[str, np.ndarray] = {}
    rows = []
    for h in hs:
        c1 = c0 + h
        bad = c1 > end_c
        mid1 = asof(sn, sid, c1, "mid")
        cv1, cq1 = asof(sn, sid, c1, "cv"), asof(sn, sid, c1, "cq")
        with np.errstate(divide="ignore", invalid="ignore"):
            ym = np.where(bad, np.nan, mid1 / mid0 - 1)
            yv = np.where(bad | (cq1 <= cq0), np.nan, ((cv1 - cv0) / (cq1 - cq0)) / mid0 - 1)
        labels[f"mid_{h:g}"], labels[f"vwap_{h:g}"] = ym, yv
        for nm, y in (("mid", ym), ("vwap", yv)):
            p_, r_, po = ic(mark, alpha, y)
            rows.append({"price": nm, "h": h, "ic_p": p_, "ic_s": r_, "pooled": po, "n": int(np.isfinite(y).sum())})
    ict = pl.DataFrame(rows)
    ict.write_parquet(f"{a.out}_ic.parquet")
    print("A0 IC of PM alpha vs forward return (per-mark pearson / spearman / pooled):")
    for r in ict.iter_rows(named=True):
        print(f"  {r['price']:<4} h={r['h']:>6g}s  {r['ic_p']:+.4f} {r['ic_s']:+.4f} {r['pooled']:+.4f}  n={r['n']}")
    best = ict.sort("ic_p", descending=True).row(0, named=True)
    print(f"A0 peak: {best['price']} h={best['h']:g}s ic {best['ic_p']:+.4f}")
    refs = [("ref", labels[f"vwap_{a.ref_h:g}"] if f"vwap_{a.ref_h:g}" in labels else labels[f"mid_{a.ref_h:g}"]),
            ("peak", labels[f"{best['price']}_{best['h']:g}"])]

    # per-(mark) cross-sectional median of each column, the neutral fill
    dfX = pl.DataFrame(X, schema=[f"c{i}" for i in range(X.shape[1])]).with_columns(pl.Series("_m", mark))
    med = dfX.with_columns([pl.col(f"c{i}").median().over("_m").alias(f"c{i}") for i in range(X.shape[1])])
    M = med.select([f"c{i}" for i in range(X.shape[1])]).to_numpy().astype(np.float32)
    nan_m = ~np.isfinite(M)
    M[nan_m] = X[nan_m]  # a mark where the column is all NaN keeps NaN (the default branch)

    base = {t: ic(mark, alpha, y)[0] for t, y in refs}
    fam_rows = []
    for fm in fams:
        cols = [i for i, f in enumerate(fam) if f == fm]
        Xa = X.copy()
        Xa[:, cols] = M[:, cols]
        pa = predict(Xa)
        Xb = M.copy()
        Xb[:, cols] = X[:, cols]
        pb = predict(Xb)
        r = {"fam": fm, "n": len(cols), "corr_alpha_drop": float(np.corrcoef(pa, alpha)[0, 1])}
        for t, y in refs:
            r[f"a1_drop_{t}"] = base[t] - ic(mark, pa, y)[0]
            r[f"a2_alone_{t}"] = ic(mark, pb, y)[0]
        fam_rows.append(r)
        print(f"  {fm:<6} n={len(cols):>3} A1 drop ref {r['a1_drop_ref']:+.4f} peak {r['a1_drop_peak']:+.4f} | "
              f"A2 alone ref {r['a2_alone_ref']:+.4f} | corr(alpha w/o, alpha) {r['corr_alpha_drop']:.4f}", flush=True)

    # A3: TreeSHAP, a row sample per session, mean over that session's fits
    rng = np.random.default_rng(0)
    idx = rng.choice(len(X), size=min(a.shap_rows, len(X)), replace=False)
    C = np.zeros((len(idx), len(names)))
    for i, k in enumerate(sess):
        m = which[idx] == i
        if not m.any():
            continue
        acc = np.zeros((m.sum(), len(names) + 1))
        for b in models[k]:
            acc += b.predict(X[idx][m], pred_contrib=True, num_threads=16)
        C[m] = acc[:, :-1] / len(models[k])
    absum = np.abs(C).sum()
    for r in fam_rows:
        cols = [i for i, f in enumerate(fam) if f == r["fam"]]
        cf = C[:, cols].sum(axis=1)
        r["a3_abs_share"] = float(np.abs(C[:, cols]).sum() / absum)
        r["a3_var"] = float(cf.var())
    tv = sum(r["a3_var"] for r in fam_rows)
    for r in fam_rows:
        r["a3_var_share"] = r["a3_var"] / tv if tv else float("nan")
    ft = pl.DataFrame(fam_rows).with_columns(pl.lit(a.date).alias("date")).sort("a1_drop_ref", descending=True)
    ft.write_parquet(f"{a.out}_fam.parquet")
    print(f"base IC ref {base['ref']:+.4f} peak {base['peak']:+.4f}")
    print("fam     n  A1drop_ref A1drop_peak A2alone_ref A3abs A3var")
    for r in ft.iter_rows(named=True):
        print(f"{r['fam']:<6} {r['n']:>3} {r['a1_drop_ref']:+.4f} {r['a1_drop_peak']:+.4f} {r['a2_alone_ref']:+.4f} "
              f"{r['a3_abs_share']:.4f} {r['a3_var_share']:.4f}")


if __name__ == "__main__":
    main()
