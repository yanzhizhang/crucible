# Day-chained PM replay on 97 (docs/PM_DAILY_PIPELINE.md sections 3-4)

Run from `/tmp/dc` on 97 (no git there; delivered by paste, md5-checked). Addresses are never in these files:
`/work/pmrun/dc/h224.txt` holds 224's, read-only use only, never `*.json5`.

| file | what |
|---|---|
| dc_day.sh | `dc_day.sh <D> <prev D> <live\|lake> [seed]`: copy exec, cfg date + dumpCpFile, 224 static files of D / prev, rings, run PM under strace (open/openat), then ev_day.sh |
| ev_day.sh | evidence record `/work/pmrun/dc/<D>/evidence.txt`, one line per item of section 3 |
| ev_ring.py | item 4 from the ring itself: ring day, per-index Wind id counts, suffix-less records |
| cmp_jz.py | dump vs answer / seed .jz: keys, identical share, per-family max rel err |
| m1.py | M1 check: lake-built 000300.SH vs the raw ring at matching exchange times |
| s5.sh | S5 probe: where chan.bin (zzeg.c) could come from on 97 |
| pmtrace.c / pmtrace_read.py | ptrace probes on PM (int3 at function entries, entry instruction emulated, return via a dead-byte trampoline) -> 336-byte records -> parquet; dc_day.sh `WRAP=` runs PM under it |
| fingerprint.py | PM's captured column vs the engine's, statistics only (shape, cadence, memory, time of day, scale, event response); see docs/README.md |
