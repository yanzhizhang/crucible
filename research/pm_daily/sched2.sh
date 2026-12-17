# status scheduler (cron stand-in kept under /work): nightly for today at 21:00 and 23:00, for the previous trading day (DataYes calendar) at 07:00;
# QD start-of-day input snapshot at 09:20 (qdsnap.sh snap, skips non-trading days) and its rewrite check at 21:00 (qdsnap.sh check).
# One slot fires once (stamp file). Low priority. Stop: kill this loop's pid (logged in status/log/sched.pid).
S=/work/status; F=/work/gt79x/ff43; mkdir -p $S/log $S/.stamps; echo $$ > $S/log/sched.pid
while :; do hm=$(date +%H%M); t=$(date +%Y%m%d)
  case $hm in 210[0-9]|230[0-9]) D=$t;; 070[0-9]) D=$(ls /mnt/TickDataRepo/DataYesSharesL2 | grep -oE "^2026[0-9]{4}" | sort -u | awk -v d=$t '$1<d' | tail -1);; 092[0-9]) D=$t;; *) D="";; esac
  if [ -n "$D" ] && [ ! -e $S/.stamps/$t-${hm:0:2} ]; then touch $S/.stamps/$t-${hm:0:2}
    if [ "${hm:0:2}" = 09 ]; then nice -n 15 bash $F/qdsnap.sh snap $D >> $S/log/qdsnap.log 2>&1 &
    else { [ "${hm:0:2}" = 21 ] && bash $F/qdsnap.sh check $D >> $S/log/qdsnap.log 2>&1; nice -n 15 ionice -c3 bash $F/nightly.sh $D; } >> $S/log/nightly_$D.log 2>&1 &
    fi
  fi; sleep 120
done
