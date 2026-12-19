"""Backs: TWE stop-time check. Per exchange: keys whose value moves between the 15:02:30 and the 15:10 stop (v1502 exact < 1), and for
those keys the share within 1e-6 of 224 at 15:02:30 vs at 15:10. usage: stopcmp.py <cmp prefix 1502 vs 224> <1510 vs 224> <1510 vs 1502>"""
import sys, polars as pl
A, B, C = sys.argv[1:4]; out = []
for ex in ("SH", "SZ"):
    r = lambda p: pl.read_csv(f"{p}_{ex}.tsv", separator="\t")
    a, b, c = r(A), r(B), r(C)
    j = c.select("key", pl.col("exact").alias("same")).join(a.select("key", pl.col("within_1e6").alias("e6_1502")), on="key") \
         .join(b.select("key", pl.col("within_1e6").alias("e6_1510")), on="key")
    mv = j.filter(pl.col("same") < 1).with_columns((pl.col("e6_1510") - pl.col("e6_1502")).alias("gain")).sort("gain")
    better, worse = mv.filter(pl.col("gain") > 0.005).height, mv.filter(pl.col("gain") < -0.005).height
    out.append(f"{ex}: keys {j.height}, moved by 15:02:30-15:10 {mv.height}; closer to 224 at 15:10 {better}, further {worse}, "
               f"mean 1e-6 share {mv['e6_1502'].mean() if mv.height else 0:.3f} -> {mv['e6_1510'].mean() if mv.height else 0:.3f}")
    fam = mv.with_columns(pl.col("key").str.split(".").list.first().alias("fam")).group_by("fam").agg(
        pl.len().alias("keys"), pl.col("e6_1502").mean(), pl.col("e6_1510").mean()).sort("keys", descending=True)
    out += [f"   {ex} {x['fam']:<8} keys {x['keys']:>3} 1e-6 {x['e6_1502']:.3f} -> {x['e6_1510']:.3f}" for x in fam.iter_rows(named=True)]
print(" | ".join(out[:1] + [o for o in out[1:] if not o.startswith("   ")]))
print("\n".join(out))
