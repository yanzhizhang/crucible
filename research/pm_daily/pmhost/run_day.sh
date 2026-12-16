#!/usr/bin/env bash
# One PM day under pmhost, straight from the lake: lake_rings.py --stream feeds two FIFOs, pmhost feeds PM, PM's signal
# goes to chrono_sink over UDS. Nothing of the day is written besides PM's own outputs in <run>/exec.
#   run_day.sh <run dir with exec/> <YYYYMMDD> <sids file> [--tie md|ot] [--signal] [-- <extra lake_rings args>]
# PM's sender (libregression) is chrono_wire's publisher (sht-demo chrono/cpp/chrono_wire/publisher.hpp): type "tcp" =
# connect_tcp(address, port), type "udp" = connect_uds(path) (AF_UNIX stream, no CRC). run_day sets the COPY's
# <run>/exec/signal.json to type "udp", path <run>/sig.sock and need_connect = --signal (default off: with need_connect
# true PM throws std::out_of_range ~12 s in, after a connect over UDS or a refused TCP one alike; alpha.parquet does not
# depend on the signal, the 1208 acceptance ran with it off).
# env: PY (python with duckdb / polars), CRUCIBLE (repo root), LAKE, PMHOST (binary), PMHOST_ARGS (limits etc.)
set -euo pipefail
R=$(readlink -f "$1"); D=$2; SIDS=$(readlink -f "$3"); shift 3
TIE=md; SIGNAL=False; EXTRA=()
while [ $# -gt 0 ]; do
  case $1 in
    --tie) TIE=$2; shift 2 ;;
    --signal) SIGNAL=True; shift ;;
    --) shift; EXTRA=("$@"); break ;;
    *) echo "run_day: unknown arg $1" >&2; exit 2 ;;
  esac
done
PY=${PY:-/opt/anaconda3/envs/crucible/bin/python}
CRUCIBLE=${CRUCIBLE:-/work/crucible}
LAKE=${LAKE:-/work/tickaudit_lake}
PMHOST=${PMHOST:-/work/pmhost/build/pmhost}
# signal over the unix socket only (pmhost's seccomp refuses every AF_INET socket anyway)
"$PY" - "$R/exec/signal.json" "$R/sig.sock" "$SIGNAL" <<'PYEOF'
import json, sys
p, sock, on = sys.argv[1], sys.argv[2], sys.argv[3] == "True"
c = json.load(open(p))
c.update(type="udp", path=sock, need_connect=on)
json.dump(c, open(p, "w"), indent=2)
PYEOF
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
