"""Backs: TWE. Lake rows of day D whose exchange time of day is after a cut, per file: 15:00:00, 15:02:30, 15:05, 15:10, max.
Every integer column whose values look like epoch ns (> 1e17) is tried. usage: late_ev.py <lake> <D>"""
import glob, sys, duckdb
L, D = sys.argv[1], sys.argv[2]; con = duckdb.connect(); con.sql("SET threads=8")
cuts = [54000, 54150, 54300, 54600]
for p in sorted(glob.glob(f"{L}/*/*/*/day={D}/*.parquet") + glob.glob(f"{L}/*/*/day={D}/*.parquet")):
    cols = [(r[0], r[1]) for r in con.sql(f"DESCRIBE SELECT * FROM '{p}'").fetchall()]
    tc = [c for c, t in cols if ("Time" in c or c.endswith("_ns") or c.startswith("local_")) and t in ("BIGINT", "UBIGINT", "HUGEINT")]
    n = con.sql(f"SELECT count(*) FROM '{p}'").fetchone()[0]
    for c in tc:
        tod = f"((\"{c}\" // 1000000000) + 28800) % 86400"
        q = ", ".join(f"count(*) FILTER (WHERE {tod} >= {k} AND \"{c}\" > 1e17)" for k in cuts)
        r = con.sql(f"SELECT {q}, max({tod}) FILTER (WHERE \"{c}\" > 1e17) FROM '{p}'").fetchone()
        mx = r[-1]; mxs = f"{mx // 3600:02d}:{mx % 3600 // 60:02d}:{mx % 60:02d}" if mx is not None else "-"
        print(f"{p.replace(L, '')[:70]:70s} {c:22s} n {n:>11d} >=15:00 {r[0]:>8d} >=15:02:30 {r[1]:>8d} >=15:05 {r[2]:>7d} >=15:10 {r[3]:>6d} max {mxs}")
