r"""Real-data adapter of the mock host: one day of tickaudit's lake (and an alpha parquet) -> the host's binary inputs.

Two subcommands, each writing one file in the layout of ``md.hpp`` (16-byte header, fixed-size little-endian records)::

    md       <lake>/tick/<table>/day=D/source=S/data.parquet  (sse_snap, szse_snap; also the newer per-stream layout
             <lake>/tick/<MIC>/<stream>/day=D/source=S/data.parquet, as engine/lake.py resolves it)
             -> md.bin: one record per stock snapshot, both exchanges merged by local time
    signals  an alpha parquet (date, symbol / sid, local ts, exch ts, value; column names are arguments)
             -> sig.bin: one record per alpha, ordered by delivery time

Scales and sentinels are from_tickaudit.py's, verbatim: SSE prices x1e3, qty x1e3, value x1e5; SZSE preClose x1e4,
other prices x1e6, qty x1e2, value x1e4; INT64_MIN = absent -> 0; SZSE's no-limit sentinel -> 0 (no band); the local
clock is localNs, or the exchange time (timeNs) when the source has none (localNs <= 0). Rows: ``*_stock`` streams,
A-share codes only (60/68xxxx SH, 00/30xxxx SZ). Symbols are written as chrono writes them: 600000.SH / 000001.SZ.
The fixed-point integers are divided in numpy, not in polars: polars turns ``col / 1e3`` into a multiplication by the
reciprocal and misses the nearest double by one bit (23400 / 1e3 -> 23.400000000000002); numpy divides exactly.

Signals, built as chrono hands them to a plugin: md_recv_ts_ns = the alpha's local ts (the receive time of the book it
was built on; run_s pm pairs it with that book's local time), md_ts_ns = its exch ts, delivered at local ts +
--latency-us. Rows with a null value are dropped (no alpha = no signal) and counted.

    uv run python research/strategy/mock_host/lake_to_md.py md --date 20261204 --source datayes \\
        --symbols holding.csv --out /work/mh/20261204/md.bin
    uv run python research/strategy/mock_host/lake_to_md.py signals --in alpha.parquet --date 20261204 \\
        --symbol-col sid --local-col local_ts --exch-col exch_ts --value-col pred --out /work/mh/20261204/sig.bin
"""

from __future__ import annotations

import argparse
import re
import struct
import sys
from datetime import date as _date
from pathlib import Path

import numpy as np
import polars as pl

LAKE = Path("/work/tickaudit_lake")
ABSENT = -(2**63)
SZ_NO_LIMIT = 999999999_9999 * 100  # 999999999.9999 yuan x1e6 (from_tickaudit.SZ_NO_LIMIT)
LEVELS = 10
VERSION = 1
MD_MAGIC, SIG_MAGIC = b"CMHD", b"CMHS"
SNAP_STREAM = {"sse_snap": "sse_ua3202_stock", "szse_snap": "szse_300111_stock"}  # engine/lake.py
MIC = {"sse_snap": "XSHG", "szse_snap": "XSHE"}
BEIJING_NS = 8 * 3600 * 10**9

MD_DTYPE = np.dtype(
    [("local_ns", "<i8"), ("exch_ns", "<i8"), ("symbol", "S16"), ("last", "<f8"), ("pre_close", "<f8"),
     ("up_limit", "<f8"), ("down_limit", "<f8"), ("open", "<f8"), ("high", "<f8"), ("low", "<f8"),
     ("amount", "<f8"), ("volume", "<i8"), ("bid_px", "<f8", (LEVELS,)), ("ask_px", "<f8", (LEVELS,)),
     ("bid_qty", "<i8", (LEVELS,)), ("ask_qty", "<i8", (LEVELS,))]
)  # fmt: skip
SIG_DTYPE = np.dtype(
    [("recv_ns", "<i8"), ("md_ts_ns", "<i8"), ("md_recv_ts_ns", "<i8"), ("symbol", "S16"),
     ("prediction", "<f8"), ("name", "S16")]
)  # fmt: skip
assert MD_DTYPE.itemsize == 424  # md.hpp static_assert
assert SIG_DTYPE.itemsize == 64


def header(magic: bytes, dtype: np.dtype) -> bytes:
    """Return the 16-byte file header of md.hpp."""
    return struct.pack("<4sIII", magic, VERSION, dtype.itemsize, 0)


def snap_path(lake: Path, table: str, date: str, source: str) -> Path:
    """Resolve tick/<MIC>/<stream>/day=D/source=S (per stream), else tick/<table>/day=D/source=S."""
    new = (
        lake
        / "tick"
        / MIC[table]
        / SNAP_STREAM[table]
        / f"day={date}"
        / f"source={source}"
        / "data.parquet"
    )
    return (
        new
        if new.exists()
        else lake / "tick" / table / f"day={date}" / f"source={source}" / "data.parquet"
    )


def v(col: str) -> pl.Expr:
    """Read an int64 lake column with INT64_MIN (absent) as 0 (from_tickaudit.v, before its division)."""
    return pl.when(pl.col(col) == ABSENT).then(0).otherwise(pl.col(col)).cast(pl.Int64)


def snapshots(lf: pl.LazyFrame, sse: bool, symbols: set[str] | None) -> pl.LazyFrame:
    """Select md.bin columns of one snapshot table (unsorted; prices still fixed point, with their scales)."""
    names = lf.collect_schema().names()
    has = names.__contains__
    ps, pre, qd, val = (1e3, 1e3, 1000, 1e5) if sse else (1e6, 1e4, 100, 1e4)
    sid = pl.col("securityId").cast(pl.Int64)
    keep = (sid // 10000).is_in([60, 68]) if sse else ((sid // 10000).is_in([0, 30]) & (sid > 0))
    sym = sid.cast(pl.String).str.zfill(6) + (".SH" if sse else ".SZ")
    t = pl.col("timeNs").cast(pl.Int64)
    loc = (
        pl.when(pl.col("localNs") > 0).then(pl.col("localNs")).otherwise(t).cast(pl.Int64)
        if has("localNs")
        else t
    )

    def q(c: str) -> pl.Expr:
        return (v(c) // qd).cast(pl.Int64) if has(c) else pl.lit(0, pl.Int64)

    def px(c: str) -> pl.Expr:  # fixed point, divided in write_md
        return v(c) if has(c) else pl.lit(0, pl.Int64)

    def lim(c: str) -> pl.Expr:
        return (
            pl.when(pl.col(c) == SZ_NO_LIMIT).then(0).otherwise(v(c)).cast(pl.Int64)
            if has(c)
            else pl.lit(0, pl.Int64)
        )

    stream = pl.col("stream").str.ends_with("_stock") if has("stream") else pl.lit(True)
    out = lf.filter(stream & keep).with_columns(sym.alias("symbol"))
    if symbols is not None:
        out = out.filter(pl.col("symbol").is_in(sorted(symbols)))
    cols = [
        loc.alias("local_ns"),
        t.alias("exch_ns"),
        pl.col("symbol"),
        px("lastPx").alias("last"),
        px("preClosePx").alias("pre_close"),
        lim("highLimitPx").alias("up_limit"),
        lim("lowLimitPx").alias("down_limit"),
        px("openPx").alias("open"),
        px("highPx").alias("high"),
        px("lowPx").alias("low"),
        px("totalValue").alias("amount"),
        q("totalVolume").alias("volume"),
        pl.lit(ps).alias("ps"),
        pl.lit(pre).alias("pre_s"),
        pl.lit(val).alias("val_s"),
    ]
    for side in ("bid", "ask"):
        cols += [px(f"{side}{i}_price").alias(f"{side}_px{i}") for i in range(1, LEVELS + 1)]
        cols += [q(f"{side}{i}_qty").alias(f"{side}_qty{i}") for i in range(1, LEVELS + 1)]
    return out.select(cols)


def read_symbols(arg: str | None) -> set[str] | None:
    """Read a comma list or a csv / text file (column symbol / sid / wind_code, else the first); None = all."""
    if not arg:
        return None
    p = Path(arg)
    if not p.exists():
        return {s.strip() for s in arg.split(",") if s.strip()}
    if p.suffix in (".csv", ".txt"):
        df = pl.read_csv(p, infer_schema_length=0, has_header=True)
        col = next((c for c in ("symbol", "sid", "wind_code") if c in df.columns), df.columns[0])
        return {normalize_symbol(s) for s in df[col].drop_nulls().to_list() if s and s != "CASH"}
    raise SystemExit(f"--symbols {arg}: expected a comma list or a .csv / .txt file")


def write_md(df: pl.DataFrame, out: Path) -> int:
    """Write md.bin from snapshots() rows (sorted by the caller); return the record count."""
    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix(out.suffix + ".tmp")
    n = 0
    with tmp.open("wb") as f:
        f.write(header(MD_MAGIC, MD_DTYPE))
        for c in df.iter_slices(500_000):
            rec = np.zeros(c.height, MD_DTYPE)
            ps = c["ps"].to_numpy()
            for k in ("local_ns", "exch_ns", "volume"):
                rec[k] = c[k].to_numpy()
            for k in ("last", "up_limit", "down_limit", "open", "high", "low"):
                rec[k] = (
                    c[k].to_numpy() / ps
                )  # exact IEEE division: the nearest double to the decimal
            rec["pre_close"] = c["pre_close"].to_numpy() / c["pre_s"].to_numpy()
            rec["amount"] = c["amount"].to_numpy() / c["val_s"].to_numpy()
            rec["symbol"] = c["symbol"].to_numpy().astype("S16")
            for side in ("bid", "ask"):
                rec[f"{side}_px"] = np.column_stack(
                    [c[f"{side}_px{i}"].to_numpy() / ps for i in range(1, LEVELS + 1)]
                )
                rec[f"{side}_qty"] = np.column_stack(
                    [c[f"{side}_qty{i}"].to_numpy() for i in range(1, LEVELS + 1)]
                )
            rec.tofile(f)
            n += c.height
    tmp.replace(out)
    return n


def convert_md(lake: Path, date: str, source: str, symbols: set[str] | None, out: Path) -> int:
    """Convert one day of both exchanges' snapshots to md.bin, merged by (local, exch, symbol)."""
    parts = []
    for table, sse in (("sse_snap", True), ("szse_snap", False)):
        p = snap_path(lake, table, date, source)
        if not p.exists():
            raise SystemExit(f"no {p}: decode {table} {date} source={source} in tickaudit first")
        parts.append(snapshots(pl.scan_parquet(p), sse, symbols))
    df = pl.concat(parts).sort(["local_ns", "exch_ns", "symbol"]).collect()
    if df.height == 0:
        raise SystemExit(
            f"no stock snapshot for {date} source={source} (symbols filter: {symbols and len(symbols)})"
        )
    return write_md(df, out)


def normalize_symbol(s: object) -> str:
    """Map 600000 / '600000' / '600000.SH' / '600000.XSHG' / 'SH600000' to chrono's '600000.SH'."""
    text = str(s).strip().upper()
    m = re.fullmatch(r"(\d{1,6})\.(SH|SZ|BJ|XSHG|XSHE)", text) or re.fullmatch(
        r"(SH|SZ|BJ)(\d{6})", text
    )
    if m:
        code, ex = (m.group(1), m.group(2)) if m.group(1).isdigit() else (m.group(2), m.group(1))
        ex = {"XSHG": "SH", "XSHE": "SZ"}.get(ex, ex)
        return f"{code.zfill(6)}.{ex}"
    if text.isdigit():
        code = text.zfill(6)
        ex = "SH" if code[0] in "69" else "BJ" if code[0] in "48" else "SZ"
        return f"{code}.{ex}"
    raise ValueError(f"cannot read a stock code from {s!r}")


def beijing_midnight_ns(date: str) -> int:
    """Return the epoch ns of 00:00 Beijing on YYYYMMDD."""
    d = _date(int(date[:4]), int(date[4:6]), int(date[6:8]))
    return (d - _date(1970, 1, 1)).days * 86400 * 10**9 - BEIJING_NS


def to_ns(col: pl.Expr, dtype: pl.DataType, unit: str, date: str) -> pl.Expr:
    """Convert a time column to epoch ns (UTC); naive datetimes and 'sod' (seconds of day) are Beijing time."""
    if isinstance(dtype, pl.Datetime):
        if dtype.time_zone is None:
            return col.dt.epoch("ns") - BEIJING_NS
        return col.dt.epoch("ns")
    if unit == "sod":
        return (col.cast(pl.Float64) * 1e9).round().cast(pl.Int64) + beijing_midnight_ns(date)
    mult = {"ns": 1, "us": 10**3, "ms": 10**6, "s": 10**9}[unit]
    return (
        (col.cast(pl.Float64) * mult).round().cast(pl.Int64)
        if unit == "s"
        else col.cast(pl.Int64) * mult
    )


def convert_signals(src: Path, date: str, out: Path, symbol_col: str, local_col: str, exch_col: str | None,
                    value_col: str, date_col: str | None, unit: str, latency_us: int, name: str,
                    value_scale: float) -> tuple[int, int]:  # fmt: skip
    """Convert an alpha parquet to sig.bin; return (written, dropped for a null value)."""
    lf = pl.scan_parquet(src)
    schema = lf.collect_schema()
    missing = [
        c for c in (symbol_col, local_col, exch_col, value_col, date_col) if c and c not in schema
    ]
    if missing:
        raise SystemExit(f"{src}: no column(s) {missing}; has {schema.names()}")
    if date_col:
        d = pl.col(date_col)
        d = (
            d.dt.strftime("%Y%m%d")
            if isinstance(schema[date_col], pl.Date | pl.Datetime)
            else d.cast(pl.String)
        )
        lf = lf.filter(d.str.replace_all("-", "") == date)
    loc = to_ns(pl.col(local_col), schema[local_col], unit, date)
    exch = to_ns(pl.col(exch_col), schema[exch_col], unit, date) if exch_col else loc
    df = lf.select(pl.col(symbol_col).alias("sym"), loc.alias("local"), exch.alias("exch"),
                   (pl.col(value_col).cast(pl.Float64) * value_scale).alias("value")).collect()  # fmt: skip
    n0 = df.height
    df = df.filter(
        pl.col("value").is_not_null() & pl.col("value").is_not_nan() & pl.col("local").is_not_null()
    )
    dropped = n0 - df.height
    raw = df["sym"].cast(pl.String)
    names = {
        u: normalize_symbol(u) for u in raw.unique().drop_nulls().to_list()
    }  # once per distinct code
    df = df.with_columns(raw.replace_strict(names, return_dtype=pl.String).alias("symbol"),
                         (pl.col("local") + latency_us * 1000).alias("recv"))  # fmt: skip
    df = df.sort(["recv", "symbol"])
    rec = np.zeros(df.height, SIG_DTYPE)
    rec["recv_ns"] = df["recv"].to_numpy()
    rec["md_ts_ns"] = df["exch"].to_numpy()
    rec["md_recv_ts_ns"] = df["local"].to_numpy()
    rec["symbol"] = df["symbol"].to_numpy().astype("S16")
    rec["prediction"] = df["value"].to_numpy()
    rec["name"] = name.encode()[:15]
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("wb") as f:
        f.write(header(SIG_MAGIC, SIG_DTYPE))
        rec.tofile(f)
    return df.height, dropped


def main(argv: list[str] | None = None) -> None:
    """Run the CLI (see the module docstring)."""
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("md", help="lake snapshots -> md.bin")
    m.add_argument("--date", required=True, help="YYYYMMDD")
    m.add_argument("--source", default="datayes", help="tickaudit source of the snapshot tables")
    m.add_argument("--lake", type=Path, default=LAKE)
    m.add_argument(
        "--symbols",
        help="comma list, or a csv (holding / universe) whose symbol|sid|wind_code column is used",
    )
    m.add_argument("--out", type=Path, required=True)
    s = sub.add_parser("signals", help="alpha parquet -> sig.bin")
    s.add_argument("--in", dest="src", type=Path, required=True)
    s.add_argument(
        "--date",
        required=True,
        help="YYYYMMDD (rows of other dates are dropped when --date-col is given)",
    )
    s.add_argument("--symbol-col", default="sid")
    s.add_argument(
        "--local-col", required=True, help="receive time of the book the alpha was built on"
    )
    s.add_argument("--exch-col", help="exchange time of that book (default: the local time)")
    s.add_argument("--value-col", required=True)
    s.add_argument("--date-col", help="filter on this column == --date")
    s.add_argument("--time-unit", default="ns", choices=["ns", "us", "ms", "s", "sod"],
                   help="integer epoch unit of the time columns, or sod = Beijing seconds of day (datetime columns are read as such)")  # fmt: skip
    s.add_argument("--latency-us", type=int, default=0, help="delivery = local time + this")
    s.add_argument(
        "--value-scale", type=float, default=1.0, help="prediction = value x this (decimal return)"
    )
    s.add_argument("--name", default="alpha", help="signal name (<= 15 chars)")
    s.add_argument("--out", type=Path, required=True)
    a = ap.parse_args(argv)
    if a.cmd == "md":
        n = convert_md(a.lake, a.date, a.source, read_symbols(a.symbols), a.out)
        print(f"md: {n:,} snapshots -> {a.out}")
    else:
        n, dropped = convert_signals(a.src, a.date, a.out, a.symbol_col, a.local_col, a.exch_col, a.value_col,
                                     a.date_col, a.time_unit, a.latency_us, a.name, a.value_scale)  # fmt: skip
        print(f"signals: {n:,} -> {a.out} ({dropped:,} rows with a null value dropped)")


if __name__ == "__main__":
    sys.exit(main())
