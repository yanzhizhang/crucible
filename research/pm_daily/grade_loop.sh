#!/usr/bin/env bash
# grade loop: gl.sh <tag> [day ...]  -- engine on every day of /work/gradeloop/days.tsv (or the given days) in parallel at the installed
# tree, grade vs PM's capture, state vs the answer .jz; then gl_cmp.py: per-day totals, columns whose exact moved > 1e-3 vs the
# previous tag, state grade per term. days.tsv: D <tab> input (--rings a,b | --events-from dir) <tab> sod-prod dir <tab> seed .jz <tab>
# capture.bin <tab> alpha.parquet <tab> answer .jz (or -)
# GL_SAVE_EVENTS=<dir>: also save each day's events.bin / levels.bin to <dir>/<D> (run_cpp --save-events); GL_DAYS=<file>: another
# days list, e.g. one whose input is --events-from <dir>/<D>, which skips the ~64 s ring export of every run
set -u; PY=/opt/anaconda3/envs/crucible/bin/python; W=/work/crucible_data; G=/work/gradeloop; T=$1; shift; mkdir -p $G/$T; cd ${GL_ROOT:-/work/crucible}
want=" $* "; echo "== $T $(date +%T) | src md5 $(cd research/engine && $PY -c 'import run_cpp as r; print(r.src_hash(r.engine_srcs())[:12])')"
one() {
  local D=$1 IN=$2 SP=$3 U=$4 CAP=$5 AL=$6 ANS=$7 O=$G/$T/$1; rm -rf $O; mkdir -p $O
  env CRUCIBLE_UNHOLD=1 CRUCIBLE_RUNTIME_CONSTS=$W/private/runtime_consts.tsv $PY research/engine/run_cpp.py --date $D --universe pm:$U --prev $U \
    $IN --lake /work/tickaudit_lake --sod-prod $SP --matrix $W/prod_models/lgb_fn_v1_209_cte.csv --out $O --work $O/work --threads ${GL_THREADS:-16} \
    --write-matrix ${GL_SAVE_EVENTS:+--save-events $GL_SAVE_EVENTS/$D} > $O/engine.log 2>&1; local e=$?; rm -rf $O/work
  $PY research/pm_capture/grade.py --capture $CAP --alpha $AL --matrix $O/matrix_$D.parquet --date $D --out $O/grade > $O/grade.log 2>&1; local g=$?
  local s=-; if [ "$ANS" != - ] && [ -s "$ANS" ]; then $PY research/engine/eng_vs_jz.py --engine $O/engine_$D.json.gz --jz $ANS --tsv $O/state.tsv > $O/state.log 2>&1; s=$?; fi
  echo "$D engine rc=$e grade rc=$g state rc=$s"; rm -f $O/engine_$D.json.gz.keep
}
# build once (engine + ring_export), then every day at once
(cd research/engine && $PY -c "import run_cpp as r; r.ensure_binary(); r.ensure_ring_export()") || exit 1
while IFS=$'\t' read -r D IN SP U CAP AL ANS; do
  case "$D" in \#*|"") continue;; esac; [ "$want" = "  " ] || [[ "$want" == *" $D "* ]] || continue
  one "$D" "$IN" "$SP" "$U" "$CAP" "$AL" "$ANS" & sleep 3
done < ${GL_DAYS:-$G/days.tsv}; wait
$PY ${GL_ROOT:-/work/crucible}/research/pm_daily/grade_loop_cmp.py $G $T | tee $G/$T/summary.txt; echo GL_DONE $T $(date +%T)
