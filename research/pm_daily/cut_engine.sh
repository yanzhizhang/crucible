#!/usr/bin/env bash
# cut_engine.sh <tag> <D> <HHMMSS> ... : the engine on day D stopped at each cut time (run_cpp --stop = local seconds of day),
# state vs PM's dump of the same cut (/work/pmrun/cut/<D>/<HHMMSS>/dump_end.jz, cut_day.sh) -> /work/gradeloop/cut_<tag>/<HHMMSS>/
# state.tsv (eng_vs_jz). Inputs = D's row of /work/gradeloop/days.tsv (as grade_loop.sh). Cuts run in parallel.
set -u; PY=/opt/anaconda3/envs/crucible/bin/python; W=/work/crucible_data; G=/work/gradeloop; T=$1; D=$2; shift 2; cd /work/crucible
IFS=$'\t' read -r _ IN SP U _ _ _ < <(grep -P "^$D\t" $G/days.tsv) || { echo "no $D in days.tsv"; exit 1; }
echo "== cut_$T $D $(date +%T) | tree md5 $(find research/engine/cpp -name '*.?pp' -type f | sort | xargs cat | md5sum | cut -c1-12)"
for C in "$@"; do
  ( O=$G/cut_$T/$C; rm -rf $O; mkdir -p $O; S=$((10#${C:0:2} * 3600 + 10#${C:2:2} * 60 + 10#${C:4:2}))
    env CRUCIBLE_UNHOLD=1 CRUCIBLE_RUNTIME_CONSTS=$W/private/runtime_consts.tsv $PY research/engine/run_cpp.py --date $D --universe pm:$U \
      --prev $U $IN --lake /work/tickaudit_lake --sod-prod $SP --matrix $W/prod_models/lgb_fn_v1_209_cte.csv --out $O --work $O/work \
      --threads 8 --stop $S > $O/engine.log 2>&1; e=$?; rm -rf $O/work
    $PY research/engine/eng_vs_jz.py --engine $O/engine_$D.json.gz --jz /work/pmrun/cut/$D/$C/dump_end.jz --tsv $O/state.tsv > $O/state.log 2>&1
    echo "$C stop $S engine rc=$e state rc=$?" ) &
  sleep 2
done
wait; echo CUTENG_DONE $T $(date +%T)
