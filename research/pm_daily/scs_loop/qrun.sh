#!/bin/bash
# Backs: SZ open offset, buffer-reuse question. pmhost's default --mode direct hands PM each record and refills ONE md_buf for
# the next without waiting for PM; --mode queue waits for StockMDProcessed per record. Replay 1207 and 1203 in queue mode
# (XTP lake, same lake_rings args as seedrun.sh), then per exchange c(t) vs 224 (ctprof.py, against the direct-mode xj run
# too) and the ZZUP .t match share of the day-end dump against 224's next sod.
set -u; F=/work/gt79x/ff43; PY=/opt/anaconda3/envs/crucible/bin/python; O=/work/status/raw/qrun.txt; SOD=/work/pm_ref/224/prodfiles/h/HS300/sod/p1_intrading_dcp
for DP in 20261207:20261204:20261208 20261203:20261202:20261204; do
  T=${DP%%:*}; r=${DP#*:}; P=${r%%:*}; N=${r##*:}; R=/work/pmrun/ph/${T}xq
  echo "$(date +%T) $T xq start" >> $O
  bash $F/phday.sh stage $T $P xq >/dev/null 2>&1
  ( cd /work/crucible; LAKE=/work/tickaudit_lake_xtp PMHOST=/work/pmhost/build_fdca9e6/pmhost PMHOST_ARGS="--cpu-base 98 --mode queue" bash research/pm_daily/pmhost/run_day.sh $R $T $R/sids.txt -- \
    --index 399300.SZ,399905.SZ,000300.SH --snap-source xtp --local-source xtp --local-floor-ns 1000000 > $R/run_day.out 2>&1; echo "rc=$?" >> $R/run_day.out )
  find $R -type f -name "*buffer*" -delete 2>/dev/null
  echo "$(date +%T) $T xq done $(tail -1 $R/run_day.out)" >> $O
  $PY $F/ctprof.py $T "xq_queue=$R/exec/alpha.parquet" "xj_direct=/work/pmrun/ph/${T}xj/exec/alpha.parquet" >> $O 2>&1
  for V in xq xj; do
    $PY - /work/pmrun/ph/${T}$V/dump_end.jz $SOD/$N.jz $V >> $O 2>&1 <<'PYEOF'
import gzip, json, sys
ld = lambda p: (lambda d: d.get("stocks", d) if isinstance(d, dict) else d)(json.load(gzip.open(p)))
def t(v):
    def walk(x, pre=""):
        if isinstance(x, dict):
            for k, y in x.items(): yield from walk(y, f"{pre}.{k}" if pre else k)
        elif isinstance(x, (int, float)) and not isinstance(x, bool): yield pre, float(x)
    return {k: x for k, x in walk(v) if k.lower().endswith("zzup.pf.t")}
P, Q = ld(sys.argv[1]), ld(sys.argv[2])
for ex, f in (("SZ", lambda s: s < 600000), ("SH", lambda s: s >= 600000)):
    ss = [s for s in Q if str(s).isdigit() and f(int(s)) and s in P]
    ok = sum(1 for s in ss if t(P[s]) and t(Q[s]) and abs(list(t(P[s]).values())[0] - list(t(Q[s]).values())[0]) < 0.01)
    print(f"  {sys.argv[3]} day-end zzup.pf.t within 10 ms of 224: {ex} {ok}/{len(ss)}")
PYEOF
  done
done; echo "$(date +%T) done qrun ($O)" >> /work/status/jobq_ends.log
