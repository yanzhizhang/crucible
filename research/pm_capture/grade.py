r"""Grade every model column: PM's own input rows (lgbm_capture.so's capture.bin) against the engine's matrix_<D>.parquet.

1. capture.bin -> one input row per scored snapshot, grouped by call structure (--fits predictions per row; batch calls
   paired row by row), never by content. Each row's ensemble = the plain mean of its fits' predictions (w = 1/3 each).
2. Align with PM's alpha.parquet of the same run: rows are taken in file order and the ensemble is checked against the
   parquet's alpha (bit-identical share and max |diff| are reported; the grading refuses to go on below --min-align).
   Each captured row thus gets (sid, src_epoch).
3. Join the engine's matrix on (sid, src_epoch) and grade each featFile column (Column_i = featFile data row i):
   exact = bit-identical (NaN == NaN), close = |diff| <= --close (relative to max(1, |PM|)), then max / median |diff|,
   PM-NaN vs engine-finite counts. Writes grade_<D>.tsv; a column the engine does not build is 'not built'.

    python research/pm_capture/grade.py --capture /work/pmrun/<D>/capture.bin --alpha /work/pmrun/<D>/out/alpha.parquet \
        --matrix /work/crucible_data/engine_<D>/matrix_<D>.parquet --feature-csv <featFile> --date <D> --out <dir>
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engine"))
from matrix import feature_names  # noqa: E402


def read_capture(path: Path, nfit: int = 3) -> tuple[np.ndarray, list[list[float]]]:
    """(rows[n, ncol] f64, the nfit predictions per row), grouped by structure, never by content (two snapshots can have
    identical inputs): single-row calls come nfit at a time for one row (checked: the nfit inputs must be identical);
    batch calls (marker tag 4) come nfit calls of the same nrow at a time, row i of each call being one row."""
    b = path.read_bytes()
    o, ncol, prev = 0, None, None
    ents: list[tuple[str, np.ndarray, float] | tuple[str, int]] = []  # ("s", row, out) / ("b", row, out) / ("m", nrow)
    while o < len(b):
        tag = struct.unpack_from("<Q", b, o)[0]
        if tag in (11, 12, 13):
            if o + 24 > len(b):
                break
            ents.append(("b" if tag == 13 else "s", prev, struct.unpack_from("<d", b, o + 16)[0]))
            o += 24
            continue
        if tag == 4:
            if o + 32 > len(b):
                break
            ents.append(("m", struct.unpack_from("<i", b, o + 16)[0]))
            o += 32
            continue
        if tag not in (1, 2, 3) or o + 32 > len(b):
            raise SystemExit(f"{path}: bad record tag {tag} at byte {o}")
        _h, _dt, nc, out = struct.unpack_from("<QiId", b, o + 8)
        if o + 32 + 8 * nc > len(b):
            break  # a cut last record (process killed)
        if ncol is None:
            ncol = nc
        elif nc != ncol:
            raise SystemExit(f"{path}: ncol changed {ncol} -> {nc} at byte {o}")
        prev = np.frombuffer(b, "<f8", nc, o + 32)
        ents.append(("b" if tag == 3 else "s", prev, out))
        o += 32 + 8 * nc
    rows, preds, i, bad = [], [], 0, 0
    while i < len(ents):
        e = ents[i]
        if e[0] == "s":
            grp = ents[i:i + nfit]
            if len(grp) < nfit or any(g[0] != "s" for g in grp):
                break  # an incomplete trailing group
            bad += any(not np.array_equal(g[1], e[1]) for g in grp)
            rows.append(e[1])
            preds.append([g[2] for g in grp])
            i += nfit
        elif e[0] == "m":
            calls, j = [], i
            while len(calls) < nfit and j < len(ents) and ents[j][0] == "m":
                n = ents[j][1]
                calls.append(ents[j + 1:j + 1 + n])
                j += 1 + n
            if len(calls) < nfit or len({len(c) for c in calls}) != 1:
                raise SystemExit(f"{path}: batch calls do not come {nfit} at a time with equal nrow (at entry {i})")
            for r in range(len(calls[0])):
                bad += any(not np.array_equal(c[r][1], calls[0][r][1]) for c in calls)
                rows.append(calls[0][r][1])
                preds.append([c[r][2] for c in calls])
            i = j
        else:
            raise SystemExit(f"{path}: batch rows without a call marker at entry {i}")
    if bad:
        print(f"WARNING: {bad} row groups whose {nfit} fit inputs differ: the grouping is wrong, inspect before grading")
    return (np.vstack(rows) if rows else np.zeros((0, 0))), preds


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--capture", type=Path, required=True)
    ap.add_argument("--alpha", type=Path, required=True, help="the same replay's alpha.parquet")
    ap.add_argument("--matrix", type=Path, required=True)
    ap.add_argument("--feature-csv", type=Path, default=Path("/work/crucible_data/prod_models/lgb_fn_v1_209_cte.csv"))
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--fits", type=int, default=3, help="predictions per row (the ensemble's fits)")
    ap.add_argument("--close", type=float, default=1e-9, help="'close' tolerance, relative to max(1, |PM|)")
    ap.add_argument("--min-align", type=float, default=0.99, help="required share of rows whose ensemble equals the alpha")
    ap.add_argument("--out", type=Path, default=Path("."))
    a = ap.parse_args()
    names = feature_names(a.feature_csv)
    X, preds = read_capture(a.capture, a.fits)
    if X.shape[1] != len(names):
        raise SystemExit(f"capture has {X.shape[1]} columns, featFile {len(names)}")
    nfit = sorted({len(p) for p in preds})
    ens = np.array([sum(p) / len(p) for p in preds])
    al = pl.read_parquet(a.alpha)
    print(f"capture: {len(X)} rows, fits per row {nfit}; alpha.parquet: {al.height} rows")
    n = min(len(X), al.height)
    pa = al["alpha"].to_numpy()[:n]
    same = float(np.mean(ens[:n] == pa)) if n else 0.0
    print(f"alignment by order: {same:.4%} bit-identical ensemble vs alpha, max |diff| {np.nanmax(np.abs(ens[:n] - pa)) if n else 0:.3g}")
    if same < a.min_align:
        raise SystemExit("rows do not line up with alpha.parquet in order: inspect before grading (fits per row, order)")
    key = al.select("sid", "src_epoch").head(n)
    pm = key.with_columns([pl.Series(nm, X[:n, i]) for i, nm in enumerate(names)])
    en = pl.read_parquet(a.matrix)
    j = pm.join(en.select(["sid", "src_epoch"] + [c for c in names if c in en.columns]), on=["sid", "src_epoch"], how="left", suffix="_eng")
    print(f"joined {j.height} PM rows to the engine matrix ({en.height} rows)")
    lines = ["col\tname\tgrade\tn\texact_share\tclose_share\tmax_abs\tmed_abs\tpm_nan_eng_finite\tpm_finite_eng_nan"]
    for i, nm in enumerate(names):
        p = j[nm].to_numpy()
        ec = nm + "_eng"
        if ec not in j.columns:
            lines.append(f"Column_{i}\t{nm}\tnot built\t{len(p)}\t\t\t\t\t\t")
            continue
        e = j[ec].to_numpy()
        both_nan = np.isnan(p) & np.isnan(e)
        exact = (p == e) | both_nan
        fin = np.isfinite(p) & np.isfinite(e)
        d = np.abs(p - e)
        close = exact | (fin & (d <= a.close * np.maximum(1.0, np.abs(p))))
        ex, cl = float(exact.mean()), float(close.mean())
        grade = "exact" if ex == 1.0 else "close" if cl == 1.0 else "differs"
        mx = float(d[fin].max()) if fin.any() else float("nan")
        md = float(np.median(d[fin])) if fin.any() else float("nan")
        lines.append(f"Column_{i}\t{nm}\t{grade}\t{len(p)}\t{ex:.6f}\t{cl:.6f}\t{mx:.3g}\t{md:.3g}\t"
                     f"{int((np.isnan(p) & np.isfinite(e)).sum())}\t{int((np.isfinite(p) & np.isnan(e)).sum())}")
    a.out.mkdir(parents=True, exist_ok=True)
    dst = a.out / f"grade_{a.date}.tsv"
    dst.write_text("\n".join(lines) + "\n")
    g = pl.read_csv(dst, separator="\t")["grade"].value_counts()
    print(f"-> {dst}\n{g}")


if __name__ == "__main__":
    main()
