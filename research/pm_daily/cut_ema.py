r"""What PM does to every carried Ema (keys <base>.sum / .wgt / .t) at load and on the first pushes of the day, read from
cut-ring dumps (cut_day.sh): each dump is PM's state at its cut time.

    python cut_ema.py <seed .jz> <cut base dir: /work/pmrun/cut/<D>>   (dumps <base>/<HHMMSS>/dump_end.jz, in time order)

Per Ema base and per cut, over the stocks: share with t / wgt / sum equal to the seed's, median t, median wgt, and for
stocks where t moved since the previous dump the one-push solution of w' = w * 2^(-dt / hl) + 1 for d = (w' - 1) / w and
hl = -dt / log2(d) (exact only when exactly one push fell between the two cuts; spread shows when it did not).
Counts and medians only: no per-stock values leave the VDI.
"""

from __future__ import annotations

import gzip
import json
import sys
from pathlib import Path

import numpy as np


def load(p: Path) -> dict:
    return json.loads(gzip.open(p).read())


def q(a: np.ndarray) -> str:
    if len(a) == 0:
        return "-"
    lo, md, hi = np.percentile(a, [10, 50, 90])
    return f"{md:.6g} [{lo:.4g},{hi:.4g}]"


def main() -> None:
    seed = load(Path(sys.argv[1]))
    base = Path(sys.argv[2])
    cuts = sorted(p.parent.name for p in base.glob("*/dump_end.jz"))
    dumps = [("seed", seed)] + [(c, load(base / c / "dump_end.jz")) for c in cuts]
    s0 = next(iter(seed.values()))
    emas = sorted(k[:-2] for k in s0 if k.endswith(".t") and k[:-2] + ".wgt" in s0 and k[:-2] + ".sum" in s0)
    sf = [base / c / "rings" / "sentinel_sids.txt" for c in cuts]
    drop = {int(x) for f in sf if f.exists() for x in f.read_text().split()}
    sids = sorted(s for s in set.intersection(*(set(d) for _, d in dumps)) if int(s) not in drop)
    print(f"cuts {cuts} | stocks in all dumps {len(sids)} (sentinel stocks dropped: {len(drop)}) | Emas {len(emas)}")

    def col(d: dict, k: str) -> np.ndarray:
        return np.array([d[s].get(k, np.nan) if isinstance(d[s].get(k), (int, float)) else np.nan for s in sids], float)

    for e in emas:
        print(f"== {e}")
        t0, w0, u0 = col(seed, e + ".t"), col(seed, e + ".wgt"), col(seed, e + ".sum")
        pt, pw = t0, w0
        for name, d in dumps[1:]:
            t, w, u = col(d, e + ".t"), col(d, e + ".wgt"), col(d, e + ".sum")
            mv = (t != pt) & np.isfinite(t) & np.isfinite(pt) & (pw > 0)
            dd = (w[mv] - 1) / pw[mv]
            dt = t[mv] - pt[mv]
            ok = (dd > 0) & (dd < 1) & (dt > 0)
            hl = -dt[ok] / np.log2(dd[ok])
            print(f"  {name:>8} t==seed {np.mean(t == t0):.3f} wgt==seed {np.mean(w == w0):.3f} sum==seed {np.mean(u == u0):.3f}"
                  f" | t {q(t)} | wgt {q(w)} | moved {int(mv.sum())}: dt {q(dt)} d {q(dd)} hl(1 push) {q(hl)}"
                  f" d==1 {np.mean(dd == 1) if len(dd) else 0:.3f} d==0 {np.mean(dd == 0) if len(dd) else 0:.3f}")
            pt, pw = t, w


if __name__ == "__main__":
    main()
