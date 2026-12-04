# compare PM's own end-of-day dump with 224's live end-of-day .jz (and the loaded seed): counts and stats only
import gzip, json, sys
from collections import defaultdict
import numpy as np
def ld(p):
    try: return json.loads(gzip.open(p).read())
    except Exception as e: print('cannot read', p.split('/')[-1], type(e).__name__); return None
a, b, s = ld(sys.argv[1]), ld(sys.argv[2]), ld(sys.argv[3])
if a is None: sys.exit()
ka = {k for v in a.values() for k in v}
print(f'dump: sids {len(a)} keys {len(ka)}')
for name, ref in (('224 live end-of-day', b), ('loaded seed (end of prev)', s)):
    if ref is None: continue
    kb = {k for v in ref.values() for k in v}; sids = sorted(set(a) & set(ref))
    fam = defaultdict(lambda: [0, 0, 0.0])
    for sid in sids:
        for k in set(a[sid]) & set(ref[sid]):
            x, y = a[sid][k], ref[sid][k]; f = fam[k.split('.')[0]]; f[0] += 1
            if x == y or (x is None and y is None): f[1] += 1
            elif isinstance(x, (int, float)) and isinstance(y, (int, float)) and y != 0: f[2] = max(f[2], abs(x / y - 1))
            else: f[2] = max(f[2], float('inf'))
    tot = sum(v[0] for v in fam.values()); eq = sum(v[1] for v in fam.values())
    print(f'vs {name}: sids {len(sids)} keys only-dump {len(ka - kb)} only-ref {len(kb - ka)} common values {tot} identical {eq / max(1, tot):.5f}')
    if name.startswith('224'):
        bad = sorted(((v[1] / v[0], f, v[0], v[2]) for f, v in fam.items()), key=lambda t: t[0])
        print('  families by identical share (share, family, n, max rel err):')
        print('  ' + ' | '.join(f'{f} {r:.4f} n{n} {m:.2g}' for r, f, n, m in bad[:40]))
        print(f'  families fully identical: {sum(1 for r, *_ in bad if r == 1.0)} of {len(bad)}')
