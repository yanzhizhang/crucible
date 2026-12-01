#!/usr/bin/env bash
# 97, read-only: dump.jz format check + two lookups for crucible's engine-vs-dump comparison (1127).
# Usage on 97:  bash step_a_1127.sh 2>&1 | tee /work/crucible_data/step_a_1127.txt
J=/work/pmrun/20261127/out/dump.jz
echo "== md5"; md5sum $J
echo "== keys"
python -c "import gzip,json,sys;d=json.load(gzip.open(sys.argv[1]));s=d.get('stocks',d);k=[x for x in s if str(x).isdigit()];print(len(k),'stocks');v=s[k[0]];print(len(v),'keys');print(sorted(v)[:60])" $J \
  || { echo "== open failed, magic:"; head -c 16 $J | xxd; }
echo "== lake 1127"; ls -d /work/tickaudit_lake/*/ | head -20; ls -d /work/tickaudit_lake/*/date=20261127 2>/dev/null
echo "== loadCpFile"; grep -o '"loadCpFile"[^,]*' /work/pmrun/20261127/exec/cfg.json
