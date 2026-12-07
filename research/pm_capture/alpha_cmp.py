r"""Engine features -> PM's own LightGBM ensemble -> compare with PM's alpha; plus split gain per model column.

1. Session map: PM's captured input rows (<capture>.pm.parquet) are predicted with each session sub-model s1..s4 (mean of the
   fits); the session whose ensemble reproduces PM's alpha on a row is that row's session. Prints the time-of-day range per
   session (facts for the map) and how many rows each explains.
2. Engine rows (matrix_<D>.parquet, joined on (sid, rint(src_epoch * 1e5))) are cast to float32 (PM feeds LightGBM float32)
   and predicted with the row's session model. Compared with PM's alpha: exact share, |d| quantiles, Pearson, per-mark
   Spearman (cross-section per 3 s bucket, >= 30 names), top / bottom decile overlap.
   The same metrics for PM's own rows are printed as the ceiling (should be exact).
3. Gain: feature_importance('gain') summed over every session x fit, per model column (names + numbers only), joined with
   the grade tsv's exact share; families ranked by sum(gain * (1 - exact)).

    python research/pm_capture/alpha_cmp.py --pm <capture>.pm.parquet --alpha <alpha.parquet> --matrix <matrix.parquet> \
        --models <prod_models/tk5m/YYYYMM/lgb> --grade <grade_D.tsv> [--every 10]
"""

from __future__ import annotations

import argparse
import re
from pathlib import Path

import lightgbm as lgb
import numpy as np
import polars as pl


def feature_names(csv: Path) -> list[str]:
    from grade import feature_names as fn  # same reader as the grader

    return fn(csv)


def load_models(root: Path) -> dict[str, list[lgb.Booster]]:
    """session -> its fits' boosters: <root>/<fit dir>/model_<session>.txt."""
    out: dict[str, list[lgb.Booster]] = {}
    for fit in sorted(p for p in root.iterdir() if p.is_dir()):
        for m in sorted(fit.glob("model_*.txt")):
            out.setdefault(m.stem.removeprefix("model_"), []).append(lgb.Booster(model_file=str(m)))
    return out


def ens(models: list[lgb.Booster], X: np.ndarray) -> np.ndarray:
    acc = np.zeros(len(X))
    for b in models:
        acc += b.predict(X, num_threads=16)
    return acc / len(models)


def spearman_by_mark(t: np.ndarray, a: np.ndarray, b: np.ndarray, min_n: int = 30) -> tuple[float, int, float]:
    """mean per-bucket Spearman, number of buckets, mean top/bottom-decile overlap (share of names in both)."""
    df = pl.DataFrame({"t": t, "a": a, "b": b}).filter(pl.col("a").is_finite() & pl.col("b").is_finite())
    g = df.group_by("t").agg(pl.len().alias("n"), pl.corr("a", "b", method="spearman").alias("rho"),
                             pl.col("a"), pl.col("b")).filter(pl.col("n") >= min_n)
    ov = []
    for a_, b_ in zip(g["a"].to_list(), g["b"].to_list()):
        a_, b_ = np.asarray(a_), np.asarray(b_)
        k = max(1, len(a_) // 10)
        ia, ib = np.argsort(a_), np.argsort(b_)
        ov.append((len(set(ia[-k:]) & set(ib[-k:])) + len(set(ia[:k]) & set(ib[:k]))) / (2 * k))
    return float(g["rho"].mean()), g.height, float(np.mean(ov)) if ov else float("nan")


def report(tag: str, t: np.ndarray, pred: np.ndarray, alpha: np.ndarray) -> None:
    ok = np.isfinite(pred) & np.isfinite(alpha)
    d = np.abs(pred[ok] - alpha[ok])
    rho, nb, ov = spearman_by_mark(t, pred, alpha)
    print(f"{tag}: rows {ok.sum()} exact {np.mean(pred[ok] == alpha[ok]):.4f} |d|<=1e-9 {np.mean(d <= 1e-9):.4f} "
          f"|d| q50/q90/q99 {np.quantile(d, .5):.3g}/{np.quantile(d, .9):.3g}/{np.quantile(d, .99):.3g} "
          f"pearson {np.corrcoef(pred[ok], alpha[ok])[0, 1]:.4f} | per-mark spearman {rho:.4f} over {nb} marks, "
          f"decile overlap {ov:.3f}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--pm", type=Path, required=True)
    ap.add_argument("--alpha", type=Path, required=True)
    ap.add_argument("--matrix", type=Path, required=True)
    ap.add_argument("--models", type=Path, required=True)
    ap.add_argument("--grade", type=Path, required=True)
    ap.add_argument("--feature-csv", type=Path, default=Path("/work/crucible_data/prod_models/lgb_fn_v1_209_cte.csv"))
    ap.add_argument("--every", type=int, default=10, help="keep every k-th 3 s bucket (whole cross-sections)")
    ap.add_argument("--swap", action="store_true", help="per family not yet exact: replace the engine's columns of that family by "
                    "PM's and rescore; the pearson gain is what fixing the family is worth to the alpha")
    a = ap.parse_args()
    names = feature_names(a.feature_csv)
    models = load_models(a.models)
    print("sessions:", {s: len(v) for s, v in models.items()})

    key = [(pl.col("src_epoch") * 1e5).round().cast(pl.Int64).alias("_k"), pl.col("sid").cast(pl.Int64)]
    al = pl.read_parquet(a.alpha, columns=["sid", "src_epoch", "alpha"]).with_columns(key).select("sid", "_k", "alpha")
    pm = pl.read_parquet(a.pm, columns=["sid", "src_epoch"] + names).with_columns(key)
    pm = pm.with_columns((pl.col("src_epoch") // 3).cast(pl.Int64).alias("_b")).filter(pl.col("_b") % a.every == 0)
    pm = pm.join(al, on=["sid", "_k"], how="inner").unique(["sid", "_k"], keep="first").sort("_k", "sid")
    en = pl.read_parquet(a.matrix, columns=["sid", "src_epoch"] + names).with_columns(key).drop("src_epoch")
    j = pm.join(en, on=["sid", "_k"], how="inner", suffix="_eng")
    print(f"rows: PM sampled {pm.height}, with an engine row {j.height}")
    t = j["_b"].to_numpy()
    tod = ((j["src_epoch"].to_numpy() + 28800) % 86400)
    alpha = j["alpha"].to_numpy()
    Xp = j.select(names).to_numpy().astype(np.float32)
    Xe = j.select([n + "_eng" for n in names]).to_numpy().astype(np.float32)

    # 1. session per row: the session whose ensemble equals alpha (PM's own rows)
    sess = sorted(models)
    pp = {s: ens(models[s], Xp) for s in sess}
    which = np.full(len(j), -1)
    for i, s in enumerate(sess):
        hit = (which < 0) & (np.abs(pp[s] - alpha) <= 1e-12 * np.maximum(1, np.abs(alpha)))
        which[hit] = i
    for i, s in enumerate(sess):
        m = which == i
        if m.any():
            print(f"session {s}: {m.sum()} rows, tod {tod[m].min():.0f} .. {tod[m].max():.0f}")
    print(f"rows no session reproduces: {(which < 0).sum()}")
    m = which >= 0
    pm_pred = np.choose(np.where(m, which, 0), [pp[s] for s in sess])
    en_all = {s: ens(models[s], Xe) for s in sess}
    en_pred = np.choose(np.where(m, which, 0), [en_all[s] for s in sess])
    report("PM rows (ceiling)", t[m], pm_pred[m], alpha[m])
    report("ENGINE rows", t[m], en_pred[m], alpha[m])
    for i, s in enumerate(sess):
        mm = which == i
        if mm.sum() > 1000:
            report(f"  engine, session {s}", t[mm], en_pred[mm], alpha[mm])
    # half-hour profile (local time of day): where in the day the engine's alpha departs from PM's
    hh = (tod // 1800).astype(int)
    print("half-hour  rows  exact  pearson  per-mark spearman")
    for h in np.unique(hh[m]):
        mm = m & (hh == h)
        ok = np.isfinite(en_pred[mm]) & np.isfinite(alpha[mm])
        if ok.sum() < 100:
            continue
        rho, _, _ = spearman_by_mark(t[mm], en_pred[mm], alpha[mm])
        print(f"  {h // 2:02d}:{30 * (h % 2):02d}  {ok.sum():>6} {np.mean(en_pred[mm][ok] == alpha[mm][ok]):.4f} "
              f"{np.corrcoef(en_pred[mm][ok], alpha[mm][ok])[0, 1]:.4f} {rho:.4f}")

    if a.swap:
        famof = [re.match(r"[a-z]+", n).group(0) for n in names]
        ex = dict(pl.read_csv(a.grade, separator="\t", infer_schema_length=None).select("name", pl.col("exact_share").fill_null(0.0)).iter_rows())
        base = np.corrcoef(en_pred[m], alpha[m])[0, 1]
        res = []
        for fm in sorted(set(famof)):
            cols = [i for i, f in enumerate(famof) if f == fm]
            if all(ex.get(names[i], 0) >= .999 for i in cols):
                continue
            X = Xe.copy()
            X[:, cols] = Xp[:, cols]
            pr = np.choose(np.where(m, which, 0), [ens(models[s], X) for s in sess])
            res.append((np.corrcoef(pr[m], alpha[m])[0, 1] - base, fm, len(cols)))
        print(f"swap: PM's columns for one family at a time (base pearson {base:.4f}); gain in pearson:")
        for g, fm, n in sorted(res, reverse=True):
            print(f"  {fm:<6} {n:>3} {g:+.4f}")

    # 3. gain per column x (1 - exact)
    gain = np.zeros(len(names))
    for s in sess:
        for b in models[s]:
            fn = b.feature_name()
            gi = b.feature_importance("gain")
            for f, g in zip(fn, gi):
                gain[int(f.split("_")[1])] += g
    gr = pl.read_csv(a.grade, separator="\t", infer_schema_length=None).select("name", pl.col("exact_share").fill_null(0.0), pl.col("pearson").cast(pl.Float64, strict=False))
    gt = pl.DataFrame({"name": names, "gain": gain}).join(gr, on="name", how="left").with_columns(
        (pl.col("gain") / pl.col("gain").sum()).alias("share"),
        pl.col("name").map_elements(lambda x: re.match(r"[a-z]+", x).group(0), return_dtype=pl.String).alias("fam"))
    gt = gt.with_columns((pl.col("share") * (1 - pl.col("exact_share"))).alias("lost"))
    print(f"gain share in columns with exact >= .999: {gt.filter(pl.col('exact_share') >= .999)['share'].sum():.3f}")
    fam = gt.group_by("fam").agg(pl.len().alias("n"), pl.col("share").sum(), pl.col("lost").sum(),
                                 pl.col("exact_share").median().alias("med")).sort("lost", descending=True)
    print("family  n  gain_share  lost(=sum share*(1-exact))  med_exact")
    for r in fam.head(30).iter_rows(named=True):
        print(f"{r['fam']:<6} {r['n']:>3} {r['share']:.4f} {r['lost']:.4f} {r['med']:.3f}")
    print("top columns by lost:")
    for r in gt.sort("lost", descending=True).head(25).iter_rows(named=True):
        pr = r["pearson"] if r["pearson"] is not None else float("nan")
        print(f"  {r['name']:<10} share {r['share']:.4f} exact {r['exact_share']:.4f} pearson {pr:.4f} lost {r['lost']:.4f}")


if __name__ == "__main__":
    main()
