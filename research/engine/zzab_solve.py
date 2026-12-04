r"""ZZAB back-solve on a PM capture (docs/specs/ZZAB.md, engine families/zzab_pm.hpp).

out = B[k] / r - 1, B[k] = the binned snapshot price of the current bin, r = an Ema mean of the same price. For a price
candidate px (the asof snapshot by exchange time), r = px / (1 + out) is an Ema: it must move SLOWLY row to row. The right
px gives the smallest row-to-row jitter of r. The same r implied from the engine matrix shows whether the engine's error
sits in B[k] (jitter differs) or in r (smooth ratio PM / engine drifting).

    python research/engine/zzab_solve.py --pm /work/pmrun/20261203/capture.bin.pm.parquet \
        --ring /work/pmrun/20261203/lake_rings/datayes_shares_buffer --matrix /work/pmrun/20261203/engine_fb2/matrix_20261203.parquet
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import pandas as pd
import pyarrow.parquet as pq

sys.path.insert(0, str(Path(__file__).resolve().parent))
from zzsa_solve import ring  # noqa: E402


def jitter(d: pd.DataFrame, col: str) -> float:
    """Median over stocks of the median |r_t / r_{t-1} - 1| between consecutive capture rows of one stock."""
    r = d[col]
    prev = d.groupby("sid")[col].shift(1)  # same stock, previous capture row (rows sorted by sid, sod)
    j = (r / prev - 1).abs()
    return float(j.groupby(d["sid"]).median().median())


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--pm", type=Path, required=True)
    ap.add_argument("--ring", type=Path, required=True)
    ap.add_argument("--matrix", type=Path, required=True)
    ap.add_argument("--terms", default="zzab,zzab2")
    a = ap.parse_args()
    terms = a.terms.split(",")
    pm = pq.read_table(a.pm, columns=["sid", "src_epoch", *terms]).to_pandas()
    pm["sid"] = pm["sid"].astype(np.int64)
    e = pq.read_table(a.matrix, columns=["sid", "src_epoch", *terms]).to_pandas()
    e["sid"] = e["sid"].astype(np.int64)
    pm = pm.merge(e, on=["sid", "src_epoch"], suffixes=("", "_en"))
    pm["sod"] = (pm["src_epoch"] + 8 * 3600) % 86400
    x = pd.merge_asof(pm.sort_values("sod"), ring(a.ring), left_on="sod", right_on="ets", by="sid")
    x = x.sort_values(["sid", "sod"], kind="stable").reset_index(drop=True)
    print(f"rows {len(x)} sids {x['sid'].nunique()}")
    for t in terms:
        z, ze = x[t], x[t + "_en"]
        print(f"== {t}: pm zero {(z == 0).mean():.4f}  eng zero {(ze == 0).mean():.4f}  both nonzero {((z != 0) & (ze != 0)).mean():.4f}")
        ok = (z != 0) & (ze != 0) & np.isfinite(z) & np.isfinite(ze)
        d = (z - ze)[ok]
        print(f"   pm - eng: med {d.median():.3g}  p10 {d.quantile(.1):.3g}  p90 {d.quantile(.9):.3g};  (1+pm)/(1+eng) med {((1 + z) / (1 + ze))[ok].median():.9g}")
        for px in ("mid", "last"):
            x["r_pm"] = x[px] / (1 + z)
            x["r_en"] = x[px] / (1 + ze)
            print(f"   px={px:4s}: jitter r_pm {jitter(x[ok], 'r_pm'):.3g}  r_en {jitter(x[ok], 'r_en'):.3g}")
        x["ratio"] = (1 + ze) / (1 + z)  # = r_pm / r_en if B[k] agrees
        y = x[ok]
        print(f"   r_pm / r_en (if B agrees): jitter {jitter(y, 'ratio'):.3g}; by hour:")
        hh = (y["sod"] // 3600).astype(int)
        print(y.groupby(hh)["ratio"].agg(["size", "median", lambda s: s.quantile(.1), lambda s: s.quantile(.9)]).to_string())
        first = y.groupby("sid").head(3)
        print("   first rows per stock (sod, mid, last, pm, eng):")
        print(first[["sid", "sod", "mid", "last", t, t + "_en"]].head(12).to_string(index=False))


if __name__ == "__main__":
    main()
