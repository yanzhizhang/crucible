r"""The strategy's per-stock daily statistics for trading day D: mb, vr, msr (run_s `daily_csv`, PM's stats/sod/<D>.xr).

PM's strategy loads three numbers per stock at start-up (docs/specs/RUN_S_ALG.md section 10): vr prices the risk of a
position, msr / 2 is the end of the afternoon threshold ramp, 5 x mb is the position cap. They are the ZZDS samplerS
table made after the close of the trading day before D (docs/specs/STATIC_INPUTS.md):

    samplerS = median over the last 22 trading days up to D-1 of the daily ZZDS sampler.nc's LAST time row (15:00)

(mean of the two middle days; a stock missing on a day is skipped). Two ways to get the table, both under PM's prod root:

  --mode build   the median over the 22 daily files  <prod>/hstats/HS300/ZZDS/<P>/sampler.nc, P < D   (default)
  --mode table   PM's own table as the sod tree holds it  <prod>/hstats/sod/HS300/ZZDS/<D>/samplerS.nc
  --check        build AND table, compared cell by cell (bit-equal count per field); the csv is the built one

The daily sampler.nc itself (the per-day value of mb / vr / msr from the tick data) is PM's file. `--source ticks --ticks
<dir>` builds the same median from our own daily values instead: research/pm_daily/zzds_daily.py's csvs named
<dir>/zzds_<P>.csv (their 15:00:00 rows; mb and vr are approximate there, see that script). --prod is then needed only for
--check / --mode table.

Output: a csv `symbol,mb,vr,msr`, the symbol as the file's S label (600000.SH), one line per stock that has all three.

    python research/pm_daily/run_s_daily.py --date 20261204 --prod /work/crucible_data/prodfiles_224 --out /work/run_s/daily_20261204.csv --check
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np

FIELDS = ("mb", "vr", "msr")
DAILY = "hstats/HS300/ZZDS/{P}/sampler.nc"
TABLE = "hstats/sod/HS300/ZZDS/{D}/samplerS.nc"
WINDOW = 22


def cube(path: Path) -> tuple[list[str], list[str], np.ndarray]:
    """(S labels, V names, x[S, I, V] as double) of one sampler file (x[S, 0, I, V])."""
    import h5netcdf

    with h5netcdf.File(path, "r") as f:
        def lab(k: str) -> list[str]:
            return [x.decode() if isinstance(x, bytes) else str(x) for x in np.asarray(f.variables[k][...]).ravel().tolist()]

        s, v = lab("S"), lab("V")
        x = np.asarray(f.variables["x"][...], dtype=np.float64)[:, 0, :, :]
    return s, v, x


def last_row(path: Path) -> dict[str, np.ndarray]:
    """symbol -> (mb, vr, msr) of the file's last time row."""
    s, v, x = cube(path)
    miss = [k for k in FIELDS if k not in v]
    if miss:
        raise SystemExit(f"{path}: no field {miss} (has {v})")
    col = [v.index(k) for k in FIELDS]
    return {sym: x[i, -1, col] for i, sym in enumerate(s)}


def data_days(prod: Path, before: int) -> list[int]:
    """The trading days that have a daily ZZDS file, earlier than `before`, ascending."""
    root = (prod / DAILY.format(P="x")).parent.parent
    days = [int(p.name) for p in root.iterdir() if p.name.isdigit() and int(p.name) < before and (p / "sampler.nc").exists()]
    return sorted(days)


TICKS = "zzds_{P}.csv"


def ticks_days(tdir: Path, before: int) -> list[int]:
    """The days that have a zzds_daily csv in `tdir`, earlier than `before`, ascending."""
    return sorted(int(p.stem[5:]) for p in tdir.glob("zzds_*.csv") if p.stem[5:].isdigit() and int(p.stem[5:]) < before)


def ticks_row(path: Path) -> dict[str, np.ndarray]:
    """symbol -> (mb, vr, msr) of a zzds_daily csv's 15:00:00 rows."""
    out = {}
    with open(path, encoding="ascii") as fh:
        head = fh.readline().strip().split(",")
        ix = [head.index(k) for k in FIELDS]
        for line in fh:
            c = line.rstrip("\n").split(",")
            if c[1] == "15:00:00":
                out[c[0]] = np.array([float(c[i]) for i in ix])
    return out


def build(prod: Path | None, date: int, short: bool = False, ticks: Path | None = None) -> tuple[dict[str, np.ndarray], list[int]]:
    """The 22-day median table for trading day `date`, and the days it used (PM's daily files, or zzds_daily csvs in `ticks`)."""
    where = ticks if ticks is not None else prod
    days = (ticks_days(ticks, date) if ticks is not None else data_days(prod, date))[-WINDOW:]
    if len(days) < WINDOW and not short:
        raise SystemExit(f"only {len(days)} daily files before {date} under {where}, {WINDOW} needed: the result would not be PM's "
                         "table. Use --mode table, or --allow-short to build from what is there.")
    if not days:
        raise SystemExit(f"no daily ZZDS file before {date} under {where}")
    per: dict[str, list[np.ndarray]] = {}
    for p in days:
        day = ticks_row(ticks / TICKS.format(P=p)) if ticks is not None else last_row(prod / DAILY.format(P=p))
        for sym, row in day.items():
            per.setdefault(sym, []).append(row)
    # a stock absent on a day has no row for it; NaN cells inside a row are skipped too (nanmedian)
    with np.errstate(all="ignore"):
        return {sym: np.nanmedian(np.vstack(rows), axis=0) for sym, rows in per.items()}, days


def same(a: float, b: float) -> bool:
    return (a == b) or (a != a and b != b)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--date", type=int, required=True, help="the trading day the strategy runs on (YYYYMMDD)")
    ap.add_argument("--prod", type=Path, help="PM's prod root (holds hstats/); needed unless --source ticks without --check")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--mode", choices=("build", "table"), default="build")
    ap.add_argument("--check", action="store_true", help="build and compare with PM's table of the day")
    ap.add_argument("--allow-short", action="store_true", help="build from fewer than 22 daily files (NOT PM's table)")
    ap.add_argument("--source", choices=("pm", "ticks"), default="pm", help="build from PM's daily files (default) or zzds_daily csvs")
    ap.add_argument("--ticks", type=Path, help="with --source ticks: the directory of zzds_<P>.csv")
    a = ap.parse_args()
    if a.source == "ticks" and a.ticks is None:
        raise SystemExit("--source ticks needs --ticks <dir>")
    if a.prod is None and (a.source == "pm" or a.check or a.mode == "table"):
        raise SystemExit("--prod is needed here")

    tab = None
    if a.mode == "table" or a.check:
        tp = a.prod / TABLE.format(D=a.date)
        if tp.exists():
            tab = last_row(tp)
        elif a.mode == "table":
            raise SystemExit(f"no table {tp}")
        else:
            print(f"--check: no table {tp}, nothing to compare with", file=sys.stderr)
    if a.mode == "build" or a.check:
        out, days = build(a.prod, a.date, a.allow_short, a.ticks if a.source == "ticks" else None)
        print(f"built from {len(days)} days {days[0]} .. {days[-1]}: {len(out)} stocks")
    if a.mode == "table":
        out = tab
    if a.check and tab is not None:
        both = sorted(set(out) & set(tab))
        print(f"check against the table of {a.date}: {len(both)} stocks in both, {len(set(tab) - set(out))} only in the table, "
              f"{len(set(out) - set(tab))} only built")
        for j, k in enumerate(FIELDS):
            eq = sum(same(float(out[s][j]), float(tab[s][j])) for s in both)
            print(f"  {k}: {eq} / {len(both)} bit-equal")

    rows = [(s, v) for s, v in sorted(out.items()) if np.all(np.isfinite(v))]
    a.out.parent.mkdir(parents=True, exist_ok=True)
    with open(a.out, "w", encoding="ascii", newline="\n") as f:
        f.write("symbol,mb,vr,msr\n")
        for s, v in rows:
            f.write(f"{s},{float(v[0])!r},{float(v[1])!r},{float(v[2])!r}\n")
    print(f"wrote {a.out}: {len(rows)} stocks ({len(out) - len(rows)} left out: a value missing)")


if __name__ == "__main__":
    main()
