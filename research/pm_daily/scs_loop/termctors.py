"""Backs: PARAM_CATALOG provenance ('unknown' rows) in one pass. Stripped PIE libCtePolicyBTE.so: for every RTTI name
'...Term<X>E' find typeinfo (RELATIVE reloc pointing at the name, at typeinfo+8), the vtable (address point - 8 -> typeinfo),
the ctor(s) (rip-relative lea of the address point), and in each ctor every config-getter call: key = the bytes [rdx-n, rdx)
from 'lea K(%rip),%rdx; lea -n(%rdx),%rsi', default = the double loaded into xmm0 (or the immediate moved into edx/ecx/r8d)
before the indirect call, dest = the store of the result. Joins with cfg.json term entries by type.
usage: termctors.py <so> <cfg.json> > out.tsv"""
import bisect, json, re, struct, subprocess, sys
from pathlib import Path
so, cfgp = sys.argv[1], sys.argv[2]; data = Path(so).read_bytes(); sec = {}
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
ro = sec[".rodata"]; blob = rd(ro[0], ro[1])
names = {}
for m in re.finditer(rb"N3cte\d+(Term[A-Za-z0-9_]+)E\0|\d+(Term[A-Z0-9]+)E\0", blob):
    names[(m.group(1) or m.group(2)).decode()] = ro[0] + m.start()
fd = []
for ln in subprocess.run(["readelf", "--debug-dump=frames", so], capture_output=True, text=True).stdout.splitlines():
    m = re.search(r"FDE cie=\w+ pc=([0-9a-f]+)\.\.([0-9a-f]+)", ln)
    if m: fd.append((int(m.group(1), 16), int(m.group(2), 16)))
fd = sorted(set(fd)); starts = [a for a, _ in fd]
def fn_of(a):
    i = bisect.bisect_right(starts, a) - 1
    return fd[i] if i >= 0 and fd[i][0] <= a < fd[i][1] else None
asm_all = subprocess.run(["objdump", "-d", "--no-show-raw-insn", so], capture_output=True, text=True).stdout
leas = {}
for m in re.finditer(r"^\s*([0-9a-f]+):\s+lea\s+0x[0-9a-f]+\(%rip\),%\w+\s+#\s*([0-9a-f]+)", asm_all, re.M):
    leas.setdefault(int(m.group(2), 16), []).append(int(m.group(1), 16))
cfg = json.load(open(cfgp))
def terms(x):
    if isinstance(x, dict):
        if "type" in x and isinstance(x.get("type"), str): yield x
        for v in x.values(): yield from terms(v)
    elif isinstance(x, list):
        for v in x: yield from terms(v)
bytype = {}
for t in terms(cfg): bytype.setdefault(t["type"].upper(), []).append(t)
print("term\tctor\tkey\tdefault\tdest\tcfg_values")
for tn, na in sorted(names.items()):
    fam = tn[4:].upper()
    tis = [o - 8 for o in byval.get(na, [])]
    aps = [o + 8 for ti in tis for o in byval.get(ti, [])]
    ctors = sorted({fn_of(h) for ap in aps for h in leas.get(ap, []) if fn_of(h)})
    cv = bytype.get(fam, [])
    if not ctors: print(f"{fam}\t-\t(no ctor found; typeinfo {len(tis)} vtables {len(aps)})\t\t\t{len(cv)} cfg entries"); continue
    for a, b in ctors:
        asm = subprocess.run(["objdump", "-d", "--no-show-raw-insn", f"--start-address={a}", f"--stop-address={b}", so], capture_output=True, text=True).stdout.splitlines()
        key = dflt = None; got = []
        for i, ln in enumerate(asm):
            m = re.search(r"lea\s+0x[0-9a-f]+\(%rip\),%rdx\s+#\s*([0-9a-f]+)", ln)
            if m:
                end = int(m.group(1), 16); n = None
                for l2 in asm[i + 1:i + 14]:
                    m2 = re.search(r"lea\s+-0x([0-9a-f]+)\(%rdx\),%rsi", l2)
                    if m2: n = int(m2.group(1), 16)
                if n and n < 40:
                    b2 = rd(end - n, n); key = b2.decode("latin1") if b2 else None; dflt = None
            m = re.search(r"movsd\s+0x[0-9a-f]+\(%rip\),%xmm0\s+#\s*([0-9a-f]+)", ln)
            if m and key: b8 = rd(int(m.group(1), 16), 8); dflt = f"{struct.unpack('<d', b8)[0]:.10g}" if b8 else None
            m = re.search(r"mov\s+\$0x([0-9a-f]+),%(edx|ecx|r8d)", ln)
            if m and key and dflt is None: dflt = str(int(m.group(1), 16))
            if key and re.search(r"callq?\s+\*%r\w+", ln):
                dest = "-"
                for l2 in asm[i + 1:i + 3]:
                    m3 = re.search(r"mov\w*\s+%(?:xmm0|eax|rax|al),(0x[0-9a-f]+\(%r\w+\))", l2)
                    if m3: dest = m3.group(1); break
                vals = sorted({str(t.get(key)) for t in cv if key in t})
                got.append(key); print(f"{fam}\t{a:x}\t{key}\t{dflt}\t{dest}\t{'|'.join(vals) if vals else 'absent'}"); key = None
        extra = sorted({k for t in cv for k in t if k not in ("name", "type") and k not in got})
        if extra: print(f"{fam}\t{a:x}\t(cfg keys not seen as getter args: {' '.join(extra)})\t\t\t")
