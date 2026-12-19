"""Backs: RUN_S.md "Check's lower edge" (RS B). Census of run_s WARNINGs in 224's chrono logs, per day / hour / sc.
Reads grep output on stdin: lines '<day>\t<log line>' for alpha.cpp:134/125/139, engine.cpp:233/225, w.cpp:184."""
import re, sys, collections as C
cnt = C.Counter(); lhs0 = C.Counter(); gap = C.defaultdict(list); sids = C.defaultdict(set)
for ln in sys.stdin:
    d, s = ln.split("\t", 1)
    m = re.search(r" (\d\d):\d\d:\d\d\.\d+\] \[WARNING\] \[(\w+\.cpp:\d+)\] (.*)", s)
    if not m: continue
    hh, src, msg = m.groups(); sc = re.search(r"sc: (\d+)", msg); sc = sc.group(1) if sc else "-"
    cnt[(d, src, hh, sc)] += 1
    si = re.search(r"sidIdx:? (\d+)", msg) or re.search(r"lastTs\[sidIdx (\d+)\]", msg)
    if si: sids[(d, src)].add(si.group(1))
    if src == "alpha.cpp:134":
        a = re.search(r"Check (\S+) < (\S+) - EPS", msg)
        if a and float(a.group(1)) == 0: lhs0[(d, src)] += 1
    if src == "engine.cpp:233":
        a = re.search(r"OurEpoch (\S+) <= lastTs\[sidIdx (\S+)\] \d+ \+ EPS", msg)
        if a: gap[d].append(float(a.group(2)) - float(a.group(1)))
days = sorted({k[0] for k in cnt}); srcs = sorted({k[1] for k in cnt})
for src in srcs:
    print(f"== {src}")
    for d in days:
        tot = sum(v for k, v in cnt.items() if k[0] == d and k[1] == src)
        bysc = C.Counter(); byh = C.Counter()
        for k, v in cnt.items():
            if k[0] == d and k[1] == src: bysc[k[3]] += v; byh[k[2]] += v
        x = f" lhs==0 {lhs0[(d, src)]}" if src == "alpha.cpp:134" else ""
        g = sorted(gap[d]); y = f" lastTs-OurEpoch p50 {g[len(g)//2]:.6f} max {g[-1]:.6f} n0 {sum(1 for v in g if v == 0)}" if src == "engine.cpp:233" and g else ""
        print(f"{d} n={tot} sids={len(sids[(d, src)])} sc={dict(bysc)} hours={dict(sorted(byh.items()))}{x}{y}")
