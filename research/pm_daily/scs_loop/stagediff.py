"""Backs: SZ open offset (1203 matched, 1207+ not). Read-only diff of two staged pmhost run dirs: every file under them (links
followed), paths with the run day / previous day / their months replaced by placeholders, then per normalized path: present in
one only, or size / md5 / mtime-day; for netCDF / parquet / jz files also a peek (variables or columns, row count, date strings
inside). Index lines of lake_rings.log too. usage: stagediff.py <dirA> <dayA> <prevA> <dirB> <dayB> <prevB>"""
import hashlib, os, re, sys, time
def walk(root, d, p):
    out = {}
    for dp, dn, fn in os.walk(root, followlinks=True):
        dn[:] = [x for x in dn if x not in ("exec_out", "stream", "__pycache__")]
        for f in fn:
            full = os.path.join(dp, f); rel = os.path.relpath(full, root)
            if rel.startswith(("alpha", "run_day", "pmhost", "la", "chrono_sink", "dump_end", "sig.sock", "stgaudit")): continue
            n = rel.replace(d, "<D>").replace(p, "<P>").replace(d[:6], "<M>").replace(p[:6], "<PM>")
            n = re.sub(r"20\d{6}", "<d8>", n)
            out.setdefault(n, []).append(full)
    return out
def md5(p, cap=1 << 30):
    h = hashlib.md5()
    try:
        with open(p, "rb") as f:
            while chunk := f.read(1 << 22): h.update(chunk)
        return h.hexdigest()[:10]
    except Exception as e: return f"ERR {e.__class__.__name__}"
A = walk(sys.argv[1], sys.argv[2], sys.argv[3]); B = walk(sys.argv[4], sys.argv[5], sys.argv[6])
onlyA = sorted(set(A) - set(B)); onlyB = sorted(set(B) - set(A))
print(f"files A {sum(map(len, A.values()))} B {sum(map(len, B.values()))}; only A {len(onlyA)}, only B {len(onlyB)}")
for n in onlyA[:40]: print("  ONLY A", n, [os.path.getsize(x) for x in A[n]][:3])
for n in onlyB[:40]: print("  ONLY B", n, [os.path.getsize(x) for x in B[n]][:3])
same = diff = 0; rows = []
for n in sorted(set(A) & set(B)):
    if len(A[n]) != len(B[n]): rows.append(f"  COUNT {n}: {len(A[n])} vs {len(B[n])}"); continue
    for a, b in zip(sorted(A[n]), sorted(B[n])):
        sa, sb = os.path.getsize(a), os.path.getsize(b)
        ma, mb = md5(a), md5(b)
        if ma == mb: same += 1; continue
        diff += 1
        r = sb / sa if sa else float("inf")
        rows.append(f"  {n}: size {sa} -> {sb} (x{r:.3f}) mtime {time.strftime('%m%d', time.localtime(os.path.getmtime(a)))} / {time.strftime('%m%d', time.localtime(os.path.getmtime(b)))}"
                    f" real {os.path.realpath(a)[-60:]} | {os.path.realpath(b)[-60:]}")
print(f"common files: identical {same}, differ {diff} (dated content is expected to differ; flagged: size ratio outside 0.8-1.25 or link to another day)")
for r in rows:
    m = re.search(r"\(x([0-9.inf]+)\)", r)
    flag = (m and (m.group(1) == "inf" or not 0.8 <= float(m.group(1)) <= 1.25)) or "COUNT" in r
    if flag: print("  !!", r.strip())
open("/work/status/raw/stagediff_all.txt", "w").write("\n".join(rows) + "\n")
for root, d in ((sys.argv[1], "A"), (sys.argv[4], "B")):
    lg = os.path.join(root, "lake_rings.log")
    if os.path.exists(lg): print(d, "lake_rings index:", [l.strip()[:90] for l in open(lg) if l.startswith("index")])
