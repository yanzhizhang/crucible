"""Backs: docs/specs/SAMPLERS.md ZZHL (sampling grids). Runs on 22 (XTP lake + SCS dailies under /work).
ZZHL n = day-so-far mean of the resting bid order count, sampled at SCS's own ZZHL rows (book read at the last snapshot)."""
import sys, duckdb
R = "/work/pm_ref/23/scs_hstats_r/HS300"; D = sys.argv[1]
con = duckdb.connect()
con.sql(f"""CREATE TEMP TABLE j AS SELECT b.*, b.sid, b.L, b.bn c, b.an ca, s.n y, CASE WHEN b.sid >= 600000 THEN 'SH' ELSE 'SZ' END m,
    row_number() OVER (PARTITION BY b.sid ORDER BY b.L) k, strftime(make_timestamp(b.L * 1000) + INTERVAL 8 HOUR, '%H:%M:%S') t
    FROM '{R}/ZZHL/{D}/sampler.parquet' s JOIN '/work/gt79x/E/c/l3bk/{D}_r0.parquet' b ON CAST(s.sid AS BIGINT) = b.sid AND CAST(round(s.rec_epoch*1000) AS BIGINT) = b.L""")
print("first rows:", con.sql("SELECT k, t, c, y FROM j WHERE sid = 600000 ORDER BY k LIMIT 5").fetchall())
print("rows at/around noon:", con.sql("SELECT k, t FROM j WHERE sid = 600000 AND t BETWEEN '11:28' AND '13:03' ORDER BY k").fetchall())
def sc(nm, e):
    r = con.sql(f"""SELECT m, count(*), round(avg(CASE WHEN y = e THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(y - e) <= 1e-9 * y THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(y - e) <= 1e-3 * y THEN 1 ELSE 0 END), 4), round(median(y / e), 6)
        FROM (SELECT *, {e} e FROM j) WHERE e IS NOT NULL GROUP BY 1 ORDER BY 1""").fetchall()
    print(nm, " | ".join(f"{x[0]} n{x[1]} ex {x[2]} 1e-9 {x[3]} 1e-3 {x[4]} r50 {x[5]}" for x in r), flush=True)
W = "OVER (PARTITION BY sid ORDER BY L ROWS BETWEEN UNBOUNDED PRECEDING AND {} PRECEDING)"
sc("cummean incl current", "avg(c) " + W.format(0).replace("0 PRECEDING", "CURRENT ROW"))
sc("cummean excl current", "avg(c) " + W.format(1))
sc("cummean bid+ask incl", "avg(c + ca) " + W.format(0).replace("0 PRECEDING", "CURRENT ROW"))
sc("instant", "c")
for v in ("bn_s0", "bn_s925", "bn_s926", "bn_s930", "bn_s930nl", "ev925", "ev930"): sc("per-snapshot/event mean " + v, v)
con.sql("CREATE OR REPLACE TEMP TABLE x AS SELECT *, round(k * y - (k - 1) * coalesce(lag(y) OVER (PARTITION BY sid ORDER BY L), 0)) xi FROM j")
print("implied instant count x vs ours c (exact / |d|<=1 / |d|<=1%):", con.sql("SELECT m, count(*), round(avg(CASE WHEN xi = c THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(xi - c) <= 1 THEN 1 ELSE 0 END), 4), round(avg(CASE WHEN abs(xi - c) <= .01 * c THEN 1 ELSE 0 END), 4), round(median(xi - c), 2) FROM x GROUP BY 1 ORDER BY 1").fetchall())
print("  by hour:", con.sql("SELECT m, substr(t, 1, 2) h, round(avg(CASE WHEN xi = c THEN 1 ELSE 0 END), 3), round(median(xi - c), 1) FROM x GROUP BY ALL ORDER BY 1, 2").fetchall())
print("  sample 600000:", con.sql("SELECT t, c, xi FROM x WHERE sid = 600000 ORDER BY L LIMIT 14").fetchall())
print("  x vs our count at other read points: ask side", con.sql("SELECT m, round(avg(CASE WHEN xi = ca THEN 1 ELSE 0 END), 4) FROM x GROUP BY 1").fetchall())
