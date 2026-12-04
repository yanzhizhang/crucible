r"""The engine's day-end state against PM's day-end .jz: per key, the share of stocks bit-equal / within 1e-9 / 1e-6 / 1e-3
(relative), the median and q10 / q90 of PM / ours; then one line per term (the key's first component), worst first.
PM's end of day D is sod/p1_intrading_dcp/<D+1>.jz (the next day's seed), so run the engine on D seeded with sod/<D>.jz
and compare its state with sod/<D+1>.jz. Keys only one side has are counted per term. Read-only.

    python research/engine/eng_vs_jz.py --engine <run>/s.json --jz <prod>/h/HS300/sod/p1_intrading_dcp/<D+1>.jz [--prefix zzhj.,zzpk.] [--tsv out.tsv]
"""

from __future__ import annotations

import argparse
import gzip
import json
from pathlib import Path

import numpy as np


def load(p: Path) -> dict[int, dict]:
    with gzip.open(p) as f:
        d = json.load(f)
    if isinstance(d, dict) and "stocks" in d and isinstance(d["stocks"], dict):
        d = d["stocks"]
    return {int(k): v for k, v in d.items() if str(k).isdigit() and isinstance(v, dict)}


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--engine", type=Path, required=True)
    ap.add_argument("--jz", type=Path, required=True)
    ap.add_argument("--prefix", default="", help="comma list of key prefixes; default: every key")
    ap.add_argument("--tsv", type=Path, help="also write the per-key table as tsv")
    a = ap.parse_args()
    eng, pm = load(a.engine), load(a.jz)
    pre = tuple(x for x in a.prefix.split(",") if x) or ("",)
    ek = {k for kv in eng.values() for k in kv if k.startswith(pre)}
    pk = {k for kv in pm.values() for k in kv if k.startswith(pre)}
    keys = sorted(ek | pk)
    print(f"engine {len(eng)} stocks, PM {len(pm)} stocks, {len(keys)} keys ({len(pk - ek)} PM only, {len(ek - pk)} engine only)")
    rows, term = [], {}
    for k in keys:
        t = term.setdefault(k.split(".")[0], {"keys": 0, "pm_only": 0, "eng_only": 0, "exact": [], "e6": []})
        t["keys"] += 1
        if k not in ek:
            t["pm_only"] += 1
            continue
        if k not in pk:
            t["eng_only"] += 1
            continue
        x = np.array([float(eng[s][k]) if isinstance(eng.get(s, {}).get(k), (int, float)) else np.nan for s in pm])
        y = np.array([float(pm[s][k]) if isinstance(pm[s].get(k), (int, float)) else np.nan for s in pm])
        ok = np.isfinite(x) & np.isfinite(y)
        if not ok.any():
            print(f"   {k:<24} ours {int(np.isfinite(x).sum())} / PM {int(np.isfinite(y).sum())} values: nothing to compare")
            continue
        rel = np.abs(x[ok] - y[ok]) / np.maximum(1e-12, np.abs(y[ok]))
        with np.errstate(divide="ignore", invalid="ignore"):
            r = y[ok] / x[ok]
        q10, q50, q90 = np.nanpercentile(r, [10, 50, 90])
        ex, e9, e6, e3 = float(np.mean(x[ok] == y[ok])), float(np.mean(rel <= 1e-9)), float(np.mean(rel <= 1e-6)), float(np.mean(rel <= 1e-3))
        t["exact"].append(ex)
        t["e6"].append(e6)
        rows.append((k, int(ok.sum()), ex, e9, e6, e3, q50, q10, q90))
        print(f"   {k:<24} n {ok.sum():>3}  exact {ex:.3f}  1e-9 {e9:.3f}  1e-6 {e6:.3f}  1e-3 {e3:.3f}"
              f"  PM / ours {q50:.6g} ({q10:.5g} .. {q90:.5g})")
    print("per term (mean over compared keys), worst first:")
    for nm, t in sorted(term.items(), key=lambda kv: np.mean(kv[1]["exact"]) if kv[1]["exact"] else -1):
        m = f"exact {np.mean(t['exact']):.3f}  1e-6 {np.mean(t['e6']):.3f}" if t["exact"] else "nothing compared"
        print(f"   {nm:<10} keys {t['keys']:>4}  PM only {t['pm_only']:>4}  engine only {t['eng_only']:>3}  {m}")
    if a.tsv:
        hdr = "key\tn\texact\twithin_1e9\twithin_1e6\twithin_1e3\tpm_over_ours_q50\tq10\tq90\n"
        a.tsv.write_text(hdr + "".join("\t".join(str(v) for v in r) + "\n" for r in rows))
    print("[done]")


if __name__ == "__main__":
    main()
