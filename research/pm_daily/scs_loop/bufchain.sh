#!/bin/bash
# Backs: buffer-reuse test sequence: waits for qrun, then 1207 + 1203 at 65536 slots, then 1207 again at 1 slot (determinism).
F=/work/gt79x/ff43; while pgrep -f "qrun.sh" > /dev/null; do sleep 30; done
bash $F/bufrun.sh xb 65536; bash $F/bufrun.sh xd 1 "20261207:20261204:20261208"
