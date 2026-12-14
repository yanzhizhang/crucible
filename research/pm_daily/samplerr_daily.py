"""One day's per-order sizes from the lake's merged ticks, the raw population candidates of PM's samplerR tables.

    python research/pm_daily/samplerr_daily.py --date 20260902 --sids u.parquet --out /work/zqtc/static/samplerr

Writes two files under <out>:
  cr_<D>.parquet  sid, kind, size, s, n: each order's cumulative FILLED qty in one role (n = its fills in that role) (ZZCR: a / p = active / passive,
                  s / b = sell / buy); kind 0 as, 1 ps, 2 ab, 3 pb; s = exchange second of its first fill. Aggressor = SH the
                  trade's flag (flag N: the later order number), SZ the leg with the larger ApplSeqNum (the engine's rule).
  ac_<D>.parquet  sid, side, size, s: each SUBMITTED order's size (ZZAC as / bs), side +1 buy / -1 sell. SZ = orderQty
                  of the order record; SH = the add record's qty plus the qty it traded as aggressor before resting (an SSE
                  add carries only the resting remainder; an order filled at once has no add), s = its first record.
  crt_<D>.parquet sid, kind, size, s: every fill on its own (per-trade size) in both roles.
  crq_<D>.parquet sid, kind, size, s: each (order, role) once with the order's SUBMITTED size (as ac; the filled sum where
                  the order record is missing).
  crc_<D>.parquet sid, kind, size, s: every fill with the order's RUNNING filled sum in that role after it (a sampler that
                  draws trade rows and records the taker's cum, as zzwf keeps it).
Sizes in shares. Every record of the day, the auctions included: the window is a fit option, not baked in.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import duckdb
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engine"))
import lake as L  # noqa: E402

from trades_day import read_sids  # noqa: E402

SIDE_SH_T = "CASE flag WHEN 'B' THEN 1 WHEN 'S' THEN -1 ELSE (CASE WHEN buyOrderNo > sellOrderNo THEN 1 ELSE -1 END) END"
SIDE_SZ_T = "CASE WHEN bidApplSeqNum > offerApplSeqNum THEN 1 ELSE -1 END"


def queries(sh: Path, so: Path, st: Path) -> dict[str, str]:
    # one row per fill: the aggressor's (ano, aside) and the passive leg's (pno) order numbers
    fills = f"""
        SELECT securityId::INT AS sid, {L.sod('tickTimeNs')}::DOUBLE AS s, {L.f('qty', 1e3)} AS q, ({SIDE_SH_T})::INT AS aside,
               CASE WHEN ({SIDE_SH_T}) = 1 THEN buyOrderNo ELSE sellOrderNo END AS ano,
               CASE WHEN ({SIDE_SH_T}) = 1 THEN sellOrderNo ELSE buyOrderNo END AS pno, 1 AS mkt
        FROM read_parquet('{sh}') x JOIN want w ON w.sid = x.securityId WHERE stream LIKE '%_stock' AND type = 'T'
        UNION ALL
        SELECT securityId::INT, {L.sod('transactTimeNs')}::DOUBLE, {L.f('lastQty', 1e2)}, ({SIDE_SZ_T})::INT,
               CASE WHEN ({SIDE_SZ_T}) = 1 THEN bidApplSeqNum ELSE offerApplSeqNum END,
               CASE WHEN ({SIDE_SZ_T}) = 1 THEN offerApplSeqNum ELSE bidApplSeqNum END, 2
        FROM read_parquet('{st}') x JOIN want w ON w.sid = x.securityId WHERE stream LIKE '%_stock' AND execType = 'F'
    """
    # kind: 0 as (aggressor sells), 1 ps (passive seller), 2 ab (aggressor buys), 3 pb (passive buyer)
    cr = f"""
        WITH f AS ({fills})
        SELECT sid, kind::TINYINT AS kind, sum(q) AS size, min(s) AS s, count(*)::INT AS n FROM (
            SELECT sid, s, q, mkt, ano AS ono, CASE WHEN aside = 1 THEN 2 ELSE 0 END AS kind FROM f
            UNION ALL
            SELECT sid, s, q, mkt, pno, CASE WHEN aside = 1 THEN 1 ELSE 3 END FROM f
        ) GROUP BY sid, mkt, kind, ono
    """
    # each order's submitted size, keyed by (sid, mkt, order number): SH add qty + aggressor fills, SZ orderQty
    osz = f"""
        SELECT sid, 1 AS mkt, ono, sum(q) AS size FROM (
            SELECT securityId::INT AS sid, CASE flag WHEN 'B' THEN buyOrderNo ELSE sellOrderNo END AS ono, {L.f('qty', 1e3)} AS q
            FROM read_parquet('{sh}') x JOIN want w ON w.sid = x.securityId
            WHERE stream LIKE '%_stock' AND type = 'A' AND flag IN ('B', 'S')
            UNION ALL
            SELECT sid, ano, q FROM f WHERE mkt = 1
        ) GROUP BY sid, ono
        UNION ALL
        SELECT securityId::INT, 2, applSeqNum, {L.f('orderQty', 1e2)}
        FROM read_parquet('{so}') x JOIN want w ON w.sid = x.securityId WHERE stream LIKE '%_stock' AND side IN ('1', '2')
    """
    roles = """
        SELECT sid, s, q, mkt, ano AS ono, CASE WHEN aside = 1 THEN 2 ELSE 0 END AS kind FROM f
        UNION ALL
        SELECT sid, s, q, mkt, pno, CASE WHEN aside = 1 THEN 1 ELSE 3 END FROM f
    """
    # crt: every fill on its own, in both roles; crq: each (order, role) once, with the order's submitted size
    crt = f"WITH f AS ({fills}) SELECT sid, kind::TINYINT AS kind, q AS size, s FROM ({roles})"
    crq = f"""
        WITH f AS ({fills}), o AS ({osz}),
        r AS (SELECT sid, mkt, kind, ono, sum(q) AS filled, min(s) AS s FROM ({roles}) GROUP BY sid, mkt, kind, ono)
        SELECT r.sid, r.kind::TINYINT AS kind, coalesce(o.size, r.filled) AS size, r.s
        FROM r LEFT JOIN o ON o.sid = r.sid AND o.mkt = r.mkt AND o.ono = r.ono
    """
    ac = f"""
        WITH f AS ({fills})
        SELECT sid, side::TINYINT AS side, sum(q) AS size, min(s) AS s FROM (
            SELECT securityId::INT AS sid, CASE flag WHEN 'B' THEN 1 ELSE -1 END AS side,
                   CASE flag WHEN 'B' THEN buyOrderNo ELSE sellOrderNo END AS ono, {L.f('qty', 1e3)} AS q,
                   {L.sod('tickTimeNs')}::DOUBLE AS s
            FROM read_parquet('{sh}') x JOIN want w ON w.sid = x.securityId
            WHERE stream LIKE '%_stock' AND type = 'A' AND flag IN ('B', 'S')
            UNION ALL
            SELECT sid, aside, ano, q, s FROM f WHERE mkt = 1
        ) GROUP BY sid, side, ono
        UNION ALL
        SELECT securityId::INT, (CASE side WHEN '1' THEN 1 ELSE -1 END)::TINYINT, {L.f('orderQty', 1e2)},
               {L.sod('transactTimeNs')}::DOUBLE
        FROM read_parquet('{so}') x JOIN want w ON w.sid = x.securityId WHERE stream LIKE '%_stock' AND side IN ('1', '2')
    """
    crc = f"""
        WITH f AS ({fills})
        SELECT sid, kind::TINYINT AS kind, sum(q) OVER (PARTITION BY sid, mkt, kind, ono ORDER BY s ROWS UNBOUNDED PRECEDING) AS size, s
        FROM ({roles})
    """
    return {"cr": cr, "ac": ac, "crt": crt, "crq": crq, "crc": crc}


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--sids", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--lake", type=Path, default=L.LAKE)
    ap.add_argument("--mem", default="64GB")
    ap.add_argument("--threads", type=int, default=8)
    ap.add_argument("--files", default="cr,ac,crt,crq", help="which of cr / ac / crt / crq / crc to write")
    a = ap.parse_args()
    sh, so, st, _qs, _qz = L.check(a.date, "datayes", a.lake)
    con = duckdb.connect()
    con.execute(f"SET memory_limit='{a.mem}'")
    con.execute(f"SET threads={a.threads}")
    con.register("want", pl.DataFrame({"sid": read_sids(a.sids)}))
    a.out.mkdir(parents=True, exist_ok=True)
    qs = queries(sh, so, st)
    for name in a.files.split(","):
        q = qs[name]
        df = con.sql(f"SELECT * FROM ({q}) ORDER BY sid, s").pl()
        dst = a.out / f"{name}_{a.date}.parquet"
        df.write_parquet(dst)
        print(f"{a.date}: {name} {df.height} orders, {df['sid'].n_unique()} stocks -> {dst}", flush=True)


if __name__ == "__main__":
    main()
