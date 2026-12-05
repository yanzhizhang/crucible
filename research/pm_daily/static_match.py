r"""Find PM's static (day-constant / day-table) model columns and what they are bound to (offline, no PM run).

    python research/pm_daily/static_match.py classify <capture.pm.parquet> <matrix.parquet> [--out tsv]

classify: per model column and stock, over the day's captured rows (after 09:30): constant (one finite value all day),
stepped (every change of value falls within the first 3 s after a multiple of a step: 60 / 300 / 900 / 1800 s, the
largest step that fits is reported), or varying. Per column: the share of stocks in each class for PM's rows and for the
engine's (matrix_<D>.parquet), so a column constant on one side only stands out. Values never leave the machine; the
output is names, shares and steps.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import polars as pl

STEPS = (1800, 900, 300, 60)  # largest first: a 300 s grid also fits 60 s
SLACK = 3.0  # a value set at a step boundary shows on the first snapshot after it (<= 3 s)
OPEN = 34200  # 09:30 local


def feature_names(cap: Path) -> list[str]:
    return [c for c in pl.read_parquet_schema(cap) if c not in ("sid", "src_epoch") and not c.startswith("_")]


def classify_side(df: pl.DataFrame, names: list[str]) -> dict[str, dict[str, float]]:
    """Per column: share of stocks constant / stepped (by step) / varying / all-NaN."""
    df = df.with_columns(((pl.col("src_epoch") + 28800) % 86400).alias("_tod")).filter(pl.col("_tod") >= OPEN)
    df = df.sort("sid", "src_epoch")
    sid = df["sid"].to_numpy()
    tod = df["_tod"].to_numpy().astype(np.float64)
    cut = np.flatnonzero(np.diff(sid)) + 1
    starts = np.r_[0, cut]
    ends = np.r_[cut, len(sid)]
    out: dict[str, dict[str, float]] = {}
    for n in names:
        v = df[n].to_numpy().astype(np.float64)
        cnt = {"const": 0, "nan": 0, "vary": 0} | {f"step{s}": 0 for s in STEPS}
        for a, b in zip(starts, ends):
            x, t = v[a:b], tod[a:b]
            fin = np.isfinite(x)
            if not fin.any():
                cnt["nan"] += 1
                continue
            x, t = x[fin], t[fin]
            ch = np.flatnonzero(x[1:] != x[:-1]) + 1
            if len(ch) == 0:
                cnt["const"] += 1
                continue
            tc = t[ch]
            for s in STEPS:
                if np.all((tc % s) < SLACK):
                    cnt[f"step{s}"] += 1
                    break
            else:
                cnt["vary"] += 1
        k = len(starts)
        out[n] = {c: cnt[c] / k for c in cnt}
    return out


def classify(a: argparse.Namespace) -> None:
    names = feature_names(a.capture)
    pm = pl.read_parquet(a.capture, columns=["sid", "src_epoch"] + names).with_columns(pl.col("sid").cast(pl.Int64))
    en_names = [n for n in names if n in pl.read_parquet_schema(a.matrix)]
    en = pl.read_parquet(a.matrix, columns=["sid", "src_epoch"] + en_names).with_columns(pl.col("sid").cast(pl.Int64))
    en = en.join(pm.select("sid").unique(), on="sid", how="semi")  # the same stocks on both sides
    cp, ce = classify_side(pm, names), classify_side(en, en_names)
    rows = []
    for n in names:
        p, e = cp[n], ce.get(n)
        def top(d: dict[str, float]) -> str:
            stepped = {k: v for k, v in d.items() if k.startswith("step") and v > 0}
            st = " ".join(f"{k[4:]}s:{v:.2f}" for k, v in stepped.items())
            return f"const {d['const']:.2f} vary {d['vary']:.2f} nan {d['nan']:.2f}" + (f" step {st}" if st else "")
        static_pm = p["const"] + sum(v for k, v in p.items() if k.startswith("step"))
        static_en = (e["const"] + sum(v for k, v in e.items() if k.startswith("step"))) if e else float("nan")
        rows.append((n, static_pm, static_en, top(p), top(e) if e else "-"))
    rows.sort(key=lambda r: -max(r[1], r[2] if r[2] == r[2] else 0))
    lines = ["name\tstatic_pm\tstatic_eng\tpm\tengine"] + [f"{r[0]}\t{r[1]:.3f}\t{r[2]:.3f}\t{r[3]}\t{r[4]}" for r in rows]
    if a.out:
        a.out.write_text("\n".join(lines) + "\n")
    for ln in lines:
        r = ln.split("\t")
        if r[0] == "name" or max(float(r[1]), float(r[2]) if r[2] != "nan" else 0) >= 0.5:
            print(ln)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("classify")
    c.add_argument("capture", type=Path)
    c.add_argument("matrix", type=Path)
    c.add_argument("--out", type=Path)
    a = ap.parse_args()
    if a.cmd == "classify":
        classify(a)
    else:
        sys.exit(f"unknown command {a.cmd}")


if __name__ == "__main__":
    main()
