# nightly <D>: fetch 224 / 23 outputs for D (read-only pulls), build lake + min1 for D, PM exec replay on our lake
# (alpha run without dump, then a dump run for the end-of-day .jz), grade, rebuild STATUS.md, write a short summary.
# Idempotent: each step is skipped when its output exists; missing vendor data = "waiting data", never fail.
set -u; D=${1:-$(date +%Y%m%d)}; S=/work/status; mkdir -p $S/raw $S/log /work/locks
exec 9> /work/locks/status_nightly.lock; flock -n 9 || { echo "$(date +%T) another nightly holds the lock"; exit 0; }
PY=/opt/anaconda3/envs/crucible/bin/python; F=/work/gt79x/ff43; D0=/work/pmrun/dc; ST=$S/raw/state_$D.txt
H4=zhangyanzhi@$(cat $D0/h224.txt); H3=root@$(sed -n 's/.*grep -o "\([^"]*\)" ~\/.ssh\/known_hosts.*/\1/p' $F/pmref.sh | head -1 | tr -d '\\')
S4="ssh -o BatchMode=yes -o ConnectTimeout=20"; S3="ssh -p 60777 -o BatchMode=yes -o ConnectTimeout=20"; X="--exclude=*.json5 --exclude=*.xml --timeout=1800"
say() { echo "$(date '+%F %T') $*"; }; st() { grep -v "^STATE $D $1 " $ST 2>/dev/null > $ST.t; echo "STATE $D $1 $2" >> $ST.t; mv $ST.t $ST; }
say "== nightly $D"
# 1) 224 (read-only)
L=/work/crucible_data/from224/$D; mkdir -p $L
if [ ! -s $L/sig_alpha.parquet ]; then
  if $S4 $H4 "ls /tmp/o/executor/$D/chrono_logs/*.log" > /dev/null 2>&1; then $S4 $H4 "grep -h 'trk SIG' /tmp/o/executor/$D/chrono_logs/*.log" | $PY $F/sigx.py $L/sig_alpha.parquet; else st alpha "waiting 224 run"; fi
fi
rsync -aL $X -e "$S4" $H4:/tmp/o/sig/$D/ /work/pm_ref/224/sig/$D/ > /dev/null 2>&1
for d in h hstats; do rsync -aL $X -e "$S4" $H4:/tmp/data/prodfiles/$d/ /work/pm_ref/224/prodfiles/$d/ 2>&1 | tail -1; done
rsync -aL $X -e "$S4" $H4:/tmp/s/stsfile/ /work/pm_ref/224/stsfile/ 2>&1 | tail -1
z=$($S4 $H4 "md5sum /tmp/zyq/sht-stg-lib/plugins/libcatchRun.so 2>/dev/null" | cut -c1-12); old=$(tail -1 $S/zyq_md5.txt 2>/dev/null | cut -f2)
[ -n "$z" ] && [ "$z" != "$old" ] && { printf "%s\t%s\n" $D $z >> $S/zyq_md5.txt; say "ZYQ plugin md5 changed: ${old:-none} -> $z"; st plugin "changed $z"; }
( cd /work/pm_ref/224 && find . -type f -path "*$D*" -printf "%p\t%s\t%TY-%Tm-%Td %TH:%TM\n" | sort > MANIFEST_$D.tsv; find . -type f -path "*$D*" \( -name "*.jz" -o -name "*alpha*.parquet" \) -print0 | xargs -0 -r md5sum > MD5_$D.txt )
# 2) 23 (read-only)
for p in 1min_src index/1min_src; do mkdir -p /work/pm_ref/23/$p; rsync -aL $X -e "$S3" $H3:/data/share/data/prod/$p/$D.nc /work/pm_ref/23/$p/ > /dev/null 2>&1; done
for d in h hstats; do rsync -aL $X -e "$S3" $H3:/data/share/data/prod/$d/ /work/pm_ref/23/$d/ 2>&1 | tail -1; done
# 2b) param audit (G4, 22 only) + model inventory (G5, read-only on 224 / 23)
C=$(ls -t $D0/*/exec/cfg.json 2>/dev/null | head -1); [ -n "$C" ] && $PY $F/g4.py $C /work/crucible_data/private/runtime_consts.tsv /work/crucible/research/engine $S/raw/g4.tsv
bash $F/g5.sh $D
# 3) lake day (v2m, same cfg as dyr)
if ! ls /mnt/TickDataRepo/DataYesSharesL2 | grep -q "^$D"; then st market "waiting data"; say "DataYes $D not on the NAS yet"; $PY /work/crucible/research/pm_daily/status_report.py; exit 0; fi
if [ ! -e /work/tickaudit_lake/_ready/day=$D.json ]; then
  if pgrep -f "bash ff43/dyr.sh" > /dev/null; then st market "waiting lake (dyr batch running)"; say "dyr running, lake $D deferred"; $PY /work/crucible/research/pm_daily/status_report.py; exit 0; fi
  ( cd /work/tickaudit_main/py && /opt/anaconda3/envs/tickaudit/bin/python -m tickaudit_py pipeline --config ../cfg/local_22u.json5 --bin ../build/v2m/tickaudit/app/tickaudit --out /work/tickaudit_out --lake /work/tickaudit_lake --range $D-$D --jobs 1 --threads 16 ) > $S/log/lake_$D.log 2>&1; say "lake $D rc=$?"
fi
[ -e /work/tickaudit_lake/_ready/day=$D.json ] || { st market "lake build failed, see log/lake_$D.log"; $PY /work/crucible/research/pm_daily/status_report.py; exit 1; }
st market ready
# 3b) XTP lake day (v2m, lkx's cfg local_22x) right after the DataYes day: layer1 grades on XTP rings when it is ready
LX=/work/tickaudit_lake_xtp
if [ ! -e $LX/_ready/day=$D.json ]; then
  ( cd /work/tickaudit_main/py && /opt/anaconda3/envs/tickaudit/bin/python -m tickaudit_py pipeline --config ../cfg/local_22x.json5 --bin ../build/v2m/tickaudit/app/tickaudit --out /work/tickaudit_out_xtp --lake $LX --range $D-$D --jobs 1 --threads 16 ) > $S/log/lakex_$D.log 2>&1; say "lake xtp $D rc=$?"
fi
[ -e $LX/_ready/day=$D.json ] && XR=1 || XR=0
# 4) min1 + compare with PM 1min
O=/work/crucible_data/min1store
[ -s $O/min1/date=$D/stock.parquet ] || ( cd /work/crucible && $PY research/pm_daily/min1_build.py --date $D --out $O --lake /work/tickaudit_lake 2>&1 | tail -1 )
if [ -e /work/pm_ref/23/1min_src/$D.nc ]; then [ -s $S/raw/m1_$D.txt ] || ( cd /work/crucible && $PY $F/m1cmp.py $D /work/tickaudit_lake > $S/raw/m1_$D.txt 2>&1 ); else st min1 "waiting PM 1min"; fi
# 5) exec replays: alpha (no dump) then end-of-day dump
CAL=$(ls /mnt/TickDataRepo/DataYesSharesL2 | grep -oE '^2026[0-9]{4}' | sort -u); P=$(echo "$CAL" | awk -v d=$D '$1<d' | tail -1)
if [ -s $L/sig_alpha.parquet ] && [ ! -s $S/raw/la_$D.txt ]; then R=$D0/${D}n
  # all PM runs on pmhost (12-17): stage from 224 / the lake as dc_day.sh did, then run_day.sh under pmhost (no policyserver)
  ( flock /work/locks/pm_${D}n.lock bash $F/phday.sh stage $D $P n && env PMHOST=/work/pmhost/build_fdca9e6/pmhost PMHOST_ARGS="--cpu-base 26" TAG=n bash $F/phday.sh run $D - n ) > $D0/ph_${D}n.log 2>&1; R=/work/pmrun/ph/${D}n
  $PY $F/la.py $D $R > $S/raw/la_$D.txt 2>&1; say "alpha $(tail -1 $S/raw/la_$D.txt | cut -c1-160)"
fi
# layer1 dump run: XTP rings (xj, grade -> jz_<D>xj.txt) when the XTP day is ready, else DataYes rings (nj, jz_<D>.txt) noted in state
if [ $XR = 1 ]; then T=xj; JZ=$S/raw/jz_${D}xj.txt; else T=nj; JZ=$S/raw/jz_$D.txt; fi
st layer1 "dump run off: PM runs on pmhost only, which has no end-of-day dump yet (12-17)"
if false; then R=$D0/${D}$T
  [ -s $R/dump_end.jz ] || ( export RDIR=$R DCLOG=$D0/dc_${D}$T.log; [ $T = xj ] && export LAKE=$LX LRX="--snap-source xtp --local-source xtp --local-floor-ns 1000000"
    TMO=150m LOCK=/work/locks/pm_${D}$T.lock bash $D0/dc_day4.sh $D $P lake > $D0/dc_${D}$T.log 2>&1 )
  A=$(find $R -path "*p1_intrading_dcp/$D.jz" 2>/dev/null | head -1)
  [ -z "$A" ] && $S4 $H4 "test -s /tmp/data/prodfiles/h/HS300/sod/p1_intrading_dcp/$D.jz" && { rsync -aL -e "$S4" $H4:/tmp/data/prodfiles/h/HS300/sod/p1_intrading_dcp/$D.jz $R/answer_$D.jz; A=$R/answer_$D.jz; }
  if [ -s $R/dump_end.jz ] && [ -n "$A" ]; then $PY $F/jzg.py $R/dump_end.jz $A $D > $JZ 2>&1; else st layer1 "waiting QD end-of-day .jz"; fi
  [ $T = nj ] && st layer1 "graded on DataYes rings: XTP lake day not ready (log/lakex_$D.log)"
fi
# replay inputs are rebuildable from the lake: drop them after grading (user 12-15: keep /work small)
find $D0/${D}n $D0/${D}nj $D0/${D}xj -type f -name "datayes_shares_*buffer*" -delete 2>/dev/null
# 6) collect + summary
$PY /work/crucible/research/pm_daily/status_report.py
{ echo "NIGHTLY $D $(date '+%F %T')"; cut -c1-200 $S/daily/$D.tsv; cat $ST 2>/dev/null; } > $S/log/summary_$D.txt; cat $S/log/summary_$D.txt
