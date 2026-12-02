r"""Find how PM turns the 3 fits' predictions into alpha: statistics only (no feature values), from capture.bin + alpha.

Prints, for the per-row fits grouped by input content (grade.read_by_content's grouping, fits in handle order):
1. moments and quantiles of each fit's prediction, of their plain mean, and of alpha;
2. a fit of sorted(alpha) against sorted(mean) (same length): slope, intercept, R^2, max residual -- a clean linear fit means
   alpha = a * mean + b globally; a monotone non-linear shape suggests a squashing transform; neither suggests a per-time
   cross-sectional transform (demean / rank / z-score) or a mix with other inputs;
3. for 8 sampled rows: the 3 fits, their mean, the nearest alpha value, and alpha / mean;
4. the same sorted fit for each single fit (alpha may come from one fit or a weighted mix).

    python research/pm_capture/diag_ens.py --capture <capture.bin> --alpha <alpha.parquet of the same run>
"""

from __future__ import annotations

import argparse
import hashlib
import mmap
import struct
from pathlib import Path

import numpy as np
import polars as pl


def fits_per_row(path: Path) -> np.ndarray:
    """rows x nfit predictions, fits in handle order, one row per distinct input (as grade.read_by_content groups them)."""
    f = path.open("rb")
    b = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    groups: dict[bytes, dict[int, float]] = {}
    o, n, last = 0, len(b), None
    while o < n:
        tag = struct.unpack_from("<Q", b, o)[0]
        if tag in (11, 12, 13):
            h, out = struct.unpack_from("<Qd", b, o + 8)
            groups[last].setdefault(h, out)
            o += 24
            continue
        if tag == 4:
            o += 32
            continue
        h, _dt, nc, out = struct.unpack_from("<QiId", b, o + 8)
        if o + 32 + 8 * nc > n:
            break
        last = hashlib.blake2b(b[o + 32:o + 32 + 8 * nc], digest_size=16).digest()
        groups.setdefault(last, {}).setdefault(h, out)
        o += 32 + 8 * nc
    k = max(len(g) for g in groups.values())
    rows = [[g[h] for h in sorted(g)] for g in groups.values() if len(g) == k]
    return np.asarray(rows)


def desc(name: str, x: np.ndarray) -> str:
    q = np.quantile(x, [0.001, 0.01, 0.25, 0.5, 0.75, 0.99, 0.999])
    return (f"{name:>8}: n {len(x)} mean {x.mean():.6g} std {x.std():.6g} min {x.min():.6g} max {x.max():.6g} | q.001 "
            + " ".join(f"{v:.5g}" for v in q))


def sorted_fit(name: str, x: np.ndarray, a: np.ndarray) -> str:
    xs, as_ = np.sort(x), np.sort(a)
    m = min(len(xs), len(as_))
    xs, as_ = xs[np.linspace(0, len(xs) - 1, m).astype(int)], as_[np.linspace(0, len(as_) - 1, m).astype(int)]
    slope, icpt = np.polyfit(xs, as_, 1)
    res = as_ - (slope * xs + icpt)
    r2 = 1 - res.var() / as_.var() if as_.var() > 0 else float("nan")
    return f"sorted fit alpha ~ {name}: slope {slope:.9g} intercept {icpt:.6g} R^2 {r2:.9f} max |res| {np.abs(res).max():.3g}"


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--capture", type=Path, required=True)
    ap.add_argument("--alpha", type=Path, required=True)
    a = ap.parse_args()
    P = fits_per_row(a.capture)
    al = pl.read_parquet(a.alpha)["alpha"].to_numpy()
    mean = P.mean(axis=1)
    print(f"rows {len(P)}, fits {P.shape[1]}; alpha rows {len(al)}")
    for j in range(P.shape[1]):
        print(desc(f"fit{j}", P[:, j]))
    print(desc("mean", mean))
    print(desc("alpha", al))
    print(sorted_fit("mean", mean, al))
    for j in range(P.shape[1]):
        print(sorted_fit(f"fit{j}", P[:, j], al))
    srt = np.sort(al)
    rng = np.random.default_rng(0)
    for i in rng.choice(len(P), 8, replace=False):
        m = mean[i]
        k = np.searchsorted(srt, m)
        near = min((srt[j] for j in (k - 1, k) if 0 <= j < len(srt)), key=lambda v: abs(v - m))
        print("sample fits " + " ".join(f"{v:.17g}" for v in P[i]) + f" | mean {m:.17g} | nearest alpha {near:.17g} | "
              f"alpha/mean {near / m if m else float('nan'):.9g}")


if __name__ == "__main__":
    main()
