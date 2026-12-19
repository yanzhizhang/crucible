#!/bin/bash
# Backs: docs/STATUS.md SZB staging audit. For every file in a replay's prodfiles (dated files + hstats + h): where it really
# comes from (readlink -f root) and whether its md5 equals 224's prodfiles file at the same relative path.
# usage: stgaudit.sh <run dir>
R=$1/prodfiles; P=/work/pm_ref/224/prodfiles
cd $R && find -L . -type f | sed 's#^\./##' | while read f; do
  src=$(readlink -f "$f" | cut -d/ -f1-5); a=$(md5sum < "$f" | cut -c1-12)
  if [ -e "$P/$f" ]; then b=$(md5sum < "$P/$f" | cut -c1-12); [ "$a" = "$b" ] && st=same || st=DIFF; else st=no224; fi
  echo "$st $src $f $a"
done > $1/stgaudit.txt; awk "{print \$1, \$2}" $1/stgaudit.txt | sort | uniq -c | sort -rn; grep -v "^same" $1/stgaudit.txt | grep -E "hstats|/h/|1204|1207" | head -30
