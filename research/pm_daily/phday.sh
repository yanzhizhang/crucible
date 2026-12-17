#!/bin/bash
# phday.sh stage <D> <prevD> [suffix]          -> stage /work/pmrun/ph/<D><suffix> with dc_day.sh's own staging lines (DUMPCP=0)
# phday.sh run <D> [cpus|-] [suffix]           -> run_day.sh streaming (optionally under taskset -c cpus), then la.py vs 224 SIG
M=$1; D=$2
if [ $M = stage ]; then
  P1=$3; R=/work/pmrun/ph/$D${4:-}
  sed -n '1,/^echo "sids:/p' /work/crucible/research/pm_daily/dc_day.sh > /work/gt79x/ff43/ph_stage_body.sh
  mkdir -p $R; RDIR=$R DUMPCP=0 bash /work/gt79x/ff43/ph_stage_body.sh $D $P1 lake > $R/stage.log 2>&1
  echo "stage rc=$? $(tail -1 $R/stage.log)"
else
  C=${3:--}; R=/work/pmrun/ph/$D${4:-}; TS=""; [ "$C" != - ] && TS="taskset -c $C"
  command rm -f $R/exec/alpha.parquet; cd /work/crucible
  ( m=0; while sleep 1; do p=$(pgrep -f "lake_rings.py --date $D .*ph/$D${4:-}/" | tr '\n' ',' | sed 's/,$//')
      if [ -z "$p" ]; then [ $m -gt 0 ] && break; continue; fi
      r=$(ps -o rss= -p $p | awk '{s+=$1} END{print s+0}'); [ "$r" -gt $m ] && { m=$r; echo $m > $R/lake_rings_peak_kb.txt; }; done ) &
  MON=$!
  PMHOST=${PMHOST:-/work/pmhost/build_fa2311a/pmhost} $TS bash research/pm_daily/pmhost/run_day.sh $R $D $R/sids.txt -- --index 399300.SZ,399905.SZ,000300.SH > $R/run_day.out 2>&1
  echo "rc=$? cpus=$C" >> $R/run_day.out; kill $MON 2>/dev/null
  /opt/anaconda3/envs/crucible/bin/python /work/gt79x/ff43/la.py $D $R > $R/la.txt 2>&1
  T=${TAG:-run}; command cp -f $R/exec/alpha.parquet $R/alpha_$T.parquet 2>/dev/null; for f in run_day.out pmhost.log la.txt lake_rings_peak_kb.txt; do command cp -f $R/$f $R/${f%.*}_$T.${f##*.}; done
fi
