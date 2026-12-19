#!/bin/bash
# Backs: RUN_S.md "Check's lower edge" (RS B). Locate the latest run_s plugin, its warn/less-than strings, and sample log lines.
P=$(find /work/pm_ref/224 -name "libcatchRun*.so*" -type f 2>/dev/null | while read f; do echo "$(md5sum < $f | cut -c1-10) $f"; done | grep ^1c4b54 | head -1 | cut -d" " -f2)
echo "plugin: $P"
strings -t x -n 6 "$P" | grep -i -E "less than|earlier|exit [0-9]|hold|warn|stale|older|behind" | head -40 | cut -c1-180
L=/work/pm_ref/224/chrono_logs/20261217; f=$(ls $L/*.log | head -1)
echo "--- sample WARN lines 1217"; grep -m5 -i -E "less than|earlier than" $f | cut -c1-260
grep -i -E "less than|earlier than" $f | grep -o -E "\[[a-zA-Z_]+\.cpp:[0-9]+\]" | sort | uniq -c
