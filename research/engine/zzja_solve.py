r"""ZZJA back-solve on a PM capture, no candidate for H needed.

Decode (docs/specs/ZZJA.md): zzja = ssqrt(cum / H[k] * s), k = floor(clk / 60) + 15, H fixed per minute bin, cum = the
latest snapshot's rec+0x30 (docs/specs/QTAPI_LAYOUT.md: cumulative AMOUNT). So within one (stock, minute), cum / zzja^2 =
H[k] / s must be CONSTANT for the right cum. This scores candidate cum fields (ring volume / amount, this or the previous
snapshot) by that dispersion, then dumps the solved H[k] / s per (stock, k) for matching against stored curves.

    python research/engine/zzja_solve.py --pm /work/pmrun/20261203/capture.bin.pm.parquet \
        --ring /work/pmrun/20261203/lake_rings/datayes_shares_buffer --out /work/pmrun/20261203/zzja_h.parquet
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import pandas as pd
import pyarrow.parquet as pq

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lake_rings import MD_DTYPE  # noqa: E402
from wind_ids import stock_sid  # noqa: E402


def ring(path: Path) -> pd.DataFrame:
    """Stock snapshots of a lake-built MD ring (128-byte header, record count u64 @64)."""
    raw = np.fromfile(path, dtype=np.uint8)
    n = int(raw[64:72].view("<u8")[0])
    r = raw[128:128 + n * MD_DTYPE.itemsize].view(MD_DTYPE)
    iid = np.char.decode(r["instrument_id"]).astype(str)
    sid = stock_sid(iid)  # code + market: 000300.SH / 000001.SH are indices, not sids 300 / 1
    stock = sid >= 0
    t = r["timestamp_s"].astype(np.float64) + r["timestamp_ns"].astype(np.float64) * 1e-9
    d = pd.DataFrame({"sid": sid, "t": t,
                      "vol": r["volume"], "amt": r["amount"], "et": r["exchange_time"]})[stock]
    d = d.sort_values(["sid", "t"], kind="stable")
    g = d.groupby("sid", sort=False)
    d["vol_prev"], d["amt_prev"] = g["vol"].shift(1), g["amt"].shift(1)  # same-sid previous snapshot (explicit, per sid)
    return d.sort_values("t", kind="stable").reset_index(drop=True)


def disp(x: pd.DataFrame, col: str) -> tuple[float, float, int]:
    """Median over (sid, minute) groups of max |r / median(r) - 1|; share of groups below 1e-9; groups scored."""
    r = x[col] / (x["zzja"] ** 2)
    ok = np.isfinite(r) & (r > 0)
    y = pd.DataFrame({"g": x["grp"][ok], "r": r[ok]})
    med = y.groupby("g")["r"].transform("median")
    dev = (y["r"] / med - 1).abs().groupby(y["g"]).max()
    dev = dev[y.groupby("g").size() >= 2]
    return float(dev.median()), float((dev < 1e-9).mean()), len(dev)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--pm", type=Path, required=True)
    ap.add_argument("--ring", type=Path, required=True)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--clock", choices=("exch", "local"), default="exch", help="snapshot visibility clock for the asof join")
    a = ap.parse_args()
    pm = pq.read_table(a.pm, columns=["sid", "src_epoch", "zzja"]).to_pandas()
    pm = pm[np.isfinite(pm["zzja"]) & (pm["zzja"] != 0)].sort_values("src_epoch", kind="stable")
    pm["sid"] = pm["sid"].astype(np.int64)
    snap = ring(a.ring)
    et = snap["et"].astype(np.int64)
    snap["ets"] = (et // 10_000_000) * 3600 + (et // 100_000 % 100) * 60 + (et % 100_000) / 1000.0  # exchange sec of day
    snap = snap.sort_values("ets", kind="stable")
    pm["sod"] = (pm["src_epoch"] + 8 * 3600) % 86400
    pm = pm.sort_values("sod", kind="stable")
    # PM's 3-s grid row at T sees every snapshot with EXCHANGE time <= T (it already holds a snapshot that arrives ~0.25 s
    # after T in local time); --clock local keeps the old local-arrival match
    if a.clock == "local":
        x = pd.merge_asof(pm.sort_values("src_epoch"), snap.sort_values("t"), left_on="src_epoch", right_on="t", by="sid")
    else:
        x = pd.merge_asof(pm, snap, left_on="sod", right_on="ets", by="sid")
    x["min_local"] = (((x["src_epoch"] + 8 * 3600) % 86400) // 60).astype("Int64")
    et = x["et"].fillna(0).astype(np.int64)
    x["min_exch"] = (et // 10_000_000) * 60 + (et // 100_000) % 100
    print(f"pm rows (zzja != 0) {len(pm)}, matched {x['t'].notna().sum()}, sids {x['sid'].nunique()}")
    print(f"zzja: min {x['zzja'].min():.6g} med {x['zzja'].median():.6g} max {x['zzja'].max():.6g}; negative {(x['zzja'] < 0).sum()}")
    for clock in ("min_local", "min_exch"):
        x["grp"] = x["sid"].astype(str) + ":" + x[clock].astype(str)
        for col in ("vol", "amt", "vol_prev", "amt_prev"):
            m, z, n = disp(x, col)
            print(f"{clock:9s} cum={col:8s} median max-dev {m:.3g}  groups exact {z:.3f}  of {n}")
    best = "amt"
    x["grp"] = x["sid"].astype(str) + ":" + x["min_local"].astype(str)
    x["h_over_s"] = x[best] / x["zzja"] ** 2
    h = x.groupby(["sid", "min_local"])["h_over_s"].median().reset_index()
    print(h.groupby("min_local")["h_over_s"].median().iloc[::30].to_string())
    if a.out:
        h.to_parquet(a.out)
        print(f"-> {a.out} ({len(h)} rows)")


if __name__ == "__main__":
    main()
