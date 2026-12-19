"""Backs: SZ offset clock question (read-binary). The ZZUP vtable slots of a stripped BTE .so: per slot its target, the calls it
makes (PLT names resolved), the displacements it reads off its argument registers, and every caller of the clock imports
(steady_clock / system_clock now, clock_gettime, time) with the function start that contains it.
usage: zzupdis.py <so> <vtable address point hex> <slots>"""
import re, subprocess, sys
so, vt, ns = sys.argv[1], int(sys.argv[2], 16), int(sys.argv[3])
rel = {}
for ln in subprocess.run(["readelf", "-rW", so], capture_output=True, text=True).stdout.splitlines():
    p = ln.split()
    if len(p) >= 4 and re.fullmatch(r"[0-9a-f]{8,16}", p[0]) and "RELATIVE" in p[2]:
        rel[int(p[0], 16)] = int(p[3], 16)
dis = subprocess.run(["objdump", "-d", "--no-show-raw-insn", so], capture_output=True, text=True).stdout.splitlines()
ins = []
for ln in dis:
    m = re.match(r"\s+([0-9a-f]+):\s+(.*)", ln)
    if m: ins.append((int(m.group(1), 16), m.group(2)))
idx = {a: i for i, (a, _) in enumerate(ins)}
def body(t, cap=600):
    i = idx.get(t); out = []
    if i is None: return out
    for a, s in ins[i:i + cap]:
        out.append((a, s))
        if s.startswith("ret") or s.startswith("jmp ") and "<" in s and "plt" in s: break
    return out
for k in range(ns):
    t = rel.get(vt + 8 * k)
    if t is None: print(f"slot {k}: no reloc"); continue
    b = body(t)
    calls = [s.split("call")[-1].strip()[:70] for _, s in b if s.startswith("call")]
    disp = sorted({m for _, s in b for m in re.findall(r"(0x[0-9a-f]+)\(%r(?:di|si|dx|bx|bp|12|13|14|15)\)", s)})
    print(f"slot {k}: {t:#x} len {len(b)} calls {calls[:12]}")
    print(f"   disps {disp[:40]}")
clk = re.compile(r"call.*<(_ZNSt6chrono3_V212(steady|system)_clock3nowEv|clock_gettime|time|gettimeofday)@plt>")
starts = sorted(set(rel.values()))
import bisect
print("clock callers (address, nearest vtable-referenced function start <= it):")
for a, s in ins:
    if clk.search(s):
        j = bisect.bisect_right(starts, a) - 1
        print(f"  {a:#x} {s.split('<')[-1][:45]} fn<= {starts[j]:#x} (+{a - starts[j]:#x})" if j >= 0 else f"  {a:#x} {s}")
