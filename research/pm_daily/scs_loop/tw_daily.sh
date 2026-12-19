#!/bin/bash
# Backs: TW (two worlds) step 2. Per-day hstats daily values of one feed's lake, in build_hstats.py's --daily-dir layout
# (<W>/daily/<FAM>/<D>.parquet: sid, label, fields), then build_hstats.py rolls them into samplerS tables under <W>/hstats
# with 224's tables as templates (--keep-template: cells we cannot build keep 224's value). W = /work/tw/<feed>.
# usage: tw_daily.sh <xtp|datayes> [from=20261020] [to=20261217] [parallel days=6]
# Built: ZZXC ZZTS (trades_day + hstats_trade_daily), ZZQO (hstats_order_daily), ZZMS ZZAL (hstats_snap_daily),
# ZZDS (zzds_daily, csv -> parquet), ZZSQ (zzsq_daily, one call). NOT built (need a PM engine replay):
# ZZQI ZZUG ZZVC ZZGW ZZHL ZZWA ZZAC ZZCR -- build_hstats is not asked for them. samplerr_daily is not run: build_hstats
# has no samplerR input. Idempotent: a step whose output exists is skipped; rerun after a failure.
set -u
F=${1:?usage: tw_daily.sh <xtp|datayes> [from] [to] [par]}; FROM=${2:-20261020}; TO=${3:-20261217}; NP=${4:-6}
case $F in
  xtp) LAKE=/work/tickaudit_lake_xtp; TRSRC="--source xtp" ;;
  datayes) LAKE=/work/tickaudit_lake; TRSRC="" ;;
  *) echo "feed must be xtp or datayes" >&2; exit 2 ;;
esac
PY=/opt/anaconda3/envs/crucible/bin/python; C=/work/crucible/research/pm_daily; REF=/work/pm_ref/224/prodfiles
W=/work/tw/$F; DD=$W/daily; LG=$DD/logs; RUN="taskset -c 8-95 nice -n 10"; SRC="--local-source $F --snap-source $F"
mkdir -p $LG $W/sids $W/trades $W/zzds
export F LAKE TRSRC PY C REF W DD LG RUN SRC
ALL=$(find $LAKE/merged -maxdepth 3 -type d -path '*szse_trade/day=*' | sed 's/.*day=//' | sort -u)
DAYS=$(echo "$ALL" | awk -v a=$FROM -v b=$TO '$1>=a && $1<=b')
[ -n "$DAYS" ] || { echo "no lake days in $FROM..$TO under $LAKE" >&2; exit 1; }
echo "$(date '+%F %T') start feed $F $FROM..$TO: $(echo $DAYS | wc -w) days" >> $DD/progress.log

tm() {  # 224's table of family $1 for day $2 (HS300/<D>, else sod/<D>, else the latest HS300 one): the labels' source
  local p=$REF/hstats/HS300/$1/$2/samplerS.nc
  [ -s $p ] || p=$REF/hstats/sod/HS300/$1/$2/samplerS.nc
  [ -s $p ] || p=$(ls $REF/hstats/HS300/$1/*/samplerS.nc 2>/dev/null | tail -1)
  echo $p
}
labels() {  # sorted unique I labels of a samplerS.nc, comma-joined (h5py: netCDF4 is not installed)
  $PY -c "import h5py, sys
with h5py.File(sys.argv[1], 'r') as f: v = f['I'][...].ravel().tolist()
print(','.join(sorted({x.decode() if isinstance(x, bytes) else str(x) for x in v})))" "$1"
}
st() {  # st <name> <D> <output> cmd...: skip if output exists, else run under taskset/nice, log, drop a partial output
  local n=$1 d=$2 o=$3; shift 3
  [ -s $o ] && { echo "$n=skip"; return 0; }
  if $RUN "$@" > $LG/${n}_$d.log 2>&1 && [ -s $o ]; then echo "$n=ok"; else rm -f $o; echo "$n=FAIL"; return 1; fi
}
day() {
  local D=$1 S=$W/sids/$1.txt J r="" rc=0
  J=$REF/h/HS300/sod/p1_intrading_dcp/$D.jz
  [ -s $J ] || J=$(ls $REF/h/HS300/sod/p1_intrading_dcp/*.jz | awk -v d=$REF/h/HS300/sod/p1_intrading_dcp/$D.jz '$1<d' | tail -1)
  [ -s $S ] || $PY -c "import sys; sys.path.insert(0, '/work/crucible/research/engine')
from pathlib import Path; from stream import universe_from_state
print('\n'.join(map(str, universe_from_state(Path(sys.argv[1]))[0])))" "$J" > $S.part 2> $LG/sids_$D.log && mv $S.part $S
  if [ ! -s $S ]; then echo "$(date '+%F %T') $D FAIL sids ($J)" >> $DD/progress.log; return 1; fi
  r+=" $(st trades $D $W/trades/trades_$D.parquet $PY $C/trades_day.py --date $D --sids $S --out $W/trades --lake $LAKE $SRC --mem 24GB)" || rc=1
  r+=" $(st trade $D $DD/ZZTS/$D.parquet $PY $C/hstats_trade_daily.py --date $D --trades $W/trades --out $DD $TRSRC --open-auction \
        --families ZZXC,ZZTS --template ZZXC=$(tm ZZXC $D) --template ZZTS=$(tm ZZTS $D))" || rc=1
  r+=" $(st order $D $DD/ZZQO/$D.parquet $PY $C/hstats_order_daily.py --date $D --sids $S --out $DD --lake $LAKE $SRC --mem 24GB)" || rc=1
  r+=" $(st snap $D $DD/ZZAL/$D.parquet $PY $C/hstats_snap_daily.py --date $D --lake $LAKE --snap-source $F --families ZZMS,ZZAL \
        --template ZZMS=$(tm ZZMS $D) --template ZZAL=$(tm ZZAL $D) --sids $S --out $DD)" || rc=1
  r+=" $(st zzds $D $W/zzds/zzds_$D.csv $PY $C/zzds_daily.py --date $D --lake $LAKE --snap-source $F --sids $S \
        --rows "$(labels $(tm ZZDS $D))" --out $W/zzds/zzds_$D.csv)" || rc=1
  mkdir -p $DD/ZZDS  # zzds_daily writes csv (symbol 600000.SH, row, o..vr, approx): to sid, label, fields
  r+=" $(st zzdsp $D $DD/ZZDS/$D.parquet $PY -c "import polars as pl, sys
df = pl.read_csv(sys.argv[1], infer_schema_length=0)
df = df.select(pl.col('symbol').str.split('.').list.first().cast(pl.Int64).alias('sid'), pl.col('row').alias('label'),
               *[pl.col(c).cast(pl.Float64) for c in ('o', 'h', 'l', 'c', 'ms', 'msr', 'mb', 'vr')])
df.sort('sid', 'label').write_parquet(sys.argv[2])" $W/zzds/zzds_$D.csv $DD/ZZDS/$D.parquet)" || rc=1
  echo "$(date '+%F %T') $D$r" >> $DD/progress.log
  return $rc
}
export -f tm labels st day
echo "$DAYS" | xargs -P $NP -I{} bash -c 'day {}'; RC=$?

# ZZSQ: one call over the days still missing; PM's single I label from 224's template, sids = union of the days' universes
MISS=$(for D in $DAYS; do [ -s $DD/ZZSQ/$D.parquet ] || echo $D; done | paste -sd,)
if [ -n "$MISS" ]; then
  cat $W/sids/[0-9]*.txt | sort -un > $W/sids/union.txt
  LBL=$(labels $(tm ZZSQ $(echo $DAYS | awk '{print $NF}')) | cut -d, -f1)
  CRUCIBLE_DUCKDB_MEM=24GB $RUN $PY $C/zzsq_daily.py --dates $MISS --out $DD --label "$LBL" --lake $LAKE \
    --sids $W/sids/union.txt > $LG/zzsq_$FROM-$TO.log 2>&1 || RC=1
  NOK=$(for D in $DAYS; do [ -s $DD/ZZSQ/$D.parquet ] && echo $D; done | wc -l)
  echo "$(date '+%F %T') zzsq label $LBL: $NOK of $(echo $DAYS | wc -w) days present" >> $DD/progress.log
  [ $NOK -eq $(echo $DAYS | wc -w) ] || RC=1
fi

# roll into samplerS tables; --next-day = the lake's first day after the range, when it has one
NXT=$(echo "$ALL" | awk -v b=$(echo $DAYS | awk '{print $NF}') '$1>b' | head -1)
$RUN $PY $C/build_hstats.py --daily-dir $DD --out-root $W --dates $FROM..$TO --families ZZQO,ZZXC,ZZTS,ZZMS,ZZAL,ZZDS,ZZSQ \
  --template-root $REF --keep-template ${NXT:+--next-day $NXT} > $LG/build_hstats_$FROM-$TO.log 2>&1 \
  && echo "$(date '+%F %T') build_hstats ok -> $W/hstats" >> $DD/progress.log \
  || { echo "$(date '+%F %T') build_hstats FAIL (log $LG/build_hstats_$FROM-$TO.log)" >> $DD/progress.log; RC=1; }
echo "$(date '+%F %T') end feed $F rc=$RC" >> $DD/progress.log
exit $RC
