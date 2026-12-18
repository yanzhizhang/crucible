"""Backs: docs/specs/SAMPLERS.md ZZAL (cage on / off). Runs on 22 (XTP lake + SCS dailies under /work).
Score ZZAL an/bn and ZZHL n against l3bk2 output (cage 0 and 1)."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]
con = duckdb.connect()
def score(B, fam, field, cands):
    con.sql(f"CREATE OR REPLACE TEMP TABLE j AS SELECT b.*, CASE WHEN b.sid >= 600000 THEN 'SH' ELSE 'SZ' END m, s.{field} y FROM '{R}/{fam}/{D}/sampler.parquet' s JOIN '{B}' b ON CAST(s.sid AS BIGINT) = b.sid AND CAST(round(s.rec_epoch*1000) AS BIGINT) = b.L WHERE NOT isnan(s.{field})")
    for nm, e in cands.items():
        r = con.sql(f"""SELECT m, count(*), round(avg(CASE WHEN y = {e} THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(y - ({e})) <= 1e-6 * greatest(abs(y), 1e-9) THEN 1 ELSE 0 END), 4),
            round(avg(CASE WHEN abs(y - ({e})) <= 1e-3 * greatest(abs(y), 1e-9) THEN 1 ELSE 0 END), 4), round(median(y / nullif({e}, 0)), 6) FROM j GROUP BY 1 ORDER BY 1""").fetchall()
        print(f"{fam}.{field} ~ {nm}: " + " | ".join(f"{x[0]} n{x[1]} ex {x[2]} 1e-6 {x[3]} 1e-3 {x[4]} r50 {x[5]}" for x in r), flush=True)
for c in (0, 1):
    B = f"/work/gt79x/E/c/l3bk/{D}_r{c}.parquet"; print("cage", c)
    score(B, "ZZAL", "an", {"apq": "apq", "apq+held": "apq + apqh"}); score(B, "ZZAL", "bn", {"bpq": "bpq", "bpq+held": "bpq + bpqh"})
    score(B, "ZZHL", "n", {"bn": "bn", "an": "an", "bn+held": "bn + bnh", "blv": "blv"})
