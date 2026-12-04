#!/usr/bin/env bash
# run inside `unshare -rn` (a new user + net namespace: no route out; root on 97 lacks CAP_NET_ADMIN, so a plain `unshare -n`
# cannot bring lo up). lo up, chrono's address from ./signal.json put on lo, a sink accepting PM's signal connection, then the
# command. usage (from the exec dir): unshare -rn pm_sandbox.sh <run dir> <command...>
set -u; R=$1; shift
read IP PORT < <(/opt/anaconda3/envs/crucible/bin/python -c "import json; c = json.load(open('signal.json')); print(c['address'], c['port'])")
/usr/sbin/ip link set lo up || { echo "pm_sandbox: cannot bring lo up (run under unshare -rn)" >&2; exit 3; }
case $IP in 127.*) ;; *) /usr/sbin/ip addr add $IP/32 dev lo || exit 3 ;; esac
rm -f $R/chrono_sink.bin $R/chrono_sink.log
/opt/anaconda3/envs/crucible/bin/python /work/pmrun/dc/chrono_sink.py --ip $IP --port $PORT --out $R/chrono_sink.bin --log $R/chrono_sink.log &
S=$!; sleep 1
/opt/anaconda3/envs/crucible/bin/python -c "import socket; socket.create_connection(('$IP', $PORT), 2).close()" \
  || { echo "pm_sandbox: sink not reachable on $IP:$PORT" >&2; kill $S; exit 3; }
"$@"; rc=$?
kill $S; wait $S 2>/dev/null
exit $rc
