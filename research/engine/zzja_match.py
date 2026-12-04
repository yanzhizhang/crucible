r"""Match ZZJA's solved H[k] / s (zzja_solve.py --out) against stored prior-day curves.

For the right curve C, (H / s)(sid, minute) / C(sid, minute + off) is one constant per stock (s, and any fixed scale).
Scores every V field of every samplerS cube given (raw, and as a fraction of its last row), per minute offset: the median
over stocks of max |ratio / median - 1|.

    python research/engine/zzja_match.py --h /work/pmrun/20261203/zzja_h.parquet \
        --nc /work/pmrun/20261203/prodfiles/hstats/sod/HS300/ZZMS/20261203/samplerS.nc ...
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import pandas as pd

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sod  # noqa: E402


def score(h: pd.DataFrame, curve: dict[int, np.ndarray], lab_min: np.ndarray, off: int) -> tuple[float, float, int]:
    devs, ks = [], []
    for sid, g in h.groupby("sid"):
        c = curve.get(int(sid))
        if c is None:
            continue
        idx = np.searchsorted(lab_min, g["min_local"].to_numpy() + off)
        ok = (idx < len(lab_min)) & (lab_min[np.minimum(idx, len(lab_min) - 1)] == g["min_local"].to_numpy() + off)
        if ok.sum() < 20:
            continue
        r = g["h_over_s"].to_numpy()[ok] / c[idx[ok]]
        r = r[np.isfinite(r) & (r > 0)]
        if len(r) < 20:
            continue
        med = np.median(r)
        devs.append(np.max(np.abs(r / med - 1)))
        ks.append(med)
    if not devs:
        return np.nan, np.nan, 0
    return float(np.median(devs)), float(np.median(ks)), len(devs)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--h", type=Path, required=True)
    ap.add_argument("--nc", type=Path, nargs="+", required=True)
    a = ap.parse_args()
    h = pd.read_parquet(a.h)
    for p in a.nc:
        lab, fields, cube = sod.nc_cube(p)
        lab_min = (np.asarray(lab) // 60).astype(np.int64)
        print(f"== {p}  rows {len(lab)} ({lab[0]:.0f}..{lab[-1]:.0f} s)  fields {fields}  stocks {len(cube)}")
        for j, fname in enumerate(fields):
            for kind in ("raw", "frac"):
                curve = {}
                for sid, x in cube.items():
                    v = x[:, j]
                    curve[sid] = v / v[np.isfinite(v)][-1] if kind == "frac" and np.isfinite(v).any() and v[np.isfinite(v)][-1] != 0 else v
                best = min(((score(h, curve, lab_min, off), off) for off in range(-2, 3)), key=lambda t: (np.nan_to_num(t[0][0], nan=9)))
                (dev, k, n), off = best
                print(f"  {fname:>8s} {kind:4s} off {off:+d}  median max-dev {dev:.3g}  median scale {k:.6g}  stocks {n}")



def kmin(minute: np.ndarray) -> np.ndarray:
    """Local minute of day -> PM's k = floor(clk / 60) + 15 (lunch-free clock, 09:30 = 0)."""
    clk = np.where(minute < 13 * 60, minute - (9 * 60 + 30), minute - 13 * 60 + 120)
    return clk + 15


def min_src_main() -> None:
    ap = argparse.ArgumentParser(description="ZZJA H vs 1min_src p1..pN (I = 0 = 09:15), N relative to the private prevDays")
    ap.add_argument("--h", type=Path, required=True)
    ap.add_argument("--prod", type=Path, required=True)
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--consts", type=Path, default=Path("/work/crucible_data/private/runtime_consts.tsv"))
    a = ap.parse_args(sys.argv[2:])
    prev = next(int(float(ln.split("\t")[1])) for ln in a.consts.read_text().splitlines() if ln.startswith("zzja.prevDays\t"))
    h = pd.read_parquet(a.h)
    h["k"] = kmin(h["min_local"].to_numpy())
    cubes = []
    for d in range(1, 11):
        p = a.prod / f"1min_src/p{d}/{a.date}.nc"
        cubes.append(sod._raw_cube(p) if p.exists() else None)
    print(f"1min_src days present: {sum(c is not None for c in cubes)} of 10; fields {cubes[0][0] if cubes[0] else None}")
    for fld in ("dollarVolumeTotal", "volumeTotal"):
        for rel in (-1, 0, 1):
            n = prev + rel
            if n < 1 or n > 10 or any(c is None for c in cubes[:n]):
                continue
            for agg in ("meanfrac", "sumratio", "meanraw", "cumsum_meanfrac"):
                devs, ss = [], []
                for sid, g in h.groupby("sid"):
                    rows = []
                    for c in cubes[:n]:
                        x = c[1].get(int(sid))
                        rows.append(None if x is None else x[:, c[0].index(fld)])
                    if any(r is None for r in rows):
                        continue
                    m = np.vstack(rows)
                    if agg == "cumsum_meanfrac":  # if the field is per-minute, not day-cumulative
                        m = np.nancumsum(m, axis=1)
                    last = np.array([r[np.isfinite(r)][-1] if np.isfinite(r).any() else np.nan for r in m])
                    if agg in ("meanfrac", "cumsum_meanfrac"):
                        H = np.nanmean(m / last[:, None], axis=0)
                    elif agg == "sumratio":
                        H = np.nansum(m, axis=0) / np.nansum(last)
                    else:
                        H = np.nanmean(m, axis=0)
                    k = g["k"].to_numpy()
                    ok = (k >= 0) & (k < len(H))
                    r = g["h_over_s"].to_numpy()[ok] / H[k[ok]]
                    r = r[np.isfinite(r) & (r > 0)]
                    if len(r) < 20:
                        continue
                    med = np.median(r)
                    devs.append(np.max(np.abs(r / med - 1)))
                    ss.append(med)
                if devs:
                    print(f"  {fld:17s} N=prevDays{rel:+d} {agg:15s} median max-dev {np.median(devs):.3g}  p90 {np.percentile(devs, 90):.3g}"
                          f"  scale med {np.median(ss):.6g} (p10 {np.percentile(ss, 10):.6g} p90 {np.percentile(ss, 90):.6g})  stocks {len(devs)}")



def scale_main() -> None:
    """s per stock from zzja^2 = cum * s / H[k] (H = mean of prevDays 1min_src dollarVolumeTotal), vs candidate scales."""
    ap = argparse.ArgumentParser()
    ap.add_argument("--h", type=Path, required=True)
    ap.add_argument("--prod", type=Path, required=True)
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--consts", type=Path, default=Path("/work/crucible_data/private/runtime_consts.tsv"))
    a = ap.parse_args(sys.argv[2:])
    prev = next(int(float(ln.split("\t")[1])) for ln in a.consts.read_text().splitlines() if ln.startswith("zzja.prevDays\t"))
    h = pd.read_parquet(a.h)
    h["k"] = kmin(h["min_local"].to_numpy())
    cubes = [sod._raw_cube(a.prod / f"1min_src/p{d}/{a.date}.nc") for d in range(1, 11)]
    fi = cubes[0][0].index("dollarVolumeTotal")
    rows = []
    for sid, g in h.groupby("sid"):
        xs = [c[1].get(int(sid)) for c in cubes]
        if any(x is None for x in xs):
            continue
        m = np.vstack([x[:, fi] for x in xs])  # days x I
        H = np.nanmean(m[:prev], axis=0)
        k = g["k"].to_numpy()
        s = np.median(1.0 / (g["h_over_s"].to_numpy() / H[k]))
        last = np.array([r[np.isfinite(r)][-1] for r in m])
        cand = {f"mean_last_{n}": np.mean(last[:n]) for n in range(1, 11)}
        cand |= {f"H_end_{j}": H[j] for j in (-1, -2, 255, 240, 135)}
        cand |= {"max_H": np.nanmax(H), "sum_lastN/prevDays": np.sum(last[:prev]) / prev}
        rows.append({"sid": sid, "s": s, **cand})
    d = pd.DataFrame(rows)
    print(f"stocks {len(d)}; s median {d.s.median():.6g}")
    for c in d.columns[2:]:
        r = d.s / d[c]
        print(f"  s / {c:22s} median {r.median():.9g}  max|r/med-1| {np.max(np.abs(r / r.median() - 1)):.3g}  p90 {np.percentile(np.abs(r / r.median() - 1), 90):.3g}")
    d.to_parquet(a.h.with_name("zzja_s.parquet"))


def eod_main() -> None:
    """s (zzja_s.parquet) vs the mean over the same prior days of every field of CEDxr4d/daily/p{k}/{D}_EOD.nc (and SOD)."""
    ap = argparse.ArgumentParser()
    ap.add_argument("--s", type=Path, required=True)
    ap.add_argument("--prod", type=Path, required=True)
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--consts", type=Path, default=Path("/work/crucible_data/private/runtime_consts.tsv"))
    a = ap.parse_args(sys.argv[2:])
    prev = next(int(float(ln.split("\t")[1])) for ln in a.consts.read_text().splitlines() if ln.startswith("zzja.prevDays\t"))
    d = pd.read_parquet(a.s)
    for kind in ("EOD", "SOD"):
        cubes = []
        for k in range(1, 11):
            p = a.prod / f"CEDxr4d/daily/p{k}/{a.date}_{kind}.nc"
            cubes.append(sod._raw_cube(p) if p.exists() else None)
        have = [c for c in cubes if c is not None]
        print(f"== {kind}: files {len(have)} of 10; fields {have[0][0] if have else None}")
        if not have:
            continue
        for rel in (-1, 0, 1):
            n = prev + rel
            if n < 1 or n > len(cubes) or any(c is None for c in cubes[:n]):
                continue
            for j, f in enumerate(cubes[0][0]):
                c = np.array([np.nanmean([cb[1][int(s)][0, j] if int(s) in cb[1] else np.nan for cb in cubes[:n]]) for s in d.sid])
                r = d.s.to_numpy() / c
                ok = np.isfinite(r) & (r > 0)
                if ok.sum() < 50:
                    continue
                med = np.median(r[ok])
                dev = np.abs(r[ok] / med - 1)
                if np.percentile(dev, 90) < 0.05:
                    print(f"  {kind} N=prevDays{rel:+d} {f:24s} s/x median {med:.9g}  max dev {dev.max():.3g}  p90 {np.percentile(dev, 90):.3g}  n {ok.sum()}")


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "minsrc":
        min_src_main()
    elif len(sys.argv) > 1 and sys.argv[1] == "scale":
        scale_main()
    elif len(sys.argv) > 1 and sys.argv[1] == "eod":
        eod_main()
    else:
        main()
