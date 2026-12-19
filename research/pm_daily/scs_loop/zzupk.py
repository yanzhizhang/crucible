"""Backs: STATUS SZB. ZZUP seed keys: 224's sod 1207 seed (staged) vs our XTP end-of-1204, SZ vs SH; and whether 224's value
equals the same key in another seed / day-end file (another day's values). jz = gzip JSON keyed by sid (code as int string)."""
import gzip, json, glob, numpy as np
def ld(p): j = json.load(gzip.open(p)); return j.get("stocks", j)
def v(x): return np.ravel(np.asarray(x, dtype=float)) if x is not None else np.array([np.nan])
A = ld("/work/pmrun/ph/20261207xj/seed_staged.jz") if glob.glob("/work/pmrun/ph/20261207xj/seed_staged.jz") else ld(glob.glob("/work/pm_ref/224/prodfiles/h/HS300/sod/p1_intrading_dcp/20261207.jz")[0])
B = ld("/work/pmrun/ph/20261204xj/dump_end.jz")
alt = {"ours_end_" + p.split("/")[-2][:8]: p for p in sorted(glob.glob("/work/pmrun/ph/2026120[0-3]xj/dump_end.jz"))}
alt.update({"224_" + p.split("/")[-1][:8]: p for p in sorted(glob.glob("/work/pm_ref/224/prodfiles/h/HS300/p1_intrading_dcp/2026120[1-8].jz"))})
alt = {k: ld(p) for k, p in alt.items()}
keys = sorted({k for s, e in A.items() if s.isdigit() and isinstance(e, dict) for k in e if k.startswith("zzup.")})
print("zzup keys:", keys, " others:", list(alt))
for k in keys:
    for grp, isx in (("SZ", lambda s: int(s) < 600000), ("SH", lambda s: int(s) >= 600000)):
        sids = [s for s in A if s.isdigit() and isx(s) and isinstance(A[s], dict) and k in A[s] and s in B and k in B[s]]
        same = sum(1 for s in sids if np.allclose(v(A[s][k]), v(B[s][k]), rtol=1e-9, atol=0, equal_nan=True))
        rel = [np.nanmax(np.abs(v(A[s][k]) - v(B[s][k])) / np.maximum(np.abs(v(A[s][k])), 1e-12)) for s in sids]
        eq = {nm: sum(1 for s in sids if s in M and k in M[s] and v(M[s][k]).shape == v(A[s][k]).shape and np.allclose(v(M[s][k]), v(A[s][k]), rtol=1e-9, atol=0, equal_nan=True)) for nm, M in alt.items()}
        print(f"{k:12s} {grp} n={len(sids)} 224==ours {same} relp50 {np.nanmedian(rel):.3g} relmax {np.nanmax(rel) if rel else 0:.3g} | 224 equals: {eq}")
s0 = next(s for s in A if s.isdigit() and int(s) < 600000 and isinstance(A[s], dict) and keys and keys[0] in A[s])
for k in keys: print("sample", s0, k, "224:", str(A[s0].get(k))[:90], "ours:", str(B[s0].get(k))[:90])
