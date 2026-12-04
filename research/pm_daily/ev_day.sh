#!/usr/bin/env bash
# per-day evidence record (docs/PM_DAILY_PIPELINE.md section 3): ev_day.sh <D> <prev D> -> /work/pmrun/dc/<D>/evidence.txt
# one ASCII line per item; read-only on 224 (answer .jz only, never *.json5); addresses never printed
set -u
D=$1; P1=$2; R=/work/pmrun/dc/$D; P=$R/prodfiles; PY=/opt/anaconda3/envs/crucible/bin/python; O=$R/evidence.txt; L=/work/pmrun/dc/dc_$D.log
H=${H224:-zhangyanzhi@$(cat /work/pmrun/dc/h224.txt 2>/dev/null)}
exec > >(tee $O) 2>&1
C=$R/exec/cfg.json
echo "1 cfg: date $(grep -o '"date" *: *[^,}]*' $C | head -1 | sed 's/.*: *//') | mirror plain (224 prodfiles of D + prev, cp -as base + rsync -L of D / prev-named files) | dumpCpFile $(grep -o '"dumpCpFile" *: *"[^"]*"' $C | sed 's/.*: *//')"
# 2. inputs: strace opens if present, else the staged dated list
T=$R/open.trace; F=$R/inputs_md5.txt; : > $F
if [ -s $T ]; then src="strace open+openat"; grep -v ENOENT $T | grep -oE '"[^"]+"' | tr -d '"' | grep "^$P/" | sort -u > $R/opened.txt
else src="NO strace (run predates the rule): staged dated_list"; sed "s#^#$P/#" $R/dated_list.txt > $R/opened.txt; fi
while read -r f; do [ -f "$f" ] && { rp=$(realpath "$f"); echo "$(md5sum < "$rp" | cut -c1-32) $(stat -c %Y "$rp") ${f#$P/} -> $rp"; }; done < $R/opened.txt > $F
cut0=$(TZ=Asia/Shanghai date -d "$D 09:15" +%s)
late=$(awk -v d=$D -v c=$cut0 'index($3, d) && $2 > c' $F | wc -l)
echo "2 inputs ($src): $(wc -l < $F) files hashed -> $F | $D-named with mtime after $D 09:15: $late | md5 of the list $(cut -d' ' -f1,3 $F | md5sum | cut -c1-12)"
# 3. seed
J=$P/h/HS300/sod/p1_intrading_dcp/$D.jz; E=$P/h/HS300/p1_intrading_dcp/$P1.jz
a=$(md5sum < $J | cut -c1-32); b=$(md5sum < $E 2>/dev/null | cut -c1-32)
echo "3 seed: sod/$D.jz $a | p1_intrading_dcp/$P1.jz $b | $([ "$a" = "$b" ] && echo MATCH || echo DIFF)"
# 4. rings
$PY /tmp/dc/ev_ring.py $R/rings/datayes_shares_buffer $D
grep -h "ring_export:" $R/engine*/engine.log 2>/dev/null | tail -3 | sed 's/^/4 /' || true
# 5. run
rc=$(grep -o 'pm rc=[0-9]*' $L | tail -1); t0=$(grep -o '== run [0-9:]*' $L | tail -1 | cut -c8-); t1=$(grep -o 'pm rc=[0-9]* [0-9:]*' $L | tail -1 | awk '{print $3}')
A=$R/exec/alpha.parquet
echo "5 run: $rc | $t0 -> $t1 | fatal lines $(grep -ci fatal $R/pm.log) | alpha $( [ -s $A ] && $PY -c "import pyarrow.parquet as q,sys; print('rows', q.ParquetFile(sys.argv[1]).metadata.num_rows)" $A || echo MISSING) md5 $(md5sum < $A 2>/dev/null | cut -c1-12)"
# 6. answer = 224's end of D (= sod/<D+1>.jz)
K=$R/answer_$D.jz
[ -s $K ] || { ssh -o BatchMode=yes -o ConnectTimeout=10 $H "test -s /tmp/data/prodfiles/h/HS300/p1_intrading_dcp/$D.jz" 2>/dev/null && rsync -aL -e "ssh -o BatchMode=yes" $H:/tmp/data/prodfiles/h/HS300/p1_intrading_dcp/$D.jz $K 2>/dev/null; }
DU=$R/dump_end.jz
echo "6 dump: $( [ -s $DU ] && stat -c '%s bytes mtime %y' $DU | cut -c1-45 || echo 'dump_end.jz MISSING') | answer: $( [ -s $K ] && echo "224 end-of-$D md5 $(md5sum < $K | cut -c1-12)" || echo "224 end-of-$D not there yet")"
if [ -s $DU ] && [ -s $K ]; then
  echo "6 md5 dump $(md5sum < $DU | cut -c1-12) answer $(md5sum < $K | cut -c1-12)"
  $PY /tmp/dc/cmp_jz.py $DU $K $J | sed 's/^/6 /'
fi
echo EV_DONE $D
