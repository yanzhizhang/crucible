r"""Daily values of the trade-flow hstats tables (ZZXC q / n, ZZTS q) for build_hstats.py, from trades_day.py's per-trade file.

Definitions (docs/specs/STATIC_INPUTS.md section 1 and "ZZTS q, fitted from raw trades"):

    ZZXC q, n   per 5-minute bar (prev label, label], the continuous-session trade volume (shares) / amount (yuan)
    ZZTS q      the same bars, the amount of the trades whose aggressor is the buyer (trades_day.py's side = +1)

- The bar is on the RECEIVE time (lsod) LESS a fixed offset d (docs/specs/RECV_CUT.md). --source xtp: 22 ms on both
  exchanges (ZZTS 20 ms), PM's rule; --source datayes (default): ZZXC SH 24 / SZ 31 ms, ZZTS SH 26 / SZ 31 ms, a proxy
  fit (--offsets to override either). Continuous session only, by exchange time (09:30-11:30, 13:00-14:57); auctions left out.
- --open-auction: the opening call auction's trades (exchange time 09:15-09:30) go to the 09:30 bar. Fits ZZXC
  (09:30 ratio 1.0000 at p1 / p99, q .9466 -> .9656 exact, 22 days to 1207); ZZTS 09:30 is 0 (an auction trade has no
  aggressor; SCS daily 1207: SH 100 %, SZ 98 %).
- Lunch rule: a morning trade received up to 60 s after 11:30:00 goes to the 11:30 bar.
- A stock with no trade in a bar gets 0 there (it traded that day); a stock with no trade all day gets no rows.
Fit vs PM: ZZXC q .969, n .970 exact; ZZTS .952 exact (22 days to 1203). The 15:00 label collects (14:55, 15:00]; PM's
last ZZTS bar was read as (14:50, 14:55], so the 15:00 cell is open.

Input: <trades>/trades_<D>.parquet (sid, lsod, s, amt, qty, side). Labels: a template's I labels (--template FAM=path) or
the 5-minute ends 09:30..11:30, 13:05..15:00 (09:30: the opening auction with --open-auction, else 0). SH = codes starting 6 / 9, the rest SZ (no BJ in the tables).
Output: <out>/<FAM>/<D>.parquet (sid, label, fields), build_hstats.py's --daily-dir layout.

    python research/pm_daily/hstats_trade_daily.py --date 20261204 --trades /work/zqtc/static/trades --out /work/zqtc/static/daily
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parent))
from zzds_daily import NS, label_str, pm_file  # noqa: E402

FAMS = ("ZZXC", "ZZTS")
# Receive-time cut d per lake source, (SH, SZ) seconds subtracted from the receive time; derivation in
# docs/specs/RECV_CUT.md. XTP: one d on both exchanges (22 ms, every fit peaks there: 224 samplerS 1 ms grid over 22 days,
# per-day refit .018-.026, SCS daily src_epoch on 1207). DataYes: per-exchange best fits, a weaker proxy.
OFFSETS_BY_SOURCE = {
    "xtp": {"ZZXC": (0.022, 0.022), "ZZTS": (0.020, 0.020)},
    "datayes": {"ZZXC": (0.024, 0.031), "ZZTS": (0.026, 0.031)},
}
OFFSETS = dict(OFFSETS_BY_SOURCE["datayes"])  # default unchanged; --source xtp switches
AM0, AM1, PM0, PM1 = 34200.0, 41400.0, 46800.0, 53820.0
LUNCH_GRACE = 60.0


def default_labels() -> list[float]:
    am = [AM0 + 300 * k for k in range(0, 25)]  # 09:30 included: the opening auction's bar (ZZXC) / 0 (ZZTS)
    pm = [PM0 + 300 * k for k in range(1, 25)]
    return am + pm


def bin_of(t: np.ndarray, labels: np.ndarray) -> np.ndarray:
    """Index of the bar (prev, label] holding t (the first label >= t); -1 after the last label."""
    j = np.searchsorted(labels, t, side="left")
    return np.where(j < len(labels), j, -1)


OPEN0 = 33300.0  # 09:15:00, start of the opening call auction


def build(tr: pl.DataFrame, fam: str, labels: list[float], open_auction: bool = False) -> pl.DataFrame:
    lab = np.asarray(sorted(labels), dtype=np.float64)
    sid = tr["sid"].to_numpy().astype(np.int64)
    sh = np.isin(sid // 100000, (6, 9))
    off_sh, off_sz = OFFSETS[fam]
    s = tr["s"].to_numpy().astype(np.float64)
    t = tr["lsod"].to_numpy().astype(np.float64) - np.where(sh, off_sh, off_sz)
    cont = ((s >= AM0) & (s < AM1)) | ((s >= PM0) & (s < PM1))
    auc = (s >= OPEN0) & (s < AM0)
    if open_auction:  # the opening auction's match (09:25) goes to the first bar, (.., 09:30]
        cont = cont | auc
        t = np.where(auc, AM0, t)
    t = np.where((s < AM1) & (t > AM1) & (t <= AM1 + LUNCH_GRACE), AM1, t)  # lunch rule
    b = bin_of(t, lab)
    keep = cont & (b >= 0)
    amt = tr["amt"].to_numpy().astype(np.float64)
    qty = tr["qty"].to_numpy().astype(np.float64)
    side = tr["side"].to_numpy()
    # an auction trade has no aggressor: SCS's ZZTS 09:30 is 0 (SH 100 %, SZ 98 % on 1207)
    d = pl.DataFrame({"sid": sid[keep], "b": b[keep], "q": qty[keep], "n": amt[keep],
                      "buy": np.where((side[keep] > 0) & ~auc[keep], amt[keep], 0.0)})
    # sums accumulate one trade at a time in arrival (file) order, float64, as the producer does: a pairwise sum
    # differs in the last bits (SCS ZZXC n exact .87 pairwise vs .999 sequential, docs/specs/SAMPLERS.md)
    agg = (d.with_columns(pl.col("q", "n", "buy").cum_sum().over("sid", "b"))
           .group_by("sid", "b", maintain_order=True).agg(pl.col("q", "n", "buy").last()))
    sids = np.unique(sid)
    grid = pl.DataFrame({"sid": np.repeat(sids, len(lab)), "b": np.tile(np.arange(len(lab)), len(sids))})
    names = pl.DataFrame({"b": np.arange(len(lab)), "label": [label_str(int(round(x)) * NS) for x in lab]})
    g = (grid.join(agg, on=["sid", "b"], how="left").with_columns(pl.col("q", "n", "buy").fill_null(0.0))
         .join(names, on="b").sort("sid", "b"))
    if fam == "ZZXC":
        return g.select(pl.col("sid").cast(pl.Int32), "label", "q", "n")
    return g.select(pl.col("sid").cast(pl.Int32), "label", pl.col("buy").alias("q"))


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--trades", type=Path, required=True, help="dir of trades_day.py's trades_<D>.parquet")
    ap.add_argument("--families", default=",".join(FAMS))
    ap.add_argument("--template", action="append", default=[], help="FAM=path.nc: the table's I labels")
    ap.add_argument("--source", choices=sorted(OFFSETS_BY_SOURCE), default="datayes",
                    help="lake the trades came from; picks the receive-time cut (docs/specs/RECV_CUT.md)")
    ap.add_argument("--offsets", action="append", default=[], help="FAM=SH_s,SZ_s, overrides --source")
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--open-auction", action="store_true", help="add the opening auction's trades to the first bar")
    a = ap.parse_args()
    OFFSETS.update(OFFSETS_BY_SOURCE[a.source])
    for o in a.offsets:
        f, v = o.split("=", 1)
        x, y = (float(z) for z in v.split(","))
        OFFSETS[f] = (x, y)
    tmpl = dict(t.split("=", 1) for t in a.template)
    tr = pl.read_parquet(a.trades / f"trades_{a.date}.parquet")
    for f in [f for f in a.families.split(",") if f]:
        if f not in FAMS:
            raise SystemExit(f"unknown family {f}; known {FAMS}")
        labels = [t / NS for t in sorted(set(pm_file(Path(tmpl[f]))[1]))] if f in tmpl else default_labels()
        out = build(tr, f, labels, a.open_auction)
        p = a.out / f / f"{a.date}.parquet"
        p.parent.mkdir(parents=True, exist_ok=True)
        out.write_parquet(p)
        print(f"{f}: {out.height} rows, {len(labels)} labels -> {p}")


if __name__ == "__main__":
    main()
