#!/bin/bash
# Backs: TW finish log. Every 60 s, turns finished TW units into lines of /work/status/jobq_ends.log (the jobq end log):
# "<time> done tw/<feed> <D> <min>" per chain day (or "FAIL"), "<time> done tw2/<feed> <what>" per step-2 feed end / table roll.
E=/work/status/jobq_ends.log; SEEN=/work/tw/ends.seen; touch $SEEN
while true; do
  for F in xtp datayes; do
    [ -s /work/tw/$F/chain.log ] && awk -v f=$F '
      function m(a,b){split(a,x,":");split(b,y,":");return int(((y[1]*3600+y[2]*60+y[3])-(x[1]*3600+x[2]*60+x[3])+86400)%86400/60+.5)}
      $3=="prev"{t[$2]=$1} $3=="done"{print $1" done tw/"f" "$2" "m(t[$2],$1)}
      $3=="NO"||$3=="strip"{print $1" FAIL tw/"f" "$2} /CHAIN_DONE/{print $1" done tw/"f" chain complete"}' /work/tw/$F/chain.log
    [ -s /work/tw/$F/daily/progress.log ] && awk -v f=$F '/ end feed /{print $2" done tw2/"f" daily values "$NF} /build_hstats ok/{print $2" done tw2/"f" tables (build_hstats)"}
      /build_hstats FAIL/{print $2" FAIL tw2/"f" tables (build_hstats)"} / zzsq label /{print $2" done tw2/"f" ZZSQ "$5" of "$7" days"}' /work/tw/$F/daily/progress.log
  done | while IFS= read -r l; do grep -qxF "$l" $SEEN || { echo "$l" >> $SEEN; echo "$l" >> $E; }; done
  sleep 60
done
