#!/bin/bash
# Backs: ZZUP SZ offset by key / board. zzupkeys.py for both TWE worlds, end of D vs 224 sod/<D+1>, around the 12-06 regeneration.
PY=/opt/anaconda3/envs/crucible/bin/python; SOD=/work/pm_ref/224/prodfiles/h/HS300/sod/p1_intrading_dcp; O=${OUT:-/work/status/raw/zzupk.txt}; : > $O
for p in ${PAIRS:-20261202:20261203 20261203:20261204 20261204:20261207 20261207:20261208 20261208:20261209 20261215:20261216 20261216:20261217}; do
  D=${p%:*}; N=${p#*:}
  for F in xtp datayes; do E=$(find /work/twe/$F -name "engine_$D.json.gz" 2>/dev/null | head -1)
    [ -n "$E" ] && [ -e $SOD/$N.jz ] && taskset -c 30 $PY /work/gt79x/ff43/zzupkeys.py $E $SOD/$N.jz "$F end $D vs 224 sod $N" >> $O 2>&1 || echo "== $F $D: missing ($E / $N.jz)" >> $O; done
done; echo "$(date +%T) done zzupk ($O)" >> /work/status/jobq_ends.log
