r"""ZZSQ daily values from the tickaudit lake: per stock-day, the mean age of the PASSIVE (resting) order at every fill.

docs/specs/STATIC_INPUTS.md: PM's ZZSQ table = the over-days rule (mean of 3 days) of this per-day value, in seconds, with
a = passive ask (the fill's maker is the sell order), b = passive bid (the maker is the buy order), ab = all fills. The maker
of a fill is its older leg: SZ the smaller ApplSeqNum, SH the smaller order number. Age = the fill's exchange time minus the
maker order's exchange time. Fills outside --sessions (default continuous trading, exchange seconds) are left out, and so
is a fill whose maker order has no add record that day.

Output, build_hstats.py's daily layout: <out>/ZZSQ/<YYYYMMDD>.parquet, columns sid (int code), label (PM's one I label,
--label), ab, a, b, n_ab, n_a, n_b (fill counts, for checks).

    uv run --extra pm python research/pm_daily/zzsq_daily.py --dates 20261027..20261204 --out DAILY --label 15:00:00 \
        [--lake /work/tickaudit_lake] [--sids hs300.txt]
"""
from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path

import duckdb
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engine"))
from lake import LAKE, merged  # noqa: E402

SESSIONS = ((34200.0, 41400.0), (46800.0, 53820.0))  # 09:30-11:30, 13:00-14:57 exchange time


def sod(ns: str) -> str:
    """Exchange (CST) second of day of a UTC-ns column."""
    return f"(({ns} / 1e9 + 28800) % 86400)"


def day(date: int, lake: Path, sids: list[int] | None, sessions: tuple, con: duckdb.DuckDBPyConnection) -> pl.DataFrame:
    """One day's per-stock means."""
    so, st, sh = (merged(t, date, lake) for t in ("szse_order", "szse_trade", "sse_tick"))
    miss = [str(p) for p in (so, st, sh) if not p.exists()]
    if miss:
        raise FileNotFoundError(f"{date}: no {miss}")
    want = f"AND securityId IN ({', '.join(map(str, sids))})" if sids else ""
    gate = " OR ".join(f"(s >= {lo} AND s < {hi})" for lo, hi in sessions)
    q = f"""
    WITH
    zo AS (SELECT securityId AS sid, applSeqNum AS no, transactTimeNs AS tn FROM read_parquet('{so}')
           WHERE stream LIKE '%_stock' {want}),
    zt AS (SELECT securityId AS sid, transactTimeNs AS tn, bidApplSeqNum AS bno, offerApplSeqNum AS ano FROM read_parquet('{st}')
           WHERE stream LIKE '%_stock' AND execType = 'F' {want}),
    zf AS (SELECT zt.sid, {sod('zt.tn')} AS s, (zt.tn - zo.tn) / 1e9 AS age, CASE WHEN zt.bno < zt.ano THEN 'b' ELSE 'a' END AS pside
           FROM zt JOIN zo ON zo.sid = zt.sid AND zo.no = LEAST(zt.bno, zt.ano)),
    ho AS (SELECT securityId AS sid, CASE flag WHEN 'S' THEN sellOrderNo ELSE buyOrderNo END AS no, tickTimeNs AS tn
           FROM read_parquet('{sh}') WHERE stream LIKE '%_stock' AND type = 'A' {want}),
    ht AS (SELECT securityId AS sid, tickTimeNs AS tn, buyOrderNo AS bno, sellOrderNo AS ano FROM read_parquet('{sh}')
           WHERE stream LIKE '%_stock' AND type = 'T' {want}),
    hf AS (SELECT ht.sid, {sod('ht.tn')} AS s, (ht.tn - ho.tn) / 1e9 AS age, CASE WHEN ht.bno < ht.ano THEN 'b' ELSE 'a' END AS pside
           FROM ht JOIN ho ON ho.sid = ht.sid AND ho.no = LEAST(ht.bno, ht.ano)),
    f AS (SELECT * FROM zf UNION ALL SELECT * FROM hf)
    SELECT sid::INT AS sid,
           avg(age) AS ab, avg(age) FILTER (WHERE pside = 'a') AS a, avg(age) FILTER (WHERE pside = 'b') AS b,
           count(*) AS n_ab, count(*) FILTER (WHERE pside = 'a') AS n_a, count(*) FILTER (WHERE pside = 'b') AS n_b
    FROM f WHERE {gate} GROUP BY sid ORDER BY sid
    """
    return con.sql(q).pl()


def main() -> None:
    """Write one parquet per day."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dates", required=True, help="D1..D2 (every day the lake has in the range) or D1,D2,...")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--label", required=True, help="PM's ZZSQ I label (one row), e.g. as read from its samplerS.nc")
    ap.add_argument("--lake", type=Path, default=LAKE)
    ap.add_argument("--sids", type=Path, help="one stock code per line (default: every stock)")
    ap.add_argument("--all-day", action="store_true", help="keep fills outside continuous trading too")
    a = ap.parse_args()
    if ".." in a.dates:
        lo, hi = a.dates.split("..")
        root = a.lake / "merged"
        found = {int(p.name[4:]) for p in root.rglob("szse_trade/day=*") if p.name[4:].isdigit()}
        dates = sorted(d for d in found if int(lo) <= d <= int(hi))
    else:
        dates = [int(x) for x in a.dates.split(",")]
    sids = [int(x) for x in a.sids.read_text().split()] if a.sids else None
    sessions = ((0.0, 86400.0),) if a.all_day else SESSIONS
    con = duckdb.connect()
    con.execute(f"SET memory_limit='{os.environ.get('CRUCIBLE_DUCKDB_MEM', '48GB')}'")
    (a.out / "ZZSQ").mkdir(parents=True, exist_ok=True)
    for d in dates:
        try:
            df = day(d, a.lake, sids, sessions, con)
        except FileNotFoundError as e:
            print(e, file=sys.stderr)
            continue
        df = df.with_columns(pl.lit(a.label).alias("label")).select("sid", "label", "ab", "a", "b", "n_ab", "n_a", "n_b")
        df.write_parquet(a.out / "ZZSQ" / f"{d}.parquet")
        print(f"{d}: {df.height} stocks, fills {int(df['n_ab'].sum())}, median ab {df['ab'].median():.1f} s", flush=True)


if __name__ == "__main__":
    main()
