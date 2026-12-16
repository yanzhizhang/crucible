#!/usr/bin/env bash
# day-chained PM replay: dc_day.sh <D> <prev D> <ring source: live | lake> [seed .jz; default = 224's sod/<D>.jz]
# env: INDEX=<Wind codes> (index records in lake rings; default = the real ring's 399300.SZ / 399905.SZ / 000300.SH: without them
#      PM's index families (zzfb A = 399300.SZ, B = 399905.SZ) see nothing), LOCK=<flock file> (default heavy.lock; give each day its own to run days in parallel -- every day starts from its own
#      seed .jz, so days are independent), CAPTURE=1 (same PM run also loads lgbm_capture.so -> $R/capture.bin),
#      WRAP=<command prefix> (runs PM under it instead of strace: pmtrace.c probes), TMO=<timeout> (default 90m)
# static data = 224 prodfiles (read-only rsync, never *.json5); market data = the datayes rings only. PM dumps its end-of-day state
# (dumpCp on: $R/dump_end.jz).
set -u
LK=${LOCK:-/work/locks/heavy.lock}
D=$1; P1=$2; SRC=$3; SEED=${4:-}; R=${RDIR:-/work/pmrun/dc/$D}; P=$R/prodfiles; mkdir -p $P $R/rings; cd $R
H=${H224:-zhangyanzhi@$(cat /work/pmrun/dc/h224.txt 2>/dev/null)}
[ "${H#*@}" != "" ] || { echo 'no 224 host (/work/pmrun/dc/h224.txt)'; exit 1; }
ssh -o BatchMode=yes -o ConnectTimeout=10 $H true && echo '224 ssh ok' || { echo '224 ssh FAILED'; exit 1; }
echo "== stage $D (prev $P1, rings $SRC) $(date +%T)"
[ -d $R/exec ] || command cp -a /work/exec $R/exec; chmod +x $R/exec/policyserver_bin
# cp -a keeps /work/exec's owner (not root); inside `unshare -r` only uid 0 is mapped, so PM could not write ./alpha.parquet
# (errno 13 after "done sampling"). The run's exec dir belongs to the runner.
chown $(id -u):$(id -g) $R/exec
C=$R/exec/cfg.json
sed -i "s#/tmp/data/prodfiles#$P#g; s#\"date\" *: *\"\?[0-9]\{8\}\"\?#\"date\": \"$D\"#; s#\"dumpCpFile\" *: *\"[^\"]*\"#\"dumpCpFile\": \"$R/dump_end.jz\"#" $C
# dumpCp: true beside every loadCp (the getter reads a missing key as false): PM writes its end-of-day state to dumpCpFile
# DUMPCP=0 leaves the cfg without dumpCp. A run WITH dumpCp is not a clean capture: bisected 2026-12-09 on 1204 (same
# rings, same hour, one stock), dumpCp on -> ZZHJ's accumulator stays 0 all day, ZZXO sits on its floor for its first
# window and zzfb.b is off; dumpCp off -> all three as in the 12-04 capture. So: the capture that is graded comes from a
# DUMPCP=0 run, the end-of-day state from a second run with dumpCp.
[ "${DUMPCP:-1}" = 0 ] || grep -q '"dumpCp"' $C || sed -i 's/"loadCp" *: *\(true\|false\)/&, "dumpCp": true/g' $C
echo "dumpCp: $(grep -o '"dumpCp"' $C | wc -l) of $(grep -o '"loadCp"' $C | wc -l) loadCp"
echo "cfg: $(grep -o '"date"[^,]*' $C | head -1) | $(grep -o '"dumpCpFile"[^,]*' $C | head -1) | tmp/data left $(grep -c /tmp/data $C)"
sed -i "s#/mnt/huge/#$R/rings/#g" $R/exec/config/BTE_MD.xml; echo "BTE rings: $(grep -o "$R/rings/[A-Za-z_]*" $R/exec/config/BTE_MD.xml | sort -u | tr '\n' ' ')"
[ -e $P/.seeded ] || { command cp -as /work/crucible_data/prodfiles_224/. $P/ 2>/dev/null; touch $P/.seeded; }
[ -e $P/models ] || command cp -a /work/pmrun/20261203/prodfiles/models $P/models
MM=${D:0:6}  # PM loads tk5m/<YYYYMM of D>; the 1203 copy holds 202612 only. Months are links (202611 -> 202609): copy the target
[ -e $P/models/tk5m/$MM/lgb ] || { command rm -rf $P/models/tk5m/$MM; command cp -aL /work/crucible_data/prod_models/tk5m/$MM $P/models/tk5m/$MM; }
echo "models: $(ls $P/models/tk5m | tr '\n' ' ')"
ssh -o BatchMode=yes $H "cd /tmp/data/prodfiles && find -L . \( -path \"*$D*\" -o -path \"*$P1*\" \) -type f ! -name '*.json5' 2>/dev/null" | sed 's#^\./##' > $R/dated_list.txt
echo "dated files: $(wc -l < $R/dated_list.txt)"
flock $LK rsync -aLR --timeout=900 --ignore-missing-args --exclude='*.json5' -e "ssh -o BatchMode=yes" --files-from=$R/dated_list.txt $H:/tmp/data/prodfiles/ $P/ > $R/dated_rsync.log 2>&1; echo "rsync rc=$?"
J=$P/h/HS300/sod/p1_intrading_dcp/$D.jz
if [ -n "$SEED" ]; then command rm -f $J; command cp $SEED $J; echo "seed = $SEED"; fi
# HSTATS_FROM=<root>: our own start-of-day tables replace 224's, <root>/<FAM>/<D>/<file>.nc -> $P/hstats/sod/HS300/<FAM>/<D>/<file>.nc.
# --remove-destination: the staged table may be a symlink into prodfiles_224; it is replaced, never written through.
if [ -n "${HSTATS_FROM:-}" ]; then for f in $HSTATS_FROM/*/$D/*.nc; do [ -e "$f" ] || continue; fam=$(basename $(dirname $(dirname $f)))
  mkdir -p $P/hstats/sod/HS300/$fam/$D && command cp --remove-destination $f $P/hstats/sod/HS300/$fam/$D/ && echo "hstats ours: $fam/$(basename $f)"; done; fi
echo "seed md5 $(md5sum < $J | cut -c1-12)  224 end-of-$P1 md5 $(md5sum < $P/h/HS300/p1_intrading_dcp/$P1.jz 2>/dev/null | cut -c1-12)  224 end-of-$D exists: $(ls $P/h/HS300/p1_intrading_dcp/$D.jz 2>/dev/null | wc -l)"
[ -s $R/sids.txt ] || /opt/anaconda3/envs/crucible/bin/python -c "import sys; sys.path.insert(0, '/work/crucible/research/engine')
from pathlib import Path; from stream import universe_from_state
print('\n'.join(map(str, universe_from_state(Path('$J'))[0])))" > $R/sids.txt  # the seed's stocks, as run_cpp --universe pm: reads them
echo "sids: $(wc -l < $R/sids.txt)"
if [ $SRC = live ]; then
  [ -s $R/rings/datayes_shares_buffer ] || flock $LK sh -c "command cp /mnt/huge/datayes_shares /mnt/huge/datayes_shares_buffer /mnt/huge/datayes_shares_order_transaction /mnt/huge/datayes_shares_order_transaction_buffer $R/rings/"
  # The 2 MiB descriptor holds the ABSOLUTE path of its _buffer (NUL-terminated at 0x10). Copied verbatim it still names
  # /mnt/huge/..._buffer, and PM maps 97's live ring instead of the copy. Point it at the copy.
  for d in datayes_shares datayes_shares_order_transaction; do /opt/anaconda3/envs/crucible/bin/python -c "
import sys; p, b = sys.argv[1], sys.argv[2].encode(); f = open(p, 'r+b'); f.seek(0x10); assert len(b) < 0x70; f.write(b + bytes(0x70 - len(b)))" $R/rings/$d $R/rings/${d}_buffer; done
  echo "ring descriptors -> $(strings -a $R/rings/datayes_shares | grep -m1 /) | $(strings -a $R/rings/datayes_shares_order_transaction | grep -m1 /)"
else
  [ -s $R/rings/datayes_shares_buffer ] || flock $LK /opt/anaconda3/envs/crucible/bin/python /work/crucible/research/engine/lake_rings.py --date $D --lake /work/tickaudit_lake --sids $R/sids.txt --index ${INDEX:-399300.SZ,399905.SZ,000300.SH} --out $R/rings > $R/lake_rings.log 2>&1
fi
ls -la $R/rings | tail -4
echo "== run $(date +%T)"; cd $R/exec && command rm -f alpha.parquet $R/dump_end.jz $R/open.trace
ST=""; command -v strace > /dev/null && ST="strace -f -qq -e trace=open,openat -o $R/open.trace"; strace --seccomp-bpf -f -e trace=openat true 2> /dev/null && [ -n "$ST" ] && ST="$ST --seccomp-bpf"
[ -n "${WRAP:-}" ] && ST="$WRAP"  # WRAP = a tracer prefix (pmtrace.c) in place of strace
echo "trace: ${ST:-none (no strace on 97)}"
CAP=""; if [ "${CAPTURE:-0}" = 1 ]; then command cp -f /work/pmrun/20261203/lgbm_capture.so $R/lgbm_capture.so; command rm -f $R/capture.bin
  CAP="LGBM_CAPTURE_OUT=$R/capture.bin LD_PRELOAD=$R/lgbm_capture.so"; echo "capture shim on"; fi
# chrono stand-in inside the netns (pm_sandbox.sh): PM's signal connection succeeds, its frames land in $R/chrono_sink.bin
flock $LK timeout ${TMO:-90m} unshare -rn /work/pmrun/dc/pm_sandbox.sh $R $ST env TZ=Asia/Shanghai LD_LIBRARY_PATH=./lib $CAP ./policyserver_bin > $R/pm.log 2>&1; echo "pm rc=$? $(date +%T)"
echo "fatal lines: $(grep -c -i fatal $R/pm.log) | send-to-chrono failures: $(grep -c 'send to chrono failed' $R/pm.log) | sink: $(tail -1 $R/chrono_sink.log 2>/dev/null)"; [ -n "$CAP" ] && echo "capture $(stat -c %s $R/capture.bin 2>/dev/null) B"; grep -E "finished|tickNum" $R/pm.log | tail -2 | cut -c1-150
ls -la $R/exec/alpha.parquet $R/dump_end.jz 2>&1 | cut -c1-150
[ -s $R/dump_end.jz ] && /opt/anaconda3/envs/crucible/bin/python /tmp/dc/cmp_jz.py $R/dump_end.jz $P/h/HS300/p1_intrading_dcp/$D.jz $J
bash /tmp/dc/ev_day.sh $D $P1 > /dev/null 2>&1; cat $R/evidence.txt
echo DC_DONE $D
