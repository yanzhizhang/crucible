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
        return sorted({int(float(x)) for x in pl.read_parquet(p)["sid"].to_list()})  # PM tables store sid as a float
    return sorted({int(float(x)) for x in p.read_text().split()})


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--sids", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--lake", type=Path, default=L.LAKE)
    ap.add_argument("--local-source", default="datayes")
    ap.add_argument("--snap-source", default="datayes", help="the lake's snapshot source (only checked for presence), e.g. xtp")
    ap.add_argument("--mem", default="32GB")
    ap.add_argument("--snaps", action="store_true", help="also write snaps_<date>.parquet: sid, lsod, s of every snapshot")
    a = ap.parse_args()
    sh, _so, st, qs, qz = L.check(a.date, a.snap_source, a.lake)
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
    if a.snaps:  # the snapshots' two clocks: a sampler that ticks on the stock's snapshots closes a bar at their arrival
        loc = "CASE WHEN localNs > 0 THEN localNs ELSE timeNs END"
        sq = " UNION ALL ".join(
            f"SELECT securityId::INT AS sid, {L.sod(loc)}::DOUBLE AS lsod, {L.sod('timeNs')}::DOUBLE AS s FROM read_parquet('{src}') x "
            f"JOIN want w ON w.sid = x.securityId WHERE stream LIKE '%_stock'" for src in (qs, qz))
        sn = con.sql(f"SELECT * FROM ({sq}) ORDER BY sid, lsod").pl()
        sn.write_parquet(a.out / f"snaps_{a.date}.parquet")
        print(f"{a.date}: {sn.height} snapshots -> {a.out / f'snaps_{a.date}.parquet'}", flush=True)


if __name__ == "__main__":
    main()
