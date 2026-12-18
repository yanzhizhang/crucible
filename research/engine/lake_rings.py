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
        [--md-type 0 --ot-type 14 --sz-cancel-bs-flag N]  (defaults = the 1202 rings' headers; SSE limits are not in the lake)

--stream (for research/pm_daily/pmhost): no ring files. <out>/md.fifo and <out>/ot.fifo (created as FIFOs if missing) get
the same 128-byte header (count at 64) and the records, unpadded, written by two threads at once so a reader that merges
the two never blocks one writer on the other. Nothing of the day is stored besides the lake.
"""

from __future__ import annotations

import argparse
import os
import struct
import threading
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


def floor_ns(ls: np.ndarray, step: int) -> np.ndarray:
    """Return receive stamps floored to a multiple of step ns (0 = as is).

    Only the WRITTEN stamp is floored; records stay sorted on the raw ns, so events inside one ms keep their true order.
    PM's 19:30 archive carries XTP's stamps at whole ms.
    """
    return (ls // step) * step if step > 0 else ls


def write_ring(path: Path, recs: np.ndarray, type_id: int) -> None:
    """The _buffer data file (128-byte header + slots) plus its 2 MiB descriptor named without _buffer (BTE_MD.xml points at it)."""
    n = len(recs)
    cap = 1 << max(1, int(np.ceil(np.log2(max(n, 2)))))
    each = recs.dtype.itemsize
    total = 128 + cap * each
    head = struct.pack("<4Q", total, cap - 1, each, type_id) + b"\0" * 32 + struct.pack("<Q", n) + b"\0" * 56
    assert len(head) == 128
    with path.open("wb") as f:
        f.write(head)
        f.write(recs.tobytes())
        f.write(b"\0" * ((cap - n) * each))
    # descriptor (relay read of the real 1202 files): u64 176 @0, 1 @8, NUL-terminated abs path of the _buffer @0x10 (< 0x80),
    # total / each / slots / type @0x90 / 0x98 / 0xa0 / 0xa8, every other byte 0
    data = str(path.resolve()).encode()
    assert path.name.endswith("_buffer") and len(data) < 0x80, path
    desc = bytearray(2_097_152)
    struct.pack_into("<2Q", desc, 0, 176, 1)
    desc[0x10:0x10 + len(data)] = data
    struct.pack_into("<4Q", desc, 0x90, total, each, cap, type_id)
    path.with_name(path.name[: -len("_buffer")]).write_bytes(bytes(desc))


def stream_ring(path: Path, recs: np.ndarray, type_id: int) -> None:
    """write_ring's header + the records, no padding, no descriptor, into a FIFO (or file), in 64 MiB pieces."""
    n, each = len(recs), recs.dtype.itemsize
    head = struct.pack("<4Q", 128 + n * each, 0, each, type_id) + b"\0" * 32 + struct.pack("<Q", n) + b"\0" * 56
    raw = memoryview(recs.view(np.uint8).reshape(-1))
    step = (64 << 20) // each * each
    with path.open("wb") as f:
        f.write(head)
        for k in range(0, len(raw), step):
            f.write(raw[k:k + step])


def record_circle(ls: np.ndarray, base: int) -> np.ndarray:
    """MD slot u64 @0: strictly increasing, base + (local ns - first local ns), ties bumped by 1 (scale of PM's check unread)."""
    x = base + (ls - ls[0]) if len(ls) else ls
    k = np.arange(len(x), dtype=np.int64)
    return (np.maximum.accumulate(x - k) + k).astype(np.uint64)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--lake", type=Path, default=L.LAKE)
    ap.add_argument("--sids", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--snap-source", default="datayes")
    ap.add_argument("--local-source", default="datayes", help="whose receive stamp orders / trades carry (local_<src> of the merged "
                    "files; 'first' = earliest); snapshots carry --snap-source's own localNs")
    ap.add_argument("--local-floor-ns", type=int, default=0, help="floor every receive stamp to this many ns (1000000 = whole ms, "
                    "as PM's 19:30 archive has XTP's); 0 = as is")
    ap.add_argument("--md-type", type=int, default=0, help="the real MD ring header's type (1202: 0)")
    ap.add_argument("--ot-type", type=int, default=14, help="the real OT ring header's type (1202: 14)")
    ap.add_argument("--order-type", type=int, default=12, help="OTExtra.type for an order record (t_order_extra)")
    ap.add_argument("--trade-type", type=int, default=13, help="OTExtra.type for a trade record (t_trade_extra)")
    ap.add_argument("--exchange-sh", default="", help="the real rings carry an EMPTY exchange_id")
    ap.add_argument("--exchange-sz", default="")
    ap.add_argument("--record-circle-base", type=int, default=81380546552813537,
                    help="MD record_circle of the first slot (default = the real 1202 ring's slot 0); then + local ns deltas")
    ap.add_argument("--sz-cancel-bs-flag", default="N", help="bs_flag on SZ cancel records (encoding still to read; 224's DataYes "
                    "TDF feed has ' ')")
    ap.add_argument("--perturb", default="", help="sensitivity probes only, never for a graded run: comma list of "
                    "sz_drop_mkt (drop SZ ordType 1 / U orders), sz_order_ms (+1 ms on SZ order localtime), sz_snap_ms (+1 ms on "
                    "SZ snapshot localtime)")
    ap.add_argument("--sz-order-shift-ms", type=float, default=0.0, help="probe only: add this many ms to every SZ order's "
                    "local receive time (merge order and stamp)")
    ap.add_argument("--sz-order-no", choices=("0", "seq"), default="0", help="order_no / biz_index on SZ order records: 0, or "
                    "applSeqNum (SH orders carry the exchange's own order_no / bizIndex)")
    ap.add_argument("--sz-fill-function-code", default="F", help="function_code on SZ fill records (224's DataYes TDF feed has '0')")
    ap.add_argument("--stream", action="store_true", help="write <out>/md.fifo and <out>/ot.fifo for pmhost instead of ring files")
    ap.add_argument("--index", default="", help="index Wind codes (code + market, a bare code is refused: 000300 is both an "
                    "SH index and an SZ code) to add as MD records, from tick/XSHE/szse_309011 (.SZ) and "
                    "tick/XSHG/sse_ua3113 (.SH), e.g. 399300.SZ,399905.SZ,000300.SH")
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
                f"{g('highLimitPx', ps)} AS up", f"{g('lowLimitPx', ps)} AS dn", f"{g('numTrades', 1)} AS nt",
                f"{g('closePx', ps)} AS cl", f"{g('wavgBidPx', ps)} AS wb", f"{g('wavgOfferPx', ps)} AS wa",
                f"{g('totalBidQty', q)} AS tb", f"{g('totalOfferQty', q)} AS ta"]
        for side in ("ask", "bid"):
            for k in range(1, 11):
                cols += [f"{g(f'{side}{k}_price', ps)} AS {side}p{k}", f"{g(f'{side}{k}_qty', q)} AS {side}q{k}"]
        df = con.sql(f"SELECT {', '.join(cols)} FROM read_parquet('{src}') x JOIN want w ON w.sid = x.securityId "
                     f"WHERE stream LIKE '%_stock' ORDER BY ls").pl()
        r = np.zeros(df.height, dtype=MD_DTYPE)
        ls = df["ls"].to_numpy().astype(np.int64)
        if not sh_mkt and "sz_snap_ms" in a.perturb:
            ls = ls + 1_000_000
        r["timestamp_s"], r["timestamp_ns"] = ls // 1_000_000_000, ls % 1_000_000_000
        r["exchange_time"] = hms_ms(df["tns"].to_numpy().astype(np.int64))
        suf = b".SH" if sh_mkt else b".SZ"
        r["instrument_id"] = [b"%06d" % s + suf for s in df["sid"].to_list()]
        r["trading_day"], r["exchange_id"] = day, (a.exchange_sh if sh_mkt else a.exchange_sz).encode()
        for f, c in (("last_price", "last"), ("open_price", "op"), ("highest_price", "hi"), ("lowest_price", "lo"),
                     ("pre_close_price", "pc"), ("volume", "vol"), ("amount", "amt"), ("upper_limit_price", "up"),
                     ("lower_limit_price", "dn"), ("turn_num", "nt"), ("close_price", "cl"), ("average_bid_price", "wb"),
                     ("average_ask_price", "wa"), ("total_bid_volume", "tb"), ("total_ask_volume", "ta")):
            r[f] = df[c].to_numpy()
        for k in range(10):
            r["ask_price"][:, k], r["ask_volume"][:, k] = df[f"askp{k + 1}"].to_numpy(), df[f"askq{k + 1}"].to_numpy()
            r["bid_price"][:, k], r["bid_volume"][:, k] = df[f"bidp{k + 1}"].to_numpy(), df[f"bidq{k + 1}"].to_numpy()
        et = r["exchange_time"]
        r["update_time"] = [b"%02d:%02d:%02d" % (x // 10_000_000, x // 100_000 % 100, x // 1000 % 100) for x in et.tolist()]
        r["milli_seconds"] = (et % 1000).astype(np.int32)
        md_parts.append((ls, r))
    if a.index:
        md_parts.append(index_md(con, a, day))
    ls_all = np.concatenate([p[0] for p in md_parts])
    order = np.argsort(ls_all, kind="stable")
    # concatenate the raw 568-byte rows: numpy's structured promotion drops the padding (568 -> 562 packed)
    md = np.concatenate([p[1].view(np.uint8).reshape(-1, 568) for p in md_parts])[order].reshape(-1).view(MD_DTYPE)
    md["record_circle"] = record_circle(floor_ns(ls_all[order], a.local_floor_ns), a.record_circle_base)
    assert md.dtype.itemsize == 568
    a.out.mkdir(parents=True, exist_ok=True)
    if a.stream:
        ot = build_ot(con, a, sh, so, st, day)
        con.close()
        paths = (a.out / "md.fifo", a.out / "ot.fifo")
        for f in paths:
            if not f.exists():
                os.mkfifo(f)
        ws = [threading.Thread(target=stream_ring, args=(paths[0], md, a.md_type)),
              threading.Thread(target=stream_ring, args=(paths[1], ot, a.ot_type))]
        print(f"md: {len(md)} records, ot: {len(ot)} records -> {paths[0]}, {paths[1]} (stream)", flush=True)
        for w in ws:
            w.start()
        for w in ws:
            w.join()
        return
    write_ring(a.out / "datayes_shares_buffer", md, a.md_type)
    print(f"md: {len(md)} records -> {a.out / 'datayes_shares_buffer'}")
    ot = build_ot(con, a, sh, so, st, day)
    write_ring(a.out / "datayes_shares_order_transaction_buffer", ot, a.ot_type)
    print(f"ot: {len(ot)} records -> {a.out / 'datayes_shares_order_transaction_buffer'}")
    con.close()


# per market: lake stream, scale of the index levels / volume / amount (tickaudit reader.py sse_index / szse_index)
INDEX_SRC = {"SZ": ("XSHE", "szse_309011", 1e6, 1e2, 1e4), "SH": ("XSHG", "sse_ua3113", 1e5, 1e3, 1e5)}


def index_codes(spec: str) -> list[tuple[int, str]]:
    """'399300.SZ,000300.SH' -> [(399300, 'SZ'), (300, 'SH')]; a code without its market suffix is an error."""
    out = []
    for x in (y.strip() for y in spec.split(",")):
        if not x:
            continue
        code, _, mkt = x.partition(".")
        if len(code) != 6 or not code.isdigit() or mkt not in INDEX_SRC:
            raise SystemExit(f"--index {x!r}: need a Wind code with its suffix, e.g. 399300.SZ / 000300.SH")
        out.append((int(code), mkt))
    return out


def index_md(con, a, day: bytes) -> tuple[np.ndarray, np.ndarray]:
    """Index snapshots as MD records, laid out as the real ring's (1203 ring: 399300.SZ / 399905.SZ / 000300.SH): "<code>.<mkt>",
    empty exchange_id, levels / volume / amount scaled per market (INDEX_SRC), close_price / turn_num / book arrays 0.
    SH units are tickaudit's reader scales: check one day's amounts against the real ring before trusting them."""
    parts = []
    for mkt in ("SZ", "SH"):
        codes = [c for c, m in index_codes(a.index) if m == mkt]
        if not codes:
            continue
        mic, stream, ks, kv, ka = INDEX_SRC[mkt]
        src = a.lake / "tick" / mic / stream / f"day={a.date}" / f"source={a.snap_source}" / "data.parquet"
        if not src.exists():
            raise SystemExit(f"no {mkt} index snapshots: {src}")
        df = con.sql(f"SELECT securityId::INT AS sid, CASE WHEN localNs > 0 THEN localNs ELSE timeNs END AS ls, timeNs AS tns, "
                     f"(lastIdx / {ks})::DOUBLE AS last, (openIdx / {ks})::DOUBLE AS op, (highIdx / {ks})::DOUBLE AS hi, "
                     f"(lowIdx / {ks})::DOUBLE AS lo, (preCloseIdx / {ks})::DOUBLE AS pc, (totalVolume / {kv})::DOUBLE AS vol, "
                     f"(totalValue / {ka})::DOUBLE AS amt FROM read_parquet('{src}') "
                     f"WHERE securityId IN ({', '.join(map(str, codes))}) ORDER BY ls").pl()
        for c in codes:
            n = df.filter(pl.col("sid") == c).height
            print(f"index {c:06d}.{mkt}: {n} records")
            if n == 0:
                raise SystemExit(f"index {c:06d}.{mkt}: 0 records in {src}")
        parts.append(df.with_columns(pl.lit(mkt).alias("mkt")))
    df = pl.concat(parts).sort("ls", maintain_order=True)
    r = np.zeros(df.height, dtype=MD_DTYPE)
    ls = df["ls"].to_numpy().astype(np.int64)
    r["timestamp_s"], r["timestamp_ns"] = ls // 1_000_000_000, ls % 1_000_000_000
    r["exchange_time"] = hms_ms(df["tns"].to_numpy().astype(np.int64))
    r["instrument_id"] = [b"%06d.%s" % (s, m.encode()) for s, m in zip(df["sid"].to_list(), df["mkt"].to_list())]
    r["trading_day"] = day
    r["exchange_id"] = [(a.exchange_sh if m == "SH" else a.exchange_sz).encode() for m in df["mkt"].to_list()]
    for f, c in (("last_price", "last"), ("open_price", "op"), ("highest_price", "hi"), ("lowest_price", "lo"),
                 ("pre_close_price", "pc"), ("volume", "vol"), ("amount", "amt")):
        r[f] = df[c].to_numpy()
    et = r["exchange_time"]
    r["update_time"] = [b"%02d:%02d:%02d" % (x // 10_000_000, x // 100_000 % 100, x // 1000 % 100) for x in et.tolist()]
    r["milli_seconds"] = (et % 1000).astype(np.int32)
    last = df.group_by("mkt", "sid").agg(pl.col("vol").last(), pl.col("amt").last()).sort("mkt", "sid")
    print("index last vol / amt:", last.rows())
    return ls, r


def build_ot(con, a, sh: Path, so: Path, st: Path, day: bytes) -> np.ndarray:
    """Orders / trades / SZ cancels, one 120-byte OTExtra each, in local-receive order (ring_export's reading, reversed)."""
    out = []  # (ls array, records)

    def cols_of(src: Path) -> set:
        return set(con.sql(f"DESCRIBE SELECT * FROM read_parquet('{src}')").pl()["column_name"].to_list())

    def z(c: str, have: set, cast: str = "BIGINT") -> str:
        return f"{c}::{cast}" if c in have else f"0::{cast}"

    def stamp(r, ls, tns, sid, suf):
        r["code"] = sid.astype(np.uint64)
        r["localtime"] = floor_ns(ls.astype(np.int64), a.local_floor_ns).astype(np.uint64)
        r["exchange_time"] = hms_ms(tns).astype(np.uint64)
        r["instrument_id"] = [b"%06d" % x + suf for x in sid.tolist()]
        r["trading_day"] = day

    # SH: merged sse_tick, type A / D = orders, T = trades (price x1e3, qty x1e3)
    hv = cols_of(sh)
    ls_sh = L.recv(sh, a.local_source)
    q = (f"SELECT securityId::INT AS sid, {ls_sh}::BIGINT AS ls, tickTimeNs::BIGINT AS tns, type, flag, (price / 1e3)::DOUBLE AS px, "
         f"(qty / 1e3)::DOUBLE AS qty, buyOrderNo::BIGINT AS bno, sellOrderNo::BIGINT AS sno, bizIndex::BIGINT AS biz, "
         f"{z('channel', hv, 'INT')} AS ch, {z('tradeIndex', hv)} AS tix FROM read_parquet('{sh}') x JOIN want w ON w.sid = x.securityId "
         f"WHERE stream LIKE '%_stock'")
    d = con.sql(q).pl()
    od, tr = d.filter(pl.col("type").is_in(["A", "D"])), d.filter(pl.col("type") == "T")
    r = np.zeros(od.height, dtype=ORDER_DTYPE)
    stamp(r, od["ls"].to_numpy(), od["tns"].to_numpy(), od["sid"].to_numpy(), b".SH")
    r["type"], r["price"], r["volumn"], r["channel_no"] = a.order_type, od["px"].to_numpy(), od["qty"].to_numpy().astype(np.uint32), od["ch"].to_numpy()
    r["order_kind"] = [x.encode() for x in od["type"].to_list()]
    r["function_code"] = [x.encode() for x in od["flag"].to_list()]
    r["order_no"] = np.where(od["flag"].to_numpy() == "S", od["sno"].to_numpy(), od["bno"].to_numpy())
    r["biz_index"] = od["biz"].to_numpy()
    out.append((od["ls"].to_numpy(), r.view(np.uint8).reshape(-1, 120)))
    t = np.zeros(tr.height, dtype=TRADE_DTYPE)
    stamp(t, tr["ls"].to_numpy(), tr["tns"].to_numpy(), tr["sid"].to_numpy(), b".SH")
    t["type"], t["price"], t["volumn"], t["channel_no"] = a.trade_type, tr["px"].to_numpy(), tr["qty"].to_numpy().astype(np.uint32), tr["ch"].to_numpy()
    t["amount"] = np.rint(tr["px"].to_numpy() * tr["qty"].to_numpy()).astype(np.uint64)
    t["ask_order"], t["bid_order"], t["biz_index"], t["index"] = tr["sno"].to_numpy(), tr["bno"].to_numpy(), tr["biz"].to_numpy(), tr["tix"].to_numpy()
    t["bs_flag"] = [x.encode() for x in tr["flag"].to_list()]
    t["function_code"], t["is_szse"], t["order_kind"] = b"F", 0, b"0"
    out.append((tr["ls"].to_numpy(), t.view(np.uint8).reshape(-1, 120)))
    # SZ orders: merged szse_order (price x1e4, qty x1e2)
    hv = cols_of(so)
    q = (f"SELECT securityId::INT AS sid, {L.recv(so, a.local_source)}::BIGINT AS ls, transactTimeNs::BIGINT AS tns, side::VARCHAR AS side, "
         f"ordType::VARCHAR AS ot, (price / 1e4)::DOUBLE AS px, (orderQty / 1e2)::DOUBLE AS qty, applSeqNum::BIGINT AS seq, "
         f"{z('channel', hv, 'INT')} AS ch FROM read_parquet('{so}') x JOIN want w ON w.sid = x.securityId WHERE stream LIKE '%_stock'")
    d = con.sql(q).pl()
    if "sz_drop_mkt" in a.perturb:
        d = d.filter(~pl.col("ot").is_in(["1", "U"]))
    if "sz_order_ms" in a.perturb:
        d = d.with_columns(pl.col("ls") + 1_000_000)
    if a.sz_order_shift_ms:
        d = d.with_columns(pl.col("ls") + round(a.sz_order_shift_ms * 1e6))
    r = np.zeros(d.height, dtype=ORDER_DTYPE)
    stamp(r, d["ls"].to_numpy(), d["tns"].to_numpy(), d["sid"].to_numpy(), b".SZ")
    r["type"], r["price"], r["volumn"], r["channel_no"], r["order"] = a.order_type, d["px"].to_numpy(), d["qty"].to_numpy().astype(np.uint32), d["ch"].to_numpy(), d["seq"].to_numpy()
    r["order_kind"] = [x.encode()[:1] if x else b"" for x in d["ot"].to_list()]
    r["function_code"] = [b"B" if x == "1" else b"S" if x == "2" else b"" for x in d["side"].to_list()]
    if a.sz_order_no == "seq":
        r["order_no"] = r["biz_index"] = d["seq"].to_numpy()
    out.append((d["ls"].to_numpy(), r.view(np.uint8).reshape(-1, 120)))
    # SZ trades / cancels: merged szse_trade, execType F = fill, 4 = cancel (function_code 'C')
    hv = cols_of(st)
    q = (f"SELECT securityId::INT AS sid, {L.recv(st, a.local_source)}::BIGINT AS ls, transactTimeNs::BIGINT AS tns, execType::VARCHAR AS et, "
         f"(lastPx / 1e4)::DOUBLE AS px, (lastQty / 1e2)::DOUBLE AS qty, bidApplSeqNum::BIGINT AS bno, offerApplSeqNum::BIGINT AS sno, "
         f"applSeqNum::BIGINT AS seq, {z('channel', hv, 'INT')} AS ch FROM read_parquet('{st}') x JOIN want w ON w.sid = x.securityId "
         f"WHERE stream LIKE '%_stock' AND execType::VARCHAR IN ('F', '4')")
    d = con.sql(q).pl()
    t = np.zeros(d.height, dtype=TRADE_DTYPE)
    stamp(t, d["ls"].to_numpy(), d["tns"].to_numpy(), d["sid"].to_numpy(), b".SZ")
    fill = d["et"].to_numpy() == "F"
    t["type"], t["volumn"], t["channel_no"], t["index"] = a.trade_type, d["qty"].to_numpy().astype(np.uint32), d["ch"].to_numpy(), d["seq"].to_numpy()
    t["price"] = np.where(fill, d["px"].to_numpy(), 0.0)
    t["amount"] = np.rint(t["price"] * d["qty"].to_numpy()).astype(np.uint64)
    t["bid_order"], t["ask_order"] = d["bno"].to_numpy(), d["sno"].to_numpy()
    t["function_code"] = np.where(fill, a.sz_fill_function_code.encode(), b"C")
    # SZ fills carry B / S in the real ring (1202 tail: 30,097 B / 19,903 S, no N): B when the bid leg is the later order
    # (bidApplSeqNum > offerApplSeqNum), as ring_export / lake.py side them -- check the full-day counts against the ring
    aggr_b = d["bno"].to_numpy() > d["sno"].to_numpy()
    t["bs_flag"] = np.where(fill, np.where(aggr_b, b"B", b"S"), a.sz_cancel_bs_flag.encode())
    t["is_szse"], t["order_kind"] = 1, b"0"
    out.append((d["ls"].to_numpy(), t.view(np.uint8).reshape(-1, 120)))
    ls_all = np.concatenate([o[0] for o in out])
    raw = np.concatenate([o[1] for o in out])[np.argsort(ls_all, kind="stable")]
    return raw.reshape(-1).view(np.dtype([("b", "u1", 120)]))


if __name__ == "__main__":
    main()
