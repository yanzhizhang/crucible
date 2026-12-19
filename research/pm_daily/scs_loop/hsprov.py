"""Backs: docs/STATUS.md SZB (hstats provenance hypothesis). For each hstats file in 224's prodfiles copy whose path names a day D
(1201..1218): mtime (copy keeps 224's mtime), size; per D: count, mtime range, files written on D itself after 09:00 (rewritten
during the session), size pattern per family vs 1203."""
import os, re, sys, collections, datetime as dt
R = "/work/pm_ref/224/prodfiles"; rows = []; dang = []
for root, _, fs in os.walk(R, followlinks=True):
    if "hstats" not in root: continue
    for f in fs:
        p = os.path.join(root, f); m = re.search(r"(2026\d{4})", p)
        if not m: continue
        try: st = os.stat(p)
        except FileNotFoundError: dang.append(p); continue
        rows.append((m.group(1), p[len(R):], st.st_mtime, st.st_size))
print("files", len(rows), "dangling", len(dang), sorted(set(re.search(r"(2026\d{4})", d).group(1) for d in dang))[-5:], "example", rows[0][1] if rows else None)
by = collections.defaultdict(list)
for r in rows: by[r[0]].append(r)
fam = lambda p: p.split("/")[-2] if len(p.split("/")) > 2 else p
ref = {fam(p): s for d, p, t, s in by.get("20261203", [])}
for D in sorted(by):
    if not ("20261125" <= D <= "20261219"): continue
    rs = by[D]; ts = sorted(r[2] for r in rs); f = lambda t: dt.datetime.fromtimestamp(t).strftime("%m-%d %H:%M")
    late = [r for r in rs if dt.datetime.fromtimestamp(r[2]).strftime("%Y%m%d") >= D and dt.datetime.fromtimestamp(r[2]).hour >= 9]
    dsz = sum(1 for d, p, t, s in rs if fam(p) in ref and ref[fam(p)] != s)
    print(f"{D}: n {len(rs)} mtime {f(ts[0])} .. {f(ts[-1])} | written on/after D 09:00: {len(late)} {[ (fam(p), f(t)) for d, p, t, s in late][:4]} | size != 1203 same family: {dsz}")
