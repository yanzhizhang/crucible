"""Backs: docs/specs/SAMPLERS.md ZZHL (bit-exact arithmetic). Runs on 22 (SCS dailies under /work).
ZZHL n arithmetic: rebuild n_k from SCS's own per-row counts x_k under candidate running-mean formulas; which is bit-exact?"""
import sys, math, numpy as np, polars as pl
from fractions import Fraction
def fma(a, b, c):
    r = Fraction(a) * Fraction(b) + Fraction(c); return float(r)
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]
t = pl.read_parquet(f"{R}/ZZHL/{D}/sampler.parquet").sort("sid", "rec_epoch")
F = {
    "sum/k": lambda x: np.cumsum(x) / np.arange(1, len(x) + 1),
    "a=1/k: (1-a)m+a*x": None, "(1-1/k)m+x/k": None, "fma(a,x,(1-a)m)": None, "fma(1-a,m,a*x)": None, "m+=(x-m)/k": None, "m=m*(k-1)/k+x/k": None, "m=(m*(k-1)+x)/k": None, "m+=(x-m)*(1/k)": None, "m=m+x/k-m/k": None,
}
def run(nm, x):
    if F[nm] is not None: return F[nm](x)
    m = 0.0; out = []
    for k, v in enumerate(x, 1):
        a = 1.0 / k
        if nm == "a=1/k: (1-a)m+a*x": m = (1.0 - a) * m + a * v
        elif nm == "(1-1/k)m+x/k": m = (1.0 - a) * m + v / k
        elif nm == "fma(a,x,(1-a)m)": m = float(np.longdouble(a) * np.longdouble(v) + np.float64((1.0 - a) * m)) if False else fma(a, v, (1.0 - a) * m)
        elif nm == "fma(1-a,m,a*x)": m = fma(1.0 - a, m, a * v)
        elif nm == "m+=(x-m)/k": m += (v - m) / k
        elif nm == "m=m*(k-1)/k+x/k": m = m * (k - 1) / k + v / k
        elif nm == "m=(m*(k-1)+x)/k": m = (m * (k - 1) + v) / k
        elif nm == "m+=(x-m)*(1/k)": m += (v - m) * (1.0 / k)
        elif nm == "m=m+x/k-m/k": m = m + v / k - m / k
        out.append(m)
    return np.array(out)
res = {k: [0, 0] for k in F}
for (sid,), g in t.group_by(["sid"], maintain_order=True):
    y = g["n"].to_numpy(); k = np.arange(1, len(y) + 1)
    x = np.round(k * y - (k - 1) * np.concatenate([[0.0], y[:-1]]))
    for nm in F:
        e = run(nm, x); res[nm][0] += int((e == y).sum()); res[nm][1] += len(y)
for nm, (a, b) in res.items(): print(f"{nm:22s} exact {a}/{b} = {a / b:.4f}")
