#!/bin/bash
# Backs: docs/STATUS.md SZB. Bisect which key families of the SZ seed entries carry the SZ offset: replay 1207 with the staged
# seed whose SZ entries take only the chosen families from our XTP end-of-1204 (donor), keep the half with the larger |SZ mean|.
# At most 7 runs. Waits for hB first. Log: /work/status/raw/xj/bisect.log
set -u; F=/work/gt79x/ff43; PY=/opt/anaconda3/envs/crucible/bin/python; DON=/work/pmrun/ph/20261204xj/dump_end.jz; L=/work/status/raw/xj/bisect.log
while pgrep -f "hybrun.sh hB" > /dev/null; do sleep 30; done
$PY $F/cex.py 20261207 hB >> $L 2>&1
FAMS=$($PY -c "import gzip,json; d=json.load(gzip.open('/work/pmrun/ph/20261207hA/seed_staged.jz')); print(' '.join(sorted({k.split('.')[0] + '.' for s, v in d.items() if s.isdigit() and int(s) < 600000 for k in v})))")
echo "$(date +%T) families: $FAMS" >> $L
score() { $PY - "$1" <<'PYEOF'
import sys, polars as pl
v = sys.argv[1]
key = lambda p: pl.read_parquet(p).filter(pl.col("sid") < 600000).select(pl.col("sid").cast(pl.Int64), (pl.col("src_epoch") * 1000).round().cast(pl.Int64).alias("k"), pl.col("alpha").cast(pl.Float64))
j = key("/work/pmrun/ph/20261207xj/exec/alpha.parquet").join(key(f"/work/pmrun/ph/20261207{v}/exec/alpha.parquet"), on=["sid", "k"], suffix="_o")
c = j.with_columns((pl.col("alpha_o") - pl.col("alpha")).alias("r")).group_by("k").agg(pl.col("r").mean().alias("c")).filter((((pl.col("k") // 1000) + 8 * 3600) % 86400) < 36000)
print(f"{c['c'].mean():.4g}")
PYEOF
}
set -- $FAMS; cur=("$@"); n=0
while [ ${#cur[@]} -gt 1 ] && [ $n -lt 7 ]; do
  h=$(( ${#cur[@]} / 2 )); A=("${cur[@]:0:$h}"); n=$((n + 1)); S=bs$n
  bash $F/seedrun.sh $S SZ $DON "$(IFS=,; echo "${A[*]}")" >> $L 2>&1
  m=$(score $S); echo "$(date +%T) run $S first half (${A[*]}): SZ mean $m (hA total -5.29e-5)" >> $L
  # keep the first half if it carries more than half of hA's effect, else the second half
  if $PY -c "import sys; sys.exit(0 if abs(float('$m')) > 2.65e-5 else 1)"; then cur=("${A[@]}"); else cur=("${cur[@]:$h}"); fi
  echo "   -> keep: ${cur[*]}" >> $L
  find /work/pmrun/ph/20261207$S -type f -name "*buffer*" -delete 2>/dev/null
done
echo "$(date +%T) bisect done: ${cur[*]} after $n runs" >> $L
