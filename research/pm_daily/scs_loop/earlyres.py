"""Backs: TWE / TW early results. (1) per feed and day, the TWE end state vs 224's next-day sod (twe_split tsvs): mean over keys of the
share of stocks within 1e-6, all / SH / SZ, and the zzup keys' mean per exchange; worst 5 terms on the latest common day.
usage: earlyres.py"""
import glob, os, polars as pl
feeds = ("xtp", "datayes"); res = {}
for f in feeds:
    for p in sorted(glob.glob(f"/work/twe/{f}/cmp/2026????_all.tsv")):
        d = os.path.basename(p)[:8]; row = {}
        for ex in ("all", "SH", "SZ"):
            q = p.replace("_all.tsv", f"_{ex}.tsv")
            if not os.path.exists(q): continue
            t = pl.read_csv(q, separator="\t"); row[ex] = t["within_1e6"].mean()
            if ex != "all":
                z = t.filter(pl.col("key").str.starts_with("zzup.")); row["zzup" + ex] = z["within_1e6"].mean() if z.height else None
        res[(f, d)] = row
days = sorted({d for _, d in res})
print("day      | xtp all  SH    SZ    zzupSH zzupSZ | datayes all SH    SZ    zzupSH zzupSZ")
fm = lambda v: f"{v:.3f}" if isinstance(v, float) else "  -  "
for d in days:
    print(d, "|", " ".join(fm(res.get((f, d), {}).get(k)) for k in ("all", "SH", "SZ", "zzupSH", "zzupSZ") for f in ("xtp",)), "|",
          " ".join(fm(res.get(("datayes", d), {}).get(k)) for k in ("all", "SH", "SZ", "zzupSH", "zzupSZ")))
common = [d for d in days if ("xtp", d) in res and ("datayes", d) in res]
if common:
    last = common[-1]
    for f in feeds:
        t = pl.read_csv(f"/work/twe/{f}/cmp/{last}_all.tsv", separator="\t").with_columns(pl.col("key").str.split(".").list.first().alias("term"))
        w = t.group_by("term").agg(pl.len().alias("keys"), pl.col("within_1e6").mean().alias("e6"), pl.col("exact").mean().alias("ex")).sort("e6").head(5)
        print(f"{f} worst terms on {last}: " + "; ".join(f"{r['term']} keys {r['keys']} 1e-6 {r['e6']:.3f} exact {r['ex']:.3f}" for r in w.iter_rows(named=True)))
