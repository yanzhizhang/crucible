r"""Per-day training universe from our CED index weights: (date, sid) of every stock with a weight in any chosen index.

Reads <store>/<dataset>/date=YYYYMMDD/part.parquet (research/ced: index_universe, or index_universe_hist), one row per
Wind symbol, one weight column per index. A stock is a member on a day when any of --indices (default: every column but
symbol / date) is non-null and nonzero. BJ symbols (.BJ) are dropped unless --keep-bj (no tick source on the intranet host).
Output: Parquet (date int, sid int) for train_tk5m's [sample] members.

    uv run --extra pm python research/train/build_members.py --store /work/crucible_data/store/ced --start 20260601 \
        --end 20261021 --out /work/crucible_data/universe/members_9idx.parquet [--dataset index_universe_hist] [--indices a,b]
"""
from __future__ import annotations

import argparse
from pathlib import Path

import polars as pl


def members(store: Path, dataset: str, start: str, end: str, indices: list[str] | None, keep_bj: bool) -> pl.DataFrame:
    """Return (date, sid) rows over the date range."""
    out = []
    for p in sorted((store / dataset).glob("date=*")):
        d = p.name[5:]
        if not (start <= d <= end) or not (p / "part.parquet").exists():
            continue
        df = pl.read_parquet(p / "part.parquet")
        cols = indices or [c for c in df.columns if c not in ("symbol", "date")]
        hit = pl.any_horizontal([pl.col(c).is_not_null() & (pl.col(c).cast(pl.Float64) != 0) for c in cols])
        sel = df.filter(hit).select("symbol")
        if not keep_bj:
            sel = sel.filter(~pl.col("symbol").str.ends_with(".BJ"))
        out.append(sel.select(pl.lit(int(d)).alias("date"), pl.col("symbol").str.split(".").list.first().cast(pl.Int64).alias("sid")))
    return pl.concat(out) if out else pl.DataFrame({"date": [], "sid": []}, schema={"date": pl.Int64, "sid": pl.Int64})


def main() -> None:
    """Write the membership table and print a per-day count summary."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--store", type=Path, required=True)
    ap.add_argument("--dataset", default="index_universe")
    ap.add_argument("--start", required=True)
    ap.add_argument("--end", required=True)
    ap.add_argument("--indices", help="comma-separated weight columns (default: all)")
    ap.add_argument("--keep-bj", action="store_true")
    ap.add_argument("--out", type=Path, required=True)
    a = ap.parse_args()
    df = members(a.store, a.dataset, a.start, a.end, a.indices.split(",") if a.indices else None, a.keep_bj)
    a.out.parent.mkdir(parents=True, exist_ok=True)
    df.write_parquet(a.out)
    per = df.group_by("date").len().sort("date")
    print(f"{per.height} days, members per day min / median / max {per['len'].min()} / {per['len'].median()} / {per['len'].max()}, "
          f"{df['sid'].n_unique()} distinct stocks -> {a.out}")


if __name__ == "__main__":
    main()
