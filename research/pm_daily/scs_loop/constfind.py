"""Backs: PARAM_CATALOG code literals. For each double value, every function in the .so that loads it (rip-relative 8-byte
load), mapped to the term whose vtable lists that function (or whose ctor it is). usage: constfind.py <so> <v1,v2,...>"""
import bisect, re, struct, subprocess, sys
from pathlib import Path
so = sys.argv[1]; vals = [float(x) for x in sys.argv[2].split(",")]; data = Path(so).read_bytes(); sec = {}
for ln in subprocess.run(["objdump", "-h", so], capture_output=True, text=True).stdout.splitlines():
    p = ln.split()
    if len(p) >= 7 and p[0].isdigit(): sec[p[1]] = (int(p[3], 16), int(p[2], 16), int(p[5], 16))
def rd(a, n):
    for k, (vma, size, off) in sec.items():
        if vma <= a < vma + size and k not in (".bss", ".tbss"): return data[off + a - vma: off + a - vma + n]
rel = {}
for ln in subprocess.run(["readelf", "-rW", so], capture_output=True, text=True).stdout.splitlines():
    m = re.match(r"\s*([0-9a-f]+)\s+[0-9a-f]+\s+R_X86_64_RELATIVE\s+([0-9a-f]+)", ln)
    if m: rel[int(m.group(1), 16)] = int(m.group(2), 16)
byval = {}
for o, a in rel.items(): byval.setdefault(a, []).append(o)
fd = []
for ln in subprocess.run(["readelf", "--debug-dump=frames", so], capture_output=True, text=True).stdout.splitlines():
    m = re.search(r"FDE cie=\w+ pc=([0-9a-f]+)\.\.([0-9a-f]+)", ln)
    if m: fd.append((int(m.group(1), 16), int(m.group(2), 16)))
fd = sorted(set(fd)); starts = [a for a, _ in fd]
def fn_of(a):
    i = bisect.bisect_right(starts, a) - 1
    return fd[i] if i >= 0 and fd[i][0] <= a < fd[i][1] else None
ro = sec[".rodata"]; blob = rd(ro[0], ro[1])
owner = {}  # function start -> "TERM slot k" / "TERM ctor"
for m in re.finditer(rb"\d+(Term[A-Z0-9]+)E\0", blob):
    tn = m.group(1).decode()[4:]; na = ro[0] + m.start()
    for ti in [o - 8 for o in byval.get(na, [])]:
        for ap in [o + 8 for o in byval.get(ti, [])]:
            k = 0
            while ap + 8 * k in rel and k < 40:
                owner.setdefault(rel[ap + 8 * k], f"{tn} slot{k}"); k += 1
asm = subprocess.run(["objdump", "-d", "--no-show-raw-insn", so], capture_output=True, text=True).stdout
loads = {}
for m in re.finditer(r"^\s*([0-9a-f]+):\s+\w+\s+0x[0-9a-f]+\(%rip\),%xmm\d+\s+#\s*([0-9a-f]+)", asm, re.M):
    loads.setdefault(int(m.group(2), 16), []).append(int(m.group(1), 16))
for v in vals:
    hits = []
    for a, ins in loads.items():
        b8 = rd(a, 8)
        if b8 and len(b8) == 8 and struct.unpack("<d", b8)[0] == v:
            for i in ins:
                f = fn_of(i); hits.append(f"{owner.get(f[0], hex(f[0])) if f else '?'}@{i:x}")
    print(f"{v:g}: {len(hits)} loads: " + " ".join(sorted(set(hits))[:25]))
