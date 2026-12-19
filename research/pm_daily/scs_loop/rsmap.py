"""Backs: docs/specs/RUN_S_LATEST.md. BinDiff-style map of a stripped run_s plugin onto an unstripped build, objdump only.
usage: rsmap.py <old.so (symbols)> <new.so (stripped)> <outdir>
Per function (bounds from .eh_frame FDEs via readelf): referenced .rodata strings (rip-relative), double constants
(sse ops on rip-relative 8-byte loads), named / PLT callees, cmp immediates, size, branch count. Old names from nm.
Match: unique shared strings -> anchors; then callees by position of matched pairs; ties by size. Writes matches.tsv,
funcs_<tag>.json, diff_<name>.txt for the priority list, unmatched_new.tsv."""
import bisect, json, re, struct, subprocess, sys, collections as C
from pathlib import Path
OLD, NEW, OUT = sys.argv[1], sys.argv[2], Path(sys.argv[3]); OUT.mkdir(parents=True, exist_ok=True)
SSE = {"movsd", "ucomisd", "comisd", "mulsd", "addsd", "subsd", "divsd", "maxsd", "minsd", "movapd", "andpd", "movq"}
def sections(f):
    out = {}
    for ln in subprocess.run(["objdump", "-h", f], capture_output=True, text=True).stdout.splitlines():
        p = ln.split()
        if len(p) >= 7 and p[0].isdigit(): out[p[1]] = (int(p[3], 16), int(p[2], 16), int(p[5], 16))  # vma, size, off
    return out
def fdes(f):
    r = []
    for ln in subprocess.run(["readelf", "--debug-dump=frames", f], capture_output=True, text=True).stdout.splitlines():
        m = re.search(r"FDE cie=\w+ pc=([0-9a-f]+)\.\.([0-9a-f]+)", ln)
        if m: r.append((int(m.group(1), 16), int(m.group(2), 16)))
    return sorted(set(r))
def names(f):
    d = {}
    for ln in subprocess.run(["nm", "-C", "--defined-only", f], capture_output=True, text=True).stdout.splitlines():
        p = ln.split(" ", 2)
        if len(p) == 3 and p[1] in "tTwW": d.setdefault(int(p[0], 16), p[2])
    return d
def scan(f, tag):
    sec = sections(f); data = Path(f).read_bytes(); ro = [v for k, v in sec.items() if k.startswith(".rodata")]
    def rd(a, n):
        for vma, size, off in ro:
            if vma <= a < vma + size: return data[off + a - vma: off + a - vma + n]
        return None
    def cstr(a):
        b = rd(a, 400)
        if not b: return None
        s = b.split(b"\0", 1)[0]
        try: t = s.decode()
        except UnicodeDecodeError: return None
        return t if len(t) >= 4 and all(31 < ord(c) < 127 or c in "\t\n" for c in t) else None
    fd = fdes(f); starts = [a for a, _ in fd]; nm = names(f)
    F = {a: dict(addr=a, end=e, name=nm.get(a, ""), strs=[], dbl=[], calls=[], cmpimm=[], nbr=0, ninsn=0) for a, e in fd}
    p = subprocess.Popen(["objdump", "-d", "-M", "intel", "--no-show-raw-insn", "-C", "-j", ".text", f], stdout=subprocess.PIPE, text=True, bufsize=1 << 20)
    rx = re.compile(r"^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$")
    for ln in p.stdout:
        m = rx.match(ln)
        if not m: continue
        a = int(m.group(1), 16); i = bisect.bisect_right(starts, a) - 1
        if i < 0 or a >= fd[i][1]: continue
        fn = F[starts[i]]; op, rest = m.group(2), m.group(3); fn["ninsn"] += 1
        if op.startswith("j"): fn["nbr"] += 1
        if op == "call":
            t = re.search(r"([0-9a-f]+) <([^>]+)>", rest); fn["calls"].append((int(t.group(1), 16), t.group(2)) if t else (0, "indirect"))
            continue
        if "rip" in rest:
            t = re.search(r"#\s*([0-9a-f]+)", rest)
            if t:
                ta = int(t.group(1), 16)
                if op == "lea":
                    s = cstr(ta)
                    if s: fn["strs"].append(s)
                elif op in SSE and "QWORD" in rest:
                    b = rd(ta, 8)
                    if b and len(b) == 8: fn["dbl"].append(struct.unpack("<d", b)[0])
        if op == "cmp":
            t = re.search(r",\s*(0x[0-9a-f]+|-?\d+)$", rest)
            if t: fn["cmpimm"].append(int(t.group(1), 0))
    p.wait()
    json.dump({hex(k): v for k, v in F.items()}, open(OUT / f"funcs_{tag}.json", "w"))
    return F
O = scan(OLD, "old"); N = scan(NEW, "new")
print(f"funcs old {len(O)} new {len(N)}", flush=True)
def sidx(Fs):
    d = C.defaultdict(set)
    for a, f in Fs.items():
        for s in set(f["strs"]): d[s].add(a)
    return d
so, sn = sidx(O), sidx(N)
votes = C.defaultdict(C.Counter)
for s in so.keys() & sn.keys():
    if len(so[s]) == 1 and len(sn[s]) == 1: votes[next(iter(so[s]))][next(iter(sn[s]))] += 1
M = {}; ev = {}
for oa, c in votes.items():
    na, v = c.most_common(1)[0]
    if na not in M.values(): M[oa] = na; ev[oa] = f"strings:{v}"
# propagate through calls: same-length named callee lists, positional
for _ in range(4):
    add = 0
    for oa, na in list(M.items()):
        oc = [a for a, n in O[oa]["calls"] if a in O]; nc = [a for a, n in N[na]["calls"] if a in N]
        if len(oc) == len(nc):
            for x, y in zip(oc, nc):
                if x not in M and y not in M.values() and abs(O[x]["ninsn"] - N[y]["ninsn"]) <= max(8, .25 * O[x]["ninsn"]):
                    M[x] = y; ev[x] = f"callpos via {O[oa]['name'][:40]}"; add += 1
    if not add: break
with open(OUT / "matches.tsv", "w") as w:
    w.write("old_name\told_addr\tnew_addr\tevidence\told_insn\tnew_insn\n")
    for oa, na in sorted(M.items()): w.write(f"{O[oa]['name']}\t{oa:x}\t{na:x}\t{ev[oa]}\t{O[oa]['ninsn']}\t{N[na]['ninsn']}\n")
inv = set(M.values())
with open(OUT / "unmatched_new.tsv", "w") as w:
    for na, f in sorted(N.items(), key=lambda x: -x[1]["ninsn"]):
        if na not in inv: w.write(f"{na:x}\t{f['ninsn']}\t{' | '.join(sorted(set(f['strs'])))[:300]}\n")
PRI = ["Alg::onInnerMsg", "qAlpEngine::Check", "Engine::toAlgo", "Engine::Manage", "AlgW::onInnerMsg", "cOrd", "GTp", "cFtp", "autoCxl", "PlaceExOrd", "cancelExOrd"]
for key in PRI:
    for oa, f in O.items():
        if key in f["name"] and oa in M:
            g = N[M[oa]]; tag = re.sub(r"\W+", "_", f["name"])[:60]
            with open(OUT / f"diff_{tag}.txt", "w") as w:
                w.write(f"{f['name']}  old {oa:x} ({f['ninsn']} insn, {f['nbr']} br)  new {M[oa]:x} ({g['ninsn']} insn, {g['nbr']} br)  [{ev[oa]}]\n")
                w.write("strings only new:\n" + "".join(f"  {s!r}\n" for s in sorted(set(g['strs']) - set(f['strs']))))
                w.write("strings only old:\n" + "".join(f"  {s!r}\n" for s in sorted(set(f['strs']) - set(g['strs']))))
                w.write(f"doubles old: {sorted(set(f['dbl']))}\ndoubles new: {sorted(set(g['dbl']))}\n")
                w.write(f"cmp imm old: {sorted(set(f['cmpimm']))}\ncmp imm new: {sorted(set(g['cmpimm']))}\n")
                w.write(f"named callees only new: {sorted({n for _, n in g['calls']} - {n for _, n in f['calls']})[:40]}\n")
                w.write(f"named callees only old: {sorted({n for _, n in f['calls']} - {n for _, n in g['calls']})[:40]}\n")
# where are the WARNING formats now
for pat in ("less than", "earlier", "Check", "OurEpoch", "exit 1", "exit 2", "exit 3", "exTimeInt", "invalid msg", "tqub", "hold"):
    hits = [(f"{a:x}", s) for a, f in N.items() for s in set(f["strs"]) if pat in s]
    print(pat, "->", [(a, s[:90], O[[k for k, v in M.items() if v == int(a, 16)][0]]["name"][:50] if int(a, 16) in inv else "?") for a, s in hits[:6]], flush=True)
print("matched", len(M), "of old", len(O), "; unmatched new", len(N) - len(inv))
