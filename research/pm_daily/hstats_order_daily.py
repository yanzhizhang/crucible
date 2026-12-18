"""Daily ZZQO q from the lake's order records: per 5-minute bar, the qty that came to REST (both sides), each order binned
by its own time instead of by the engine's scored rows (hstats_dump_daily.py sums zzqo.a over rows, so an order resting
between the last row before a label and the label lands in the next bar there).

    python research/pm_daily/hstats_order_daily.py --date 20261009 --sids u.parquet --out /work/zqtc/static/daily_qo \
        [--local-source feitu] [--sh-shift 0.025] [--sz-clock exch] [--types all] [--auction drop]

Rested qty: SH = the add record's qty (an SSE add carries only the resting remainder); SZ = orderQty minus the qty the
order filled as aggressor (fills where its ApplSeqNum is the larger leg), kept when > 0.
Time: SH = receive second - --sh-shift, the sampler's receive-time cut (docs/specs/RECV_CUT.md; SH_SHIFT_BY_SOURCE:
feitu / datayes 25 ms proxy fit, xtp 22 ms = PM's rule); SZ = exchange second, or receive with --sz-clock recv.
--types limit drops SZ market orders (ordType 1). --auction drop leaves out records before 09:30.
Bars (prev, label], labels 09:35 .. 11:30 and 13:05 .. 15:00 (09:30 stays NaN, build_hstats KEEP_LABELS).
Output: <out>/ZZQO/<D>.parquet (sid, label, q), build_hstats.py's --daily-dir layout; a sid with resting records that day
gets every bar (0 where none); a sid with none (suspended, e.g. 601059 on 1008: one SUSP record) gets no rows, so the
over-days median skips the day as PM does.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import duckdb
import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engine"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import lake as L  # noqa: E402
from trades_day import read_sids  # noqa: E402

ENDS = [34200 + 300 * k for k in range(1, 25)] + [46800 + 300 * k for k in range(1, 25)]


def label(sec: int) -> str:
    return f"{sec // 3600:02d}:{sec // 60 % 60:02d}:{sec % 60:02d}"


# receive-time cut d (s) per --local-source, docs/specs/RECV_CUT.md; xtp is PM's own rule, the others are proxy fits
SH_SHIFT_BY_SOURCE = {"xtp": 0.022, "feitu": 0.025, "datayes": 0.025}


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--sids", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--lake", type=Path, default=L.LAKE)
    ap.add_argument("--local-source", default="feitu")
    ap.add_argument("--snap-source", default="datayes", help="snapshot source the lake check needs (xtp lake: xtp)")
    ap.add_argument("--sh-shift", type=float, default=None, help="cut in s; default SH_SHIFT_BY_SOURCE[--local-source]")
    ap.add_argument("--sz-clock", choices=("exch", "recv"), default="exch")
    ap.add_argument("--sz-shift", type=float, default=0.0, help="cut in s subtracted from the SZ receive time (--sz-clock recv)")
    ap.add_argument("--types", choices=("all", "limit"), default="all")
    ap.add_argument("--auction", choices=("drop", "keep", "own"), default="drop",
                    help="records before 09:30: drop, keep (into the first bar) or own (their own 09:30:00 label)")
    ap.add_argument("--mem", default="64GB")
    a = ap.parse_args()
    if a.sh_shift is None:
        a.sh_shift = SH_SHIFT_BY_SOURCE[a.local_source]
    sh, so, st, _qs, _qz = L.check(a.date, a.snap_source, a.lake)
    con = duckdb.connect()
    con.execute(f"SET memory_limit='{a.mem}'")
    con.execute("SET threads=8")
    sids = read_sids(a.sids)
    con.register("want", pl.DataFrame({"sid": sids}))
    ls_sh, ls_so = L.recv(sh, a.local_source), L.recv(so, a.local_source)
    sz_t = L.sod("transactTimeNs") if a.sz_clock == "exch" else f"({L.sod(ls_so)} - {a.sz_shift!r})"
    agg = "CASE WHEN bidApplSeqNum > offerApplSeqNum THEN bidApplSeqNum ELSE offerApplSeqNum END"
    types = "AND ordType::VARCHAR <> '1'" if a.types == "limit" else ""
    q = f"""
        SELECT securityId::INT AS sid, ({L.sod(ls_sh)} - {a.sh_shift!r})::DOUBLE AS tm, {L.f('qty', 1e3)} AS q
        FROM read_parquet('{sh}') x JOIN want w ON w.sid = x.securityId
        WHERE stream LIKE '%_stock' AND type = 'A' AND flag IN ('B', 'S')
        UNION ALL
        SELECT o.sid, o.tm, o.q - coalesce(f.filled, 0) FROM (
            SELECT securityId::INT AS sid, applSeqNum AS seq, {sz_t}::DOUBLE AS tm, {L.f('orderQty', 1e2)} AS q
            FROM read_parquet('{so}') x JOIN want w ON w.sid = x.securityId
            WHERE stream LIKE '%_stock' AND side IN ('1', '2') {types}
        ) o LEFT JOIN (
            SELECT securityId::INT AS sid, {agg} AS seq, sum({L.f('lastQty', 1e2)}) AS filled
            FROM read_parquet('{st}') x JOIN want w ON w.sid = x.securityId
            WHERE stream LIKE '%_stock' AND execType = 'F' GROUP BY 1, 2
        ) f ON f.sid = o.sid AND f.seq = o.seq
        WHERE o.q - coalesce(f.filled, 0) > 0
    """
    df = con.sql(q).pl()
    tm = df["tm"].to_numpy()
    if a.auction == "keep":  # the call period's resting qty goes into the first bar
        tm = np.where(tm <= 34200, 34200.5, tm)
    ends = ([34200] if a.auction == "own" else []) + ENDS
    k = np.searchsorted(np.asarray(ends, dtype=np.float64), tm, side="left")  # bar (ends[k-1], ends[k]]
    ok = (k < len(ends)) & (((tm > 34200) & (tm <= 41400)) | ((tm > 46800) & (tm <= 54000)) | ((tm <= 34200) & (a.auction == "own")))
    d = pl.DataFrame({"sid": df["sid"].to_numpy()[ok], "k": k[ok], "q": df["q"].to_numpy()[ok]})
    s = d.group_by("sid", "k").agg(pl.col("q").sum())
    # only sids that had a resting record that day: a suspended day stays absent (NaN in build_hstats, skipped by the median)
    live = np.unique(df["sid"].to_numpy())
    grid = pl.DataFrame({"sid": np.repeat(live, len(ends)), "k": np.tile(np.arange(len(ends)), len(live))})
    out = grid.join(s, on=["sid", "k"], how="left").with_columns(pl.col("q").fill_null(0.0))
    out = out.with_columns(pl.col("k").map_elements(lambda i: label(ends[i]), return_dtype=pl.Utf8).alias("label"))
    out = out.select(pl.col("sid").cast(pl.Int32), "label", pl.col("q").cast(pl.Float64)).sort("sid", "label")
    p = a.out / "ZZQO" / f"{a.date}.parquet"
    p.parent.mkdir(parents=True, exist_ok=True)
    out.write_parquet(p)
    print(f"{a.date}: {df.height} resting records, {int(ok.sum())} in bars, {out.height} cells -> {p}", flush=True)


if __name__ == "__main__":
    main()
