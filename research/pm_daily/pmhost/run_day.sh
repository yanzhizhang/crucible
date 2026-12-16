#!/usr/bin/env bash
# One PM day under pmhost, straight from the lake: lake_rings.py --stream feeds two FIFOs, pmhost feeds PM, PM's signal
# goes to chrono_sink over UDS. Nothing of the day is written besides PM's own outputs in <run>/exec.
#   run_day.sh <run dir with exec/> <YYYYMMDD> <sids file> [--tie md|ot] [-- <extra lake_rings args>]
# <run>/exec/signal.json must already say type != "tcp" and address = <run>/sig.sock (edit the COPY only).
# env: PY (python with duckdb / polars), CRUCIBLE (repo root), LAKE, PMHOST (binary), PMHOST_ARGS (limits etc.)
set -euo pipefail
R=$(readlink -f "$1"); D=$2; SIDS=$(readlink -f "$3"); shift 3
TIE=md; EXTRA=()
while [ $# -gt 0 ]; do
  case $1 in
    --tie) TIE=$2; shift 2 ;;
    --) shift; EXTRA=("$@"); break ;;
    *) echo "run_day: unknown arg $1" >&2; exit 2 ;;
  esac
done
PY=${PY:-/opt/anaconda3/envs/crucible/bin/python}
CRUCIBLE=${CRUCIBLE:-/work/crucible}
LAKE=${LAKE:-/work/tickaudit_lake}
PMHOST=${PMHOST:-/work/pmhost/build/pmhost}
S=$R/stream; mkdir -p "$S"
for f in md.fifo ot.fifo; do [ -p "$S/$f" ] || { command rm -f "$S/$f"; mkfifo "$S/$f"; }; done

"$PY" "$CRUCIBLE/research/pm_daily/chrono_sink.py" --uds "$R/sig.sock" --out "$R/chrono_sink.bin" --log "$R/chrono_sink.log" &
SINK=$!
"$PY" "$CRUCIBLE/research/engine/lake_rings.py" --date "$D" --lake "$LAKE" --sids "$SIDS" --out "$S" --stream ${EXTRA[@]+"${EXTRA[@]}"} \
  > "$R/lake_rings.log" 2>&1 &
FEED=$!
trap 'kill $SINK $FEED 2>/dev/null || true' EXIT

cd "$R/exec"
rc=0
TZ=Asia/Shanghai LD_LIBRARY_PATH=./lib /usr/bin/time -v "$PMHOST" --md-ring "$S/md.fifo" --ot-ring "$S/ot.fifo" --day "$D" \
  --tie "$TIE" ${PMHOST_ARGS:-} > "$R/pmhost.log" 2>&1 || rc=$?
wait $FEED || echo "run_day: lake_rings exited non-zero" >&2
echo "run_day: pmhost rc=$rc; alpha md5 $(md5sum < "$R/exec/alpha.parquet" 2>/dev/null | cut -c1-32)"
exit $rc
