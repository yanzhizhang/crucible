"""Backs: PARAM_CATALOG ZZUP fast / slow half-life provenance. For one PM plugin .so: every function whose demangled name has
TermZZUP (nm), its disassembly (objdump), the rip-relative 8-byte constants it loads decoded as doubles, the integer immediates,
and the calls it makes. Writes <out>/zzup_<fn>.s and prints a summary. usage: zzuphl.py <plugin.so> <outdir> [Term]"""
import re, struct, subprocess, sys
from pathlib import Path
so, out = sys.argv[1], Path(sys.argv[2]); term = sys.argv[3] if len(sys.argv) > 3 else "TermZZUP"; out.mkdir(parents=True, exist_ok=True)
sec = {}
for ln in subprocess.run(["objdump", "-h", so], capture_output=True, text=True).stdout.splitlines():
    p = ln.split()
    if len(p) >= 7 and p[0].isdigit(): sec[p[1]] = (int(p[3], 16), int(p[2], 16), int(p[5], 16))
data = Path(so).read_bytes()
def rd(a, n):
    for k, (vma, size, off) in sec.items():
        if k.startswith((".rodata", ".data")) and vma <= a < vma + size: return data[off + a - vma: off + a - vma + n]
syms = []
for ln in subprocess.run(["nm", "-C", "-S", "--defined-only", so], capture_output=True, text=True).stdout.splitlines():
    p = ln.split(" ", 3)
    if len(p) == 4 and p[2] in "tTwW" and term in p[3]: syms.append((int(p[0], 16), int(p[1], 16), p[3]))
print(f"{so}: {len(syms)} {term} functions")
for a, sz, name in sorted(syms):
    asm = subprocess.run(["objdump", "-d", "-C", "--no-show-raw-insn", f"--start-address={a}", f"--stop-address={a + sz}", so],
                         capture_output=True, text=True).stdout
    tag = re.sub(r"[^A-Za-z0-9]+", "_", name)[:80]; (out / f"zzup_{tag}.s").write_text(asm)
    dbl, imm, calls = [], set(), []
    for ln in asm.splitlines():
        m = re.search(r"\s(\w+)\s+.*?# ([0-9a-f]+)", ln)
        if m and ("rip" in ln):
            b = rd(int(m.group(2), 16), 8)
            if b and len(b) == 8 and m.group(1) in ("movsd", "mulsd", "divsd", "addsd", "subsd", "ucomisd", "comisd", "maxsd", "minsd", "movq", "movapd", "andpd", "vmovsd", "vmulsd", "vdivsd"):
                dbl.append(f"{m.group(1)} {struct.unpack('<d', b)[0]:.10g}")
        for v in re.findall(r"\$0x([0-9a-f]+)", ln):
            iv = int(v, 16)
            if 1 < iv < 100000: imm.add(iv)
        c = re.search(r"call\s+\w+ <(.+?)>", ln)
        if c: calls.append(c.group(1)[:70])
    print(f"## {name[:110]} size {sz}")
    print("   doubles:", ", ".join(dbl[:30]) or "-")
    print("   imm:", sorted(imm)[:40])
    print("   calls:", "; ".join(dict.fromkeys(calls)) or "-")
