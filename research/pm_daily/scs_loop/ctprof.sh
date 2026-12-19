#!/bin/bash
# Backs: SZ open-decay offset: TWE engine worlds vs pmhost replays vs 224, c(t) profile per use day.
PY=/opt/anaconda3/envs/crucible/bin/python; G=/work/gt79x/ff43; O=/work/status/raw/ctprof.txt; : > $O
for D in 20261207 20261208 20261215 20261216 20261217; do
  A=("twe_xtp=/work/twe/xtp/alpha/$D.parquet" "twe_datayes=/work/twe/datayes/alpha/$D.parquet")
  for f in $(ls -d /work/pmrun/ph/${D}*/exec/alpha.parquet /work/pmrun/ph/${D}*/alpha_*.parquet 2>/dev/null); do A+=("$(echo $f | cut -d/ -f5-6 | tr / :)=$f"); done
  taskset -c 30 $PY $G/ctprof.py $D "${A[@]}" >> $O 2>&1
done; echo "$(date +%T) done ctprof ($O)" >> /work/status/jobq_ends.log
