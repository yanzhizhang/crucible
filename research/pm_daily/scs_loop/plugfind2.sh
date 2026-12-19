#!/bin/bash
# Backs: RUN_S_LATEST.md build chain. Wider read-only search on 224: plugin dirs and libcatchRun anywhere incl. /data, home.
H4=zhangyanzhi@$(cat /work/pmrun/dc/h224.txt); S="ssh -o BatchMode=yes"
$S $H4 'timeout 240 find / \( -path /proc -o -path /sys -o -path /dev -o -path /run \) -prune -o \( -name "plugins*" -type d -o -name "libcatchRun*" -o -name "*catchRun*.so*" \) -print 2>/dev/null | head -60' 2>&1 | sed -E 's/[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+/x.x.x.x/g'
grep -h -i -E "plugins\.2026|catchRun" /work/pm_ref/224/MANIFEST* /work/pm_ref/224/plugins/MANIFEST* 2>/dev/null | head -10
ls -la --time-style=+%m-%d /work/pm_ref/224/plugins/
