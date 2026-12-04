r"""How many PM grid rows see a snapshot that had not ARRIVED yet (exchange time <= T, local arrival > T)?

PM's 3-s grid row at T (capture src_epoch) holds the latest snapshot with exchange time <= T (zzja_solve.py finding). The
engine orders by local arrival. This counts, per (sid, T) capture row, whether the exchange-time asof snapshot differs
from the local-arrival asof snapshot, i.e. how many rows a snapshot family could read differently.

    python research/engine/vis_count.py --pm /work/pmrun/20261203/capture.bin.pm.parquet \
        --ring /work/pmrun/20261203/lake_rings/datayes_shares_buffer
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import pandas as pd
import pyarrow.parquet as pq

sys.path.insert(0, str(Path(__file__).resolve().parent))
from zzja_solve import ring  # noqa: E402


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--pm", type=Path, required=True)
    ap.add_argument("--ring", type=Path, required=True)
    a = ap.parse_args()
    pm = pq.read_table(a.pm, columns=["sid", "src_epoch"]).to_pandas()
    pm["sid"] = pm["sid"].astype(np.int64)
    pm["sod"] = (pm["src_epoch"] + 8 * 3600) % 86400
    snap = ring(a.ring)
    et = snap["et"].astype(np.int64)
    snap["ets"] = (et // 10_000_000) * 3600 + (et // 100_000 % 100) * 60 + (et % 100_000) / 1000.0
    snap["k"] = np.arange(len(snap))  # snapshot identity
    lag = snap["t"] - (snap["ets"] - 8 * 3600 + np.floor(snap["t"] / 86400) * 86400)
    print(f"snapshots {len(snap)}; local - exchange lag s: p50 {lag.median():.3f} p90 {lag.quantile(.9):.3f} p99 {lag.quantile(.99):.3f}")
    ex = pd.merge_asof(pm.sort_values("sod"), snap[["sid", "ets", "k", "t"]].sort_values("ets"), left_on="sod",
                       right_on="ets", by="sid").rename(columns={"k": "k_ex", "t": "t_ex"})
    lo = pd.merge_asof(pm.sort_values("src_epoch"), snap[["sid", "t", "k"]].sort_values("t"), left_on="src_epoch",
                       right_on="t", by="sid").rename(columns={"k": "k_lo"})
    m = ex.merge(lo[["sid", "src_epoch", "k_lo"]], on=["sid", "src_epoch"])
    both = m["k_ex"].notna() & m["k_lo"].notna()
    late = m["t_ex"] > m["src_epoch"]
    diff = both & (m["k_ex"] != m["k_lo"])
    print(f"grid rows {len(m)}; with both {both.sum()}")
    print(f"  exch-asof snapshot arrives locally after T: {late.sum()} ({late.mean():.4f})")
    print(f"  exch-asof != local-asof snapshot:          {diff.sum()} ({diff[both].mean():.4f} of both)")
    print(f"  exch-only (no local snapshot yet):          {(m['k_ex'].notna() & m['k_lo'].isna()).sum()}")
    m["hh"] = (m["sod"] // 3600).astype(int)
    print(m[both].assign(d=diff[both]).groupby("hh")["d"].agg(["size", "mean"]).to_string())


if __name__ == "__main__":
    main()
