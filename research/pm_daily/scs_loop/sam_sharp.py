r"""Backs: FITTED_CONSTANTS E1 (SAM over-days roll N = 22). Two tests on one family's rolled samplerS (224 sod/<T>):
  sharp: N = 15..30 over the trading days before T, statistics lower median / upper median / mid (mean of the middle two) / mean;
         is N=22 a sharp peak? (daily rows: 23's hstats-r, exact scoring)
  cal:   window rules for use days T whose month-back window crosses a holiday: last 22 trading days vs last 30 / 31 calendar
         days vs from the same calendar day last month (daily rows: our XTP dailies, relative scoring)
usage: sam_sharp.py --fam ZZXC --mode sharp|cal --targets 20261215,20261216,20261217 --daily <root> [--fmt scs|tw] --out f
"""
from __future__ import annotations
import argparse, sys
from datetime import date, timedelta
from pathlib import Path
import numpy as np, polars as pl
sys.path.insert(0, "/work/crucible/research/pm_daily")
from sam_roll import load_target, score  # noqa: E402

TGT = Path("/work/pm_ref/224/prodfiles/hstats/sod/HS300")


def load_days(root: Path, fam: str, fmt: str) -> dict[str, pl.DataFrame]:
    out = {}
    if fmt == "scs":
        from sam_roll import load_daily
        days, d = load_daily(root, fam, "99999999")
        return {k: v for k, v in d.items()}
    for p in sorted((root / fam).glob("2026????.parquet")):
        df = pl.read_parquet(p)
        tcol = [c for c, t in df.schema.items() if t == pl.Utf8][0]
        icol = [c for c, t in df.schema.items() if t.is_integer()][0]
        df = df.with_columns(pl.col(icol).cast(pl.Int64).alias("sid"),
                             pl.col(tcol).str.slice(0, 8).str.split(":").list.eval(pl.element().cast(pl.Int64))
                             .list.eval(pl.element()).alias("_t"))
        df = df.with_columns((pl.col("_t").list.get(0) * 3600 + pl.col("_t").list.get(1) * 60 + pl.col("_t").list.get(2)).alias("sec")).drop("_t")
        out[p.stem] = df
    return out


def agg(daily: dict, use: list[str], var: str, stat: str) -> pl.DataFrame | None:
    parts = [pl.DataFrame({"sid": daily[d]["sid"], "sec": daily[d]["sec"], "v": daily[d][var].cast(pl.Float64)}) for d in use if var in daily[d].columns]
    if len(parts) < len(use):
        return None
    g = pl.concat(parts).filter(pl.col("v").is_not_null() & pl.col("v").is_not_nan()).group_by(["sid", "sec"]).agg(pl.col("v").sort())
    n = pl.col("v").list.len()
    e = {"lower": pl.col("v").list.get((n - 1) // 2), "upper": pl.col("v").list.get(n // 2),
         "mid": (pl.col("v").list.get((n - 1) // 2) + pl.col("v").list.get(n // 2)) / 2, "mean": pl.col("v").list.mean()}[stat]
    r = g.select("sid", "sec", e.alias("ours"))
    return r.with_columns(pl.format("{}:{}:{}", (pl.col("sec") // 3600).cast(pl.Utf8).str.zfill(2), (pl.col("sec") // 60 % 60).cast(pl.Utf8).str.zfill(2),
                                    (pl.col("sec") % 60).cast(pl.Utf8).str.zfill(2)).alias("tod")).drop("sec")


def d8(s: str) -> date:
    return date(int(s[:4]), int(s[4:6]), int(s[6:]))


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--fam", required=True); ap.add_argument("--mode", required=True); ap.add_argument("--targets", required=True)
    ap.add_argument("--daily", type=Path, required=True); ap.add_argument("--fmt", default="scs"); ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    daily = load_days(a.daily, a.fam, a.fmt); days = sorted(daily)
    lines = [f"{a.fam} {a.mode} daily {a.daily} {days[0]}..{days[-1]} n={len(days)}"]
    for T in a.targets.split(","):
        t, vn = load_target(TGT / a.fam / T / "samplerS.nc")
        prior = [d for d in days if d < T]
        if a.mode == "sharp":
            cands = [(f"N={n} {st}", prior[-n:], st) for n in range(15, 31) if len(prior) >= n for st in ("lower", "upper", "mid", "mean")]
        else:
            T0 = d8(T); m = T0.month - 1 or 12; y = T0.year if T0.month > 1 else T0.year - 1
            same = date(y, m, min(T0.day, 28)).strftime("%Y%m%d")
            rules = {"trade22": prior[-22:] if len(prior) >= 22 else None, "trade21": prior[-21:] if len(prior) >= 21 else None,
                     "trade23": prior[-23:] if len(prior) >= 23 else None,
                     "cal30": [d for d in prior if d >= (T0 - timedelta(days=30)).strftime("%Y%m%d")],
                     "cal31": [d for d in prior if d >= (T0 - timedelta(days=31)).strftime("%Y%m%d")],
                     "month": [d for d in prior if d >= same]}
            ok = days[0] <= (T0 - timedelta(days=45)).strftime("%Y%m%d") or True
            cands = [(f"{k}(n={len(v)},{v[0]}..)", v, st) for k, v in rules.items() if v for st in ("mid",)]
        for var in vn:
            res = []
            for name, use, st in cands:
                ours = agg(daily, use, var, st)
                s = score(t, var, ours) if ours is not None else None
                if s:
                    res.append((name, s))
            lines.append(f"== {T} {var}")
            for name, s in res:
                lines.append(f"   {name:<34} exact={s['exact']:.4f} 1e-6={s['1e-6']:.4f} 1e-3={s['1e-3']:.4f} r50={s['r50']:.5f} pearson={s['pearson']:.6f} n={s['n']}")
    text = "\n".join(lines); print(text)
    if a.out:
        a.out.write_text(text + "\n")


if __name__ == "__main__":
    main()
