r"""ZZSQ daily values from the tickaudit lake: per stock-day, the mean age of the PASSIVE (resting) order at every fill.

docs/specs/STATIC_INPUTS.md: PM's ZZSQ table = the over-days rule (mean of 3 days) of this per-day value, in seconds, with
a = passive ask (the fill's maker is the sell order), b = passive bid (the maker is the buy order), ab = all fills. The maker
of a fill is its older leg: SZ the smaller ApplSeqNum, SH the smaller order number. Age = the fill's exchange time minus the
maker order's exchange time. Fills outside --sessions (default continuous trading, exchange seconds) are left out, and so
is a fill whose maker order has no add record that day.

--clock local takes both times from the merged rows' first_local_ns (the session gate stays on exchange time); --nobreak
takes the 11:30-13:00 gap out of the age of an order placed in the morning and filled in the afternoon; --weight qty
weights each fill by its quantity (SZ lastQty, SH qty) instead of one per fill; --weight order_first / order_last counts each
resting order once, at the age of its first / last fill (n_* then count orders); --min-age X leaves out fills whose maker is
X seconds old or younger (0 = same-instant makers).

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
sys.path.append(str(Path(__file__).resolve().parents[1]))  # research/: hostinfo, after the local dirs so nothing is shadowed
import hostinfo as H
from lake import LAKE, merged

SESSIONS = ((34200.0, 41400.0), (46800.0, 53820.0))  # 09:30-11:30, 13:00-14:57 exchange time


def sod(ns: str) -> str:
    """Exchange (CST) second of day of a UTC-ns column."""
    return f"(({ns} / 1e9 + 28800) % 86400)"


def day(date: int, lake: Path, sids: list[int] | None, sessions: tuple, con: duckdb.DuckDBPyConnection,
        clock: str = "exch", nobreak: bool = False, weight: str = "fill", min_age: float | None = None) -> pl.DataFrame:
    """One day's per-stock means; clock "local" takes both times from first_local_ns, nobreak drops the 11:30-13:00 gap."""
    so, st, sh = (merged(t, date, lake) for t in ("szse_order", "szse_trade", "sse_tick"))
    miss = [str(p) for p in (so, st, sh) if not p.exists()]
    if miss:
        raise FileNotFoundError(f"{date}: no {miss}")
    want = f"AND securityId IN ({', '.join(map(str, sids))})" if sids else ""
    zt_t, zo_t, sh_t = ("first_local_ns",) * 3 if clock == "local" else ("transactTimeNs", "transactTimeNs", "tickTimeNs")
    gap = "- (CASE WHEN {m} < 41400 AND {f} >= 46800 THEN 5400 ELSE 0 END)" if nobreak else ""

    def age(f: str, m: str) -> str:
        return f"(({f}.tn - {m}.tn) / 1e9 {gap.format(f=sod(f + '.tn'), m=sod(m + '.tn'))})"

    gate = " OR ".join(f"(s >= {lo} AND s < {hi})" for lo, hi in sessions)
    if min_age is not None:  # leave out fills whose maker is younger than this (e.g. 0: same-instant makers)
        gate = f"({gate}) AND age > {min_age!r}"

    # order_first / order_last: one value per resting order, its age at its first / last fill in the session gate
    if weight in ("order_first", "order_last"):
        pick = "arg_min" if weight == "order_first" else "arg_max"
        per_order = (f"SELECT sid, pside, {pick}(age, xn) AS age, 1.0 AS q FROM f0 WHERE {gate} GROUP BY sid, mno, pside")
    else:
        per_order = f"SELECT * FROM f0 WHERE {gate}"

    def mean(cond: str) -> str:  # per fill, or weighted by the fill's quantity
        if weight == "qty":
            return f"sum(age * q) FILTER (WHERE {cond}) / sum(q) FILTER (WHERE {cond})"
        return f"avg(age) FILTER (WHERE {cond})"
    q = f"""
    WITH
    zo AS (SELECT securityId AS sid, applSeqNum AS no, {zo_t} AS tn FROM read_parquet('{so}')
           WHERE stream LIKE '%_stock' {want}),
    zt AS (SELECT securityId AS sid, {zt_t} AS tn, transactTimeNs AS xn, lastQty::DOUBLE AS q, bidApplSeqNum AS bno, offerApplSeqNum AS ano FROM read_parquet('{st}')
           WHERE stream LIKE '%_stock' AND execType = 'F' {want}),
    zf AS (SELECT zt.sid, LEAST(zt.bno, zt.ano) AS mno, zt.xn, {sod('zt.xn')} AS s, zt.q, {age('zt', 'zo')} AS age, CASE WHEN zt.bno < zt.ano THEN 'b' ELSE 'a' END AS pside
           FROM zt JOIN zo ON zo.sid = zt.sid AND zo.no = LEAST(zt.bno, zt.ano)),
    ho AS (SELECT securityId AS sid, CASE flag WHEN 'S' THEN sellOrderNo ELSE buyOrderNo END AS no, {sh_t} AS tn
           FROM read_parquet('{sh}') WHERE stream LIKE '%_stock' AND type = 'A' {want}),
    ht AS (SELECT securityId AS sid, {sh_t} AS tn, tickTimeNs AS xn, qty::DOUBLE AS q, buyOrderNo AS bno, sellOrderNo AS ano FROM read_parquet('{sh}')
           WHERE stream LIKE '%_stock' AND type = 'T' {want}),
    hf AS (SELECT ht.sid, LEAST(ht.bno, ht.ano) AS mno, ht.xn, {sod('ht.xn')} AS s, ht.q, {age('ht', 'ho')} AS age, CASE WHEN ht.bno < ht.ano THEN 'b' ELSE 'a' END AS pside
           FROM ht JOIN ho ON ho.sid = ht.sid AND ho.no = LEAST(ht.bno, ht.ano)),
    f0 AS (SELECT * FROM zf UNION ALL SELECT * FROM hf),
    f AS ({per_order})
    SELECT sid::INT AS sid,
           {mean('TRUE')} AS ab, {mean("pside = 'a'")} AS a, {mean("pside = 'b'")} AS b,
           count(*) AS n_ab, count(*) FILTER (WHERE pside = 'a') AS n_a, count(*) FILTER (WHERE pside = 'b') AS n_b
    FROM f GROUP BY sid ORDER BY sid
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
    ap.add_argument("--clock", choices=("exch", "local"), default="exch", help="ages on the exchange times or the receive times")
    ap.add_argument("--nobreak", action="store_true", help="an order resting over the lunch break does not age 11:30-13:00")
    ap.add_argument("--min-age", type=float, help="leave out fills whose maker age is <= this (seconds), e.g. 0")
    ap.add_argument("--weight", choices=("fill", "qty", "order_first", "order_last"), default="fill",
                    help="mean per fill, weighted by fill quantity, or one value per resting order (its first / last fill)")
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
    con.execute(f"SET memory_limit='{os.environ.get('CRUCIBLE_DUCKDB_MEM') or H.duckdb_mem_default()}'")
    (a.out / "ZZSQ").mkdir(parents=True, exist_ok=True)
    for d in dates:
        try:
            df = day(d, a.lake, sids, sessions, con, a.clock, a.nobreak, a.weight, a.min_age)
        except FileNotFoundError as e:
            print(e, file=sys.stderr)
            continue
        df = df.with_columns(pl.lit(a.label).alias("label")).select("sid", "label", "ab", "a", "b", "n_ab", "n_a", "n_b")
        df.write_parquet(a.out / "ZZSQ" / f"{d}.parquet")
        print(f"{d}: {df.height} stocks, fills {int(df['n_ab'].sum())}, median ab {df['ab'].median():.1f} s", flush=True)


if __name__ == "__main__":
    main()
