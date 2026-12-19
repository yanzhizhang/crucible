"""Backs: RUN_S_LATEST.md Check gate. In the old build: qAlpEngine methods, and in each the source lines that touch
this+0xa0 (Check's x vector) or GlobalConfig+0x88 (Check's on-switch); asm context with DWARF lines."""
import json, subprocess, re
R = "/work/status/raw/rsmap"; OLD = "/work/pm_ref/224/plugins/plugins.20261204/libcatchRun.so"; O = json.load(open(f"{R}/funcs_old.json"))
for a, f in sorted(O.items(), key=lambda x: x[1]["name"]):
    if "qAlpEngine::" not in f["name"] and "GlobalConfig::" not in f["name"]: continue
    out = subprocess.run(["objdump", "-d", "-l", "-C", "-M", "intel", "--no-show-raw-insn", f"--start-address={a}", f"--stop-address={hex(f['end'])}", OLD], capture_output=True, text=True).stdout.splitlines()
    src = ""; hits = []
    for i, ln in enumerate(out):
        if re.match(r"^/\S+:\d+", ln): src = ln.split("/")[-1]
        if re.search(r"\+0xa0\]|\+0x88\]", ln): hits.append(f"{src} | {re.sub(r' +', ' ', ln.strip())[:90]}")
    print(f"{a} {f['ninsn']:5d} {f['name'][:90]}")
    for h in hits[:8]: print("     ", h)
