#!/bin/bash
# Backs: RUN_S_LATEST.md build chain. Find every run_s plugin build on 224 (read-only), copy new ones into /work/pm_ref/224/plugins.
H4=zhangyanzhi@$(cat /work/pmrun/dc/h224.txt); S="ssh -o BatchMode=yes"; M=/work/pm_ref/224/plugins
$S $H4 'ls -la --time-style=+%m-%d_%H:%M /tmp/data/plugins.20261119 /tmp/data/plugins* 2>&1 | head -30
find -L / -xdev \( -path /proc -o -path /sys -o -path /mnt -o -path /data -o -path /dev/shm \) -prune -o -name "libcatchRun*" -type f -print 2>/dev/null | while read f; do
  echo "$(md5sum < "$f" | cut -c1-10) $(stat -L -c "%s %y" "$f" | cut -c1-30) $f symtab=$(readelf -S "$f" 2>/dev/null | grep -c -E "\.symtab") dbg=$(readelf -S "$f" 2>/dev/null | grep -c -E "\.debug_info")"; done' 2>&1 | sed -E 's/[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+/x.x.x.x/g' | tee $M/FIND_224.txt
echo "--- 22 /work/pm_ref copies"; find -L /work/pm_ref -name "libcatchRun*" -type f | while read f; do echo "$(md5sum < $f | cut -c1-10) $(stat -c %s $f) $f symtab=$(readelf -S $f | grep -c '\.symtab') dbg=$(readelf -S $f | grep -c '\.debug_info')"; done
