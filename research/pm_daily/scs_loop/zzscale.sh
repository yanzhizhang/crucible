#!/bin/bash
# Backs: STATUS SZB ZZUP scale test. Waits for za/zc, then 1207 with SZ zzup .sum keys scaled by (1+d), 3 at a time.
F=/work/gt79x/ff43; O=/work/status/raw/xj
while pgrep -f "20261207z[ac]/stream" > /dev/null; do sleep 30; done
run() { bash $F/zzrun2.sh $1 SZ scale=$2 $3 .sum > $O/$1.log 2>&1; }
run zsm2 -2e-3 74 & sleep 60; run zsm1 -1e-3 50 & sleep 60; run zsm05 -5e-4 26 & wait
run zsp05 5e-4 74 & sleep 60; run zsp1 1e-3 50 & sleep 60; run zsp2 2e-3 26 & wait
for s in zsm2 zsm1 zsm05 zsp05 zsp1 zsp2; do echo "== $s $(grep -E 'SZ z|SH z' $O/$s.log | tr '\n' ' ')"; done > $O/zscale_summary.txt
