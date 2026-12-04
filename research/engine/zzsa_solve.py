r"""ZZSA back-solve on a PM capture (docs/specs/ZZSA.md).

Slot 7: a = (P_k - q) / q, b = (V_k - q) / q with P = mid of the best levels, V = the day LOW (rec+0x80), both binned by
trading clock, and q = [0x198] a per-stock constant for the day. So q = P / (1 + a) = low / (1 + b) must be ONE number per
stock. This joins every capture row to the latest snapshot by exchange time (PM's grid visibility), solves q both ways,
reports the per-stock dispersion and matches the per-stock q against the ring's day fields and the prior-day EOD/SOD
fields (CEDxr4d/daily/p1..p3).

    python research/engine/zzsa_solve.py --pm /work/pmrun/20261203/capture.bin.pm.parquet \
        --ring /work/pmrun/20261203/lake_rings/datayes_shares_buffer --prod /work/pmrun/20261203/prodfiles --date 20261203
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

import numpy as np
import pandas as pd
import pyarrow.parquet as pq

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sod  # noqa: E402
from lake_rings import MD_DTYPE  # noqa: E402
from wind_ids import stock_sid  # noqa: E402


def ring(path: Path) -> pd.DataFrame:
    raw = np.fromfile(path, dtype=np.uint8)
    n = int(raw[64:72].view("<u8")[0])
    r = raw[128:128 + n * MD_DTYPE.itemsize].view(MD_DTYPE)
    iid = np.char.decode(r["instrument_id"]).astype(str)
    sid = stock_sid(iid)  # code + market: 000300.SH / 000001.SH are indices, not sids 300 / 1
    stock = sid >= 0
    ask, bid = r["ask_price"][:, 0], r["bid_price"][:, 0]
    a_ok, b_ok = ask >= 1e-10, bid > 0
    mid = np.where(a_ok & b_ok, (ask + bid) / 2, np.where(a_ok, ask, np.where(b_ok, bid, np.nan)))
    et = r["exchange_time"].astype(np.int64)
    d = pd.DataFrame({"sid": sid, "mid": mid, "low": r["lowest_price"],
                      "high": r["highest_price"], "pc": r["pre_close_price"], "open": r["open_price"], "last": r["last_price"],
                      "ets": (et // 10_000_000) * 3600 + (et // 100_000 % 100) * 60 + (et % 100_000) / 1000.0})[stock]
    return d.sort_values("ets", kind="stable").reset_index(drop=True)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--pm", type=Path, required=True)
    ap.add_argument("--ring", type=Path, required=True)
    ap.add_argument("--prod", type=Path)
    ap.add_argument("--date", type=int)
    ap.add_argument("--terms", default="zzsa,zzsa2")
    a = ap.parse_args()
    cols = [f"{t}.{s}" for t in a.terms.split(",") for s in "ab"]
    pm = pq.read_table(a.pm, columns=["sid", "src_epoch", *cols]).to_pandas()
    pm["sid"] = pm["sid"].astype(np.int64)
    pm["sod"] = (pm["src_epoch"] + 8 * 3600) % 86400
    x = pd.merge_asof(pm.sort_values("sod"), ring(a.ring), left_on="sod", right_on="ets", by="sid")
    print(f"rows {len(x)}, matched {x['ets'].notna().sum()}, sids {x['sid'].nunique()}")
    for c in cols:
        v = x[c]
        print(f"  {c}: finite {np.isfinite(v).mean():.4f} zero {(v == 0).mean():.4f} med {v.median():.4g} p1 {v.quantile(.01):.4g} p99 {v.quantile(.99):.4g}")
    per = []
    for t in a.terms.split(","):
        for s, base in (("a", "mid"), ("b", "low")):
            c = f"{t}.{s}"
            for b2 in (base, "last", "mid", "low"):
                q = x[b2] / (1 + x[c])
                ok = np.isfinite(q) & (x[c] != 0) & (q > 0)
                g = pd.DataFrame({"sid": x["sid"][ok], "q": q[ok]})
                med = g.groupby("sid")["q"].transform("median")
                dev = (g["q"] / med - 1).abs().groupby(g["sid"]).max()
                print(f"{c} with {b2:4s}: stocks {len(dev)}  median max-dev {dev.median():.3g}  p90 {dev.quantile(.9):.3g}  share<1e-6 {(dev < 1e-6).mean():.3f}")
                if b2 == base:
                    per.append(g.groupby("sid")["q"].median().rename(f"q_{t}_{s}"))
    q = pd.concat(per, axis=1)
    day = x.groupby("sid")[["pc", "open"]].last()
    q = q.join(day)
    for c in [k for k in q.columns if k.startswith("q_")]:
        for ref in ("pc", "open") + tuple(k for k in q.columns if k.startswith("q_") and k != c):
            r = q[c] / q[ref]
            print(f"  {c} / {ref:10s} med {r.median():.9g}  max|r/med-1| {np.nanmax(np.abs(r / r.median() - 1)):.3g}  p90 {np.nanpercentile(np.abs(r / r.median() - 1), 90):.3g}")
    if a.prod and a.date:
        for kind in ("EOD", "SOD"):
            for k in (1, 2, 3):
                p = a.prod / f"CEDxr4d/daily/p{k}/{a.date}_{kind}.nc"
                if not p.exists():
                    continue
                fields, cube = sod._raw_cube(p)
                for j, f in enumerate(fields):
                    ref = pd.Series({s: v[0, j] for s, v in cube.items()})
                    for c in [k2 for k2 in q.columns if k2.startswith("q_")]:
                        r = (q[c] / ref.reindex(q.index)).to_numpy()
                        ok = np.isfinite(r) & (r > 0)
                        if ok.sum() < 50:
                            continue
                        med = np.median(r[ok])
                        dev = np.abs(r[ok] / med - 1)
                        if np.percentile(dev, 90) < 0.02:
                            print(f"  {kind} p{k} {f:24s} {c}: q/x med {med:.9g}  max dev {dev.max():.3g}  p90 {np.percentile(dev, 90):.3g}  n {ok.sum()}")
    if a.pm.parent.exists():
        q.to_parquet(a.pm.with_name("zzsa_q.parquet"))


if __name__ == "__main__":
    main()
