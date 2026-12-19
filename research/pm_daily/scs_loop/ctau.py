"""Backs: docs/STATUS.md SZB. (1) Fit the SZ offset c(t) (224 - our XTP run, SZ mean) after the open to A*exp(-t/tau)+b on
the trading clock. (3) Kink at 09:40. (2) For every other existing replay of D (pmrun/ph/<D>*/exec/alpha.parquet), the SZ
mean curve of (that run - our xj run): its sd and corr with c(t) -- does any seed/config variant reproduce the curve?
usage: ctau.py <D>"""
import glob, os, sys, numpy as np, polars as pl
from scipy.optimize import curve_fit
D = sys.argv[1]
key = lambda x: x.filter(pl.col("sid") < 600000).select(pl.col("sid").cast(pl.Int64), (pl.col("src_epoch") * 1000).round().cast(pl.Int64).alias("k"), pl.col("alpha").cast(pl.Float64))
base = key(pl.read_parquet(f"/work/pmrun/ph/{D}xj/exec/alpha.parquet"))
def curve(other):
    j = base.join(other, on=["sid", "k"], suffix="_o").with_columns((pl.col("alpha_o") - pl.col("alpha")).alias("r"))
    return j.group_by("k").agg(pl.col("r").mean().alias("c")).sort("k").with_columns((((pl.col("k") // 1000) + 8 * 3600) % 86400).alias("tod"))
c = curve(key(pl.read_parquet(sorted(glob.glob(f"/work/crucible_data/from224/{D}/**/*alpha*.parquet", recursive=True))[0])))
am = c.filter((pl.col("tod") >= 34200) & (pl.col("tod") < 41400))
t = (am["tod"] - 34200).to_numpy().astype(float); y = am["c"].to_numpy()
f = lambda t, A, tau, b: A * np.exp(-t / tau) + b
p, _ = curve_fit(f, t, y, p0=(-2e-4, 600, 0), maxfev=20000); res = y - f(t, *p)
print(f"{D} fit 09:30-11:30: A {p[0]:.3g} tau {p[1]:.0f}s (half-life {p[1] * np.log(2):.0f}s) b {p[2]:.3g} | R2 {1 - res.var() / y.var():.3f}")
for lo in (0, 30, 60):
    m = t >= lo; q, _ = curve_fit(f, t[m], y[m], p0=p, maxfev=20000); print(f"   from 09:30+{lo}s: tau {q[1]:.0f}s A {q[0]:.3g}")
w = lambda a, b: c.filter((pl.col("tod") >= a) & (pl.col("tod") < b))["c"]
print("09:40 kink: mean 09:37-09:40 {:.3g} | 09:40-09:43 {:.3g} | last before {} first after {}".format(w(34620, 34800).mean(), w(34800, 34980).mean(),
      c.filter(pl.col("tod") < 34800).tail(2)["c"].to_list(), c.filter(pl.col("tod") >= 34800).head(2)["c"].to_list()))
dd = np.diff(y); print("largest |dc| in 09:30-11:30 at:", [(f"{int(34200 + t[i + 1]) // 3600:02d}:{(int(34200 + t[i + 1]) % 3600) // 60:02d}:{int(34200 + t[i + 1]) % 60:02d}", f"{dd[i]:.2g}") for i in np.argsort(-np.abs(dd))[:6]])
for d in sorted(glob.glob(f"/work/pmrun/ph/{D}*/exec/alpha.parquet")):
    nm = d.split("/")[4]
    if nm == f"{D}xj": continue
    try: o = curve(key(pl.read_parquet(d)))
    except Exception as e: print("  ", nm, "err", e); continue
    m = o.join(c, on="k", suffix="_224")
    print(f"   run {nm}: sd {o['c'].std():.3g} mean {o['c'].mean():.3g} open(09:30-10:00) {o.filter(pl.col('tod') < 36000)['c'].mean():.3g} | corr with c224 {m.select(pl.corr('c', 'c_224')).item():.3f}")
