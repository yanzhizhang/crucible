#!/bin/bash
# Backs: RUN_S.md (RS B). Census of WARN lines in 224's 1217 chrono log by source file, with samples.
f=$(ls /work/pm_ref/224/chrono_logs/20261217/*.log | head -1)
grep -a -E "\[(WARN|WARNING|warn)" $f | grep -o -E "\[[a-zA-Z_]+\.(cpp|h|hpp):[0-9]+\]" | sort | uniq -c | sort -rn | head -15
for k in $(grep -a -E "\[(WARN|WARNING|warn)" $f | grep -o -E "\[[a-zA-Z_]+\.(cpp|h|hpp):[0-9]+\]" | sort | uniq -c | sort -rn | head -6 | awk '{print $2}'); do grep -a -m1 -F "$k" $f | cut -c1-230; done
