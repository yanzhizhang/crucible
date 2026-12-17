r"""Build PM's hstats prior-day tables (samplerS.nc / samplerSS.nc) from our own per-day daily values, without PM.

Each table cell = an over-days rule (RULES below) applied to a per-(stock, label) daily value; docs/specs/STATIC_INPUTS.md
section 1 and docs/PM_DATA.md section 5 hold the definitions and the evidence for each rule.

Input, per family and data day: <daily_dir>/<FAM>/<YYYYMMDD>.parquet with columns
    sid    int   stock code (600000, 1 = 000001.SZ)
    label  str   'HH:MM:SS', the table's I label
    <f>    f64   one column per table field (ZZQO: q; ZZXC: q, n; ZZQI: ab a b cd c d s m; ...)
A missing (sid, label) is an absent row; a missing field column = NaN for that day. FAM "ZZUGSS" is the input of
ZZUG's samplerSS.nc (one label per stock, whatever label the template has). Trading days = the sorted dates present
in <daily_dir>/<FAM>/; a window shorter than N at the start of the list uses the days there are.

Rules: "medN" = median over the last N trading days ending at D (D included; even count -> mean of the two middle values;
a stock missing on a day is skipped), "meanN" = mean over the same window, "day" = day D alone. A stock with no row at
all on a day (suspended) but rows on another day of the window counts as 0 in a mean (--mean-absent zero, the default) and
is skipped in a median: PM's 601059, suspended from 0915, has ZZHL / ZZUG / ZZSQ go .6 / .3 / 0 of their level over three
days while ZZQO / ZZMS / ZZAL / ZZDS keep moving with the shrinking window.

Output: <out_root>/hstats/HS300/<FAM>/<D>/samplerS.nc (ZZUGSS -> ZZUG/<D>/samplerSS.nc) and the sod view
<out_root>/hstats/sod/HS300/<FAM>/<D+1>/<same file> (D+1 = next trading day in the list, or --next-day for the last),
copied or as a relative symlink (--link). netCDF: one variable x(S, D, I, V) float64, string coords S / I / V and D.
With a template (PM's file) its S order, I labels (duplicates included), V list and D dtype are copied exactly; fields
we build overwrite their column; --keep-template keeps the template value where ours is NaN; --unlisted says what V
fields without a rule get (template = copy, nan). Without one: S = union of sids, I = sorted labels, V = the RULES fields.

    uv run --extra pm python research/pm_daily/build_hstats.py --daily-dir DAILY --out-root OUT --date 20261204 \
        [--dates 20261201..20261208] [--families ZZQO,ZZXC] [--template-root PROD | --template ZZQO=path.nc] \
        [--keep-template] [--unlisted template|nan] [--next-day 20261207] [--link] [--check PROD]

--check PROD compares each built file with PM's sod file for the same sod day (fallback HS300/<FAM>/<D>), per field:
cells joined, exact share, share within rel 1e-9 / 1e-6 / 1e-3, ratio ours / PM p05 / p50 / p95, spearman; then where the
joined cells came from (src rule = built by a RULES entry, tmpl = PM's template via --unlisted template / --keep-template)
and exact(ours), the exact share over the rule cells only. A field with "rule 0" is PM's own value, whatever "exact" says.
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import sys
import warnings
from pathlib import Path

import numpy as np
import polars as pl

# labels whose cells we do not build yet (left NaN, so --keep-template takes PM's): ZZQO 09:30 = the call period
KEEP_LABELS: dict[str, set[str]] = {"ZZQO": {"09:30:00"}}

RULES: dict[str, dict[str, str]] = {
    "ZZQO": {"q": "med22"},
    "ZZXC": {"q": "med22", "n": "med22"},
    "ZZTS": {"q": "med22"},
    "ZZMS": {"q": "med22", "n": "med22"},
    "ZZAL": {"an": "med22", "bn": "med22", "da": "med22", "db": "med22"},
    "ZZDS": dict.fromkeys(("o", "h", "l", "c", "ms", "msr", "mb", "vr"), "med22"),
    "ZZVC": dict.fromkeys(("ef", "e", "f", "ab", "a", "b", "cd", "c", "d"), "mean3"),  # 601238 suspension: all nine go 2/3, 1/3, 0
    "ZZSQ": dict.fromkeys(("ab", "a", "b"), "mean3"),
    "ZZGW": dict.fromkeys(("qab", "qa", "qb", "nab", "na", "nb"), "mean3"),
    "ZZQI": dict.fromkeys(("ab", "a", "b", "c", "cd", "d", "s", "m"), "mean3"),  # 0901-0930 fit: spearman .998-.999, r50 1.000
    "ZZUG": dict.fromkeys(("ab", "a", "b", "cd", "c", "d"), "mean3"),
    "ZZHL": {"n": "mean3"},
    "ZZUGSS": dict.fromkeys(("ab", "cd", "s", "m", "a", "c", "b", "d"), "mean3"),  # 0901-0930 fit: mean3 L0 beats day on every field
}
OUTPUT = {"ZZUGSS": ("ZZUG", "samplerSS.nc")}  # input family -> (output folder, file name); default (FAM, samplerS.nc)


def out_of(fam: str) -> tuple[str, str]:
    """Output folder and file name of an input family."""
    return OUTPUT.get(fam, (fam, "samplerS.nc"))


def parse_rule(rule: str) -> tuple[str, int]:
    """'med22' -> ('med', 22), 'mean3' -> ('mean', 3), 'day' -> ('mean', 1)."""
    if rule == "day":
        return "mean", 1
    m = re.fullmatch(r"(med|mean)(\d+)", rule)
    if not m:
        raise ValueError(f"bad rule {rule!r}")
    return m.group(1), int(m.group(2))


def trading_days(daily_dir: Path, fam: str) -> list[str]:
    """Sorted YYYYMMDD of the family's daily files."""
    return sorted(p.stem for p in (daily_dir / fam).glob("*.parquet") if re.fullmatch(r"\d{8}", p.stem))


def txt(a: np.ndarray) -> list[str]:
    """Decode stored labels (bytes / str) to str."""
    return [v.decode() if isinstance(v, bytes) else str(v) for v in np.asarray(a).ravel().tolist()]


def code_of(s: str) -> int | None:
    """Stock code of an S label, None if not numeric."""
    c = s.split(".")[0]  # '600000', '1' or a wind code '600000.SH'
    return int(c) if c.isdigit() else None


def read_nc(path: Path) -> dict:
    """Raw S / I / V / D arrays (as stored) and x[S, I, V] of one table file."""
    import h5netcdf
    with h5netcdf.File(path, "r") as f:
        r = {k: (np.asarray(f.variables[k][...]) if k in f.variables else None) for k in ("S", "I", "V", "D")}
        if f.variables["x"].dimensions != ("S", "D", "I", "V"):
            raise ValueError(f"{path}: x dims {f.variables['x'].dimensions}, want (S, D, I, V)")
        r["x"] = np.asarray(f.variables["x"][...], dtype=np.float64)[:, 0]
    return r


def put(f: object, name: str, a: np.ndarray) -> None:
    """Write a 1-d coord as stored: bytes / numbers as is, str / object as a netCDF string."""
    import h5py
    if a.dtype.kind in "OU":
        f.create_variable(name, (name,), dtype=h5py.string_dtype(), data=np.array(txt(a), dtype=object))
    else:
        f.create_variable(name, (name,), data=a)


def write_nc(path: Path, t: dict) -> None:
    """Write x(S, D, I, V) float64 and its coords."""
    import h5netcdf
    path.parent.mkdir(parents=True, exist_ok=True)
    x = t["x"]
    with h5netcdf.File(path, "w") as f:
        f.dimensions = {"S": x.shape[0], "D": 1, "I": x.shape[1], "V": x.shape[2]}
        for k in ("S", "D", "I", "V"):
            put(f, k, t[k])
        f.create_variable("x", ("S", "D", "I", "V"), data=x[:, None].astype(np.float64))


def d_coord(d: str, like: np.ndarray | None) -> np.ndarray:
    """D as the template stores it (int / float / bytes / string), int64 without one."""
    if like is None or like.dtype.kind in "iu":
        return np.array([int(d)], dtype=like.dtype if like is not None else np.int64)
    if like.dtype.kind == "f":
        return np.array([float(d)], dtype=like.dtype)
    if like.dtype.kind == "S":
        return np.array([d.encode()], dtype=like.dtype)
    return np.array([d], dtype=object)


def dense(df: pl.DataFrame, field: str, rows: dict[int, int], cols: dict[str, int], shape: tuple[int, int]) -> np.ndarray:
    """One day's field as [S, I] (NaN where absent); labels map to their first I index."""
    a = np.full(shape, np.nan)
    if field not in df.columns:
        return a
    m = df.select(
        pl.col("sid").replace_strict(rows, default=None, return_dtype=pl.Int64).alias("r"),
        pl.col("label").replace_strict(cols, default=None, return_dtype=pl.Int64).alias("c"),
        pl.col(field).cast(pl.Float64).alias("v"),
    ).drop_nulls(["r", "c"])
    a[m["r"].to_numpy(), m["c"].to_numpy()] = m["v"].fill_null(np.nan).to_numpy()
    return a


def present(df: pl.DataFrame, rows: dict[int, int], n: int) -> np.ndarray:
    """[S] bool: the stock has at least one row that day."""
    a = np.zeros(n, dtype=bool)
    r = df.select(pl.col("sid").replace_strict(rows, default=None, return_dtype=pl.Int64)).drop_nulls().to_series().to_numpy()
    a[r] = True
    return a


def build(fam: str, d: str, days: list[str], daily_dir: Path, tmpl: dict | None, keep: bool, unlisted: str,
          mean_absent: str = "zero") -> dict:
    """One table of data day d: S / I / V / D coords and x[S, I, V]."""
    rules = RULES[fam]
    i = days.index(d)
    need = max(parse_rule(r)[1] for r in rules.values())
    frames = {dd: pl.read_parquet(daily_dir / fam / f"{dd}.parquet") for dd in days[max(0, i - need + 1): i + 1]}
    if tmpl is not None:
        s_arr, i_arr, v_arr = tmpl["S"], tmpl["I"], tmpl["V"]
    else:
        sids = sorted(set().union(*(set(f["sid"].to_list()) for f in frames.values())))
        labs = sorted(set().union(*(set(f["label"].to_list()) for f in frames.values())))
        s_arr, i_arr, v_arr = np.array([str(s) for s in sids], dtype=object), np.array(labs, dtype=object), np.array(list(rules), dtype=object)
    s_txt, i_txt, v_txt = txt(s_arr), txt(i_arr), txt(v_arr)
    rows: dict[int, int] = {}
    for k, s in enumerate(s_txt):
        c = code_of(s)
        if c is not None:
            rows.setdefault(c, k)
    cols: dict[str, int] = {}
    for k, lab in enumerate(i_txt):
        cols.setdefault(lab, k)
    dup = [(k, cols[lab]) for k, lab in enumerate(i_txt) if cols[lab] != k]  # repeated labels copy their first column
    shape = (len(s_txt), len(i_txt))
    x = np.full((*shape, len(v_txt)), np.nan)
    src = np.full(x.shape, SRC_NAN, dtype=np.int8)  # where each cell came from (report only, not written)
    for v, field in enumerate(v_txt):
        base = tmpl["x"][:, :, v] if tmpl is not None else None
        if field not in rules:
            if base is not None and unlisted == "template":
                x[:, :, v] = base
                src[:, :, v] = np.where(np.isnan(base), SRC_NAN, SRC_TEMPLATE)
            continue
        kind, n = parse_rule(rules[field])
        win = days[max(0, i - n + 1): i + 1]
        cube = np.stack([dense(frames[dd], field, rows, cols, shape) for dd in win])
        if kind == "mean" and mean_absent == "zero" and len(win) > 1:  # a suspended day (no rows) is a 0 in the mean
            pres = np.stack([present(frames[dd], rows, shape[0]) for dd in win])
            gap = ~pres & pres.any(axis=0)[None, :]
            cube[np.broadcast_to(gap[:, :, None], cube.shape)] = 0.0
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", RuntimeWarning)  # all-NaN cells stay NaN
            val = np.nanmedian(cube, axis=0) if kind == "med" else np.nanmean(cube, axis=0)
        for k, k0 in dup:
            val[:, k] = val[:, k0]
        for k, lab in enumerate(i_txt):  # cells we cannot build yet: NaN, so --keep-template fills them
            if lab in KEEP_LABELS.get(fam, ()):
                val[:, k] = np.nan
        ours = ~np.isnan(val)
        if base is not None and keep:
            val = np.where(ours, val, base)
        x[:, :, v] = val
        src[:, :, v] = np.where(ours, SRC_RULE, np.where(np.isnan(val), SRC_NAN, SRC_TEMPLATE))
    return {"S": s_arr, "I": i_arr, "V": v_arr, "D": d_coord(d, tmpl["D"] if tmpl is not None else None), "x": x,
            "src": src}


def pm_file(root: Path, fam: str, d: str, nxt: str | None) -> Path | None:
    """PM's table for data day d: sod/<D+1> first, then HS300/<D>."""
    folder, name = out_of(fam)
    cands = ([root / "hstats/sod/HS300" / folder / nxt / name] if nxt else []) + [root / "hstats/HS300" / folder / d / name]
    return next((p for p in cands if p.exists()), None)


def cells(t: dict, key: str = "x") -> dict[tuple[int, str, int, str], float]:
    """(sid, label, occurrence of the label, field) -> value of t[key] (x, or our src tags)."""
    out = {}
    s_txt, i_txt, v_txt = txt(t["S"]), txt(t["I"]), txt(t["V"])
    occ, seen = [], {}
    for lab in i_txt:
        occ.append(seen.get(lab, 0))
        seen[lab] = occ[-1] + 1
    for a, s in enumerate(s_txt):
        c = code_of(s)
        if c is None:
            continue
        for b, lab in enumerate(i_txt):
            for v, f in enumerate(v_txt):
                out[(c, lab, occ[b], f)] = t[key][a, b, v]
    return out


SRC_NAN, SRC_RULE, SRC_TEMPLATE = 0, 1, 2  # build()'s per-cell source tags


def src_tag(g: np.ndarray, x: np.ndarray, y: np.ndarray) -> str:
    """Return the ' | src rule R tmpl T | exact(ours) E' suffix of a --check line, over the joined finite cells.

    'ours' = the cells a RULES entry built, so a field PM's template filled never reads as exact; '-' with no rule cell.
    """
    rule = g == SRC_RULE
    ex = f"{np.mean(x[rule] == y[rule]):.4f}" if rule.any() else "-"
    return f" | src rule {int(rule.sum())} tmpl {int((g == SRC_TEMPLATE).sum())} | exact(ours) {ex}"


def check(ours: dict, pm_path: Path) -> None:
    """Print the per-field agreement of a built table with PM's file."""
    from scipy.stats import spearmanr
    a, b = cells(ours), cells(read_nc(pm_path))
    sa = cells(ours, "src") if "src" in ours else {}
    print(f"  check vs {pm_path}")
    for f in txt(ours["V"]):
        keys = [k for k in a if k[3] == f and k in b]
        x = np.array([a[k] for k in keys])
        y = np.array([b[k] for k in keys])
        g = np.array([sa.get(k, SRC_NAN) for k in keys], dtype=np.int8)
        ok = np.isfinite(x) & np.isfinite(y)
        x, y, g = x[ok], y[ok], g[ok]
        tag = src_tag(g, x, y) if sa else ""
        if not len(x):
            print(f"    {f:5s} joined 0{tag}")
            continue
        rel = np.abs(x - y) / np.maximum(np.maximum(np.abs(x), np.abs(y)), 1e-300)
        rel[x == y] = 0.0
        nz = y != 0
        r = np.percentile(x[nz] / y[nz], [5, 50, 95]) if nz.any() else [np.nan] * 3
        rho = spearmanr(x, y).statistic if len(x) > 2 and np.ptp(x) > 0 and np.ptp(y) > 0 else np.nan
        print(f"    {f:5s} joined {len(x):7d} exact {np.mean(x == y):.4f} rel1e-9 {np.mean(rel <= 1e-9):.4f}"
              f" rel1e-6 {np.mean(rel <= 1e-6):.4f} rel1e-3 {np.mean(rel <= 1e-3):.4f}"
              f" ratio {r[0]:.4f}/{r[1]:.4f}/{r[2]:.4f} spearman {rho:.4f}{tag}")


def sod_view(src: Path, dst: Path, link: bool) -> str:
    """Place the sod copy / relative symlink of src at dst."""
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.exists() or dst.is_symlink():
        dst.unlink()
    if link:
        try:
            dst.symlink_to(os.path.relpath(src, dst.parent))
            return "link"
        except OSError as e:
            print(f"  symlink failed ({e}); copying", file=sys.stderr)
    shutil.copyfile(src, dst)
    return "copy"


def main() -> None:
    """CLI."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--daily-dir", type=Path, required=True)
    ap.add_argument("--out-root", type=Path, required=True)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--date", help="data day D (YYYYMMDD)")
    g.add_argument("--dates", help="D1..D2, every trading day in the range")
    ap.add_argument("--families", default=",".join(RULES))
    ap.add_argument("--template-root", type=Path, help="prod root: template = PM's table of the same day (sod/<D+1>, else HS300/<D>)")
    ap.add_argument("--template", action="append", default=[], help="FAM=path.nc, wins over --template-root")
    ap.add_argument("--keep-template", action="store_true", help="cells we lack keep the template value (else NaN)")
    ap.add_argument("--unlisted", choices=("template", "nan"), default="template", help="V fields without a rule")
    ap.add_argument("--mean-absent", choices=("zero", "skip"), default="zero", help="a suspended day in a mean rule")
    ap.add_argument("--next-day", help="D+1 for the last trading day in the list")
    ap.add_argument("--link", action="store_true", help="sod view as a relative symlink (else a copy)")
    ap.add_argument("--check", type=Path, help="prod root to compare with")
    a = ap.parse_args()
    explicit = dict(t.split("=", 1) for t in a.template)
    for fam in a.families.split(","):
        if fam not in RULES:
            sys.exit(f"unknown family {fam}; RULES has {','.join(RULES)}")
        days = trading_days(a.daily_dir, fam)
        if a.date:
            todo = [a.date] if a.date in days else []
        else:
            lo, hi = a.dates.split("..")
            todo = [d for d in days if lo <= d <= hi]
        if not todo:
            print(f"{fam}: no daily file for {a.date or a.dates} under {a.daily_dir / fam}")
            continue
        folder, name = out_of(fam)
        for d in todo:
            i = days.index(d)
            nxt = days[i + 1] if i + 1 < len(days) else a.next_day
            tp = Path(explicit[fam]) if fam in explicit else (pm_file(a.template_root, fam, d, nxt) if a.template_root else None)
            tmpl = read_nc(tp) if tp else None
            t = build(fam, d, days, a.daily_dir, tmpl, a.keep_template, a.unlisted, a.mean_absent)
            out = a.out_root / "hstats/HS300" / folder / d / name
            write_nc(out, t)
            msg = f"{fam} {d}: {out} S={len(t['S'])} I={len(t['I'])} V={','.join(txt(t['V']))} template={tp or '-'}"
            if nxt:
                msg += f" sod {nxt} ({sod_view(out, a.out_root / 'hstats/sod/HS300' / folder / nxt / name, a.link)})"
            else:
                msg += " sod: no next day (give --next-day)"
            print(msg)
            if a.check:
                pp = pm_file(a.check, fam, d, nxt)
                if pp is None:
                    print(f"  check: no PM file for {fam} {d} under {a.check}")
                else:
                    check(t, pp)


if __name__ == "__main__":
    main()
