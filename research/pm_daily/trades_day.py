"""One day's trades of a stock list straight from the lake's merged ticks, for fitting PM's daily sampler values.

    python research/pm_daily/trades_day.py --date 20261203 --sids <file: one sid per line | parquet with a sid column> --out <dir>

Writes <out>/trades_<date>.parquet: sid, lsod (local receive second of day), s (exchange second of day), amt (price x qty,
yuan), qty (shares), side (+1 the buyer is the aggressor, -1 the seller; the engine's rule: SH the trade's own flag, a flag
N trade by the later order number; SZ the leg with the larger ApplSeqNum). Every trade of the day, the auctions included:
the bar and window conventions are tried on this file, not baked in.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import duckdb
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engine"))
import lake as L  # noqa: E402


def read_sids(p: Path) -> list[int]:
    if p.suffix == ".parquet":
        return sorted({int(x) for x in pl.read_parquet(p)["sid"].to_list()})
    return sorted({int(x) for x in p.read_text().split()})


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--sids", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--lake", type=Path, default=L.LAKE)
    ap.add_argument("--local-source", default="datayes")
    ap.add_argument("--mem", default="32GB")
    a = ap.parse_args()
    sh, _so, st, _qs, _qz = L.check(a.date, "datayes", a.lake)
    con = duckdb.connect()
    con.execute(f"SET memory_limit='{a.mem}'")
    con.execute("SET threads=8")
    con.register("want", pl.DataFrame({"sid": read_sids(a.sids)}))
    ls_sh, ls_st = L.recv(sh, a.local_source), L.recv(st, a.local_source)
    side_sh = "CASE flag WHEN 'B' THEN 1 WHEN 'S' THEN -1 ELSE (CASE WHEN buyOrderNo > sellOrderNo THEN 1 ELSE -1 END) END"
    side_sz = "CASE WHEN bidApplSeqNum > offerApplSeqNum THEN 1 ELSE -1 END"
    q = f"""
        SELECT securityId::INT AS sid, {L.sod(ls_sh)}::DOUBLE AS lsod, {L.sod('tickTimeNs')}::DOUBLE AS s,
               {L.f('price', 1e3)} * {L.f('qty', 1e3)} AS amt, {L.f('qty', 1e3)} AS qty, ({side_sh})::TINYINT AS side
        FROM read_parquet('{sh}') x JOIN want w ON w.sid = x.securityId WHERE stream LIKE '%_stock' AND type = 'T'
        UNION ALL
        SELECT securityId::INT, {L.sod(ls_st)}::DOUBLE, {L.sod('transactTimeNs')}::DOUBLE,
               {L.f('lastPx', 1e4)} * {L.f('lastQty', 1e2)}, {L.f('lastQty', 1e2)}, ({side_sz})::TINYINT
        FROM read_parquet('{st}') x JOIN want w ON w.sid = x.securityId WHERE stream LIKE '%_stock' AND execType = 'F'
    """
    a.out.mkdir(parents=True, exist_ok=True)
    dst = a.out / f"trades_{a.date}.parquet"
    df = con.sql(f"SELECT * FROM ({q}) ORDER BY sid, lsod").pl()
    df.write_parquet(dst)
    print(f"{a.date}: {df.height} trades, {df['sid'].n_unique()} stocks, amount {df['amt'].sum():.6g} -> {dst}", flush=True)


if __name__ == "__main__":
    main()
