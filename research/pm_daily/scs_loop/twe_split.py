"""Backs: TWE. eng_vs_jz.py on all stocks, then SH (sid >= 600000) and SZ only. usage: twe_split.py <engine.json.gz> <224 sod jz> <outprefix>
Writes <out>_{all,SH,SZ}.txt (eng_vs_jz output) and <out>.sum: per exchange, the 8 worst terms' lines plus the zzup lines."""
import gzip, json, subprocess, sys
from pathlib import Path
E, J, O = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
PY, EVJ = sys.executable, "/work/crucible/research/engine/eng_vs_jz.py"
def ld(p):
    with gzip.open(p) as f: d = json.load(f)
    return d["stocks"] if isinstance(d, dict) and isinstance(d.get("stocks"), dict) else d
e, j = ld(E), ld(J); summ = []
for ex, keep in (("all", lambda s: True), ("SH", lambda s: int(s) >= 600000), ("SZ", lambda s: int(s) < 600000)):
    fe, fj = Path(f"{O}_{ex}_e.json.gz"), Path(f"{O}_{ex}_j.json.gz")
    for src, dst in ((e, fe), (j, fj)):
        with gzip.open(dst, "wt") as g: json.dump({k: v for k, v in src.items() if str(k).isdigit() and keep(k)}, g)
    r = subprocess.run([PY, EVJ, "--engine", str(fe), "--jz", str(fj), "--tsv", f"{O}_{ex}.tsv"], capture_output=True, text=True)
    Path(f"{O}_{ex}.txt").write_text(r.stdout + r.stderr); fe.unlink(); fj.unlink()
    if ex != "all":
        ls = r.stdout.splitlines(); terms = [l for l in ls if l and not l.startswith(" ")][-40:]
        summ += [f"{ex}: " + l for l in ls if "zzup" in l.lower()][:6]
Path(f"{O}.sum").write_text("\n".join(summ) + "\n")
