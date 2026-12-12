r"""PM's 1min_src minute references from the tickaudit lake, and a check against PM's own file.

PM's ZZZL / ZZJA read 1min_src/p{k}/<D>.nc: x[S, D, I, V], I = minute with I = 0 = 09:15. Stocks: midPriceLastValid (ZZZL)
and dollarVolumeTotal (ZZJA, the day-cumulative turnover); the index: lastTradePrice (ZZZL, 399300.SZ). This builds the same
values for data day D from the lake's snapshots, minute by minute:
    value at minute k = the last snapshot with second <= 09:15 + 60 (k + 1)   (--edge incl, default)
                                              <  09:15 + 60 (k + 1)          (--edge excl)
on the exchange clock (--clock exch, default) or the receive clock (local); a minute with no snapshot carries the previous
value (midPriceLastValid only from snapshots with both bid1 and ask1 > 0); NaN before the first. --nmin minutes (default 346 =
09:15 .. 15:00 inclusive). The convention is a guess until --compare-pm agrees with PM's file.

Output: <out>/min1/date=D/stock.parquet (sid, mkt, i, midPriceLastValid, dollarVolumeTotal) and index.parquet (sid, mkt, i,
lastTradePrice), mkt 1 = SH, 2 = SZ (000001 is both an SZ stock and the SSE index, so keys are code + market).

    uv run --extra pm python research/pm_daily/min1_build.py --date 20261201 --out OUT [--sids union.txt] [--lake L]
        [--clock exch|local] [--edge incl|excl] [--compare-pm PROD/1min_src/p1/20261202.nc]
"""
from __future__ import annotations

import argparse
import os
import sys
from pathlib import Path

import duckdb
import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engine"))
from lake import ABSENT, LAKE, merged, snap

T0 = 9 * 3600 + 15 * 60  # 09:15, minute 0
SCALE = {1: (1e3, 1e5), 2: (1e6, 1e4)}  # market -> (price, value) fixed-point divisors, as lake.quote
INDEX_CODES = (399300, 399905)  # the SZ index copies the engine reads


def sod(ns: str) -> str:
    """CST second of day of a UTC-ns column."""
    return f"(({ns} / 1e9 + 28800) % 86400)"


def minute_of(sec: pl.Expr, edge: str) -> pl.Expr:
    """Minute index a snapshot second belongs to: the first minute whose end it does not pass."""
    x = (sec - T0) / 60.0
    return (x.ceil() - 1).cast(pl.Int64) if edge == "incl" else x.floor().cast(pl.Int64)


def grid(df: pl.DataFrame, keys: list[str], cols: list[str], nmin: int) -> pl.DataFrame:
    """Last value per (keys, minute), carried forward over minutes 0 .. nmin - 1."""
    last = df.sort([*keys, "_t"]).group_by([*keys, "i"], maintain_order=True).agg([pl.col(c).drop_nulls().last() for c in cols])
    ids = last.select(keys).unique()
    full = ids.join(pl.DataFrame({"i": np.arange(nmin, dtype=np.int64)}), how="cross")
    out = full.join(last, on=[*keys, "i"], how="left").sort([*keys, "i"])
    return out.with_columns([pl.col(c).forward_fill().over(keys) for c in cols])


def build(date: int, lake: Path, src: str, sids: set[tuple[int, int]] | None, clock: str, edge: str, nmin: int) -> tuple[pl.DataFrame, pl.DataFrame]:
    """(stocks, index) minute frames of one day."""
    con = duckdb.connect()
    con.execute(f"SET memory_limit='{os.environ.get('CRUCIBLE_DUCKDB_MEM', '48GB')}'")
    parts = []
    for table, mkt in (("sse_snap", 1), ("szse_snap", 2)):
        p = snap(table, date, src, lake)
        if not p.exists():
            raise FileNotFoundError(f"{date}: no {p}")
        ps, val = SCALE[mkt]
        t = "timeNs" if clock == "exch" else "CASE WHEN localNs > 0 THEN localNs ELSE timeNs END"
        f = lambda c, s: f"(CASE WHEN {c} = {ABSENT} THEN NULL ELSE {c} / {s!r} END)"  # noqa: E731
        parts.append(con.sql(
            f"SELECT securityId::BIGINT AS sid, {mkt} AS mkt, {sod(t)} AS sec, {t} AS _t, {f('bid1_price', ps)} AS b1, "
            f"{f('ask1_price', ps)} AS a1, {f('totalValue', val)} AS tv FROM read_parquet('{p}') WHERE stream LIKE '%_stock'").pl())
    df = pl.concat(parts)
    if sids:
        df = df.filter(pl.struct(["sid", "mkt"]).is_in([{"sid": s, "mkt": m} for s, m in sids]))
    df = df.with_columns(
        minute_of(pl.col("sec"), edge).alias("i"),
        pl.when((pl.col("b1") > 0) & (pl.col("a1") > 0)).then((pl.col("b1") + pl.col("a1")) / 2).otherwise(None).alias("midPriceLastValid"),
        pl.col("tv").alias("dollarVolumeTotal"),
    ).filter((pl.col("i") >= 0) & (pl.col("i") < nmin))
    stocks = grid(df, ["sid", "mkt"], ["midPriceLastValid", "dollarVolumeTotal"], nmin)
    qi = merged("szse_index", date, lake)
    idx = pl.DataFrame(schema={"sid": pl.Int64, "mkt": pl.Int64, "i": pl.Int64, "lastTradePrice": pl.Float64})
    if qi.exists():
        t = "timeNs"
        raw = con.sql(f"SELECT securityId::BIGINT AS sid, 2 AS mkt, {sod(t)} AS sec, {t} AS _t, "
                      f"(CASE WHEN lastIdx = {ABSENT} THEN NULL ELSE lastIdx / 1e6 END) AS lastTradePrice FROM read_parquet('{qi}') "
                      f"WHERE securityId IN ({', '.join(map(str, INDEX_CODES))})").pl()
        raw = raw.with_columns(minute_of(pl.col("sec"), edge).alias("i")).filter((pl.col("i") >= 0) & (pl.col("i") < nmin))
        idx = grid(raw, ["sid", "mkt"], ["lastTradePrice"], nmin)
    return stocks.select("sid", "mkt", "i", "midPriceLastValid", "dollarVolumeTotal"), idx.select("sid", "mkt", "i", "lastTradePrice")


def compare(stocks: pl.DataFrame, idx: pl.DataFrame, pm_path: Path) -> None:
    """Print per field: cells joined, exact share, share within rel 1e-6 / 1e-3, median ratio ours / PM, and the minute count."""
    import h5netcdf
    with h5netcdf.File(pm_path, "r") as f:
        lab = lambda k: [x.decode() if isinstance(x, bytes) else str(x) for x in np.asarray(f.variables[k][...]).ravel().tolist()]  # noqa: E731
        S, V = lab("S"), lab("V")
        x = np.asarray(f.variables["x"][...], dtype=np.float64)[:, 0, :, :]
    print(f"PM {pm_path}: {len(S)} S x {x.shape[1]} I x {V}")
    idx_codes = [s for s in S if s.split(".")[0].replace(".0", "").isdigit() and int(float(s.split(".")[0])) >= 10000000]
    print(f"  codes stored as 10000000 + code (indices): {idx_codes[:20]}{' ...' if len(idx_codes) > 20 else ''}; first S: {S[:5]}")
    rows = []
    for a, s in enumerate(S):
        code, _, ex = s.partition(".")
        c = int(float(code)) if code.replace(".0", "").isdigit() else None
        if c is None:
            continue
        mkt = 1 if ex.upper().startswith("SH") else 2 if ex.upper().startswith("SZ") else 0
        if c >= 10000000:  # an index stored as 10000000 + code
            c, mkt = c % 10000000, 2
        for v, name in enumerate(V):
            for i in range(x.shape[1]):
                rows.append((c, mkt, i, name, x[a, i, v]))
    pm = pl.DataFrame(rows, schema=["sid", "mkt", "i", "field", "pm"], orient="row")
    ours = pl.concat([
        stocks.unpivot(index=["sid", "mkt", "i"], variable_name="field", value_name="ours"),
        idx.unpivot(index=["sid", "mkt", "i"], variable_name="field", value_name="ours"),
    ])
    j = pm.join(ours, on=["sid", "mkt", "i", "field"], how="inner").filter(pl.col("pm").is_not_nan() & pl.col("ours").is_not_null())
    # phase of minute i (its end second): call auction to 09:25, continuous, lunch, close auction from 14:57
    end = T0 + 60 * (pl.col("i") + 1)
    phase = (pl.when(end <= 9 * 3600 + 25 * 60).then(pl.lit("auction"))
             .when((end > 11 * 3600 + 30 * 60) & (end <= 13 * 3600)).then(pl.lit("lunch"))
             .when(end > 14 * 3600 + 57 * 60).then(pl.lit("close"))
             .otherwise(pl.lit("continuous")))
    j = j.with_columns(phase.alias("phase"))
    for (name, ph), g in sorted(j.group_by(["field", "phase"]), key=lambda kv: kv[0]):
        a_, b_ = g["ours"].to_numpy(), g["pm"].to_numpy()
        rel = np.abs(a_ - b_) / np.maximum(np.maximum(np.abs(a_), np.abs(b_)), 1e-300)
        rel[a_ == b_] = 0
        nz = b_ != 0
        print(f"  {name:20s} {ph:10s} joined {len(a_):8d} exact {np.mean(a_ == b_):.4f} rel1e-6 {np.mean(rel <= 1e-6):.4f} "
              f"rel1e-3 {np.mean(rel <= 1e-3):.4f} ratio_p50 {np.median(a_[nz] / b_[nz]) if nz.any() else float('nan'):.6f}")
    pm_only = pm.join(ours, on=["sid", "mkt", "i", "field"], how="anti").filter(pl.col("pm").is_not_nan())
    print(f"  PM cells we lack: {pm_only.height} ({pm_only.select('sid', 'mkt').n_unique()} keys)")


def main() -> None:
    """Build one day, write it, and optionally compare with PM's file."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--date", type=int, required=True, help="data day D (PM files it as p1 of the next trading day)")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--lake", type=Path, default=LAKE)
    ap.add_argument("--src", default="datayes", help="snapshot source in the lake")
    ap.add_argument("--sids", type=Path, help="wind codes, one per line (default: every stock)")
    ap.add_argument("--clock", choices=("exch", "local"), default="exch")
    ap.add_argument("--edge", choices=("incl", "excl"), default="incl")
    ap.add_argument("--nmin", type=int, default=346)
    ap.add_argument("--compare-pm", type=Path)
    a = ap.parse_args()
    sids = None
    if a.sids:
        sids = set()
        for w in a.sids.read_text().split():
            code, _, ex = w.partition(".")
            sids.add((int(code), 1 if ex.upper() == "SH" else 2))
    stocks, idx = build(a.date, a.lake, a.src, sids, a.clock, a.edge, a.nmin)
    d = a.out / "min1" / f"date={a.date}"
    d.mkdir(parents=True, exist_ok=True)
    stocks.write_parquet(d / "stock.parquet")
    idx.write_parquet(d / "index.parquet")
    print(f"{a.date}: {stocks.select('sid', 'mkt').n_unique()} stocks, {idx.select('sid', 'mkt').n_unique()} indices, {a.nmin} minutes -> {d}")
    if a.compare_pm:
        compare(stocks, idx, a.compare_pm)


if __name__ == "__main__":
    main()
