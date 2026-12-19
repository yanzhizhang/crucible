"""Backs: RUN_S_LATEST.md. Callers of qAlpEngine::Check in the old build, and the asm + source lines after each call site."""
import json, subprocess, re
R = "/work/status/raw/rsmap"; OLD = "/work/pm_ref/224/plugins/plugins.20261204/libcatchRun.so"; O = json.load(open(f"{R}/funcs_old.json"))
for a, f in O.items():
    if any("qAlpEngine::Check" in n for _, n in f["calls"]):
        print("CALLER", a, f["name"][:100], f["ninsn"])
        out = subprocess.run(["objdump", "-d", "-l", "-C", "-M", "intel", "--no-show-raw-insn", f"--start-address={a}", f"--stop-address={hex(f['end'])}", OLD], capture_output=True, text=True).stdout.splitlines()
        for i, ln in enumerate(out):
            if "qAlpEngine::Check" in ln and "call" in ln:
                for x in out[max(0, i - 14): i + 22]:
                    if x.strip(): print("   ", re.sub(r"<std::[^>]*>", "", re.sub(r" +", " ", x))[:130])
