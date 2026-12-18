"""Backs: docs/specs/SAMPLERS.md ZZAL (summation order, bands). Runs on 22 (XTP lake + SCS dailies under /work).
Score ZZAL an/bn/da/db and ZZHL n against l3bk book variants."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]; B = f"'/work/gt79x/E/c/l3bk/{D}{sys.argv[2] if len(sys.argv) > 2 else ''}.parquet'"
con = duckdb.connect()
con.sql(f"CREATE TEMP TABLE b AS SELECT *, CASE WHEN sid >= 600000 THEN 'SH' ELSE 'SZ' END m, CASE WHEN sid >= 600000 THEN 1e-3 ELSE 1e-4 END ps, CASE WHEN sid >= 600000 THEN 1e-3 ELSE 1e-2 END qs FROM {B}")
def score(fam, field, cands):
    con.sql(f"CREATE OR REPLACE TEMP TABLE j AS SELECT b.*, s.{field} y FROM '{R}/{fam}/{D}/sampler.parquet' s JOIN b ON CAST(s.sid AS BIGINT) = b.sid AND CAST(round(s.rec_epoch*1000) AS BIGINT) = b.L WHERE NOT isnan(s.{field})")
    for nm, e in cands.items():
        r = con.sql(f"""SELECT m, count(*), round(avg(CASE WHEN y = {e} THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(y - ({e})) <= 1e-6 * greatest(abs(y), 1e-9) THEN 1 ELSE 0 END), 4),
            round(avg(CASE WHEN abs(y - ({e})) <= 1e-3 * greatest(abs(y), 1e-9) THEN 1 ELSE 0 END), 4), round(median(y / nullif({e}, 0)), 6) FROM j GROUP BY 1 ORDER BY 1""").fetchall()
        print(f"{fam}.{field} ~ {nm}: " + " | ".join(f"{x[0]} n{x[1]} ex {x[2]} 1e-6 {x[3]} 1e-3 {x[4]} r50 {x[5]}" for x in r), flush=True)
amt = lambda s, t="": {f"pq{t}": f"{s}pq{t} * ps * qs"}
for side, f in (("a", "an"), ("b", "bn")):
    c = {}
    c = {f"{side}pq": f"{side}pq * ps * qs", f"{side}pq_lvb": f"{side}pq_lvb", f"{side}pq_lvw": f"{side}pq_lvw", f"{side}pq_ord": f"{side}pq_ord"}
    score("ZZAL", f, c)
for side, f in (("a", "da"), ("b", "db")):
    c = {}
    for t in ("", "10", "02"):
        w = f"({side}pq{t} / nullif({side}q{t}, 0))"
        for rn, ref in (("last", "last"), ("mid", "(abest + bbest) / 2"), ("own", f"{side}best")):
            c[f"wavg{t}/{rn}-1"] = f"{w} / nullif({ref}, 0) - 1"; c[f"(wavg{t}/{rn}-1)*100"] = f"({w} / nullif({ref}, 0) - 1) * 100"
            c[f"ln(wavg{t}/{rn})*100"] = f"ln({w} / nullif({ref}, 0)) * 100"
    score("ZZAL", f, c)
c = {}
for side in ("b", "a"):
    for t in ("", "_top5", "_top10"): c[f"{side}n{t}"] = f"{side}n{t}"
    for t in ("_untouched", "_partial", "_auct", "_cont"): c[f"{side}n{t}"] = f"{side}n{t}"
score("ZZHL", "n", c)
