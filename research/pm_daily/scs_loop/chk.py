"""Backs: RUN_S_LATEST.md qAlpEngine::Check. Old build (symbols + DWARF): functions referencing the Check WARNING formats,
then objdump -d -l (source lines) around each format's lea. Also the same strings' function in the new build."""
import json, subprocess, sys
R = "/work/status/raw/rsmap"; OLD = "/work/pm_ref/224/plugins/plugins.20261204/libcatchRun.so"
O = json.load(open(f"{R}/funcs_old.json")); N = json.load(open(f"{R}/funcs_new.json"))
for tag, F in (("old", O), ("new", N)):
    for a, f in F.items():
        hit = [s for s in set(f["strs"]) if "qAlpEngine" in s or "EPS" in s]
        if hit: print(tag, a, f["name"][:80], f["ninsn"], "insn", [h[:100] for h in hit], "dbl", sorted(set(f["dbl"]))[:20], "cmp", sorted(set(f["cmpimm"]))[:12])
for a, f in O.items():
    if any("qAlpEngine::Check" in s for s in f["strs"]):
        out = subprocess.run(["objdump", "-d", "-l", "-C", "-M", "intel", "--no-show-raw-insn", f"--start-address={a}", f"--stop-address={hex(f['end'])}", OLD], capture_output=True, text=True).stdout
        open(f"{R}/check_old_{a}.txt", "w").write(out); print("wrote", f"{R}/check_old_{a}.txt", len(out.splitlines()), "lines")
