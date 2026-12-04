#!/usr/bin/env bash
# run inside `unshare -n` (an empty netns): lo up, chrono's address from ./signal.json put on lo, a sink accepting PM's signal
# connection, then the command. usage (from the exec dir): unshare -n pm_sandbox.sh <run dir> <command...>
set -u; R=$1; shift
read IP PORT < <(/opt/anaconda3/envs/crucible/bin/python -c "import json; c = json.load(open('signal.json')); print(c['address'], c['port'])")
ip link set lo up
case $IP in 127.*) ;; *) ip addr add $IP/32 dev lo ;; esac
rm -f $R/chrono_sink.bin $R/chrono_sink.log
/opt/anaconda3/envs/crucible/bin/python /work/pmrun/dc/chrono_sink.py --ip $IP --port $PORT --out $R/chrono_sink.bin --log $R/chrono_sink.log &
S=$!; sleep 1
"$@"; rc=$?
kill $S; wait $S 2>/dev/null
exit $rc
