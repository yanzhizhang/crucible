r"""PM's 1min_src minute cubes from the tickaudit lake (docs/PM_DATA.md section 3 rules), and a check against PM's file.

PM's 1min_src/<D>.nc: x[S, D, I, V], S = bare stock code, I = 257 labels 09:15-11:30 and 13:00-15:00, V = volumeTotal,
dollarVolumeTotal, tradesTotal, lastTradePrice, askPrice, askSize, bidPrice, bidSize, close, midPriceLastValid. Index file:
S = 10000000 + code (000300 / 000852 / 000905 SH and 399300 / 399852 / 399905 SZ), V = cumVol, cumTo, lastTradePrice.
ZZZL reads midPriceLastValid and the index lastTradePrice, ZZJA dollarVolumeTotal. The rules (reproduced on 97 earlier):
  - snapshots by exchange time; minute L covers (L - 60, L]; 11:30 reads the last snapshot at or before 13:00:00, 15:00 the
    day's last snapshot;
  - book fields and lastTradePrice: the last snapshot inside the minute, no carry-forward (an empty minute is NaN);
  - midPriceLastValid: that snapshot; both sides -> mid, one side -> that side, neither -> 0;
  - volumeTotal / dollarVolumeTotal: snapshot day totals minus the opening auction (the last snapshot before 09:30:00), NaN
    through 09:30, carried over minutes without a snapshot; 13:00 = 11:30; 14:58-15:00 hold 14:57;
  - index cumVol / cumTo: cumulative minus the value at 09:30, NaN through 09:30; index lastTradePrice: the last record inside
    the minute.
Built here: volumeTotal, dollarVolumeTotal, lastTradePrice, ask / bid price and size, midPriceLastValid (not tradesTotal /
close), and the three index fields. Checked on 97 against PM's 1201 cubes: lastTradePrice, midPriceLastValid, volumeTotal
and the index price exact; dollarVolumeTotal within 1e-6 (exact .56-.61); index scales as in indices().

Output: <out>/min1/date=D/stock.parquet and index.parquet: sid, mkt (1 SH, 2 SZ), label (seconds of day), fields.

    uv run --extra pm python research/pm_daily/min1_build.py --date 20261202 --out OUT [--sids union.txt] [--lake L] \
        [--compare-pm PROD/1min_src/p1/20261203.nc] [--compare-pm-index PROD/index/1min_src/p1/20261203.nc]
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
sys.path.append(str(Path(__file__).resolve().parents[1]))  # research/: hostinfo, after the local dirs so nothing is shadowed
import hostinfo as H
from lake import ABSENT, LAKE, merged, snap

LABELS = [9 * 3600 + 15 * 60 + 60 * k for k in range(136)] + [13 * 3600 + 60 * k for k in range(121)]  # 257 label seconds
L1130, L1300, L1457, L1500, OPEN = 11 * 3600 + 1800, 13 * 3600, 14 * 3600 + 57 * 60, 15 * 3600, 9 * 3600 + 1800
SCALE = {1: (1e3, 1e3, 1e5), 2: (1e6, 1e2, 1e4)}  # market -> (price, qty, value) divisors, as lake.quote
INDEX = ((300, 1), (852, 1), (905, 1), (399300, 2), (399852, 2), (399905, 2))
BOOK = ["lastTradePrice", "askPrice", "askSize", "bidPrice", "bidSize", "midPriceLastValid"]
TOTALS = ["volumeTotal", "dollarVolumeTotal"]
GRID = pl.DataFrame({"label": LABELS}, schema={"label": pl.Int64})


def label_of(sec: pl.Expr) -> pl.Expr:
    """Label second of a snapshot: the first label >= it ((L - 60, L]); 11:30 takes up to 13:00:00, 15:00 everything after 14:59."""
    up = (((sec - 9 * 3600 - 15 * 60) / 60).ceil() * 60 + 9 * 3600 + 15 * 60).cast(pl.Int64)
    return (pl.when(sec <= 9 * 3600 + 14 * 60).then(None)
            .when((sec > L1130) & (sec <= L1300)).then(pl.lit(L1130, pl.Int64))
            .when(sec > L1500 - 60).then(pl.lit(L1500, pl.Int64))
            .otherwise(up))


def _grid(last: pl.DataFrame, base: pl.DataFrame) -> pl.DataFrame:
    keys = last.select("sid", "mkt").unique()
    return keys.join(GRID, how="cross").join(last, on=["sid", "mkt", "label"], how="left").join(
        base, on=["sid", "mkt"], how="left").sort("sid", "mkt", "label")


def stocks(con: duckdb.DuckDBPyConnection, date: int, lake: Path, src: str, want: set[tuple[int, int]] | None) -> pl.DataFrame:
    """Return per (sid, mkt, label) the stock fields."""
    parts = []
    for table, mkt in (("sse_snap", 1), ("szse_snap", 2)):
        p = snap(table, date, src, lake)
        if not p.exists():
            raise FileNotFoundError(f"{date}: no {p}")
        ps, qs, val = SCALE[mkt]
        f = lambda c, s: f"(CASE WHEN {c} = {ABSENT} THEN NULL ELSE {c} / {s!r} END)"
        parts.append(con.sql(
            f"SELECT securityId::BIGINT AS sid, {mkt}::BIGINT AS mkt, ((timeNs / 1e9 + 28800) % 86400) AS sec, timeNs AS tn, "
            f"{f('lastPx', ps)} AS lastTradePrice, {f('ask1_price', ps)} AS askPrice, {f('ask1_qty', qs)} AS askSize, "
            f"{f('bid1_price', ps)} AS bidPrice, {f('bid1_qty', qs)} AS bidSize, {f('totalVolume', qs)} AS vol, "
            f"{f('totalValue', val)} AS amt FROM read_parquet('{p}') WHERE stream LIKE '%_stock'").pl())
    df = pl.concat(parts)
    if want:
        df = df.join(pl.DataFrame(sorted(want), schema=["sid", "mkt"], orient="row"), on=["sid", "mkt"], how="semi")
    b, a = pl.col("bidPrice").fill_null(0), pl.col("askPrice").fill_null(0)
    df = df.with_columns(label_of(pl.col("sec")).alias("label"),
                         pl.when((b > 0) & (a > 0)).then((a + b) / 2).when(b > 0).then(b).when(a > 0).then(a)
                         .otherwise(0.0).alias("midPriceLastValid"))
    base = df.filter(pl.col("sec") < OPEN).sort("tn").group_by("sid", "mkt").agg(
        pl.col("vol").last().alias("v0"), pl.col("amt").last().alias("a0"))
    last = df.filter(pl.col("label").is_not_null()).sort("tn").group_by("sid", "mkt", "label").agg(
        [pl.col(c).last() for c in [*BOOK, "vol", "amt"]])
    out = _grid(last, base).with_columns((pl.col("vol") - pl.col("v0").fill_null(0)).alias("volumeTotal"),
                                         (pl.col("amt") - pl.col("a0").fill_null(0)).alias("dollarVolumeTotal"))
    out = out.with_columns([pl.col(c).forward_fill().over("sid", "mkt") for c in TOTALS])
    hold = {L1300: L1130, L1457 + 60: L1457, L1457 + 120: L1457, L1500: L1457}  # 13:00 = 11:30, 14:58-15:00 = 14:57
    ref = out.filter(pl.col("label").is_in([L1130, L1457])).select("sid", "mkt", pl.col("label").alias("_src"),
                                                                   *[pl.col(c).alias("_" + c) for c in TOTALS])
    out = out.with_columns(pl.col("label").replace_strict(hold, default=None, return_dtype=pl.Int64).alias("_src")).join(
        ref, on=["sid", "mkt", "_src"], how="left")
    out = out.with_columns([pl.when(pl.col("_src").is_not_null()).then(pl.col("_" + c)).otherwise(pl.col(c)).alias(c) for c in TOTALS])
    out = out.with_columns([pl.when(pl.col("label") <= OPEN).then(None).otherwise(pl.col(c)).alias(c) for c in TOTALS])
    return out.select("sid", "mkt", "label", *TOTALS, *BOOK)


def indices(con: duckdb.DuckDBPyConnection, date: int, lake: Path) -> pl.DataFrame:
    """Return per (sid, mkt, label) cumVol / cumTo / lastTradePrice of the six indices."""
    parts = []
    for table, mkt in (("sse_index", 1), ("szse_index", 2)):
        p = merged(table, date, lake)
        if not p.exists():
            print(f"{date}: no {p}: its indices are left out", file=sys.stderr)
            continue
        cols = duckdb.sql(f"DESCRIBE SELECT * FROM read_parquet('{p}')").pl()["column_name"].to_list()
        codes = ", ".join(str(c) for c, m in INDEX if m == mkt)
        # 97 vs PM (1201): price SH / 1e5, SZ / 1e6 (exact); cumVol SH / 1e5, SZ / 1e2; cumTo SH / 1e5, SZ / 1e4
        # 22 DataYes vs PM (1109, 1201): cumTo (both) and SH cumVol differ by a uniform +-50 rounding (std 28.9 = 100/sqrt 12,
        # <= 1e-7 rel), SZ cumVol exact; left unrounded on purpose
        px = f"lastIdx / {1e6 if mkt == 2 else 1e5!r}"
        vs, as_ = (1e5, 1e5) if mkt == 1 else (1e2, 1e4)
        vol = f"totalVolume / {vs!r}" if "totalVolume" in cols else "NULL"
        amt = f"totalValue / {as_!r}" if "totalValue" in cols else "NULL"
        parts.append(con.sql(
            f"SELECT securityId::BIGINT AS sid, {mkt}::BIGINT AS mkt, ((timeNs / 1e9 + 28800) % 86400) AS sec, timeNs AS tn, "
            f"(CASE WHEN lastIdx = {ABSENT} THEN NULL ELSE {px} END)::DOUBLE AS lastTradePrice, {vol}::DOUBLE AS vol, "
            f"{amt}::DOUBLE AS amt FROM read_parquet('{p}') WHERE securityId IN ({codes})").pl())
    if not parts:
        return pl.DataFrame(schema={"sid": pl.Int64, "mkt": pl.Int64, "label": pl.Int64, "cumVol": pl.Float64,
                                    "cumTo": pl.Float64, "lastTradePrice": pl.Float64})
    df = pl.concat(parts).with_columns(label_of(pl.col("sec")).alias("label"))
    base = df.filter(pl.col("sec") <= OPEN).sort("tn").group_by("sid", "mkt").agg(
        pl.col("vol").last().alias("v0"), pl.col("amt").last().alias("a0"))
    last = df.filter(pl.col("label").is_not_null()).sort("tn").group_by("sid", "mkt", "label").agg(
        pl.col("lastTradePrice", "vol", "amt").last())
    out = _grid(last, base).with_columns((pl.col("vol") - pl.col("v0")).alias("cumVol"), (pl.col("amt") - pl.col("a0")).alias("cumTo"))
    out = out.with_columns([pl.col(c).forward_fill().over("sid", "mkt") for c in ("cumVol", "cumTo")])
    out = out.with_columns([pl.when(pl.col("label") <= OPEN).then(None).otherwise(pl.col(c)).alias(c) for c in ("cumVol", "cumTo")])
    # 14:58-15:00 hold 14:57, as the stock totals (close auction excluded)
    ref = out.filter(pl.col("label") == L1457).select("sid", "mkt", pl.col("cumVol").alias("_v"), pl.col("cumTo").alias("_t"))
    out = out.join(ref, on=["sid", "mkt"], how="left").with_columns(
        pl.when(pl.col("label") > L1457).then(pl.col("_v")).otherwise(pl.col("cumVol")).alias("cumVol"),
        pl.when(pl.col("label") > L1457).then(pl.col("_t")).otherwise(pl.col("cumTo")).alias("cumTo"))
    return out.select("sid", "mkt", "label", "cumVol", "cumTo", "lastTradePrice")


def pm_cube(path: Path, index: bool) -> pl.DataFrame:
    """Return PM's cube as (sid, [mkt,] label, V, pm); stock S = bare code, index S = 10000000 + code."""
    import h5netcdf
    with h5netcdf.File(path, "r") as f:
        lab = lambda k: [x.decode() if isinstance(x, bytes) else str(x) for x in np.asarray(f.variables[k][...]).ravel().tolist()]
        S, labs, V = lab("S"), lab("I"), lab("V")
        x = np.asarray(f.variables["x"][...], dtype=np.float64)[:, 0, :, :]
    secs = [int(h) * 3600 + int(m) * 60 + int(s) for h, m, s in (t.split(":") for t in labs)]
    rows = []
    for a, s in enumerate(S):
        c = int(float(s.split(".")[0]))
        mkt = next((m for code, m in INDEX if code == c % 10000000), 0) if index else 0
        for i, sec in enumerate(secs):
            for v, name in enumerate(V):
                rows.append((c % 10000000 if index else c, mkt, sec, name, x[a, i, v]))
    print(f"PM {path.name}: {len(S)} S x {len(labs)} I ({labs[0]}..{labs[-1]}) x {V}" + (f"; S = {S}" if index else ""))
    return pl.DataFrame(rows, schema=["sid", "mkt", "label", "V", "pm"], orient="row")


def compare(ours: pl.DataFrame, pm: pl.DataFrame, index: bool) -> None:
    """Print per field and phase: cells, NaN agreement, exact (1e-9 rel), within 1e-6 / 1e-3."""
    keys = ["sid", "mkt", "label", "V"] if index else ["sid", "label", "V"]  # stock S is a bare code
    long = ours.unpivot(index=["sid", "mkt", "label"], variable_name="V", value_name="ours")
    j = pm.join(long.drop([] if index else ["mkt"]), on=keys, how="inner")
    lab = pl.col("label")
    j = j.with_columns(pl.when(lab <= OPEN).then(pl.lit("<=09:30")).when(lab <= L1130).then(pl.lit("am"))
                       .when(lab <= L1457).then(pl.lit("pm")).otherwise(pl.lit("close")).alias("phase"))
    a, b = pl.col("pm"), pl.col("ours")
    both = a.is_not_nan() & b.is_not_null() & b.is_not_nan()
    res = j.group_by("V", "phase").agg(
        pl.len().alias("cells"),
        (a.is_nan() == (b.is_null() | b.is_nan())).mean().alias("nan_agree"),
        ((a - b).abs() <= 1e-9 * a.abs().clip(1.0, None)).filter(both).mean().alias("exact"),
        ((a - b).abs() <= 1e-6 * a.abs().clip(1.0, None)).filter(both).mean().alias("rel1e6"),
        ((a - b).abs() <= 1e-3 * a.abs().clip(1.0, None)).filter(both).mean().alias("rel1e3"),
    ).sort("V", "phase")
    with pl.Config(tbl_rows=-1, tbl_width_chars=200):
        print(res)


def main() -> None:
    """Build one data day; optionally compare with PM's stock and index cubes."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--date", type=int, required=True, help="data day D (PM: 1min_src/<D>.nc, or p1 of the next trading day)")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--lake", type=Path, default=LAKE)
    ap.add_argument("--src", default="datayes")
    ap.add_argument("--sids", type=Path, help="wind codes, one per line (default: every stock)")
    ap.add_argument("--compare-pm", type=Path)
    ap.add_argument("--compare-pm-index", type=Path)
    a = ap.parse_args()
    want = {(int(w.split(".")[0]), 1 if w.upper().endswith(".SH") else 2) for w in a.sids.read_text().split()} if a.sids else None
    con = duckdb.connect()
    con.execute(f"SET memory_limit='{os.environ.get('CRUCIBLE_DUCKDB_MEM') or H.duckdb_mem_default()}'")
    st, ix = stocks(con, a.date, a.lake, a.src, want), indices(con, a.date, a.lake)
    d = a.out / "min1" / f"date={a.date}"
    d.mkdir(parents=True, exist_ok=True)
    st.write_parquet(d / "stock.parquet")
    ix.write_parquet(d / "index.parquet")
    print(f"{a.date}: {st.select('sid', 'mkt').n_unique()} stocks, {ix.select('sid', 'mkt').n_unique()} indices, 257 labels -> {d}")
    if a.compare_pm:
        compare(st, pm_cube(a.compare_pm, False), False)
    if a.compare_pm_index:
        compare(ix, pm_cube(a.compare_pm_index, True), True)


if __name__ == "__main__":
    main()
