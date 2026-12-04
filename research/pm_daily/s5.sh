# S5: where could the engine's chan.bin (prev 3 days' high / low, zzeg.c) come from on 97? names / day ranges only
D=/work/crucible_data; rng() { ls -d $1 2>/dev/null | sed -E 's#.*(date|day)=##' | sort | awk 'NR==1{f=$0} {l=$0; n++} END{print (n ? n" days "f".."l : "none")}'; }
echo "S5 a lake merged sse_tick (lake.prev_channel, needs --lake): $(rng "/work/tickaudit_lake/merged/XSHG/sse_tick/day=*")"
echo "S5 b lake merged szse: $(rng "/work/tickaudit_lake/merged/XSHE/*/day=*")"
for r in dysl2_raw feitu_raw; do echo "S5 c $D/$r/kind=quotation (run_cpp.prev_channel, chan-hist auto): $(rng "$D/$r/kind=quotation/date=*")"; done
echo "S5 d day-hl cache $D/cache/daily_hl: $(rng "$D/cache/daily_hl/date=*")"
for d in 20261201 20261202 20261203; do echo "S5 e cache $d: $(ls $D/cache/daily_hl/date=$d 2>/dev/null | tr '\n' ' ')"; done
P=/work/pmrun/20261203/prodfiles; echo "S5 f CED daily (high / low per day) p1..p3 for 1203: $(ls $P/CEDxr4d/daily/p1/20261203_*.nc $P/CEDxr4d/daily/p2/20261203_*.nc $P/CEDxr4d/daily/p3/20261203_*.nc 2>/dev/null | sed 's#.*/CEDxr4d/##' | tr '\n' ' ')"
echo "S5 g PM ZZEG prior 1203: $(ls $P/hstats/sod/HS300/ZZEG/20261203/ 2>/dev/null | tr '\n' ' ')"
echo "S5 h engine logs mentioning chan: $(grep -lis 'chan' /work/pmrun/2026120[23]/engine_*/engine.log 2>/dev/null | wc -l) files; $(grep -his 'chan' /work/pmrun/20261203/engine_5e47*/engine.log /work/pmrun/20261203/engine_fb5/engine.log 2>/dev/null | head -2 | cut -c1-120)"
echo "S5 i any chan*.bin on /work: $(find /work/pmrun /work/crucible_data -maxdepth 5 -name 'chan*.bin' 2>/dev/null | head -5 | tr '\n' ' ')"
