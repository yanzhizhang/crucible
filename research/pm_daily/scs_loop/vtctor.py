"""Backs: PARAM_CATALOG provenance of term constants (ZZUP half-lives first). Stripped PIE .so: from one known vtable slot
target, find the vtable (R_X86_64_RELATIVE relocations whose addend is that address), print every slot of it, find the
functions that store the vtable address point (constructors: rip-relative lea of it), and for those functions and every
slot print the double constants they load, integer immediates, rodata strings and callees.
usage: vtctor.py <so> <slot target hex> <slot index> <outdir>"""
import bisect, re, struct, subprocess, sys
from pathlib import Path
so, tgt, idx, out = sys.argv[1], int(sys.argv[2], 16), int(sys.argv[3]), Path(sys.argv[4]); out.mkdir(parents=True, exist_ok=True)
data = Path(so).read_bytes(); sec = {}
for ln in subprocess.run(["objdump", "-h", so], capture_output=True, text=True).stdout.splitlines():
    p = ln.split()
    if len(p) >= 7 and p[0].isdigit(): sec[p[1]] = (int(p[3], 16), int(p[2], 16), int(p[5], 16))
def rd(a, n):
    for k, (vma, size, off) in sec.items():
        if vma <= a < vma + size and k not in (".bss", ".tbss"): return data[off + a - vma: off + a - vma + n]
def cstr(a):
    b = rd(a, 200)
    if not b: return None
    s = b.split(b"\0", 1)[0]
    return s.decode("latin1") if 3 <= len(s) and all(32 <= c < 127 for c in s) else None
rel = {}
for ln in subprocess.run(["readelf", "-rW", so], capture_output=True, text=True).stdout.splitlines():
    m = re.match(r"\s*([0-9a-f]+)\s+[0-9a-f]+\s+R_X86_64_RELATIVE\s+([0-9a-f]+)", ln)
    if m: rel[int(m.group(1), 16)] = int(m.group(2), 16)
slots = [o for o, a in rel.items() if a == tgt]
fd = []
for ln in subprocess.run(["readelf", "--debug-dump=frames", so], capture_output=True, text=True).stdout.splitlines():
    m = re.search(r"FDE cie=\w+ pc=([0-9a-f]+)\.\.([0-9a-f]+)", ln)
    if m: fd.append((int(m.group(1), 16), int(m.group(2), 16)))
fd = sorted(set(fd)); starts = [a for a, _ in fd]
def fn_of(a):
    i = bisect.bisect_right(starts, a) - 1
    return fd[i] if i >= 0 and fd[i][0] <= a < fd[i][1] else None
def describe(a, b, tag):
    asm = subprocess.run(["objdump", "-d", "--no-show-raw-insn", f"--start-address={a}", f"--stop-address={b}", so], capture_output=True, text=True).stdout
    (out / f"{tag}_{a:x}.s").write_text(asm)
    dbl, imm, strs, calls = [], [], [], []
    for ln in asm.splitlines():
        m = re.search(r"\s([a-z]+)\s+.*#\s*([0-9a-f]+)", ln)
        if m and "rip" in ln:
            ad = int(m.group(2), 16); s = cstr(ad)
            if s: strs.append(s[:60])
            elif m.group(1).endswith(("sd", "pd")) or m.group(1) in ("movq",):
                b8 = rd(ad, 8)
                if b8 and len(b8) == 8: dbl.append(f"{struct.unpack('<d', b8)[0]:.10g}")
        for v in re.findall(r"\$0x([0-9a-f]+)", ln):
            iv = int(v, 16)
            if 1 < iv < 1000000: imm.append(iv)
        c = re.search(r"call\s+([0-9a-f]+)", ln)
        if c: calls.append(c.group(1))
    print(f"   {tag} {a:x}..{b:x} size {b - a}: doubles {dbl[:24]} | imm {sorted(set(imm))[:24]} | strs {strs[:10]} | calls {list(dict.fromkeys(calls))[:12]}")
print(f"{so}: slot target {tgt:x} found at {[hex(s) for s in slots]}")
for s in slots:
    ap = s - 8 * idx  # address point
    print(f"== vtable address point {ap:x} (vtable {ap - 16:x}); typeinfo ptr -> {rel.get(ap - 8, 0):x}")
    k = 0
    while ap + 8 * k in rel and k < 40:
        f = rel[ap + 8 * k]; r = fn_of(f)
        print(f" slot {k}: {f:x}")
        if r: describe(r[0], r[1], f"slot{k}")
        k += 1
    asm_all = subprocess.run(["objdump", "-d", "--no-show-raw-insn", so], capture_output=True, text=True).stdout
    hits = [int(m.group(1), 16) for m in re.finditer(r"^\s*([0-9a-f]+):\s+lea\s+.*#\s*" + f"{ap:x}" + r"\b", asm_all, re.M)]
    print(f"== stores of the address point (ctors / dtors): {[hex(h) for h in hits]}")
    for h in hits:
        r = fn_of(h)
        if r: describe(r[0], r[1], "ctor")
