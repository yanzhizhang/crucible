r"""Daily values of the engine-dump hstats tables (ZZQO, ZZQI, ZZUG / ZZUGSS, ZZVC, ZZGW) for build_hstats.py.

Input: the matrix-only dump runs of one data day, <dump>/<run>/<D>.parquet, columns sid, s (exchange second of day) and the
family columns, one row per scored row:
    r1  CRUCIBLE_ZZQO_DUMP + ZZUC_DUMP + ZZHI_DUMP + ZZFQ_DUMP + ZZIE_DUMP=4 + CRUCIBLE_AOS_GATE=day + CRUCIBLE_AOS_SIZE=all
        + CRUCIBLE_ZZFQ_HL=300 (zzqo.a, zzuc.a-f, zzhi2.a-l, zzfq.a-f, zzie.a-c mean; PM's ZZUG producer counts every order's
        full size, fully crossed ones too, all day; PM's ZZGW producer decays with a 300 s half-life, not the term's own)
    r2  ZZIE_DUMP=5                     (zzie.a-c: sd, both / asks / bids)
    r3  ZZIE_DUMP=6, ZZIE_DUMP_Q=10      (zzie.a: p10 of both sides' ages = ZZQI s)
    r4  ZZIE_DUMP=6 (default q .9) + ZZDW_DUMP  (zzie.a: p90 = ZZQI m; zzdw: whole bid side order count)
    r5  CRUCIBLE_ZZWA_DUMP=1             (zzwa.a-d: ask_q / Q, bid_q / Q, ask_q / (fs - Q), bid_q / (fs - Q))
Rules (docs/specs/STATIC_INPUTS.md section 1; the over-days step is build_hstats.py's):
    ZZQO q                 sum of zzqo.a over the bar's rows, bar (prev label, label] on exchange time; superseded by
                           hstats_order_daily.py (bins by each order's own time: spearman .998 vs .969)
    ZZQI ab a b cd c d s m the value at the label (last row with s <= label) of zzie (term zzie, not zzie2..5): r1 a-c,
                           r2 a-c, r3 a, r4 a
    ZZUG ab a b cd c d     zzuc.a-f at the label (day-so-far mean / sd of the rested order sizes)
    ZZUGSS ab a b cd c d   zzuc.a-f at the day's last row; s / m (p50 / p90 of the rested sizes) are not in the dump: NaN
    ZZVC ab a b ef e f cd c d  zzhi2.a-c (mean) / d-f (median) of the first lvlId levels, g-i (sd ddof 0 over ALL resting
                           orders of the side; DUMP=1) at the label (0930 vs PM: cd / c / d r50 1.003 / .979 /
                           1.031, spearman .97 / .97 / .96, flat in n, label and exchange)
    ZZGW qab qa qb nab na nb  zzfq.a-f at the label (raw V; qa / na are 2x off in the earlier fit: field mapping open)
    ZZHL n                 the day-so-far mean of zzdw (r4, whole bid side order count) over the rows up to the label:
                           PM's producer averages the count since the open (mean3 vs PM: r50 1.017, spearman .999; the
                           as-of count, ZZHLASOF, is 1.18 high with a 10:00 hump; = the exchange's SH totalBidNumber)
Candidates outside the default list (compare each with PM's table named in brackets):
    ZZWA aq bq an bn       zzwa.a-d at the label (r5) [ZZWA]; ZZWAM the same, mean over the bar (prev label, label]
    ZZVCSD cd c d          zzhi2.g-i of a DUMP=2 run: sd over the first lvlId levels only (rejected: r50 .83-1.0, thin books low) [ZZVC]
    ZZVCIQR cd c d         zzhi2.j-l: p75 - p25 of the same sizes [ZZVC]
    ZZVCTSD cd c d         the sd OVER THE DAY'S LABELS of zzhi2.a-c (the mean resting size, as-of), one value per stock on
                           every label; ZZVCTSDM the same of zzhi2.d-f (the median). zzhi reads ZZVC cd / c / d only as their
                           whole-day mean, the z-score denominator of (mean - ab) / (median - ef): compare day means [ZZVC]
A stock with no row at or before a label gets NaN there. --clock lsod matches labels on the local receive second instead
of the exchange second; --lag x reads at the last row <= label + x (timing probes). Labels: a template's I labels (--template FAM=path); default
5-minute ends for ZZQO, every minute 09:30-11:30 / 13:01-15:00 for the rest, 15:00:00 for ZZUGSS.
Output: <out>/<FAM>/<D>.parquet (sid, label, fields), build_hstats.py's --daily-dir layout.

    python research/pm_daily/hstats_dump_daily.py --date 20261204 --dump /work/zqtc/static/dump --out /work/zqtc/static/daily \
        --template ZZQO=.../ZZQO/20261204/samplerS.nc ...
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parent))
from zzds_daily import NS, label_str, pm_file  # noqa: E402

# family -> (run, source column, table field) triples; "sum" families aggregate over the bar instead of taking the last row
SPEC: dict[str, list[tuple[str, str, str]]] = {
    "ZZQO": [("r1", "zzqo.a", "q")],
    "ZZQI": [("r1", "zzie.a", "ab"), ("r1", "zzie.b", "a"), ("r1", "zzie.c", "b"), ("r2", "zzie.a", "cd"), ("r2", "zzie.b", "c"),
             ("r2", "zzie.c", "d"), ("r3", "zzie.a", "s"), ("r4", "zzie.a", "m")],
    "ZZUG": [("r1", f"zzuc.{c}", f) for c, f in zip("abcdef", ("ab", "a", "b", "cd", "c", "d"))],
    "ZZUGSS": [("r1", f"zzuc.{c}", f) for c, f in zip("abcdef", ("ab", "a", "b", "cd", "c", "d"))],
    "ZZVC": [("r1", f"zzhi2.{c}", f) for c, f in zip("abcdefghi", ("ab", "a", "b", "ef", "e", "f", "cd", "c", "d"))],
    "ZZGW": [("r1", f"zzfq.{c}", f) for c, f in zip("abcdef", ("qab", "qa", "qb", "nab", "na", "nb"))],
    "ZZHL": [("r4", "zzdw", "n")],
    "ZZHLASOF": [("r4", "zzdw", "n")],
    "ZZWA": [("r5", f"zzwa.{c}", f) for c, f in zip("abcd", ("aq", "bq", "an", "bn"))],
    "ZZWAM": [("r5", f"zzwa.{c}", f) for c, f in zip("abcd", ("aq", "bq", "an", "bn"))],
    "ZZVCSD": [("r1", f"zzhi2.{c}", f) for c, f in zip("ghi", ("cd", "c", "d"))],
    "ZZVCTSD": [("r1", f"zzhi2.{c}", f) for c, f in zip("abc", ("cd", "c", "d"))],
    "ZZVCTSDM": [("r1", f"zzhi2.{c}", f) for c, f in zip("def", ("cd", "c", "d"))],
    "ZZVCIQR": [("r1", f"zzhi2.{c}", f) for c, f in zip("jkl", ("cd", "c", "d"))],  # the engine book's whole-bid-side order count (CRUCIBLE_ZZDW_DUMP in r4); not in the default list
}
EXTRA_NAN = {"ZZUGSS": ("s", "m")}
SUM = {"ZZQO"}
CLOCK, LAG = "s", 0.0  # set by --clock / --lag
MEAN = {"ZZWAM"}
CUM = {"ZZHL"}  # day-so-far mean of the rows up to the label
TSD = {"ZZVCTSD", "ZZVCTSDM"}  # sd over the day's labels of the as-of values, broadcast to every label
DEFAULT = ("ZZQI", "ZZUG", "ZZUGSS", "ZZVC", "ZZGW")  # ZZQO: hstats_order_daily.py


def default_labels(fam: str) -> list[float]:
    if fam == "ZZUGSS":
        return [54000.0]
    if fam in SUM or fam in MEAN:
        return [34200.0 + 300 * k for k in range(1, 25)] + [46800.0 + 300 * k for k in range(1, 25)]
    return [34200.0 + 60 * k for k in range(121)] + [46860.0 + 60 * k for k in range(120)]


def read_run(dump: Path, run: str, date: int, cols: list[str]) -> pl.DataFrame | None:
    p = dump / run / f"{date}.parquet"
    if not p.exists():
        print(f"WARNING {date}: no {p}: those fields are NaN", file=sys.stderr)
        return None
    have = pl.read_parquet_schema(p)
    miss = [c for c in cols if c not in have]
    if miss:
        print(f"WARNING {date}: {p} has no {miss}: NaN", file=sys.stderr)
    # CLOCK picks the row time the labels are matched on (s = exchange, lsod = local receive); LAG x reads each label at
    # the last row with time <= label + x
    df = pl.read_parquet(p, columns=["sid", CLOCK, *[c for c in cols if c in have]])
    if CLOCK != "s":
        df = df.rename({CLOCK: "s"})
    return df.with_columns(pl.col("s") - LAG).sort("sid", "s", maintain_order=True)


def at_labels(df: pl.DataFrame, col: str, lab: np.ndarray, how: str) -> pl.DataFrame:
    """sid, label index k, value: the last row with s <= label ("last"), the day's last row ("final"), or the sum / mean over
    the bar (prev, label] ("sum" / "mean"; an empty bar's mean is NaN), or the mean of all the day's rows up to the label
    ("cum")."""
    sid = df["sid"].to_numpy()
    s = df["s"].to_numpy().astype(np.float64)
    v = df[col].cast(pl.Float64).fill_null(np.nan).to_numpy() if col in df.columns else np.full(len(s), np.nan)
    bounds = np.concatenate([[0], np.flatnonzero(sid[1:] != sid[:-1]) + 1, [len(sid)]])
    out_sid, out_k, out_v = [], [], []
    for a, b in zip(bounds[:-1], bounds[1:]):
        ss, vv = s[a:b], v[a:b]
        if how == "final":
            val = np.full(len(lab), vv[-1] if len(vv) else np.nan)
        elif how in ("sum", "mean"):
            j = np.searchsorted(lab, ss, side="left")  # the bar (lab[j-1], lab[j]] holding each row
            ok = j < len(lab)
            val = np.bincount(j[ok], weights=np.nan_to_num(vv[ok]), minlength=len(lab))[: len(lab)]
            if how == "mean":
                cnt = np.bincount(j[ok], minlength=len(lab))[: len(lab)]
                val = np.where(cnt > 0, val / np.maximum(cnt, 1), np.nan)
        elif how == "cum":
            ok = np.isfinite(vv)
            cs = np.concatenate([[0.0], np.cumsum(np.where(ok, vv, 0.0))])
            cn = np.concatenate([[0], np.cumsum(ok)])
            i = np.searchsorted(ss, lab, side="right")  # rows with s <= label
            val = np.where(cn[i] > 0, cs[i] / np.maximum(cn[i], 1), np.nan)
        else:
            i = np.searchsorted(ss, lab, side="right") - 1
            val = np.where(i >= 0, vv[np.maximum(i, 0)], np.nan)
        out_sid.append(np.full(len(lab), sid[a]))
        out_k.append(np.arange(len(lab)))
        out_v.append(val)
    if not out_sid:
        return pl.DataFrame({"sid": [], "k": [], "v": []})
    return pl.DataFrame({"sid": np.concatenate(out_sid), "k": np.concatenate(out_k), "v": np.concatenate(out_v)})


def build(date: int, dump: Path, fam: str, labels: list[float]) -> pl.DataFrame:
    lab = np.asarray(sorted(labels), dtype=np.float64)
    how = "sum" if fam in SUM else "mean" if fam in MEAN else "cum" if fam in CUM else ("final" if fam == "ZZUGSS" else "last")
    runs: dict[str, pl.DataFrame | None] = {}
    for run in sorted({r for r, _, _ in SPEC[fam]}):
        runs[run] = read_run(dump, run, date, [c for r, c, _ in SPEC[fam] if r == run])
    out = None
    for run, col, field in SPEC[fam]:
        df = runs[run]
        if df is None:
            continue
        part = at_labels(df, col, lab, how)
        if fam in TSD:
            part = part.with_columns(pl.col("v").std(ddof=0).over("sid"))
        part = part.rename({"v": field})
        out = part if out is None else out.join(part, on=["sid", "k"], how="full", coalesce=True)
    if out is None:
        return pl.DataFrame()
    for field in [f for _, _, f in SPEC[fam]] + list(EXTRA_NAN.get(fam, ())):
        if field not in out.columns:
            out = out.with_columns(pl.lit(np.nan).alias(field))
    names = pl.DataFrame({"k": np.arange(len(lab)), "label": [label_str(int(round(x)) * NS) for x in lab]})
    fields = [f for _, _, f in SPEC[fam]] + list(EXTRA_NAN.get(fam, ()))
    return out.join(names, on="k").sort("sid", "k").select(pl.col("sid").cast(pl.Int32), "label", *fields)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--dump", type=Path, required=True, help="dir holding r1 .. r5 / <D>.parquet")
    ap.add_argument("--families", default=",".join(DEFAULT))
    ap.add_argument("--template", action="append", default=[], help="FAM=path.nc: the table's I labels")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--clock", choices=("s", "lsod"), default="s", help="row time the labels are matched on")
    ap.add_argument("--lag", type=float, default=0.0, help="read each label at the last row with time <= label + lag (s)")
    a = ap.parse_args()
    global CLOCK, LAG
    CLOCK, LAG = a.clock, a.lag
    tmpl = dict(t.split("=", 1) for t in a.template)
    for f in [f for f in a.families.split(",") if f]:
        if f not in SPEC:
            raise SystemExit(f"unknown family {f}; known {list(SPEC)}")
        labels = [t / NS for t in sorted(set(pm_file(Path(tmpl[f]))[1]))] if f in tmpl else default_labels(f)
        out = build(a.date, a.dump, f, labels)
        p = a.out / f / f"{a.date}.parquet"
        p.parent.mkdir(parents=True, exist_ok=True)
        out.write_parquet(p)
        print(f"{f}: {out.height} rows, {len(labels)} labels -> {p}")


if __name__ == "__main__":
    main()
