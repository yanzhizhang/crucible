"""Backs: SZ offset. Per day, how far the lake's snapshots run past the close: per exchange and source, the number of snapshot
rows with exchange time after 15:03 and the latest exchange time. usage: laketail.py <lake root> <day,day,...>"""
import glob, sys, duckdb
con = duckdb.connect()
for d in sys.argv[2].split(","):
    for ex in ("szse_snap", "sse_snap"):
        for p in sorted(glob.glob(f"{sys.argv[1]}/merged/*/{ex}/day={d}/*.parquet")):
            cols = [r[0] for r in con.sql(f"DESCRIBE SELECT * FROM read_parquet('{p}')").fetchall()]
            tc = next((c for c in ("timeNs", "exchTimeNs", "dataTimeNs", "tns", "updateTimeNs", "origTimeNs", "exch_ts", "exchange_ts", "time_ns") if c in cols), None)
            if tc is None: print(d, ex, p, "no time col in", [c for c in cols if "ime" in c][:8]); continue
            q = f"((({tc} // 1000000000) + 28800) % 86400)"
            n, mx = con.sql(f"SELECT count(*) FILTER (WHERE {q} > 54180), max({q}) FROM read_parquet('{p}')").fetchone()
            print(f"{d} {ex} {p.split('/merged/')[1].split('/')[0]}: rows after 15:03 {n}, last {int(mx) // 3600:02d}:{int(mx) // 60 % 60:02d}:{int(mx) % 60:02d} (col {tc})")
