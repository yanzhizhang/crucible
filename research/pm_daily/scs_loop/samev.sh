#!/bin/bash
# Backs: FITTED_CONSTANTS E1 evidence. READ-ONLY search for the samplerS roll (22 days / median) in 23's producer files and in PM's binaries
# copied to 22. Lines with pass / pwd / token / secret / key= are dropped. Output: /work/status/raw/samev.txt
O=/work/status/raw/samev.txt; H=$(grep -oE "^\[[0-9.]+\.23\]:60777" ~/.ssh/known_hosts | head -1 | tr -d "[]" | cut -d: -f1)
[ -n "$H" ] || { echo "no 23 entry in known_hosts" > $O; exit 1; }
{
echo "== 23 files (read-only)"
timeout 600 ssh -o BatchMode=yes -p 60777 root@$H 'for d in /data/share/scs /data/share/data/prod/hstats /data/share/data/prod /data/share; do echo "-- $d"; done;
  find /data/share/scs /data/share/data/prod -maxdepth 6 -type f -size -2M \( -name "*.json" -o -name "*.json5" -o -name "*.yaml" -o -name "*.yml" -o -name "*.py" -o -name "*.sh" -o -name "*.cfg" -o -name "*.toml" -o -name "*.ini" -o -name "*.conf" -o -name "*.txt" -o -name "crontab*" \) 2>/dev/null \
   | grep -v "/HS300/ZZ[A-Z0-9]*/2026" | head -3000 | xargs -r grep -l -iE "hstats|sampler" 2>/dev/null | head -200 | while read f; do
     echo "## $f"; grep -n -iE "lookback|window|ndays|n_days|nday|median|roll|samplerS|\b22\b" "$f" 2>/dev/null | grep -v -iE "pass|pwd|token|secret|key=" | cut -c1-220 | head -12; done;
  echo "-- crontab"; crontab -l 2>/dev/null | grep -iE "hstats|sampler|scs" | cut -c1-200' 2>&1
echo "== PM binaries on 22"
find /work/pm_ref /work/crucible_data -maxdepth 7 -type f \( -name "*.so*" -o -name "*exec*" \) -size +100k 2>/dev/null | head -40 | while read f; do
  m=$(strings -n 6 "$f" 2>/dev/null | grep -iE "samplerS|lookback|ndays|nDays|rollDays|median" | sort -u | head -15)
  [ -n "$m" ] && { echo "## $f $(md5sum < "$f" | cut -c1-6)"; echo "$m" | cut -c1-200; }; done
} > $O 2>&1
echo "$(date +%T) done samev ($O, $(wc -l < $O) lines)" >> /work/status/jobq_ends.log
