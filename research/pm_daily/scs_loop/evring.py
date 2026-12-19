"""Backs: SZ offset input check. Two events.bin (ring export vs lake export, 120-byte records after a 16-byte header): counts per
(mkt, kind); then per kind, records matched on (sid, s, occurrence #) and every field compared: share differing per field,
median / typical difference, and the first differing records of the named sids. usage: evring.py <ring events.bin> <lake events.bin> <sid,sid,...>"""
import sys, numpy as np, polars as pl
DT = np.dtype([("sid", "<i4"), ("mkt", "<i2"), ("kind", "<i2"), ("t", "<f8"), ("s", "<f8"), ("lsod", "<f8"), ("price", "<f8"), ("f", "<f8", (10,))])
def ld(p):
    raw = np.memmap(p, np.uint8, "r"); n = int(np.frombuffer(bytes(raw[8:16]), np.uint64)[0])
    a = np.frombuffer(bytes(raw[16:16 + n * 120]), DT)
    d = {k: a[k] for k in ("sid", "mkt", "kind", "t", "s", "lsod", "price")}
    for i in range(10): d[f"f{i}"] = a["f"][:, i]
    return pl.DataFrame(d).with_row_index("row")
R, L = ld(sys.argv[1]), ld(sys.argv[2]); show = [int(x) for x in sys.argv[3].split(",")]
ex = pl.when(pl.col("sid") >= 600000).then(pl.lit("SH")).otherwise(pl.lit("SZ")).alias("ex")
c = R.with_columns(ex).group_by("ex", "kind").len().join(L.with_columns(ex).group_by("ex", "kind").len(), on=["ex", "kind"], how="full", suffix="_lake").sort("ex", "kind")
print("counts ring vs lake per (exchange, kind):"); print(c)
F = ["t", "lsod", "price"] + [f"f{i}" for i in range(10)]
for kd in sorted(set(R["kind"].unique().to_list()) | set(L["kind"].unique().to_list())):
    a = R.filter(pl.col("kind") == kd).with_columns(pl.col("row").rank("ordinal").over("sid", "s").alias("occ"))
    b = L.filter(pl.col("kind") == kd).with_columns(pl.col("row").rank("ordinal").over("sid", "s").alias("occ"))
    m = a.join(b, on=["sid", "s", "occ"], suffix="_l").with_columns(ex)
    for e in ("SZ", "SH"):
        x = m.filter(pl.col("ex") == e)
        na = a.filter((pl.col("sid") >= 600000) == (e == "SH")).height; nb = b.filter((pl.col("sid") >= 600000) == (e == "SH")).height
        out = []
        for f in F:
            d = (x[f] - x[f + "_l"]).abs(); nd = int((d > 1e-9 * (x[f + "_l"].abs() + 1)).sum())
            if nd: out.append(f"{f} {nd / max(x.height, 1):.3f} med|d| {d.filter(d > 0).median():.4g}")
        print(f"kind {kd} {e}: ring {na} lake {nb} matched {x.height}; differing: " + ("; ".join(out) or "none"))
    for sid in show:
        x = m.filter(pl.col("sid") == sid)
        bad = x.filter(pl.any_horizontal([(pl.col(f) - pl.col(f + "_l")).abs() > 1e-9 * (pl.col(f + "_l").abs() + 1) for f in F])).head(3)
        ua = a.filter(pl.col("sid") == sid).height - x.height; ub = b.filter(pl.col("sid") == sid).height - x.height
        if bad.height or ua or ub:
            print(f"  sid {sid} kind {kd}: unmatched ring {ua} lake {ub}; first differing:")
            for r in bad.iter_rows(named=True):
                print("    s %.3f | " % r["s"] + " ".join(f"{f} {r[f]:.6g}/{r[f + '_l']:.6g}" for f in F if abs(r[f] - r[f + '_l']) > 1e-9 * (abs(r[f + '_l']) + 1)))
