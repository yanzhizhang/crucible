"""Backs: docs/specs/SAMPLERS.md (oracle search of ZZWA, ZZSQ, ZZDS fields over snapshot columns). Runs on 22.
Oracle value test: per SCS row, the XTP snapshot as of src_epoch (exchange ms <=, last received); search every numeric
snapshot column x scale for exact / 1e-9 matches of each field."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; X = "/work/tickaudit_lake_xtp/merged"; D = sys.argv[1]
con = duckdb.connect(); con.sql("SET threads=24"); con.sql("SET memory_limit='120GB'")
FAMS = [(f, tuple(c for c, *_ in duckdb.sql(f"DESCRIBE SELECT * FROM '{R}/{f}/{D}/sampler.parquet'").fetchall() if c not in ("sid", "date", "src_epoch", "rec_epoch"))) for f in ("ZZWA", "ZZSQ", "ZZDS")]
print(FAMS)
q = lambda x: chr(34) + x + chr(34)
SC = (1, 1e2, 1e-2, 1e-3, 1e-4, 1e-5, 1e-6, 1e-7)
for mkt, st, cond in (("SZ", "XSHE/szse_snap", "sid < 600000"), ("SH", "XSHG/sse_snap", "sid >= 600000")):
    src = f"'{X}/{st}/day={D}/data.parquet'"
    cols = [c for c, t, *_ in con.sql(f"DESCRIBE SELECT * FROM {src}").fetchall() if t in ("BIGINT", "INTEGER", "DOUBLE", "UBIGINT", "UINTEGER", "HUGEINT", "SMALLINT") and c not in ("securityId", "first_local_ns", "local_xtp", "timeNs", "n_src", "present_mask", "wrong_mask", "channel")]
    con.sql(f"CREATE OR REPLACE TEMP TABLE sn AS SELECT securityId sid, timeNs // 1000000 ems, first_local_ns lns, {', '.join(cols)} FROM {src}")
    for fam, fields in FAMS:
        con.sql(f"CREATE OR REPLACE TEMP TABLE s AS SELECT CAST(sid AS BIGINT) sid, CAST(round(src_epoch*1000) AS BIGINT) sms, {', '.join(chr(34) + x + chr(34) for x in fields)} FROM '{R}/{fam}/{D}/sampler.parquet' WHERE {cond}")
        con.sql("CREATE OR REPLACE TEMP TABLE j AS SELECT s.*, sn.* EXCLUDE (sid) FROM s ASOF LEFT JOIN (SELECT * FROM sn ORDER BY ems, lns) sn ON s.sid = sn.sid AND s.sms >= sn.ems")
        n = con.sql("SELECT count(*), count(ems), avg(CASE WHEN ems = sms THEN 1 ELSE 0 END) FROM j").fetchone()
        for f in fields:
            best = []
            for c in cols:
                for k in SC:
                    r = con.sql(f"SELECT avg(CASE WHEN {q(f)} = CAST({c} AS DOUBLE)*{k} THEN 1 ELSE 0 END), avg(CASE WHEN abs({q(f)} - CAST({c} AS DOUBLE)*{k}) <= 1e-9*greatest(abs({q(f)}),1) THEN 1 ELSE 0 END) FROM j WHERE NOT isnan({q(f)})").fetchone()
                    if r[1] and r[1] > .02 or (r[0] and r[0] > .02): best.append((round(r[1], 4), round(r[0], 4), c, k))
            best.sort(reverse=True)
            print(f"{D} {mkt} {fam}.{f}: rows {n[0]} snap {n[1]} (src==snap ems {n[2]:.3f}) best {best[:3]}", flush=True)
