"""Backs: RUN_S_LATEST.md. qAlpEngine::onMdMsg and OnAlphaMsg full asm with DWARF lines (old build); callers of setProd."""
import json, subprocess, re
R = "/work/status/raw/rsmap"; OLD = "/work/pm_ref/224/plugins/plugins.20261204/libcatchRun.so"; O = json.load(open(f"{R}/funcs_old.json"))
def dis(a, f):
    return subprocess.run(["objdump", "-d", "-l", "-C", "-M", "intel", "--no-show-raw-insn", f"--start-address={a}", f"--stop-address={hex(f['end'])}", OLD], capture_output=True, text=True).stdout.splitlines()
for a, f in O.items():
    if f["name"].startswith("cts::qlive::qAlpEngine::onMdMsg") or f["name"].startswith("cts::qlive::qAlpEngine::OnAlphaMsg"):
        print("==", f["name"][:80])
        for ln in dis(a, f):
            ln = re.sub(r"<std::[^>]*>", "", re.sub(r" +", " ", ln.strip()))
            if ln and not ln.startswith(("Disassembly", "/work/pm_ref")): print("  ", ln[:120])
for a, f in O.items():
    if any("setProd" in n for _, n in f["calls"]):
        out = dis(a, f)
        for i, ln in enumerate(out):
            if "setProd" in ln: print("setProd caller", f["name"][:70], "|", " ".join(re.sub(r" +", " ", x.strip())[:70] for x in out[max(0, i-4): i+1]))
