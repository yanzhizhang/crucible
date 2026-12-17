r"""Daily values of the snapshot-based hstats tables (ZZMS, ZZAL, ZZHL) for build_hstats.py, from the lake's snapshots.

Definitions (docs/specs/STATIC_INPUTS.md section 1); "at L" = the snapshot latest in RECEIVE order among those whose
EXCHANGE time passes the cut, as zzds_daily.py does:

    ZZMS q, n   the snapshot's cumulative volume (shares) / amount (yuan) at the last snapshot with time <= L; the 09:30
                cell is the day mean of that curve over the table's labels (ratio .992 / 1.0001 / 1.010 vs PM, rel 1e-3
                .35; 09:31 still ~10 % short: open)
    ZZAL an, bn total resting amount per side, totalOfferQty x wavgOfferPx (ask) and totalBidQty x wavgBidPx (bid), at the
                last snapshot with time STRICTLY < L (spearman .9999, ratio ~1.000; da / db are unknown and left out)
    ZZHL n      the snapshot's total resting bid order count (totalBidNumber) at the last snapshot with time <= L; SH
                only (SZ snapshots carry no order count: NaN), PARKED at +-40 % per cell. SUPERSEDED: build ZZHL from the
                engine ZZDW dumps (run r4) via hstats_dump_daily.py (day-so-far mean from 09:30, both exchanges, ec4d38c6b)

Labels: the I labels of a template table (--template FAM=path, PM's samplerS.nc, e.g. its HS300 file of any day) or
--labels HH:MM,...; absent from both = every minute 09:30-11:30 and 13:01-15:00 (241 labels).

Output: <out>/<FAM>/<YYYYMMDD>.parquet with sid (int), label ('HH:MM:SS') and the family's fields -- build_hstats.py's
--daily-dir layout. Fields whose lake column is missing are NaN with a WARNING.

    python research/pm_daily/hstats_snap_daily.py --date 20261204 --lake /work/tickaudit_lake --out /work/zqtc/static/daily \
        [--families ZZMS,ZZAL,ZZHL] [--template ZZMS=.../ZZMS/20261204/samplerS.nc] [--sids union.txt]
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engine"))
import lake as L  # noqa: E402
from zzds_daily import NS, DAY_NS, hms_ns, label_str, parse_label, pm_file, read_sids  # noqa: E402

FAMS = {"ZZMS": ("q", "n"), "ZZAL": ("an", "bn"), "ZZHL": ("n",)}
T0930 = hms_ns(9, 30)
# snapshot columns read per family: output name -> (lake column, kind); kind q / p / v / c = qty / price / amount / count
COLS = {
    "vol": ("totalVolume", "q"), "amt": ("totalValue", "v"),
    "aq": ("totalOfferQty", "q"), "ap": ("wavgOfferPx", "p"), "bq": ("totalBidQty", "q"), "bp": ("wavgBidPx", "p"),
    "bn": ("totalBidNumber", "c"),
}


def default_labels() -> list[int]:
    am = [hms_ns(9, 30) + k * 60 * NS for k in range(121)]
    pm = [hms_ns(13, 1) + k * 60 * NS for k in range(120)]
    return am + pm


def load(date: int, lake: Path, src: str, sids: list[int] | None) -> pl.DataFrame:
    """sid, tod (exchange ns of day), rk (receive order) and COLS (NaN when absent) of every stock snapshot, sorted (sid, rk)."""
    import duckdb

    con = duckdb.connect()
    if sids is not None:
        con.register("want", pl.DataFrame({"sid": sids}))
    parts = []
    for table, mk in (("sse_snap", "SH"), ("szse_snap", "SZ")):
        p = L.snap(table, date, src, lake)
        if not p.exists():
            print(f"WARNING {date}: no {mk} snapshots {p}", file=sys.stderr)
            continue
        scale = {"p": 1e3, "q": 1e3, "v": 1e5, "c": 1.0} if mk == "SH" else {"p": 1e6, "q": 1e2, "v": 1e4, "c": 1.0}
        have = set(con.sql(f"DESCRIBE SELECT * FROM read_parquet('{p}')").pl()["column_name"].to_list())
        sel = []
        for name, (col, kind) in COLS.items():
            if col not in have:
                print(f"WARNING {date}: {mk} snapshots have no {col}: {name} is NaN", file=sys.stderr)
                sel.append(f"NULL::DOUBLE AS {name}")
            else:
                sel.append(f"(CASE WHEN {col} = {L.ABSENT} THEN NULL ELSE {col} / {scale[kind]!r} END)::DOUBLE AS {name}")
        join = "JOIN want w ON w.sid = x.securityId::INT" if sids is not None else ""
        parts.append(
            f"SELECT securityId::INT AS sid, ((timeNs + {8 * 3600 * NS}) % {DAY_NS})::BIGINT AS tod, "
            f"(CASE WHEN localNs > 0 THEN localNs ELSE timeNs END)::BIGINT AS rk, timeNs::BIGINT AS tns, file_row_number AS fr, "
            f"{', '.join(sel)} FROM read_parquet('{p}', file_row_number = true) x {join} WHERE stream LIKE '%_stock'")
    if not parts:
        raise SystemExit(f"{date}: no snapshot partition in {lake} (source {src})")
    df = con.sql(f"SELECT * FROM ({' UNION ALL '.join(parts)}) ORDER BY sid, rk, tns, fr").pl()
    con.close()
    return df.drop("tns", "fr")


def last_at(tod: np.ndarray, labels: np.ndarray, strict: bool) -> np.ndarray:
    """Per label, the index (receive order) of the last snapshot with tod <= label (< with strict); -1 when none."""
    order = np.argsort(tod, kind="stable")
    best = np.maximum.accumulate(order)  # the latest receive index among the snapshots up to each sorted position
    pos = np.searchsorted(tod[order], labels, side="left" if strict else "right") - 1
    return np.where(pos >= 0, best[np.maximum(pos, 0)], -1)


def pick(v: np.ndarray, idx: np.ndarray) -> np.ndarray:
    return np.where(idx >= 0, v[np.maximum(idx, 0)], np.nan)


def build(df: pl.DataFrame, fams: list[str], labels: list[int]) -> dict[str, pl.DataFrame]:
    lab = np.asarray(labels, dtype=np.int64)
    lab_s = [label_str(int(t)) for t in lab]
    sid = df["sid"].to_numpy()
    arr = {c: df[c].cast(pl.Float64).fill_null(float("nan")).to_numpy() for c in COLS}
    tod = df["tod"].to_numpy()
    bounds = np.concatenate([[0], np.flatnonzero(sid[1:] != sid[:-1]) + 1, [len(sid)]])
    rows = {f: [] for f in fams}
    for a, b in zip(bounds[:-1], bounds[1:]):
        t = tod[a:b]
        le, lt = last_at(t, lab, False), last_at(t, lab, True)
        s = int(sid[a])
        if "ZZMS" in fams:
            q, n = pick(arr["vol"][a:b], le), pick(arr["amt"][a:b], le)
            i0 = np.flatnonzero(lab == T0930)
            if len(i0):  # the 09:30 cell is the day mean of the cumulative curve over the labels
                q[i0], n[i0] = np.nanmean(q) if np.isfinite(q).any() else np.nan, np.nanmean(n) if np.isfinite(n).any() else np.nan
            rows["ZZMS"].append(pl.DataFrame({"sid": s, "label": lab_s, "q": q, "n": n}))
        if "ZZAL" in fams:
            an = pick(arr["aq"][a:b] * arr["ap"][a:b], lt)
            bn = pick(arr["bq"][a:b] * arr["bp"][a:b], lt)
            rows["ZZAL"].append(pl.DataFrame({"sid": s, "label": lab_s, "an": an, "bn": bn}))
        if "ZZHL" in fams:
            rows["ZZHL"].append(pl.DataFrame({"sid": s, "label": lab_s, "n": pick(arr["bn"][a:b], le)}))
    return {f: pl.concat(r) if r else pl.DataFrame() for f, r in rows.items()}


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--lake", type=Path, default=L.LAKE)
    ap.add_argument("--snap-source", default="datayes")
    ap.add_argument("--families", default=",".join(FAMS))
    ap.add_argument("--template", action="append", default=[], help="FAM=path.nc: the table's I labels")
    ap.add_argument("--labels", help="HH:MM,... for every family without a template")
    ap.add_argument("--sids", help="file (one sid or S label per line) or comma list; default every stock")
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    fams = [f for f in a.families.split(",") if f]
    bad = [f for f in fams if f not in FAMS]
    if bad:
        raise SystemExit(f"unknown families {bad}; known {list(FAMS)}")
    tmpl = dict(t.split("=", 1) for t in a.template)
    df = load(a.date, a.lake, a.snap_source, read_sids(a.sids) if a.sids else None)
    print(f"{a.date}: {df.height} snapshots, {df['sid'].n_unique()} stocks")
    for f in fams:
        if f in tmpl:
            labels = sorted(set(pm_file(Path(tmpl[f]))[1]))
        elif a.labels:
            labels = sorted({parse_label(t) for t in a.labels.split(",") if t.strip()})
        else:
            labels = default_labels()
        out = build(df, [f], labels)[f]
        p = a.out / f / f"{a.date}.parquet"
        p.parent.mkdir(parents=True, exist_ok=True)
        out.write_parquet(p)
        print(f"{f}: {out.height} rows, {len(labels)} labels -> {p}")


if __name__ == "__main__":
    main()
