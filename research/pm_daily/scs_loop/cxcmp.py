"""Backs: SZ cancel-side fix. Two grade dirs (grade.py output): every column whose exact or close share moved, and the zzbo /
zzho columns in full. usage: cxcmp.py <before grade dir> <after grade dir>"""
import glob, sys, polars as pl
def ld(d):
    f = sorted(glob.glob(f"{d}/grade_*.tsv"))[0]
    return f, pl.read_csv(f, separator="\t", infer_schema_length=0)
fa, A = ld(sys.argv[1]); fb, B = ld(sys.argv[2])
key = A.columns[0]; num = [c for c in A.columns if c in ("exact", "close", "pearson", "median_abs", "max_abs")]
print(f"== {fa.split('/')[-1]}: key {key}, cols {A.columns}")
j = A.join(B, on=key, suffix="_after", how="full", coalesce=True)
f = lambda c: pl.col(c).cast(pl.Float64, strict=False)
mv = j.filter(pl.any_horizontal([(f(c) - f(c + "_after")).abs() > 1e-6 for c in ("exact", "close") if c in A.columns]))
print(f"columns moved: {mv.height}")
for r in mv.iter_rows(named=True):
    print("  " + str(r[key])[:40] + " " + " ".join(f"{c} {r.get(c)} -> {r.get(c + '_after')}" for c in num))
z = j.filter(pl.col(key).str.to_lowercase().str.contains("zzbo|zzho"))
print("zzbo / zzho columns:")
for r in z.iter_rows(named=True):
    print("  " + str(r[key])[:40] + " " + " ".join(f"{c} {r.get(c)} -> {r.get(c + '_after')}" for c in num))
