"""Shape of PM's samplerR tables (ZZAC / ZZCR / any samplerR.parquet) over days, from PM's files alone: is a table one day's
random sample (values are real order sizes, cells change every day) or an over-days aggregate (fractional values, cells
carried from the day before)?

    python research/pm_daily/samplerr_probe.py --root /data/prod/hstats/HS300 --family ZZAC --start 20260901 --end 20260930

Per day prints: rows, value columns, share of cells equal to the previous file's (same keys), share integer, share a
multiple of 100, share monotone across the quantile columns of one side, and the median of each value column.
Key columns = sid plus every non-float column; value columns = the float ones.
"""
from __future__ import annotations

import argparse
import re
from pathlib import Path

import numpy as np
import polars as pl


def days(root: Path, fam: str, start: int, end: int) -> list[tuple[int, Path]]:
    out = []
    for d in sorted((root / fam).iterdir()):
        if d.name.isdigit() and start <= int(d.name) <= end and (d / "samplerR.parquet").exists():
            out.append((int(d.name), d / "samplerR.parquet"))
    return out


def split_cols(df: pl.DataFrame) -> tuple[list[str], list[str]]:
    keys = [c for c, t in df.schema.items() if c == "sid" or not t.is_float()]
    vals = [c for c, t in df.schema.items() if t.is_float() and c != "sid"]
    return keys, vals


def monotone_share(df: pl.DataFrame, vals: list[str]) -> float:
    # group quantile columns by prefix (as_q5, as_q50 ... -> "as"), ordered by the number in the name
    groups: dict[str, list[tuple[float, str]]] = {}
    for c in vals:
        m = re.match(r"^(.*?)[_.]?q(\d+)$", c)
        if m:
            groups.setdefault(m.group(1), []).append((float(m.group(2)), c))
    ok = tot = 0
    for g in groups.values():
        if len(g) < 2:
            continue
        a = df.select([c for _, c in sorted(g)]).to_numpy()
        fin = np.isfinite(a).all(axis=1)
        ok += int((np.diff(a[fin], axis=1) >= 0).all(axis=1).sum())
        tot += int(fin.sum())
    return ok / tot if tot else float("nan")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, required=True, help="dir holding <FAM>/<D>/samplerR.parquet")
    ap.add_argument("--family", required=True)
    ap.add_argument("--start", type=int, required=True)
    ap.add_argument("--end", type=int, required=True)
    a = ap.parse_args()
    prev = None
    for d, p in days(a.root, a.family, a.start, a.end):
        df = pl.read_parquet(p)
        keys, vals = split_cols(df)
        v = df.select(vals).to_numpy().astype(np.float64)
        fin = np.isfinite(v)
        integer = float((np.abs(v[fin] - np.round(v[fin])) < 1e-9).mean()) if fin.any() else float("nan")
        lot = float((np.abs(v[fin] / 100 - np.round(v[fin] / 100)) < 1e-9).mean()) if fin.any() else float("nan")
        same = float("nan")
        if prev is not None and set(vals) <= set(prev.columns):
            j = df.join(prev, on=keys, how="inner", suffix="_p")
            if j.height:
                x = j.select(vals).to_numpy().astype(np.float64)
                y = j.select([c + "_p" for c in vals]).to_numpy().astype(np.float64)
                both = np.isfinite(x) & np.isfinite(y)
                same = float((x[both] == y[both]).mean()) if both.any() else float("nan")
        med = {c: float(np.nanmedian(df[c].to_numpy())) for c in vals[:8]}
        print(f"{d} rows {df.height} keys {keys} vals {len(vals)} finite {fin.mean():.3f} same_as_prev {same:.3f} "
              f"integer {integer:.3f} lot100 {lot:.3f} monotone {monotone_share(df, vals):.3f} median {med}")
        prev = df


if __name__ == "__main__":
    main()
