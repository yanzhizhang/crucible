#!/usr/bin/env bash
# grade_par.sh <day> <tag>[:ENV=V[,ENV=V...]] ...  -- build the installed tree once, then grade every variant at once
# (one grade_loop.sh per tag, each with its own env). 97 has 384 cores; one grade uses 16 threads for ~5 min, so a
# sweep of N variants takes ~5 min instead of N x 5. Variants must differ only by env: never install files while
# this runs (every grade reads the same binary). Prints GP_DONE when all are graded; tab with tools of your choice.
set -u; PY=/opt/anaconda3/envs/crucible/bin/python; G=/work/gradeloop; D=$1; shift; cd ${GL_ROOT:-/work/crucible}
(cd research/engine && $PY -c "import run_cpp as r; r.ensure_binary(); r.ensure_ring_export()") || exit 1
for spec in "$@"; do
  # pairs split at a comma that starts a new NAME=, so a value may hold commas (CRUCIBLE_ZZSO=ge,mid)
  t=${spec%%:*}; envs=; [ "$t" != "$spec" ] && envs=$(printf %s "${spec#*:}" | sed -E 's/,([A-Z][A-Z0-9_]*=)/ \1/g')
  [ -e $G/$t ] && { echo "tag $t exists, skipped (rerun = overwrite: rm it first)"; continue; }
  (env $envs bash research/pm_daily/grade_loop.sh $t $D > $G/$t.gl.log 2>&1; echo "$t done $(date +%T)") &
  sleep 2
done; wait; echo GP_DONE $(date +%T)
