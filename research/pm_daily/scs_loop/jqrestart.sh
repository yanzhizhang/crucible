#!/bin/bash
# Restart the jobq runner on the new jobq.py with an --on-end hook; running jobs are adopted (SIGTERM only stops the loop).
P=$(pgrep -f "research/jobq.py run" | head -1); [ -n "$P" ] || { echo "no runner"; exit 1; }
ARGS=$(tr '\0' ' ' < /proc/$P/cmdline); CWD=$(readlink /proc/$P/cwd); LOG=$(readlink /proc/$P/fd/1)
echo "old pid $P cwd $CWD log $LOG"; echo "old args: $ARGS"
md5sum /work/crucible/research/jobq.py | cut -c1-12
kill -TERM $P; for i in $(seq 60); do kill -0 $P 2>/dev/null || break; sleep 1; done; kill -0 $P 2>/dev/null && { echo "runner still alive"; exit 1; }
HT=$(awk "/HugePages_Total/{t=\$2}/Hugepagesize/{s=\$2}END{print t*s/1048576}" /proc/meminfo); MT=$(awk "/MemTotal/{print \$2/1048576}" /proc/meminfo); MB=$(awk -v m=$MT -v h=$HT "BEGIN{printf \"%d\", 0.9*(m-h)}"); echo "mem total $MT GiB hugepages $HT GiB -> budget $MB"; NEW=$(echo "$ARGS" | sed -E -e "s/ --on-end .*//" -e "s/--cores-budget [0-9]+/--cores-budget 84/" -e "s/--mem-budget [0-9]+/--mem-budget $MB/")
cd $CWD && setsid nohup taskset -c 8-95 $NEW --on-end 'echo "$(date +%T) $JOBQ_STATE $JOBQ_NAME rc=$JOBQ_RC ${JOBQ_MIN}min" >> /work/status/jobq_ends.log' >> $LOG 2>&1 < /dev/null &
sleep 5; pgrep -af "research/jobq.py run" | cut -c1-200; tail -6 $LOG | cut -c1-160
