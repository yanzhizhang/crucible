r"""Rebuild PM's two DataYes shm ring FILES from the tickaudit lake, so PM's own runtime can replay a lake day (the user's
check: does PM produce the same output from the lake as from the live rings?).

Writes <out>/datayes_shares_buffer (L2 MarketData, 568 B slots) and <out>/datayes_shares_order_transaction_buffer
(OrderTransactionExtra, 120 B slots): a 128-byte ring header + 2^k slots, records in local-receive order, tail_index =
the record count. Layouts mirror cpp/ring_export.cpp (restated from sht-demo/sdk/shm/md_gateway.h, asserts there); the
numpy dtypes below pin every offset. Point a COPY of PM's exec at these files through its BTE_MD.xml -- never write
/mnt/huge.

Fields the lake does not carry are written 0 / "" (the comparison then shows whether PM reads them). The ring header
type values, exchange_id strings and instrument format are parameters: take them from the real rings' headers / records.

    python research/engine/lake_rings.py --date 20261202 --lake <lake> --sids <file: one sid per line> --out <dir> \
        --md-type 30 --ot-type 12 [--exchange-sh SSE --exchange-sz SZSE]
"""

from __future__ import annotations

import argparse
import struct
from pathlib import Path

import duckdb
import numpy as np
import polars as pl

import lake as L

MD_DTYPE = np.dtype({
    "names": ["record_circle", "exchange_time", "timestamp_s", "timestamp_ns", "instrument_id", "last_price", "trading_day",
              "exchange_id", "open_price", "highest_price", "lowest_price", "pre_close_price", "volume", "amount", "close_price",
              "settlement_price", "pre_settlement_price", "open_interest", "average_price", "ask_price", "ask_volume",
              "bid_price", "bid_volume", "average_ask_price", "average_bid_price", "total_ask_volume", "total_bid_volume",
              "update_time", "milli_seconds", "upper_limit_price", "lower_limit_price", "iopv", "turn_num"],
    "formats": ["<u8", "<i8", "<i8", "<i8", "S16", "<f8", "S12", "S8", "<f8", "<f8", "<f8", "<f8", "<f8", "<f8", "<f8",
                "<f8", "<f8", "<f8", "<f8", ("<f8", 10), ("<f8", 10), ("<f8", 10), ("<f8", 10), "<f8", "<f8", "<f8", "<f8",
                "S10", "<i4", "<f8", "<f8", "<f8", "<f8"],
    "offsets": [0, 8, 16, 24, 32, 48, 56, 68, 80, 88, 96, 104, 112, 120, 128, 136, 144, 152, 160, 168, 248, 328, 408, 488, 496,
                504, 512, 520, 532, 536, 544, 552, 560],
    "itemsize": 568,
})
ORDER_DTYPE = np.dtype({  # OTExtra with the OrderExtra arm: type u32 @0, union @8
    "names": ["type", "code", "localtime", "exchange_time", "order", "price", "volumn", "channel_no", "order_kind",
              "function_code", "instrument_id", "trading_day", "order_no", "biz_index"],
    "formats": ["<u4", "<u8", "<u8", "<u8", "<i8", "<f8", "<u4", "<i4", "S1", "S1", "S16", "S12", "<i8", "<i8"],
    "offsets": [0, 8, 16, 24, 32, 40, 48, 52, 56, 57, 58, 74, 88, 96],
    "itemsize": 120,
})
TRADE_DTYPE = np.dtype({  # OTExtra with the TradeExtra arm
    "names": ["type", "code", "localtime", "exchange_time", "ask_order", "bid_order", "price", "amount", "volumn",
              "channel_no", "index", "bs_flag", "function_code", "is_szse", "instrument_id", "trading_day", "order_kind",
              "biz_index"],
    "formats": ["<u4", "<u8", "<u8", "<u8", "<i8", "<i8", "<f8", "<u8", "<u4", "<i4", "<i4", "S1", "S1", "u1", "S16", "S12",
                "S1", "<i8"],
    "offsets": [0, 8, 16, 24, 32, 40, 48, 56, 64, 68, 72, 76, 77, 78, 79, 95, 107, 112],
    "itemsize": 120,
})
assert MD_DTYPE.itemsize == 568 and ORDER_DTYPE.itemsize == 120 and TRADE_DTYPE.itemsize == 120


def hms_ms(ns: np.ndarray) -> np.ndarray:
    """China-time nanoseconds-of-day epoch -> hhmmssxxx (the rings' exchange_time convention)."""
    tod_ms = ((ns // 1_000_000) + 8 * 3600 * 1000) % (86400 * 1000)
    h, rem = tod_ms // 3_600_000, tod_ms % 3_600_000
    return (h * 10_000_000 + (rem // 60_000) * 100_000 + (rem % 60_000)).astype(np.int64)


def write_ring(path: Path, recs: np.ndarray, type_id: int) -> None:
    n = len(recs)
    cap = 1 << max(1, int(np.ceil(np.log2(max(n, 2)))))
    each = recs.dtype.itemsize
    head = struct.pack("<4Q", 128 + cap * each, cap - 1, each, type_id) + b"\0" * 32 + struct.pack("<Q", n) + b"\0" * 56
    assert len(head) == 128
    with path.open("wb") as f:
        f.write(head)
        f.write(recs.tobytes())
        f.write(b"\0" * ((cap - n) * each))


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--lake", type=Path, default=L.LAKE)
    ap.add_argument("--sids", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--snap-source", default="datayes")
    ap.add_argument("--md-type", type=int, required=True, help="the real MD ring header's type")
    ap.add_argument("--ot-type", type=int, required=True, help="the real OT ring header's type")
    ap.add_argument("--order-type", type=int, default=12, help="OTExtra.type for an order record (t_order_extra)")
    ap.add_argument("--trade-type", type=int, default=13, help="OTExtra.type for a trade record (t_trade_extra)")
    ap.add_argument("--exchange-sh", default="SSE")
    ap.add_argument("--exchange-sz", default="SZSE")
    a = ap.parse_args()
    sids = [int(x) for x in a.sids.read_text().split()]
    sh, so, st, qs, qz = L.check(a.date, a.snap_source, a.lake)
    con = duckdb.connect()
    con.register("want", pl.DataFrame({"sid": sids}))
    day = str(a.date).encode()
    md_parts = []
    for src, sh_mkt in ((qs, True), (qz, False)):
        ps, pre, val, q = (1e3, 1e3, 1e5, 1e3) if sh_mkt else (1e6, 1e4, 1e4, 1e2)
        have = set(con.sql(f"DESCRIBE SELECT * FROM read_parquet('{src}')").pl()["column_name"].to_list())
        g = lambda c, s: f"({c} / {s})::DOUBLE" if c in have else "0.0::DOUBLE"  # noqa: E731
        cols = [f"securityId::INT AS sid", "CASE WHEN localNs > 0 THEN localNs ELSE timeNs END AS ls", "timeNs AS tns",
                f"{g('lastPx', ps)} AS last", f"{g('openPx', ps)} AS op", f"{g('highPx', ps)} AS hi", f"{g('lowPx', ps)} AS lo",
                f"{g('preClosePx', pre)} AS pc", f"{g('totalVolume', q)} AS vol", f"{g('totalValue', val)} AS amt",
                f"{g('upperLimitPx', ps)} AS up", f"{g('lowerLimitPx', ps)} AS dn", f"{g('numTrades', 1)} AS nt"]
        for side in ("ask", "bid"):
            for k in range(1, 11):
                cols += [f"{g(f'{side}{k}_price', ps)} AS {side}p{k}", f"{g(f'{side}{k}_qty', q)} AS {side}q{k}"]
        df = con.sql(f"SELECT {', '.join(cols)} FROM read_parquet('{src}') x JOIN want w ON w.sid = x.securityId "
                     f"WHERE stream LIKE '%_stock' ORDER BY ls").pl()
        r = np.zeros(df.height, dtype=MD_DTYPE)
        ls = df["ls"].to_numpy().astype(np.int64)
        r["timestamp_s"], r["timestamp_ns"] = ls // 1_000_000_000, ls % 1_000_000_000
        r["exchange_time"] = hms_ms(df["tns"].to_numpy().astype(np.int64))
        suf = b".SH" if sh_mkt else b".SZ"
        r["instrument_id"] = [b"%06d" % s + suf for s in df["sid"].to_list()]
        r["trading_day"], r["exchange_id"] = day, (a.exchange_sh if sh_mkt else a.exchange_sz).encode()
        for f, c in (("last_price", "last"), ("open_price", "op"), ("highest_price", "hi"), ("lowest_price", "lo"),
                     ("pre_close_price", "pc"), ("volume", "vol"), ("amount", "amt"), ("upper_limit_price", "up"),
                     ("lower_limit_price", "dn"), ("turn_num", "nt")):
            r[f] = df[c].to_numpy()
        for k in range(10):
            r["ask_price"][:, k], r["ask_volume"][:, k] = df[f"askp{k + 1}"].to_numpy(), df[f"askq{k + 1}"].to_numpy()
            r["bid_price"][:, k], r["bid_volume"][:, k] = df[f"bidp{k + 1}"].to_numpy(), df[f"bidq{k + 1}"].to_numpy()
        et = r["exchange_time"]
        r["update_time"] = [b"%02d:%02d:%02d" % (x // 10_000_000, x // 100_000 % 100, x // 1000 % 100) for x in et.tolist()]
        r["milli_seconds"] = (et % 1000).astype(np.int32)
        md_parts.append((ls, r))
    ls_all = np.concatenate([p[0] for p in md_parts])
    md = np.concatenate([p[1] for p in md_parts])[np.argsort(ls_all, kind="stable")]
    a.out.mkdir(parents=True, exist_ok=True)
    write_ring(a.out / "datayes_shares_buffer", md, a.md_type)
    print(f"md: {len(md)} records -> {a.out / 'datayes_shares_buffer'}")
    print("OT ring: TODO -- orders / trades / SZ cancels from merged sse_tick / szse_order / szse_trade (next commit)")


if __name__ == "__main__":
    main()
