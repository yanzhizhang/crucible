r"""Grade every model column: PM's own input rows (lgbm_capture.so's capture.bin) against the engine's matrix_<D>.parquet.

1. capture.bin -> PM's input rows. PM predicts from ~20 threads (one PredictForMat call per row and fit), so records of
   different rows interleave: the --fits predictions of a row are grouped by identical input CONTENT (every record carries
   its booster handle, row and prediction), and each group's ensemble is matched to the replay's alpha.parquet BY VALUE,
   bit for bit; the ensemble formula (order and form of the 1/3-weighted sum) is the one that reproduces alpha on a sample.
   Identical-input snapshots have identical predictions and map to every alpha row with that value. Each matched row thus
   gets (sid, src_epoch); the grading refuses to go on below --min-align matched. (--by-order: the old order-based
   grouping for single-threaded captures.)
3. Join the engine's matrix on (sid, src_epoch) and grade each featFile column (Column_i = featFile data row i):
   exact = bit-identical (NaN == NaN), close = |diff| <= --close (relative to max(1, |PM|)), then max / median |diff|,
   PM-NaN vs engine-finite counts, Pearson / Spearman over the rows where both are finite. Writes grade_<D>.tsv; a column
   the engine does not build is 'not built'.

    python research/pm_capture/grade.py --capture /work/pmrun/<D>/capture.bin --alpha /work/pmrun/<D>/out/alpha.parquet \
        --matrix /work/crucible_data/engine_<D>/matrix_<D>.parquet --feature-csv <featFile> --date <D> --out <dir>
"""

from __future__ import annotations

import argparse
import json
import struct
import sys
from concurrent.futures import ThreadPoolExecutor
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


def capture_dtype(path: Path) -> int:
    """The data_type of the capture's first full row record (0 = float32, 1 = float64), or -1 if there is none."""
    with path.open("rb") as f:
        b = f.read(1 << 20)
    o = 0
    while o + 32 <= len(b):
        tag = struct.unpack_from("<Q", b, o)[0]
        if tag in (1, 2, 3):
            return struct.unpack_from("<i", b, o + 16)[0]
        o += 24 if tag > 10 else 32 if tag == 4 else 32 + 8 * struct.unpack_from("<i", b, o + 20)[0]
    return -1


def read_by_content(path: Path, nfit: int, alpha: np.ndarray) -> tuple[np.ndarray, np.ndarray, str]:
    """For captures whose threads interleave (PM predicts from ~20 worker threads, so a call's marker and row are not adjacent):
    every row record carries (booster handle, row, prediction) atomically, so the nfit fits of a row are grouped by identical
    input CONTENT, and each group's ensemble is matched to the alpha values bit for bit. Identical-input snapshots get identical
    predictions and map to every alpha row with that value. The ensemble formula is chosen on a sample: the one that
    reproduces alpha exactly. Returns (alpha row index per matched row, feature rows, formula)."""
    import hashlib
    import itertools
    import mmap

    f = path.open("rb")
    b = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    groups: dict[bytes, list] = {}  # key -> [offset of a full copy of the row, [(handle, pred), ...]]
    o, ncol, last_key, last_off = 0, None, None, None
    n = len(b)
    while o < n:
        tag = struct.unpack_from("<Q", b, o)[0]
        if tag in (11, 12, 13):
            h, out = struct.unpack_from("<Qd", b, o + 8)
            groups[last_key][1].append((h, out))
            o += 24
            continue
        if tag == 4:
            o += 32
            continue
        if tag not in (1, 2, 3):
            raise SystemExit(f"{path}: bad record tag {tag} at byte {o}")
        h, _dt, nc, out = struct.unpack_from("<QiId", b, o + 8)
        if o + 32 + 8 * nc > n:
            break
        ncol = ncol or nc
        last_off = o + 32
        last_key = hashlib.blake2b(b[last_off:last_off + 8 * nc], digest_size=16).digest()
        g = groups.get(last_key)
        if g is None:
            groups[last_key] = [last_off, [(h, out)]]
        else:
            g[1].append((h, out))
        o += 32 + 8 * nc
    keys = list(groups)
    print(f"capture: {len(keys)} distinct input rows, ncol {ncol}; records per row {sorted({len(groups[k][1]) for k in keys})[:8]}")
    aval = {}
    for i, v in enumerate(alpha.tolist()):
        aval.setdefault(v, []).append(i)
    w = 1.0 / nfit

    def fits_of(g):  # the first prediction of each distinct handle, in handle order
        seen = {}
        for h, out in g[1]:
            seen.setdefault(h, out)
        return [seen[h] for h in sorted(seen)]

    # The fits' weight is searched, never assumed: 1/nfit and 1/nfit rounded to 3..17 decimals (a cfg weight written with
    # d decimals, e.g. 1/3 as 0.33..3); evaluation orders: sum(p) / nfit, sum of w * p_i left to right, w * sum(p).
    weights = {"1/n": w}
    for dec in range(3, 18):
        weights.setdefault(f"round(1/n, {dec})", round(w, dec))
    forms = {}
    for perm in itertools.permutations(range(nfit)):
        def plain(p, perm=perm):
            acc = 0.0
            for i in perm:
                acc += p[i]
            return acc / nfit
        forms[f"sum/{nfit} {perm}"] = plain
        for wn, wv in weights.items():
            def wsum(p, perm=perm, wv=wv):
                acc = 0.0
                for i in perm:
                    acc += p[i] * wv
                return acc
            def wtot(p, perm=perm, wv=wv):
                acc = 0.0
                for i in perm:
                    acc += p[i]
                return wv * acc
            forms[f"sum w*p {perm} w={wn}"] = wsum
            forms[f"w*sum {perm} w={wn}"] = wtot
    # The formula (above all the fits' order) is chosen PER handle set: each session sub-model has its own nfit boosters, and
    # heap addresses need not rank them in the same cfg order in every session.
    def hset(g):
        return tuple(sorted({h for h, _ in g[1]}))
    by_set: dict[tuple, list] = {}
    for k in keys:
        by_set.setdefault(hset(groups[k]), []).append(k)
    choice, notes = {}, []
    for hs, ks in by_set.items():
        sample = [fits_of(groups[k]) for k in ks[:: max(1, len(ks) // 5000)]]
        sample = [p for p in sample if len(p) == nfit]
        score = {nm: sum(fn(p) in aval for p in sample) / max(1, len(sample)) for nm, fn in forms.items()}
        best = max(score, key=score.get)
        choice[hs] = forms[best]
        notes.append(f"{len(ks)} rows: {best} {score[best]:.4f}")
    print(f"ensemble formula per handle set ({len(by_set)} sets): " + " | ".join(notes))
    best = "; ".join(notes)
    idx, offs, miss, odd = [], [], 0, 0
    for k in keys:
        p = fits_of(groups[k])
        if len(p) != nfit:
            odd += 1
            continue
        rows = aval.get(choice[hset(groups[k])](p))
        if not rows:
            miss += 1
            continue
        for r in rows:
            idx.append(r)
            offs.append(groups[k][0])
    print(f"matched {len(set(idx))} of {len(alpha)} alpha rows; {miss} input rows whose ensemble is not an alpha value; "
          f"{odd} with a fit count != {nfit}")
    X = np.empty((len(offs), ncol))
    for i, off in enumerate(offs):
        X[i] = np.frombuffer(b, "<f8", ncol, off)
    return np.asarray(idx), X, best


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--capture", type=Path, required=True)
    ap.add_argument("--alpha", type=Path, required=True, help="the same replay's alpha.parquet")
    ap.add_argument("--matrix", type=Path, help="the engine matrix parquet (not needed with --pm-bin-only)")
    ap.add_argument("--feature-csv", type=Path, default=Path("/work/crucible_data/prod_models/lgb_fn_v1_209_cte.csv"))
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--by-order", action="store_true", help="group fits by call order and align rows to alpha by position "
                    "(single-threaded captures only); default: group by input content and match alpha by value")
    ap.add_argument("--samples", help="comma list of model columns: print (sid, src_epoch, pm, engine) for the first --nsamp "
                    "mismatching rows and --nsamp random rows")
    ap.add_argument("--nsamp", type=int, default=5)
    ap.add_argument("--fits", type=int, default=3, help="predictions per row (the ensemble's fits)")
    ap.add_argument("--close", type=float, default=1e-9, help="'close' tolerance, relative to max(1, |PM|)")
    ap.add_argument("--min-align", type=float, default=0.99, help="required share of rows whose ensemble equals the alpha")
    ap.add_argument("--out", type=Path, default=Path("."))
    ap.add_argument("--jobs", type=int, default=32, help="threads grading columns at once (the per-column ranks dominate)")
    ap.add_argument("--no-cache", action="store_true", help="re-parse the capture even if <capture>.pm.parquet is current")
    ap.add_argument("--pm-bin-only", action="store_true", help="only write <capture>.pm.bin for the engine's --grade, then stop "
                    "(--matrix is not read)")
    a = ap.parse_args()
    names = feature_names(a.feature_csv)
    samples = set(x for x in (a.samples or "").split(",") if x)
    # PM's side (capture -> keyed rows) is the same every round: parsed once, then read from <capture>.pm.parquet while the
    # capture, alpha and featFile are unchanged (size + mtime in <capture>.pm.json). --no-cache forces a re-parse.
    cache = a.capture.with_name(a.capture.name + ".pm.parquet")
    stamp_f = a.capture.with_name(a.capture.name + ".pm.json")
    # A missing --alpha (that replay's exec dir is gone) still reads the cache when everything else in the stamp matches:
    # the cache was keyed through the alpha it records.
    gone = not a.alpha.exists()
    stamp = json.dumps({"files": {str(p): [p.stat().st_size, p.stat().st_mtime_ns] for p in (a.capture, a.alpha, a.feature_csv)
                                  if p.exists()}, "fits": a.fits, "by_order": a.by_order, "min_align": a.min_align}, sort_keys=True)
    pm = None
    if not a.no_cache and cache.exists() and stamp_f.exists():
        old = json.loads(stamp_f.read_text())
        if gone:
            old["files"] = {k: v for k, v in old["files"].items() if not k.endswith("alpha.parquet")}
        if json.dumps(old, sort_keys=True) == stamp:
            pm = pl.read_parquet(cache)
            print(f"PM side from cache {cache} ({pm.height} rows){' (its alpha.parquet is gone)' if gone else ''}")
    if pm is None and gone:
        raise SystemExit(f"no {a.alpha} and no current cache {cache}")
    if pm is None:
        pm = pm_side(a, names)
        tmp = cache.with_name(cache.name + ".tmp")
        pm.write_parquet(tmp)
        tmp.replace(cache)
        stamp_f.write_text(stamp)
        print(f"PM side cached -> {cache}")
    pm_bin = a.capture.with_name(a.capture.name + ".pm.bin")
    if not pm_bin.exists() or pm_bin.stat().st_mtime_ns < cache.stat().st_mtime_ns:
        write_pm_bin(pm, names, capture_dtype(a.capture) == 0, pm_bin)
    if a.pm_bin_only:
        return
    if a.matrix is None:
        raise SystemExit("--matrix is required unless --pm-bin-only")
    grade(a, names, samples, pm)


def write_pm_bin(pm: pl.DataFrame, names: list[str], f32: bool, dst: Path) -> None:
    """PM's rows for the engine's in-place grade (engine --grade, cpp/inline_grade.hpp): "CRUPM001", n (u64), ncol (u32),
    float32 flag (u32), names length (u64), names; per row sid (i64), key = rint(src_epoch * 1e5) (i64), src_epoch, values.
    The engine computes its key with the same rule (nearbyint = round half to even), whatever polars' round does."""
    src = pm["src_epoch"].to_numpy().astype("<f8")
    rec = np.empty((pm.height, 3 + len(names)), "<f8")
    rec[:, 0] = pm["sid"].cast(pl.Int64).to_numpy().astype("<i8").view("<f8")
    rec[:, 1] = np.rint(src * 1e5).astype("<i8").view("<f8")
    rec[:, 2] = src
    for i, nm in enumerate(names):
        rec[:, 3 + i] = pm[nm].to_numpy()
    keys = "".join(n + "\n" for n in names).encode()
    tmp = dst.with_name(dst.name + ".tmp")
    with tmp.open("wb") as f:
        f.write(b"CRUPM001" + struct.pack("<QII", pm.height, len(names), int(f32)) + struct.pack("<Q", len(keys)) + keys)
        f.write(rec.tobytes())
    tmp.replace(dst)
    print(f"PM rows for the engine's in-place grade -> {dst} ({pm.height} rows)")


def pm_side(a: argparse.Namespace, names: list[str]) -> pl.DataFrame:
    """PM's input rows from the capture, keyed (sid, src_epoch) via the replay's alpha: the slow part, once per capture."""
    al = pl.read_parquet(a.alpha)
    by_content = not a.by_order
    if not by_content:
        try:
            X, preds = read_capture(a.capture, a.fits)
        except SystemExit as e:
            print(f"structural grouping failed ({e}); grouping by content")
            by_content = True
    if by_content:
        idx, X, form = read_by_content(a.capture, a.fits, al["alpha"].to_numpy())
        print(f"ensemble formula: {form}")
        if len(set(idx.tolist())) < a.min_align * al.height:
            raise SystemExit("too few alpha rows matched: inspect before grading")
        key = al.select("sid", "src_epoch")[idx.tolist()]
    else:
        nfit = sorted({len(p) for p in preds})
        ens = np.array([sum(p) / len(p) for p in preds])
        print(f"capture: {len(X)} rows, fits per row {nfit}; alpha.parquet: {al.height} rows")
        n = min(len(X), al.height)
        pa = al["alpha"].to_numpy()[:n]
        same = float(np.mean(ens[:n] == pa)) if n else 0.0
        print(f"alignment by order: {same:.4%} bit-identical ensemble vs alpha, max |diff| {np.nanmax(np.abs(ens[:n] - pa)) if n else 0:.3g}")
        if same < a.min_align:
            raise SystemExit("rows do not line up with alpha.parquet in order: inspect before grading (fits per row, order)")
        X = X[:n]
        key = al.select("sid", "src_epoch").head(n)
    if X.shape[1] != len(names):
        raise SystemExit(f"capture has {X.shape[1]} columns, featFile {len(names)}")
    return key.with_columns([pl.Series(nm, X[:, i]) for i, nm in enumerate(names)])


def pearson(x: np.ndarray, y: np.ndarray) -> float:
    """Two-pass Pearson as inline_grade.hpp computes it; NaN below 2 pairs or on zero variance."""
    if len(x) < 2:
        return float("nan")
    dx, dy = x - x.mean(), y - y.mean()
    sxx, syy = float((dx * dx).sum()), float((dy * dy).sum())
    return float((dx * dy).sum()) / float(np.sqrt(sxx * syy)) if sxx > 0 and syy > 0 else float("nan")


def ranks(x: np.ndarray) -> np.ndarray:
    """1-based ranks, ties get their average rank (inline_grade.hpp's ranks()). Every member of a tie gets the same average,
    so the order inside a tie is irrelevant: the default (SIMD quicksort) argsort gives the same ranks as a stable one, faster."""
    o = np.argsort(x)
    xs = x[o]
    start = np.flatnonzero(np.r_[True, xs[1:] != xs[:-1]])
    end = np.r_[start[1:], len(xs)]
    r = np.empty(len(x))
    r[o] = np.repeat((start + end + 1) / 2.0, end - start)
    return r


def grade(a: argparse.Namespace, names: list[str], samples: set[str], pm: pl.DataFrame) -> None:
    """Join the engine matrix to PM's rows and grade every column: the per-round part."""
    have = set(pl.read_parquet_schema(a.matrix))
    # CRUCIBLE_VARIANTS columns "<col>@<tag>" (engine families/variants.hpp) are graded against PM's <col>, after the model columns
    var = sorted(c for c in have if "@" in c and c.split("@")[0] in names)
    en = pl.read_parquet(a.matrix, columns=["sid", "src_epoch"] + [c for c in names if c in have] + var)  # only the graded columns
    en = en.rename({c: c + "_eng" for c in var})
    # join keys: integer sid and the exchange time rounded to 10 us (float epochs from two writers need not be bit-equal)
    def keyed(df: pl.DataFrame) -> pl.DataFrame:
        return df.with_columns(pl.col("sid").cast(pl.Int64), (pl.col("src_epoch") * 1e5).round().cast(pl.Int64).alias("_k"))
    pm = keyed(pm)
    en = keyed(en.select(["sid", "src_epoch"] + [c for c in names if c in en.columns] + [c + "_eng" for c in var])).drop("src_epoch")
    j = pm.join(en.with_columns(pl.lit(True).alias("_hit")), on=["sid", "_k"], how="left", suffix="_eng")
    present = j["_hit"].fill_null(False).to_numpy()  # PM row has an engine row at the same (sid, time)
    n_absent = int((~present).sum())
    print(f"PM rows with no engine row at all: {n_absent}")
    hit = int(j.select(pl.any_horizontal([pl.col(c + "_eng").is_not_null() for c in names if c + "_eng" in j.columns])).to_series().sum())         if any(c + "_eng" in j.columns for c in names) else 0
    print(f"rows with an engine match: {hit} of {j.height}")
    print(f"joined {j.height} PM rows to the engine matrix ({en.height} rows)")
    pm_f32 = capture_dtype(a.capture) == 0
    print(f"capture data_type: {'float32 (exact = float32(engine) == PM)' if pm_f32 else 'float64 (exact = engine == PM)'}")
    lines = ["col\tname\tgrade\tn\texact_share\tclose_share\tmax_abs\tmed_abs\tpm_nan_eng_finite\tpm_finite_eng_nan\texact_f64"
             "\tpearson\tspearman\tn_absent\tmiss_present"]

    def one(i: int, nm: str) -> str:  # one column's line; numpy releases the GIL in sort and the vector ops, so columns run in threads
        p = j[nm.split("@")[0]].to_numpy()  # a variant column is graded against PM's base column
        ec = nm + "_eng"
        if ec not in j.columns:
            return f"Column_{i}\t{nm}\tnot built\t{len(p)}\t\t\t\t\t\t\t\t\t\t{n_absent}\t"
        e_dbl = j[ec].to_numpy()
        # PM feeds LightGBM a float32 matrix (capture data_type 0): what PM saw of our double is float32(ours)
        e = e_dbl.astype(np.float32).astype(np.float64) if pm_f32 else e_dbl
        both_nan = np.isnan(p) & np.isnan(e)
        exact = (p == e) | both_nan
        fin = np.isfinite(p) & np.isfinite(e)
        d = np.abs(p - e)
        close = exact | (fin & (d <= a.close * np.maximum(1.0, np.abs(p))))
        ex, cl = float(exact.mean()), float(close.mean())
        grade = "exact" if ex == 1.0 else "close" if cl == 1.0 else "differs"
        mx = float(d[fin].max()) if fin.any() else float("nan")
        md = float(np.median(d[fin])) if fin.any() else float("nan")
        # exact_f64: PM's (widened float32) value equals our raw double -- informational only when the capture is float32
        ex32 = float(((p == e_dbl) | (np.isnan(p) & np.isnan(e_dbl))).mean())
        # correlations over the rows where both are finite, engine value as graded (float32 on a float32 capture)
        pr = pearson(p[fin], e[fin])
        sr = pearson(ranks(p[fin]), ranks(e[fin]))
        return (f"Column_{i}\t{nm}\t{grade}\t{len(p)}\t{ex:.6f}\t{cl:.6f}\t{mx:.3g}\t{md:.3g}\t"
                f"{int((np.isnan(p) & np.isfinite(e)).sum())}\t{int((np.isfinite(p) & np.isnan(e)).sum())}\t{ex32:.6f}"
                f"\t{pr:.6f}\t{sr:.6f}\t{n_absent}\t{int((~exact & present).sum())}")

    with ThreadPoolExecutor(max_workers=a.jobs) as ex_pool:  # map keeps column order: the tsv is byte-identical to a serial run
        lines += list(ex_pool.map(one, range(len(names) + len(var)), names + var))
    for nm in names:
        ec = nm + "_eng"
        if nm in samples and ec in j.columns:  # a few (pm, engine) pairs: the first mismatches, then random rows
            p = j[nm].to_numpy()
            e = j[ec].to_numpy().astype(np.float32).astype(np.float64) if pm_f32 else j[ec].to_numpy()
            exact = (p == e) | (np.isnan(p) & np.isnan(e))
            bad_i = np.flatnonzero(~exact)
            pick = list(bad_i[: a.nsamp]) + list(np.random.default_rng(0).choice(len(p), min(a.nsamp, len(p)), replace=False))
            for r in pick:
                print(f"sample {nm} sid {int(j['sid'][int(r)])} src_epoch {j['src_epoch'][int(r)]!r} pm {float(p[r])!r} eng {float(e[r])!r}")
    a.out.mkdir(parents=True, exist_ok=True)
    dst = a.out / f"grade_{a.date}.tsv"
    dst.write_text("\n".join(lines) + "\n")
    g = pl.read_csv(dst, separator="\t", infer_schema_length=0)["grade"].value_counts()
    print(f"-> {dst}\n{g}")


if __name__ == "__main__":
    main()
