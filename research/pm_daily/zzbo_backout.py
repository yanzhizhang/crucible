r"""Back PM's pushed zzbo x2 (and the bid-side sum S_b it implies) out of PM's zzbo.b, bin by bin.

zzbo.b = mean of Ema2 = e2.sum / e2.wgt after each bin's push, and that push adds x2 to a sum whose decayed old part is
e2.sum - x2. With our trace's e2.sum / e2.wgt AFTER the push (zzbo.hpp "bin" rows, CRUCIBLE_TRACE_OUT + TRACE_SIDS) and PM's
zzbo.b on the row of that push, PM's own pushed value is x2_PM = b_PM x e2.wgt - (e2.sum - x2), valid as long as PM's and our
Ema states agree up to that bin (true before the first miss). x2 = cbrt(S_b / D_bid), so S_b_PM = x2_PM^3 x D_bid with our
D_bid, or D_bid_PM = S_b / x2_PM^3 with our S_b: whichever input differs shows as the one that makes PM's x2.

    uv run python research/pm_daily/zzbo_backout.py --trace TRACE.txt --sid 300394 --pm pm_zzbo_b.csv [--from 34000 --to 34500]

pm_zzbo_b.csv: two columns, t and b (PM's zzbo.b on the row whose trading clock t is the bin push's). Trace rows read:
zzbo bin <sid> t local bin S_s S_b D_ask D_bid x1 x2 e2.sum e2.wgt
"""
from __future__ import annotations

import argparse
import csv
import math
from pathlib import Path


def main() -> None:
    """Print one line per bin push."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--trace", type=Path, required=True)
    ap.add_argument("--sid", type=int, required=True)
    ap.add_argument("--pm", type=Path, required=True, help="CSV t,b: PM's zzbo.b at each bin push's row")
    ap.add_argument("--from", dest="lo", type=float, default=-math.inf, help="local second of day, from")
    ap.add_argument("--to", dest="hi", type=float, default=math.inf, help="local second of day, to")
    a = ap.parse_args()
    pm = {}
    with a.pm.open() as f:
        for r in csv.DictReader(f):
            pm[round(float(r["t"]), 6)] = float(r["b"])
    print("local      bin  S_b_ours   D_bid   x2_ours      x2_PM        S_b_PM(ourD)  D_bid_PM(ourS)  dS_b")
    for line in a.trace.read_text().splitlines():
        p = line.split()
        if len(p) < 14 or p[0] != "zzbo" or p[1] != "bin" or int(p[2]) != a.sid:
            continue
        t, loc, k, _ss, sb, _da, db, _x1, x2, s2, w2 = (float(x) for x in p[3:14])
        if not (a.lo <= loc <= a.hi):
            continue
        b = pm.get(round(t, 6))
        if b is None:
            continue
        x2pm = b * w2 - (s2 - x2)
        sbpm = math.copysign(abs(x2pm) ** 3, x2pm) * db if db > 0 else float("nan")
        dbpm = sb / x2pm**3 if x2pm != 0 else float("nan")
        print(f"{loc:10.3f} {int(k):4d} {sb:10.1f} {db:8.0f} {x2:10.6f} {x2pm:12.6f} {sbpm:13.1f} {dbpm:14.1f} {sbpm - sb:9.1f}")


if __name__ == "__main__":
    main()
