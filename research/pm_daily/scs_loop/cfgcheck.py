"""Backs: PARAM_CATALOG provenance of the 'private' rows. Every numeric key of every cfg.json term entry against
runtime_consts.tsv '<name>.<key>' (the engine's private values): equal / differs / missing, and consts keys with no cfg key.
usage: cfgcheck.py <cfg.json> <runtime_consts.tsv>"""
import json, sys
cfg = json.load(open(sys.argv[1])); rc = {}
for l in open(sys.argv[2]):
    p = l.rstrip("\n").split("\t")
    if len(p) >= 2 and not l.startswith("#"): rc[p[0]] = p[1]
def terms(x):
    if isinstance(x, dict):
        if isinstance(x.get("type"), str) and "name" in x: yield x
        for v in x.values(): yield from terms(v)
    elif isinstance(x, list):
        for v in x: yield from terms(v)
eq = dif = miss = 0; seen = set()
for t in terms(cfg):
    for k, v in t.items():
        if k in ("name", "type") or isinstance(v, (dict, list, str)): continue
        key = f"{t['name']}.{k}"; seen.add(key); v = float(v)
        if key not in rc: miss += 1; print(f"missing  {t['type']} {key}"); continue
        try: same = abs(float(rc[key]) - v) <= 1e-12 * max(1, abs(v))
        except ValueError: same = False
        if same: eq += 1
        else: dif += 1; print(f"DIFFERS  {t['type']} {key}: consts {rc[key]} cfg {v:g}")
extra = sorted(k for k in rc if k.startswith("zz") and k not in seen)
print(f"cfg numeric keys: equal {eq}, differ {dif}, missing in consts {miss}; consts zz* keys with no cfg key: {len(extra)} {' '.join(extra[:30])}")
