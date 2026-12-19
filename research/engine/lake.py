r"""The engine's events straight from tickaudit's lake (``/work/tickaudit_lake``), no catalog and no feitu translation.

Ticks come from the MERGED layer (all sources majority-voted, one row per (channel, seq), gaps are real holes); the
10-level snapshots are not merged yet, so they come from one source's ``tick/`` table (``--snap-source``)::

    merged/sse_tick/day=D/data.parquet      SH UA5803: T -> kind 1 trade, A / D -> kind 2 order (S status rows dropped)
    merged/szse_order/day=D/data.parquet    SZ 300192 -> kind 2 order
    merged/szse_trade/day=D/data.parquet    SZ 300191: F -> kind 1 trade, 4 -> kind 3 cancel
    tick/sse_snap|szse_snap/day=D/source=S/data.parquet   -> kind 0 snapshot (bid1, ask1, high, low, open, pre_close, amount)

The exchange's fixed-point int64 is divided to doubles only here, at the engine boundary (SH price / qty x1e3, value
x1e5; SZ tick price x1e4, qty x1e2; SZ snapshot preClose x1e4, other prices x1e6, value x1e4). The receive stamp that
orders events is ``local_<--local-source>`` (the feed being reproduced), else ``first_local_ns`` when that source missed
the row; ``--local-source first`` uses first_local_ns throughout. Only ``*_stock`` streams are read.

``events.bin`` is the same layout as ``export.load_events`` writes, so the C++ engine is unchanged.
"""

from __future__ import annotations

import json
import os
import sys
import time
from pathlib import Path

import duckdb
import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "pm_factors"))
sys.path.append(str(Path(__file__).resolve().parents[1]))  # research/: hostinfo, after the local dirs so nothing is shadowed

import dcp_build as B  # trading clock
import hostinfo as H
from export import EVENT_DTYPE, LEVEL_N, LEVEL_W

# A snapshot and a tick record with the same receive ns: the snapshot sorts after the tick records, as PM's reader hands
# them over (ring_export.cpp); CRUCIBLE_TIE=snap restores kind order, the snapshot first.
TIE_KIND = "kind" if __import__("os").environ.get("CRUCIBLE_TIE") == "snap" else "CASE WHEN kind = 0 THEN 3.5 ELSE kind END"
# CRUCIBLE_SZ_TIE=seq (as ring_export): SZ trade / order / cancel records of one receive stamp sort by ApplSeqNum, not kind
if __import__("os").environ.get("CRUCIBLE_SZ_TIE") in ("seq", "all"):
    _mk = "mkt IN (3553, 3554)" if __import__("os").environ.get("CRUCIBLE_SZ_TIE") == "all" else "mkt = 3554"
    TIE_KIND = f"CASE WHEN {_mk} AND kind BETWEEN 1 AND 3 THEN 1 ELSE {TIE_KIND} END"

LAKE = Path("/work/tickaudit_lake")
SSE, SZSE = 3553, 3554
ABSENT = -(2**63)


def _cache_dir(lake: Path) -> Path:
    """Where derived per-day results of the lake are cached (CRUCIBLE_LAKE_CACHE, default <lake>_derived next to it)."""
    return Path(os.environ.get("CRUCIBLE_LAKE_CACHE") or f"{lake}_derived")


def _cache_key(tag: str, files: list[Path], extra: str = "") -> str:
    """A key that changes whenever an input file is rewritten (path, size, mtime ns) or the arguments change."""
    import hashlib  # noqa: PLC0415

    h = hashlib.sha1(extra.encode())
    for f in files:
        st = f.stat()
        h.update(f"{f}|{st.st_size}|{st.st_mtime_ns}".encode())
    return f"{tag}_{h.hexdigest()[:20]}"


def _cached_frame(lake: Path, key: str, build) -> pl.DataFrame | None:  # noqa: ANN001
    """build() once per key; later calls read the stored parquet (the same frame, so no result changes).
    CRUCIBLE_LAKE_CACHE=off disables it."""
    if os.environ.get("CRUCIBLE_LAKE_CACHE") == "off":
        return build()
    d = _cache_dir(lake)
    f = d / f"{key}.parquet"
    if f.exists():
        return pl.read_parquet(f)
    df = build()
    if df is None:
        return None
    try:
        d.mkdir(parents=True, exist_ok=True)
        tmp = d / f".{key}.{os.getpid()}.tmp"
        df.write_parquet(tmp)
        tmp.replace(f)
    except OSError as e:
        print(f"lake cache: not stored ({e})", file=sys.stderr)
    return df


def _null_count(path: Path, col: str) -> tuple[int, int]:
    """(rows, non-null rows of col) of a parquet file from its footer statistics, no data scan; falls back to a scan
    when a row group has no null_count statistic."""
    q = (f"SELECT sum(row_group_num_rows), sum(stats_null_count), count(*) FILTER (WHERE stats_null_count IS NULL) "
         f"FROM parquet_metadata('{path}') WHERE path_in_schema = '{col}'")
    n, nulls, missing = duckdb.sql(q).fetchone()
    if n is None or missing:
        return duckdb.sql(f"SELECT count(*), count({col}) FROM read_parquet('{path}')").fetchone()
    return int(n), int(n) - int(nulls)


def sod(ns: str) -> str:
    """Local (CST) second of day of a UTC-ns column."""
    return f"(({ns} / 1e9 + 28800) % 86400)"


def size(col: str, scale: float) -> str:
    """A level-1 size as a double, absent as NULL (NaN in the engine: the source has no size, not an empty level)."""
    return f"(CASE WHEN {col} = {ABSENT} THEN NULL ELSE {col} / {scale!r} END)::DOUBLE"


def f(col: str, scale: float) -> str:
    """A fixed-point column as a double, INT64_MIN (absent) as 0."""
    return f"(CASE WHEN {col} = {ABSENT} THEN 0 ELSE {col} END / {scale!r})::DOUBLE"


def mic(table: str) -> str:
    """ISO 10383 exchange of a lake table (tickaudit's layout since 94e43c6)."""
    return "XSHG" if table.startswith("sse_") else "XSHE"


# HS300 stock snapshot stream per old snapshot table, for the per-stream tick cache
SNAP_STREAM = {"sse_snap": "sse_ua3202_stock", "szse_snap": "szse_300111_stock"}


def merged(table: str, date: int, lake: Path = LAKE) -> Path:
    """merged/<MIC>/<table>/day=D (new layout), else the old merged/<table>/day=D."""
    new = lake / "merged" / mic(table) / table / f"day={date}" / "data.parquet"
    return new if new.exists() else lake / "merged" / table / f"day={date}" / "data.parquet"


def snap(table: str, date: int, src: str, lake: Path = LAKE) -> Path:
    """tick/<MIC>/<stream>/day=D/source=S (new per-stream layout), else the old tick/<table>/day=D/source=S."""
    new = lake / "tick" / mic(table) / SNAP_STREAM[table] / f"day={date}" / f"source={src}" / "data.parquet"
    return new if new.exists() else lake / "tick" / table / f"day={date}" / f"source={src}" / "data.parquet"


def recv(path: Path, local_src: str) -> str:
    """The receive-stamp expression of a merged file: the chosen source's column, else the earliest of all."""
    if local_src == "first":
        return "first_local_ns"
    cols = duckdb.sql(f"DESCRIBE SELECT * FROM read_parquet('{path}')").pl()["column_name"].to_list()
    srcs = [c[6:] for c in cols if c.startswith("local_")]
    if f"local_{local_src}" not in cols:
        raise SystemExit(f"{path} has no local_{local_src} (sources: {srcs})")
    # a source that has the column but no rows this day would silently become first_local_ns on every row: refuse it,
    # and say how many rows fall back when the coverage is partial
    n, have = _null_count(path, f"local_{local_src}")  # footer statistics: the same whole-file counts, no scan
    if n and not have:
        covered = [s for s in srcs if _null_count(path, f"local_{s}")[1]]
        raise SystemExit(f"{path}: local_{local_src} is empty on all {n:,} rows (sources with stamps: {covered})")
    if have < n:
        print(f"lake: {path.name}: {n - have:,} of {n:,} rows have no local_{local_src}, they use first_local_ns", flush=True)
    return f"coalesce(local_{local_src}, first_local_ns)"


def ready(date: int, tables: tuple[str, ...], lake: Path = LAKE) -> None:
    """Stop unless tickaudit's day marker _ready/day=D.json exists and lists tick data and each merged table we read."""
    mk = lake / "_ready" / f"day={date}.json"
    if not mk.exists():
        raise SystemExit(f"{mk} missing: tickaudit has not finished {date} (or it failed)")
    t = json.loads(mk.read_text()).get("tables") or {}
    merged_t = [str(x) for x in t.get("merged") or []]
    lack = [n for n in tables if not any(n in x for x in merged_t)]
    if not t.get("tick") or lack:
        raise SystemExit(f"{mk}: tick {len(t.get('tick') or [])} entries, merged {merged_t}; missing {lack}")


def check(date: int, snap_src: str, lake: Path = LAKE) -> list[Path]:
    """Every input file of the day, or stop naming the missing ones."""
    ready(date, ("sse_tick", "szse_order", "szse_trade"), lake)
    need = [merged(t, date, lake) for t in ("sse_tick", "szse_order", "szse_trade")] + \
           [snap(t, date, snap_src, lake) for t in ("sse_snap", "szse_snap")]
    miss = [str(p) for p in need if not p.exists()]
    if miss:
        raise SystemExit(f"tickaudit lake has no {miss}: run tickaudit's batch / merge for {date} first")
    return need


def universe(date: int, snap_src: str, lake: Path = LAKE) -> list[int]:
    """Every stock with a snapshot that day (``--universe all``)."""
    q = " UNION ".join(f"SELECT DISTINCT securityId::INT AS sid FROM read_parquet('{snap(t, date, snap_src, lake)}') WHERE stream LIKE '%_stock'"
                       for t in ("sse_snap", "szse_snap"))
    return sorted(int(r[0]) for r in duckdb.sql(q).fetchall())


INDEX_CODE = 399300  # CSI 300 (ZZZL's index R for the HS300 universe)
AMT_CODES = (399300, 399905)  # ZZFB slot 6: the SZ copies of CSI 300 / CSI 500 (ring_export amt_codes)


def load_events(date: int, sids: list[int], stop: float, snap_src: str = "datayes", local_src: str = "datayes",
                lake: Path = LAKE, levels: list | None = None, index: int | None = INDEX_CODE) -> np.ndarray:
    """Every snapshot, trade, order and cancel received by the stop, in the engine's order (as export.load_events).
    With ``levels`` (a list), the snapshots' 10-level depth is appended to it as one array (export.LEVEL_DTYPE rows) and each
    snapshot event's f[9] is its row. ``index``: the index whose snapshots (merged szse_index, stream szse_309011) go into
    every stock's stream as kind 4 (price = last index level), if the lake has them; None = none."""
    t0 = time.perf_counter()
    sh, so, st, qs, qz = check(date, snap_src, lake)
    con = duckdb.connect()
    # duckdb's default memory limit is 80 % of the machine's RAM, and on a 1.5 TB host one day's load grew to ~640 GB before
    # the sort. Cap it (CRUCIBLE_DUCKDB_MEM, default a quarter of the container's memory, at most 48GB: hostinfo) and let
    # the sort spill to CRUCIBLE_DUCKDB_TMP (default: duckdb's own .tmp in the cwd); CRUCIBLE_DUCKDB_THREADS (default 8) bounds the row groups held decoded at once.
    con.execute(f"SET memory_limit='{os.environ.get('CRUCIBLE_DUCKDB_MEM') or H.duckdb_mem_default()}'")
    con.execute(f"SET threads={int(os.environ.get('CRUCIBLE_DUCKDB_THREADS', '8'))}")
    if os.environ.get("CRUCIBLE_DUCKDB_TMP"):
        con.execute(f"SET temp_directory='{os.environ['CRUCIBLE_DUCKDB_TMP']}'")
    if len(set(sids)) != len(sids):  # a repeated sid would repeat every one of its events in the join below
        raise SystemExit(f"load_events: {len(sids)} sids, {len(set(sids))} distinct")
    con.register("want", pl.DataFrame({"sid": sids}))
    ls_sh, ls_so, ls_st = recv(sh, local_src), recv(so, local_src), recv(st, local_src)
    side_sh = "CASE flag WHEN 'B' THEN 1.0 WHEN 'S' THEN -1.0 ELSE 0.0 END"  # orders keep their own flag
    # a trade with flag N (the auctions) takes the later order's side, as the runtime does with SH's order numbers
    side_sh_t = "CASE flag WHEN 'B' THEN 1.0 WHEN 'S' THEN -1.0 ELSE (CASE WHEN buyOrderNo > sellOrderNo THEN 1.0 ELSE -1.0 END) END"
    side_sz = "CASE side WHEN '1' THEN 1.0 WHEN '2' THEN -1.0 ELSE 0.0 END"
    # an SZSE trade's aggressor is the leg with the larger ApplSeqNum (decode_tdf_day's rule)
    side_tr = "CASE WHEN bidApplSeqNum > offerApplSeqNum THEN 1.0 ELSE -1.0 END"
    # order numbers for the engine's order-level book (cpp/hob.hpp; main.cpp book_event reads f2..f4)
    no_sh = "CASE flag WHEN 'S' THEN sellOrderNo ELSE buyOrderNo END"  # an add / delete carries its own side's number
    ty_sh = "CASE type WHEN 'A' THEN 1 ELSE 2 END"  # 1 add, 2 delete
    ot_sz = "CASE ordType::VARCHAR WHEN '1' THEN 1 WHEN '2' THEN 2 WHEN 'U' THEN 3 ELSE 0 END"  # market / limit / best-own
    no_cx = "CASE WHEN bidApplSeqNum <> 0 THEN bidApplSeqNum ELSE offerApplSeqNum END"

    nlv = LEVEL_W

    def part(src: Path, mkt: int, kind: int, ls: str, tns: str, price: str, fs: list[str], sq: str, where: str) -> str:
        L, S = sod(ls), sod(tns)
        cols = ", ".join(f"{x}::DOUBLE AS f{i}" for i, x in enumerate(fs + ["0.0"] * (9 - len(fs))))

        return (f"SELECT securityId::INT AS sid, {mkt}::SMALLINT AS mkt, {kind}::SMALLINT AS kind, ({B.tc(L)})::DOUBLE AS t, "
                f"{S}::DOUBLE AS s, {L}::DOUBLE AS lsod, {ls} AS ls, {price} AS price, {cols}, {sq} AS sq "
                f"FROM read_parquet('{src}') x JOIN want w ON w.sid = x.securityId "
                f"WHERE stream LIKE '%_stock' AND {where} AND {L} <= {stop!r}")

    def quote(src: Path, mkt: int) -> str:
        ps, pre, val, qs = (1e3, 1e3, 1e5, 1e3) if mkt == SSE else (1e6, 1e4, 1e4, 1e2)
        loc = "CASE WHEN localNs > 0 THEN localNs ELSE timeNs END"
        return part(src, mkt, 0, loc, "timeNs", f("lastPx", ps),
                    [f("bid1_price", ps), f("ask1_price", ps), f("highPx", ps), f("lowPx", ps), f("openPx", ps), f("preClosePx", pre),
                     f("totalValue", val), size("bid1_qty", qs), size("ask1_qty", qs)], "NULL::DOUBLE", "TRUE")

    def depth(src: Path, mkt: int) -> str:  # the snapshots again, only their 10-level depth, ordered as in the event query
        ps, qs = (1e3, 1e3) if mkt == SSE else (1e6, 1e2)
        loc = "CASE WHEN localNs > 0 THEN localNs ELSE timeNs END"
        lv = ([size(f"ask{k}_price", ps) for k in range(1, LEVEL_N + 1)] + [size(f"bid{k}_price", ps) for k in range(1, LEVEL_N + 1)]
              + [size(f"ask{k}_qty", qs) for k in range(1, LEVEL_N + 1)] + [size(f"bid{k}_qty", qs) for k in range(1, LEVEL_N + 1)])
        have = set(duckdb.sql(f"DESCRIBE SELECT * FROM read_parquet('{src}')").pl()["column_name"].to_list())
        val = 1e5 if mkt == SSE else 1e4
        lv += [size("totalVolume", qs) if "totalVolume" in have else "NULL::DOUBLE", f("totalValue", val) if "totalValue" in have else "NULL::DOUBLE"]
        cols = ", ".join(f"{x} AS l{i}" for i, x in enumerate(lv))
        return (f"SELECT securityId::INT AS sid, {loc} AS ls, {sod('timeNs')}::DOUBLE AS s, {cols} FROM read_parquet('{src}') x "
                f"JOIN want w ON w.sid = x.securityId WHERE stream LIKE '%_stock' AND {sod(loc)} <= {stop!r}")

    parts_ix = []
    qi = merged("szse_index", date, lake)
    if index is not None and qi.exists():
        cols = duckdb.sql(f"DESCRIBE SELECT * FROM read_parquet('{qi}')").pl()["column_name"].to_list()
        ls_ix = f"coalesce(local_{local_src}, first_local_ns)" if f"local_{local_src}" in cols else "first_local_ns"
        L, S = sod(ls_ix), sod("timeNs")
        zeros = ", ".join(f"0.0::DOUBLE AS f{i}" for i in range(9))
        parts_ix.append(f"SELECT w.sid::INT AS sid, {SZSE}::SMALLINT AS mkt, 4::SMALLINT AS kind, ({B.tc(L)})::DOUBLE AS t, "
                        f"{S}::DOUBLE AS s, {L}::DOUBLE AS lsod, {ls_ix} AS ls, (lastIdx / 1e6)::DOUBLE AS price, {zeros}, "
                        f"NULL::DOUBLE AS sq FROM read_parquet('{qi}') x CROSS JOIN want w "
                        f"WHERE x.securityId = {index} AND lastIdx <> {ABSENT} AND {L} <= {stop!r}")
        print(f"{date}: index {index} from {qi} (receive stamp {ls_ix.split('(')[-1].split(',')[0]})", flush=True)
        # ZZFB slot 6 index amounts, as ring_export lays them out: price 0, f0 = cumulative turnover (yuan), f1 = the code,
        # f2 = the level, f3 = 2 (SZ); zzfb reads the SZ CSI 300 / CSI 500 copies only
        if "totalValue" in cols:
            codes = ", ".join(str(c) for c in AMT_CODES)
            parts_ix.append(f"SELECT w.sid::INT AS sid, {SZSE}::SMALLINT AS mkt, 4::SMALLINT AS kind, ({B.tc(L)})::DOUBLE AS t, "
                            f"{S}::DOUBLE AS s, {L}::DOUBLE AS lsod, {ls_ix} AS ls, 0.0::DOUBLE AS price, {f('totalValue', 1e4)} AS f0, "
                            f"x.securityId::DOUBLE AS f1, {f('lastIdx', 1e6)} AS f2, 2.0::DOUBLE AS f3, "
                            + ", ".join(f"0.0::DOUBLE AS f{i}" for i in range(4, 9)) + ", NULL::DOUBLE AS sq "
                            f"FROM read_parquet('{qi}') x CROSS JOIN want w WHERE x.securityId IN ({codes}) "
                            f"AND (totalValue <> {ABSENT} OR lastIdx <> {ABSENT}) AND {L} <= {stop!r}")
            print(f"{date}: index amounts {codes} from {qi}", flush=True)
        else:
            print(f"{date}: szse_index has no totalValue: no index amount events (zzfb.b / zzfb2.a will be empty)", flush=True)
    elif index is not None:
        print(f"{date}: no merged szse_index in the lake: no index events", flush=True)
    sql = " UNION ALL ".join(parts_ix + [
        quote(qs, SSE), quote(qz, SZSE),
        part(sh, SSE, 1, ls_sh, "tickTimeNs", f("price", 1e3), [f("qty", 1e3), side_sh_t, "buyOrderNo", "sellOrderNo"], "bizIndex::DOUBLE", "type = 'T'"),
        part(sh, SSE, 2, ls_sh, "tickTimeNs", f("price", 1e3), [f("qty", 1e3), side_sh, no_sh, ty_sh], "bizIndex::DOUBLE", "type IN ('A', 'D')"),
        part(st, SZSE, 1, ls_st, "transactTimeNs", f("lastPx", 1e4), [f("lastQty", 1e2), side_tr, "bidApplSeqNum", "offerApplSeqNum"], "applSeqNum::DOUBLE", "execType = 'F'"),
        part(so, SZSE, 2, ls_so, "transactTimeNs", f("price", 1e4), [f("orderQty", 1e2), side_sz, "applSeqNum", "1", ot_sz], "applSeqNum::DOUBLE", "TRUE"),
        part(st, SZSE, 3, ls_st, "transactTimeNs", "0.0::DOUBLE", [f("lastQty", 1e2), "CASE WHEN bidApplSeqNum <> 0 THEN 1.0 ELSE -1.0 END", no_cx], "applSeqNum::DOUBLE", "execType = '4'"),  # f1: the cancelled order's side, as ring_export (ZZBO / ZZHO read it)
    ])
    t1 = time.perf_counter()
    df = con.sql(f"SELECT sid, mkt, kind, t, s, lsod, price, f0, f1, f2, f3, f4, f5, f6, f7, f8 FROM ({sql}) ORDER BY sid, ls, {TIE_KIND}, sq, s, "
                 f"kind, mkt, t, lsod, price, f0, f1, f2, f3, f4, f5, f6, f7, f8").pl()  # the tail keys only order rows that tie on the first five (index rows of one stamp): a total order, one file per day
    t2 = time.perf_counter()
    dep = None
    if levels is not None:
        lcols = ", ".join(f"l{i}" for i in range(nlv))
        dep = con.sql(f"SELECT {lcols} FROM ({depth(qs, SSE)} UNION ALL {depth(qz, SZSE)}) ORDER BY sid, ls, s").fetchnumpy()
    t3 = time.perf_counter()
    con.close()
    out = _assemble(df)
    if levels is not None:  # the depth rows of the snapshots, in event order
        snap = (df["kind"] == 0).to_numpy()
        rows = np.column_stack([np.ma.filled(np.ma.asarray(dep[f"l{i}"], dtype=np.float64), np.nan) for i in range(nlv)])
        if len(rows) != int(snap.sum()):
            raise SystemExit(f"depth rows {len(rows)} != snapshot events {int(snap.sum())}")
        out["f"][snap, 9] = np.arange(int(snap.sum()), dtype=np.float64)
        levels.append(rows)
    t4 = time.perf_counter()
    print(f"{date}: load_events stages: setup {t1 - t0:.1f}s, events query+sort+pl {t2 - t1:.1f}s, depth query {t3 - t2:.1f}s, "
          f"numpy assembly {t4 - t3:.1f}s ({df.height} events)", file=sys.stderr, flush=True)
    return out


def _assemble(df: pl.DataFrame) -> np.ndarray:
    """The 120-byte event records from the query's columns: the same values as column-by-column assignment, filled in
    row blocks that stay in cache, on threads (numpy copies release the GIL). CRUCIBLE_FILL_THREADS (default 8)."""
    from concurrent.futures import ThreadPoolExecutor  # noqa: PLC0415

    n = df.height
    out = np.empty(n, dtype=EVENT_DTYPE)
    src = {c: df[c].to_numpy() for c in ("sid", "mkt", "kind", "t", "s", "lsod", "price")}
    fs = [df[f"f{k}"].to_numpy() for k in range(9)]
    block = 1 << 16

    def fill(a: int) -> None:
        b = min(a + block, n)
        o = out[a:b]
        for c, v in src.items():
            o[c] = v[a:b]
        f = o["f"]
        for k in range(9):
            f[:, k] = fs[k][a:b]
        f[:, 9] = np.nan

    with ThreadPoolExecutor(max_workers=int(os.environ.get("CRUCIBLE_FILL_THREADS", "8"))) as ex:
        list(ex.map(fill, range(0, n, block)))
    return out


def missed(date: int, local_src: str, lake: Path = LAKE) -> str:
    """How many merged rows the chosen receive source did not have (they fall back to first_local_ns)."""
    if local_src == "first":
        return "receive stamp: first_local_ns"
    files = [merged(t, date, lake) for t in ("sse_tick", "szse_order", "szse_trade")]
    key = _cache_key("missed", files, local_src)
    cf = _cache_dir(lake) / f"{key}.txt"
    if os.environ.get("CRUCIBLE_LAKE_CACHE") != "off" and cf.exists():
        return cf.read_text()
    parts = []
    for t in ("sse_tick", "szse_order", "szse_trade"):
        p = merged(t, date, lake)
        n, m, tie = duckdb.sql(f"SELECT count(*), count(*) FILTER (WHERE local_{local_src} IS NULL), count(*) FILTER (WHERE tie_fields <> 0) "
                               f"FROM read_parquet('{p}') WHERE stream LIKE '%_stock'").fetchone()
        parts.append(f"{t} {n:,} rows, {m:,} without local_{local_src}, {tie:,} with tied fields")
    text = "; ".join(parts)
    if os.environ.get("CRUCIBLE_LAKE_CACHE") != "off":
        try:
            cf.parent.mkdir(parents=True, exist_ok=True)
            cf.write_text(text)
        except OSError:
            pass
    return text


def day_hl(date: str, sids: list[int], lake: Path = LAKE) -> pl.DataFrame | None:
    """The day's traded high / low per stock from the merged ticks (zzeg.c channel), None when the day is not merged."""
    sh, st = merged("sse_tick", int(date), lake), merged("szse_trade", int(date), lake)
    if not (sh.exists() and st.exists()):
        return None
    key = _cache_key(f"dayhl_{date}", [sh, st], ",".join(map(str, sorted(sids))))
    return _cached_frame(lake, key, lambda: _day_hl_build(sh, st, sids))


def _day_hl_build(sh: Path, st: Path, sids: list[int]) -> pl.DataFrame:
    """day_hl's query (uncached)."""
    con = duckdb.connect()
    con.register("want", pl.DataFrame({"sid": sids}))
    df = con.sql(f"""SELECT sid AS symbol_id, max(p) AS h, min(p) AS l FROM (
        SELECT securityId::INT AS sid, price / 1e3 AS p FROM read_parquet('{sh}') WHERE stream LIKE '%_stock' AND type = 'T' AND price > 0
        UNION ALL SELECT securityId::INT, lastPx / 1e4 FROM read_parquet('{st}') WHERE stream LIKE '%_stock' AND execType = 'F' AND lastPx > 0
        ) x JOIN want w USING (sid) GROUP BY 1""").pl()
    con.close()
    return df


def eg_open(date: str, sids: list[int], snap_src: str, lake: Path = LAKE) -> dict[int, tuple[float, float]]:
    """sid -> (high x r, low x r) of yesterday's exchange high / low, for the stocks whose yesterday was an ex-rights day.

    r = yesterday's preClosePx / the day before's last price. At the open of the day after an ex-date PM's zzeg channel is
    min / max(the seed, yesterday's bar x r): the ex-day's own, already post-ex bar is adjusted AGAIN (601816 1204 exact,
    300999 1209 unchanged; relay prototype 2026-12-12). For the engine's --eg-open (CRUCIBLE_EG_OPEN)."""
    days = sorted(p.name[4:] for p in (lake / "tick" / "XSHG" / SNAP_STREAM["sse_snap"]).glob("day=*") if p.name[4:] < date)
    if not days:
        days = sorted(p.name[4:] for p in (lake / "tick" / "sse_snap").glob("day=*") if p.name[4:] < date)
    if len(days) < 2:
        return {}

    def day_snap(d: str) -> pl.DataFrame | None:
        srcs = [snap(t, int(d), snap_src, lake) for t in ("sse_snap", "szse_snap")]
        if not all(x.exists() for x in srcs):
            return None
        key = _cache_key(f"daysnap_{d}", srcs, snap_src + "|" + ",".join(map(str, sorted(sids))))
        return _cached_frame(lake, key, lambda: day_snap_build(d))

    def day_snap_build(d: str) -> pl.DataFrame | None:
        parts = []
        for t, ps, pre in (("sse_snap", 1e3, 1e3), ("szse_snap", 1e6, 1e4)):
            src = snap(t, int(d), snap_src, lake)
            if not src.exists():
                return None
            parts.append(f"""SELECT securityId::INT AS sid, arg_max(highPx, timeNs) / {ps} AS h, arg_max(lowPx, timeNs) / {ps} AS l,
                arg_min(preClosePx, timeNs) / {pre} AS pc, arg_max(lastPx, timeNs) / {ps} AS last
                FROM read_parquet('{src}') WHERE stream LIKE '%_stock' AND lastPx > 0 GROUP BY 1""")
        con = duckdb.connect()
        con.register("want", pl.DataFrame({"sid": sids}))
        df = con.sql(f"SELECT x.* FROM ({' UNION ALL '.join(parts)}) x JOIN want w USING (sid)").pl()
        con.close()
        return df

    y, yy = day_snap(days[-1]), day_snap(days[-2])
    if y is None or yy is None:
        return {}
    j = y.join(yy.select("sid", pl.col("last").alias("prev_last")), on="sid")
    out = {}
    for sid, h, lo, pc, pl_ in j.select("sid", "h", "l", "pc", "prev_last").iter_rows():
        if not (pc and pl_ and h and lo) or pc <= 0 or pl_ <= 0:
            continue
        r = pc / pl_
        if abs(r - 1.0) > 5e-4:  # an ex-date (dividends here are 0.5 % and up), not a close / last-trade rounding
            out[int(sid)] = (h * r, lo * r)
    return out


def eg_open_ced(date: str, sids: list[int], prod: Path | None) -> dict[int, tuple[float, float]] | None:
    """eg_open from CED instead of two days of lake snapshots: yesterday's (D-1) high / low and preclose from the D-1 EOD
    row, the day before's (D-2) close from its EOD row; the same rule (r = preclose / close, |r - 1| > 5e-4). Reads our
    CED store when CRUCIBLE_CED_STORE is set, else PM's CEDxr4d/daily/p{k}/<D>_EOD.nc under prod. None = files missing
    (the caller falls back to the snapshot path)."""
    import sod as SOD  # noqa: PLC0415

    def eod(k: int) -> dict[int, dict[str, float]] | None:
        tmpl = "CEDxr4d/daily/p{k}/{D}_EOD.nc"
        if SOD.CED_STORE:
            return SOD.ced_table(tmpl, int(date), k)[1]
        if prod is None:
            return None
        pth = prod / tmpl.format(D=date, k=k)
        return SOD._nc_table(pth, 0) if pth.exists() else None

    y, yy = eod(1), eod(2)
    if not y or not yy:
        return None
    want = set(sids)
    out = {}
    for sid, kv in y.items():
        if sid not in want or sid not in yy:
            continue
        h, lo, pc, pl_ = kv.get("high"), kv.get("low"), kv.get("preclose"), yy[sid].get("close")
        if not (pc and pl_ and h and lo) or pc <= 0 or pl_ <= 0 or pc != pc or pl_ != pl_:
            continue
        r = pc / pl_
        if abs(r - 1.0) > 5e-4:
            out[int(sid)] = (h * r, lo * r)
    return out


def chan_factors(date: str, prod: Path | None, n: int = 3) -> list[dict[int, float]] | None:
    """PM's lagged adj_factor per bar of the 3-day channel: [k] multiplies the k-th day back (0 = D-1), None = no scaling.

    PM reads D's CED (CEDxr4d/daily/p{k}/<D-1>_EOD.nc, whose p1 is D-2: D-1 is not in it yet) and pairs each bar d with
    the factor of the day BEFORE d, over f(D-2): bar D-1 x 1, bar D-2 x f(p2) / f(p1), bar D-3 x f(p3) / f(p1). A correct
    back-adjustment would pair d with f(d); PM's is one day late (probe 2026-12-10: 000333 1203, 002532 / 002001 1201
    exact). CRUCIBLE_CHAN_ADJ=0 = unscaled bars."""
    if os.environ.get("CRUCIBLE_CHAN_ADJ", "1") == "0":
        return None
    import sod as SOD

    if SOD.CED_STORE:  # our store: PM's p{k}/<D-1>_EOD.nc = daily_eod k+1 trading days before D
        f = []
        for k in range(1, n + 1):
            p, t = SOD.ced_table("CEDxr4d/daily/p{k}/{D}_EOD.nc", int(date), k + 1)
            if not t:
                print(f"{date}: chan_factors: MISSING {p}, bars unscaled", file=sys.stderr)
                return None
            f.append({sid: kv["adj_factor"] for sid, kv in t.items() if "adj_factor" in kv})
        out = [{}]
        for k in range(1, n):
            out.append({sid: v / f[0][sid] for sid, v in f[k].items() if sid in f[0] and f[0][sid] > 0 and v > 0})
        return out
    if prod is None:
        return None
    base = prod / "CEDxr4d" / "daily"
    names = sorted(f.name for f in (base / "p1").glob("2*_EOD.nc") if f.name[:8] < date)
    if not names:
        print(f"{date}: chan_factors: no CEDxr4d/daily/p1/*_EOD.nc before the day, bars unscaled", file=sys.stderr)
        return None
    f = []
    for k in range(1, n + 1):
        path = base / f"p{k}" / names[-1]
        if not path.exists():
            print(f"{date}: chan_factors: MISSING {path}, bars unscaled", file=sys.stderr)
            return None
        V, cube = SOD._raw_cube(path)
        j = V.index("adj_factor")
        f.append({sid: float(x[0, j]) for sid, x in cube.items()})
    out = [{}]
    for k in range(1, n):
        out.append({sid: v / f[0][sid] for sid, v in f[k].items() if sid in f[0] and f[0][sid] > 0 and v > 0})
    return out


def prev_channel(date: str, sids: list[int], lake: Path = LAKE, prod: Path | None = None) -> dict[int, tuple[float, float]]:
    """sid -> (max high, min low) over the previous 3 merged days (run_cpp.prev_channel's lake twin), each bar scaled by
    chan_factors when PM's prod root is given."""
    base = lake / "merged" / "XSHG" / "sse_tick"
    days = sorted(p.name[4:] for p in (base if base.exists() else lake / "merged" / "sse_tick").glob("day=*") if p.name[4:] < date)
    got = []
    for d in reversed(days):
        hl = day_hl(d, sids, lake)
        if hl is not None and hl.height > 0.5 * len(sids):
            got.append(hl)
        if len(got) == 3:
            break
    if not got:
        return {}
    fac = chan_factors(date, prod, len(got))
    if fac is not None:
        got = [g.with_columns(r=pl.col("symbol_id").replace_strict(fac[k], default=1.0, return_dtype=pl.Float64))
               .with_columns(pl.col("h") * pl.col("r"), pl.col("l") * pl.col("r")).drop("r") if fac[k] else g
               for k, g in enumerate(got)]
    g = pl.concat(got).group_by("symbol_id").agg(pl.col("h").max(), pl.col("l").min())
    return {int(r[0]): (float(r[1]), float(r[2])) for r in g.iter_rows() if r[1] is not None and r[2] is not None}
