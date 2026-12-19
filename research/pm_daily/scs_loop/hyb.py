"""Backs: docs/STATUS.md SZB seed search. Hybrid seed: base .jz with the "stocks" entries of the chosen exchange taken from a
donor .jz (optionally only keys with the given prefixes). Top-level non-stock keys stay from the base.
usage: hyb.py <base.jz> <donor.jz> <out.jz> <SZ|SH> [prefix,prefix...]"""
import gzip, json, sys
b, d, o, ex = sys.argv[1:5]; pre = tuple(sys.argv[5].split(",")) if len(sys.argv) > 5 else None
B = json.load(gzip.open(b)); Dn = json.load(gzip.open(d)); sb = B.get("stocks", B); sd = Dn.get("stocks", Dn)
isx = (lambda s: True) if ex == "ALL" else (lambda s: int(s) < 600000) if ex == "SZ" else (lambda s: int(s) >= 600000)
n = k = miss = 0
for sid in list(sb):
    if not (sid.isdigit() and isx(sid)): continue
    if sid not in sd: miss += 1; continue
    if pre is None: sb[sid] = sd[sid]; n += 1
    else:
        for key in list(sd[sid]):
            if key.startswith(pre): sb[sid][key] = sd[sid][key]; k += 1
        n += 1
with gzip.open(o, "wt") as f: json.dump(B, f)
print(f"hybrid {ex}: stocks {n} replaced (keys {k}), {miss} {ex} sids missing in donor; top keys {list(B)[:6]}")
