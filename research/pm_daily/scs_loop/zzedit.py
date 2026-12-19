"""Backs: STATUS SZB. Edit a seed .jz: for one exchange's sids, remove (rm) or zero (zero) every key with the given prefix.
usage: zzedit.py <in.jz> <out.jz> <SZ|SH> <rm|zero> <prefix>"""
import gzip, json, sys
i, o, ex, mode, pre = sys.argv[1:6]; J = json.load(gzip.open(i)); st = J.get("stocks", J); n = k = 0
isx = (lambda s: int(s) < 600000) if ex == "SZ" else (lambda s: int(s) >= 600000)
def z(v): return [z(x) for x in v] if isinstance(v, list) else (0.0 if isinstance(v, (int, float)) else v)
for sid, e in st.items():
    if not (sid.isdigit() and isx(sid) and isinstance(e, dict)): continue
    ks = [key for key in e if key.startswith(pre)]; n += 1; k += len(ks)
    for key in ks:
        if mode == "rm": del e[key]
        else: e[key] = z(e[key])
with gzip.open(o, "wt") as f: json.dump(J, f)
print(f"{mode} {pre} on {ex}: {n} sids, {k} keys")
