#!/bin/bash
F=/work/gt79x/ff43; O=/work/status/raw/xj
bash $F/zzrun.sh za SZ rm 74 > $O/za.log 2>&1 & sleep 60
bash $F/zzrun.sh zb SZ zero 50 > $O/zb.log 2>&1 & sleep 60
bash $F/zzrun.sh zc SH rm 26 > $O/zc.log 2>&1 &
wait; echo alldone >> $O/zc.log
