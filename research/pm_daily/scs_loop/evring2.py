"""Backs: SZ offset input check, follow-up. For kinds 1-3 of a few sids: the rows of ring and lake that did not match on
(sid, s, occurrence), side by side by occurrence order, and |s ring - s lake| after sorting both by (s, row); for kind 4,
counts per (sid, f1) in each file. usage: evring2.py <ring events.bin> <lake events.bin> <sid,sid,...>"""
import sys, numpy as np, polars as pl
DT = np.dtype([("sid", "<i4"), ("mkt", "<i2"), ("kind", "<i2"), ("t", "<f8"), ("s", "<f8"), ("lsod", "<f8"), ("price", "<f8"), ("f", "<f8", (10,))])
def ld(p, sids):
    raw = np.memmap(p, np.uint8, "r"); n = int(np.frombuffer(bytes(raw[8:16]), np.uint64)[0])
    a = np.frombuffer(raw[16:16 + n * 120], DT)
    a = a[np.isin(a["sid"], sids) | (a["kind"] == 4)]
    d = {k: a[k] for k in ("sid", "kind", "t", "s", "lsod", "price")}
    for i in range(4): d[f"f{i}"] = a["f"][:, i]
    return pl.DataFrame(d).with_row_index("row")
sids = [int(x) for x in sys.argv[3].split(",")]
R, L = ld(sys.argv[1], sids), ld(sys.argv[2], sids)
for sid in sids:
    for kd in (1, 2, 3):
        a = R.filter((pl.col("sid") == sid) & (pl.col("kind") == kd)); b = L.filter((pl.col("sid") == sid) & (pl.col("kind") == kd))
        if not a.height: continue
        sa, sb = np.sort(a["s"].to_numpy()), np.sort(b["s"].to_numpy())
        d = np.abs(sa - sb) if len(sa) == len(sb) else np.array([np.nan])
        frac = lambda x: np.mean(np.abs(x * 1000 - np.round(x * 1000)) > 1e-6)
        print(f"sid {sid} kind {kd}: n {a.height}/{b.height}; sorted |ds| max {np.nanmax(d):.6f} share>0 {np.mean(d > 1e-9):.3f}; "
              f"sub-ms share ring {frac(sa):.3f} lake {frac(sb):.3f}")
        ua = a.join(b, on=["s"], how="anti").head(3); ub = b.join(a, on=["s"], how="anti").head(3)
        for r, l in zip(ua.iter_rows(named=True), ub.iter_rows(named=True)):
            print("   ring s %.6f t %.4f p %.4f f0-3 %s | lake s %.6f t %.4f p %.4f f0-3 %s" % (r["s"], r["t"], r["price"], [r[f"f{i}"] for i in range(4)],
                  l["s"], l["t"], l["price"], [l[f"f{i}"] for i in range(4)]))
for nm, X in (("ring", R), ("lake", L)):
    k = X.filter(pl.col("kind") == 4)
    print(f"{nm} kind 4: n {k.height}, distinct sid {k['sid'].n_unique()}; by f1:",
          k.group_by("f1").agg(pl.len(), pl.col("sid").n_unique().alias("nsid"), pl.col("t").min().alias("tmin")).sort("f1").rows())
