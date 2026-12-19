#!/bin/bash
# Backs: docs/STATUS.md SZB (CED staging). Copy 224's CEDxr4d files for use day 1207 (dated 20261204 / 20261207) into
# /work/pm_ref/224/prodfiles/CEDxr4d (224 read-only), list mtimes around 12-03..12-08, then md5 vs our staged copies.
H4=zhangyanzhi@$(cat /work/pmrun/dc/h224.txt); S="ssh -o BatchMode=yes"; D=/work/pm_ref/224/prodfiles/CEDxr4d; R=/work/pmrun/ph/20261207xj/prodfiles/CEDxr4d
$S $H4 'B=$(readlink -f /tmp/data/prodfiles/CEDxr4d); echo "224 CED root: $B"; find -L /tmp/data/prodfiles/CEDxr4d -type f \( -name "*2026120[1-9]*" \) -printf "%TY-%Tm-%Td %TH:%TM %s %P\n" 2>/dev/null | sort -k3 | head -60' 2>&1 | sed -E 's/[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+/x.x.x.x/g' | cut -c1-150
mkdir -p $D
rsync -aL --include="*/" --include="*20261204*" --include="*20261207*" --exclude="*" --exclude="*.json5" -e "$S" $H4:/tmp/data/prodfiles/CEDxr4d/ $D/ 2>&1 | tail -2
echo "--- md5 ours vs 224 (use day 1207)"
(cd $R && find -L . -type f | sed 's#^\./##') | while read f; do
  if [ -e "$D/$f" ]; then [ "$(md5sum < $R/$f)" = "$(md5sum < $D/$f)" ] && s=same || s=DIFF; else s=no224; fi; echo "$s $f"; done | sort | tee /work/status/raw/xj/ced_md5_1207.txt | awk '{print $1}' | uniq -c
grep -v "^same" /work/status/raw/xj/ced_md5_1207.txt | head -40
