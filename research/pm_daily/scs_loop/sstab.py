"""Backs: FITTED_CONSTANTS E1. Tabulates sam_sharp.py output: one row per (target, var, N), exact (1e-3 for cal) per statistic."""
import re, sys
for f in sys.argv[1:]:
    T = v = None; rows = {}
    for l in open(f):
        m = re.match(r"== (\d+) (\S+)", l)
        if m: T, v = m.groups(); continue
        m = re.match(r"\s+(N=\d+|\S+\(n=\d+,\d+\.\.\)) (\S+)?\s+exact=(\S+) 1e-6=\S+ 1e-3=(\S+) r50=(\S+) pearson=(\S+)", l)
        if m: rows.setdefault((T, v, m.group(1)), {})[m.group(2) or "mid"] = (m.group(3), m.group(4), m.group(6))
    print("==", f.split("/")[-1])
    for (T, v, n), d in rows.items():
        if "sharp" in f: print(T[4:], v, n.ljust(5), " ".join(f"{s}:{d[s][0][:6]}" for s in ("lower", "upper", "mid", "mean") if s in d))
        else: print(T[4:], v, n.ljust(28), " ".join(f"{s} 1e-3 {d[s][1]} p {d[s][2][:8]}" for s in d))
