# PM reproduction: status (latest state only)

The one progress report of this repo. It holds the CURRENT state of every front; history is in git, and a finished
round's details are not kept here. Formulas live in the family specs (docs/specs/ZZ*.md), config key meanings in
docs/specs/PARAMS.md, table definitions in docs/specs/STATIC_INPUTS.md, the strategy decode in docs/specs/RUN_S_ALG.md.
Section 7 is generated on 22 every night (research/pm_daily/status_report.py) and pasted in; everything else is edited
by hand when a fact changes.

Goal (user 2026-12-19): understand PM's whole strategy and reproduce it completely. Stage 1: every layer
(samplers, factors, features, model, alpha, strategy) at correlation ~1 with PM; stage 2: cell-for-cell equality;
throughout: know WHY each piece exists (docs/design/) and which knobs it has (docs/specs/PARAM_CATALOG.md), so our own
version can be simple, effective and general.

Fronts, in the order the data flows: market data -> sample tables (premarket) -> .jz seed -> factors (209 model
columns + carried state) -> model -> alpha -> strategy (orders, risk).

## 0. Rollup

| front | state | next |
|---|---|---|
| market data | DataYes lake on build v2m, 113 ready days (rebuild done, old lake deleted); XTP lake 1008-1214; 22 = same feed as 224 | nightly adds each day |
| min1 vs PM | stock fields exact; index cumVol / cumTo differ only by PM's 100-unit rounding; two one-off rows (1012, 1015) | none |
| sample tables vs PM | rules solved or close for most samplerS fields; samplerR population solved, over-days step open; 7 fields open (section 3) | samplerR over-days fit (q22b) |
| factors, model columns | on 22, 4 capture days (1202 / 1208 / 1210 / 1211): every column >= .99, 207-209 >= .999, 170-173 exact on every shared row, 2.7-9.8k missed cells a day (97-era 1208: 191 >= .999, 111 exact, 42.7k missed) | zzeg on ex-rights days, zzpz / zzwa on STAR / high-price stocks |
| factors, carried state (exec vs QD .jz) | 10 terms fail every day since 11-09 (ZZBA ZZBD ZZCB ZZGH ZZGH2 ZZQJ ZZTX ZZUI ZZVM ZZXU); the seed fixed most others | decode those 10, ZZXU first |
| factor params vs PM config | 296 cfg keys of 124 terms / 73 families: 240 in ours, all with PM's value; the 56 missing are input-path keys only (ptdata*, dir, fn, ZZQF forOut). Every numeric / state key matches, including the 10 always-fail families (G4) | none on params; the fails are formula / state logic |
| model | the December model (202612) is the 2026-10-22 fit, the same files as 202609-202611; 224 and 23 identical; no change since 10-22 (G5) | nightly md5 watch; then learn PM's training (section 4) |
| alpha vs 224 | .977-.999 on most days; 1202 / 1210 / 1211 low (.69-.73), cause bounded: start-of-day hstats files QD read were replaced after its start and the old content is lost (lane A) | morning snapshot of QD's inputs from now on |
| strategy | decision code decoded and spot-checked on log rows; no full-day parity run yet | parity run vs 224's orders (G6) |

## 0a. Work queue (lanes run in parallel on 22; the relay runs them, this table is the plan)

Each lane batches similar work and runs beside the others. A lane's row is replaced when its step finishes; history is
in git. Budget on 22 (96 cores, ~1 TB RAM): at most 3 PM exec replays at once (6-9 GB, 6-8 cores each), engine runs on
the wide universe 3 at once (~160 GB each), the DataYes rebuild (dyr) keeps priority until it ends.

| lane | goal | now | next (batched) | done when |
|---|---|---|---|---|
| A alpha | explain the low alpha days | PARKED, bounded: QD read start-of-day files that the producer later replaced in place (temp + rename); 1202 and 1211: ALL 18 inputs (the seed .jz, then every hstats family) re-run mid-session (09:46-10:21, 11:30-11:52); 1210: ZZDS / ZZMS samplerS rewritten after the close; normal days: all 18 written the evening before. 23 holds the same replaced bytes, so the content QD read is lost. Ruled out: seed, yesterday's tables, feed, outlier stocks, every model set / single fit; the exec cannot start on a missing input | UNPARKED 12-16 (user): fit the sampler rules on normal days only (not 1202 / 1210 / 1211, not the late runs 1209 / 1212), build the rewrite days' tables from the evening-before lake, and run alpha with them vs 224 SIG; control 1208 (variants v0 / vT-lake / vT-full / vS / vTS; ZZAC / ZZCR / ZZWA stay 224's, not buildable); look on 23 for other copies of those days' tables; morning snapshot + nightly rewrite check stay | a low day recovers with our tables, or the swap shows the loaded content is the only cause |
| B carried state | the terms failing every day + zzmh, zzvx | class B solved: ours = 224's end + one seed on every stock (zzqj / zzvm v, tpv; 1203 / 1208 / 1214), i.e. 224's 19:30 job clears the 14 day-level keys at its start (zzqj / zzvm v tpv, zzpk / zzvx / zzxu high low open, zzmh.hm, zzeg.c high low) and our layer-1 replay loaded the full seed; the same keys feed class D and likely C / G. 224's .jz never holds zzsa / zzzs / zzhx (the exec dumps them), so QD starts those empty  XTP + 14-zeroed reruns (xzj 1208 / 1214) done 12-16; survivors are class B2 'upstream rewrite' (the 19:30 job rewrites state the exec never touches): zzfb.c5 (399905 bins) = replay carries the seed exactly, 224 holds today's bins (explained, engine targets 224); zzbd.drSumS / T in 224 is a flat smoothed level (~0.93 p + 0.085 du, residual 1 % S / 5 % T), not a running sum; seed-only state in our engine | closed 12-16: c5 replay == seed 213300/213300 on both days, engine EOD c5 vs 224 next seed relmax 3.4e-9; drSum parked (no model column reads it: 0 zzbd in the 209-column featFile) | F count 0 since 11-09 |
| C sample tables | our premarket tables = PM's, and for the whole 9-index union (training needs them) | the ZZHI and ZZWA dumps do not read the tables (0930, 13.8M rows each, mirror old vs fixed: 0 columns differ), so the ZZVC / ZZWA grades stand; lookback lake 0506..0630 built (152 ready days); q22b running | step 1 union dump pass 0529..1021 (3 wide runs), then daily values, samplerR on the union, build_hstats validated on HS300 | every table E or a known bound, for the union; status per family carried into the tables |
| D training | learn PM's training | DROPPED 12-17 (user: training can wait; get the factors, samplers and alpha exactly right first). Was held on lane C: the 209-column panel's ~60 table-fed columns are constant defaults for the ~3,650 non-HS300 names (PM's hstats are HS300-only) and for every name on 0701..0901 (23 holds tables from 0902 only); the mirror fix moved those 60 columns on HS300 (5-9 % of rows) | our own premarket tables for the 9-index union over 0701..1021 (lane C), then the 75-day panel; label arbiter; 3-fit retrain | our fits vs PM's per session at PM's own fit-to-fit level |
| E strategy | run_s parity with 224 | baseline counts per day on 224: SIG ~1.35-1.41M (1209 log covers ~64 % of the day); 1214: ORD 2,472, SEND 2,472, TRD 649, CXL 1,880; 1208: ORD 2,434, SEND 2,311, TRD 692, REJ 123; 1125: 0 orders; 1201: 10,241 exchange + 14,684 local rejects (the day of the 22.5k run_s ERRORs). The Check lines are per book update (normal flow) | G6 table from the 17 pnl_report summaries + per-30-min counts; then the mock-host needs | per-day order streams match 224 |
| G factor columns | every model column >= .999 exact on every day (user, 12-17) | 4 days graded (207-209 >= .999); golden set committed. ROW_FORCE oracle: the STAR / high-price group is PM-only rows (1208: 6,927 -> 1,614 missed cells, 209 >= .999). Row rule on 1208: every snapshot whose amount / bid1 qty / ask1 qty changed is scored by both (0 disagreements); PM also scores ~4 % of price-only snapshots (63 of 1,685) and no lake field separates them; book-size hypothesis refuted on 97. zzeg ex-rights: our factor = CED live ret_adj to 12 digits (historical differs <= 3.4e-7), so the miss is in which keys / how we rescale, not r | row gate: static search negative, pmtrace probe on 1208 600346 (ZZAB slot 7) for the caller; zzeg: PM rescales neither high nor rEma.sum (both break q0 by ~1 %), span irrelevant, testing low NOT rescaled (copy root egxvL); then zzqf 13:00, zzbs2.b | 209 / 209 columns >= .999 on every graded day |
| F report | keep this file current | G1 G2 G4 G5 live (status_report.py 46da26a9, f521550: labels from the file tag, --g1-only / --g1-since); section 7 = G1 from 1008 (STATUS_G1.md); nightly answer bug (graded vs the seed) fixed 12-16; 12-17: nightly alpha via pmhost (phday n); layer-1 jz grade off until pmhost has an end-of-day dump | G3, G6; nightly sends new G1 rows + md5 | all of section 7 generated nightly |

## 0c. Running now (parallel tracker; one row per task the relay has in flight, updated as each lands)

| id | lane | task | where | state (12-16 night) | result goes to |
| --- | --- | --- | --- | --- | --- |
| A1r | A/C | RESULT 12-17: the 8 lake families (ZZMS ZZAL ZZHL ZZDS ZZXC ZZTS ZZQO ZZSQ) built from 29 lake days 1102..1210 and checked vs 224 for use-days 1202-1210 (1211: 224 file not in pm_ref yet). Rewrite days (1202 / 1209 / 1210) agree with 224's FINAL tables exactly as well as normal days do, in 7 of 8 families; only ZZHL n moves (p50 ratio 1.07-1.10 vs 1.04-1.08). So a one-pass build from the evening-before lake reproduces the rewritten tables: the rewrite looks like a correction of a wrong first version (unconfirmed: the first versions are lost; from 1217 the 09:20 snapshot would keep them). Gaps: ZZSQ ~2 % low, ZZQO +0.3 %, ZZHL n +4-8 %, ZZAL an/bn and ZZMS q/n p50 1.000 but 35-80 % within 1e-3; exact fields (ZZMS bs/bm/bl, ZZAL da/db, ZZDS o/h/l/c/ms/msr) stay exact without the template, so they are ours; ZZHL n was exact only through template fill: our daily value is NaN on 37 % of cells, without the template p50 ratio 1.14-1.19 (spearman .99). Engine-dump families (ZZQI ZZUG ZZUGSS ZZVC ZZGW) need per-day engine dumps 1102..1210 (none exist yet) | 22 /work/zqtc/swap_s | DONE (lake families) | lane C rule fixes |
| C2 | C | 12-17 ZZHL cause (from repo, no run): our 22 ZZHL tables came from hstats_snap_daily (as-of SH totalBidNumber: SZ NaN = the 37 %, the 1.18x-high candidate = the 1.14-1.19 ratio). The solved rule (ec4d38c6b) is the engine's day-so-far mean from 09:30 of the ZZDW whole-bid order count, both exchanges; its sampling is superseded by SAMPLERS.md ZZHL (mean over the minute rows from the 09:26 label, count read at the L + 22 ms cut). Fix = build ZZHL from the A2 r4 ZZDW dumps via hstats_dump_daily, then build_hstats --check, then the 1208 one-family pmhost swap; snapshot path marked SUPERSEDED. G1 method proposed: in-process detour at policy base+0xc3610 inside pmhost (no gdb on 22); new PM run kind, needs the user's yes. Relay blocked 12-17 morning: VDI screen-control grant expired (re-approve on the Mac) | 22 | A2 running 12-17 (a2.sh c057343f, jobq a2_dump, 12c nice 19, 220 G; r4 first) | ZZHL from r4 -> --check -> 1208 swap |
| A6 | A | 12-17 source audit (user: same misalignment as ZZHL elsewhere?). build_hstats --unlisted defaults to template and --check drops NaN pairs, so any field with no rule or no builder reads as exact only through PM's own template: ZZMS bs/bm/bl (no RULES entry), ZZAL da/db (in RULES, no builder), ZZDS o/h/l/c/ms/msr/mb/vr (zzds_daily writes CSVs only; check 22), ZZUGSS s/m (no dump column), ZZWA (not in RULES). The A1 'exact without the template' fields and A4 vT (.9782 on 1208) therefore include PM's values; honest numbers need --unlisted nan, no --keep-template. Open: ZZVC ab/a/b mean3 (suspension fingerprint) vs ef/e/f median fit (likely our day value); ZZQO r1 vs order builder share one dir; ZZGW qa/na 2x mapping. Factor side clean: model columns use zzxu_pm / zzvx_pm only; the stand-in col_* are never called 12-17 22 results: vT used --keep-template + --unlisted template (all 8 md5 = swap_s), so vT .9782 is retired. ZZDS has a builder on 22 (ours, 6/8 fields exact; mb .33, vr 0 sp .9998). Honest rebuild (--unlisted nan, no keep; /work/zqtc/swap_s_honest): exact ZZQO .18, ZZXC q .95 n .86, ZZTS q .85; ZZSQ/ZZHL/ZZMS q,n/ZZAL an,bn exact 0 with spearman .99-1.00. vH (honest pmhost swap on 1208): pearson .97323, exact .0034 (v0 .98044 / .4091) = the honest 1208 number. Ratio quantiles: ZZAL an/bn and ZZDS mb near-solved (median ratio 1, thin tail); ZZMS q/n +-3% centred (window/day-value); ZZSQ wide, ours ~2% low (day-value def); ZZXC/ZZTS lose whole bars (ours 0); ZZHL wrong source (r4 rebuild next). Fits (12-17 night): ZZHL from r4 now covers SZ (joined 70800), spearman .9995, but a one-sided +1.8% level (edge rows); ZZMS window already the best variant, day value +0.025% off (as-of cut?); ZZAL tail is a small per-day offset on many days, not one day; ZZXC/ZZTS labels identical to PM, every ours=0 cell is the 09:30 bar (opening auction not folded in, 300 of 14400 cells); ZZSQ no window variant fits (day value). Next: 09:30 auction fold, ZZHL edge rows, shared as-of cut for ZZMS/ZZAL; then combined vH2 swap on 1208. vZ (v0 + only our r4 ZZHL): pearson .98086 (v0 .98044), exact .2614 (v0 .4091): the +1.8% level costs exact only. Opening-auction fold (hstats_trade_daily --open-auction, 22 only, uncommitted): ZZXC q .9466->.9656, n .8604->.8788, ratio 1/1/1; ZZTS q .8537->.8542. 12-18: ZZXC 09:30 = auction only (right); ZZXC residual q 496 cells real (labels 14:55, 09:35: boundary), n 73% last-bit. ZZTS 09:30 exact 0 for every auction/side split; ZZHL PM/ours 1.063 at 09:31 -> .99 at 14:55 (PM likely averages pre-open rows). Hypothesis (from ZZTS/ZZXC term specs): samplers = term dump outputs bucketed by local RECEIVE time and output-call intervals; testing receive-lag cuts. t4 4-core run invalid (pmhost re-pinned); f4 with --cpu-fold queued. Lane A (12-18 night), all exact 0: ZZTS 09:30 is no receive-lag slice and no 14:55->close wrap (same or previous day); parked (1 of 48 labels). ZZMS/ZZAL keep +-1-4% per-cell noise under all 6 as-of cuts (exchange/receive, </<=, order): not the cut. Next suspect for both: the SOURCE. The lake for 1109..1207 is DataYes TickDataRepo files only (no feitu); PM built from 224's live DataYes shm feed (2.23 copy: datayes_2_tdf/224_shm_datayes). 12-18: user OK'd a 3-day copy (1120/1123/1124, 300 sids, 1.9 G, /work/pm_ref/23/shm_datayes): 224-shm DataYes == our lake DataYes on every snapshot field and continuous trade side (auction BSFlag differs: shm has B/S/blank, ours forces +-1; no ZZTS 09:30 variant fits). Source copy ruled out. User hypothesis now under test: PM built samplers from XTP L2 (live runs on DataYes); XTP result (1208 window), CORRECTED: built with the identical command, DataYes and XTP give the same snapshot families (daily cells 100% equal; ZZMS +-1%, ZZAL tail +-0.3% on both); the earlier "XTP closer" came from comparing against a different DataYes cell set. Snapshot fields are identical across vendors; XTP hypothesis not supported for snapshot families. Raw XTP SZ snapshots carry no order count either (PM builds SZ counts from its own book). PM per-day hstats samplerS.nc are rolled tables, not daily values. P2 closed: true 4-core run f4 = 74a905cf, thread timing does not change PM output. ZZSQ close auction in: no gain. Own-book lead (12-18): ZZAL built from the engine order-book whole-side resting amount (r5 dump zzwa.i/j, old dump_zd, sod 0930) gives the first exact hits: an .1292, bn .1430 (snapshot-built 0); ZZMS from max(trade,snapshot) cum no gain. Like-for-like on sod 0930: snapshot-built ZZAL 0 exact (tails tighter), engine-built .13-.14 exact (tails wider) = bit-exact where our book equals PM's, drift elsewhere. r6 dump queued (a6_r6, 1102..1210, CRUCIBLE_ZZAL_DUMP book/tape variants). ZZXC q receive offset, same script/cells/metric (rows exact): XTP peak +.020 SH .9888 SZ .9617 (one offset both exchanges); DataYes peak SH +.025 .9775, SZ +.030 .9459. Trade side favours XTP (snapshot fields identical across vendors). 1 ms grids + ZZTS pair next. | repo 1c60253; 22 waits for VDI | open | vT rebuild with --unlisted nan; --check src tags; 12-18 1 ms grid: ZZXC q exact XTP peak +.022 SH .9950 SZ .9714 (one offset both exch); DataYes SH .9775 @+.025, SZ .9468 @+.031. ZZTS 5 ms: XTP +.020 SH .8547 SZ .8668; DataYes SH .8516 @+.025, SZ .8575 @+.030. Trade side = XTP; next: XTP-built ZZXC/ZZTS swap on 1208; 12-18 G-A v0 vs 224 1208: SH 188 stk exact .655 (open wrong, recovers ~.76 after 14:00); SZ 112 stk exact 0 all day, med err 1.4e-5, no recovery = structural SZ input diff. Next S1 other days, S2 SZ cancel rows, S3 replay fields/interleave. Probe 114 s/offset (99% full-market rebuild); harness target ~0.4 s; 12-19 SZ suspects ruled out (alpha bit-identical to v0): cancel bs_flag, SZ fill code, snap ms (all 0 in lake+shm). vH2 1208 pearson .98018 exact .0063 (SZ med err unchanged 1.42e-5: SZ gap independent of hstats). Harness 0.03 s/variant: exch+c fails (SH .64) = PM bins recv time; per-day best offset .018-.026, mostly .022 = fixed latency; SH misses = edge jitter. Next: SZ order_no/biz_index variants, sensitivity runs, per-channel fit |
| A1 | A | build our samplers for use-days 1202 / 1208 / 1210 / 1211: lake families ZZTS ZZDS ZZMS ZZAL ZZHL ZZQO ZZSQ (28 data days) | 22 jobq | running | build_hstats --check vs 224 per table |
| A2 | A | engine dump days for ZZQI ZZUG ZZUGSS ZZVC ZZGW (1127..1210, 9 days) | 22 jobq | running | the same --check |
| A3 | A | vS seeds (our EOD of D-1: 1201 / 1207 / 1209 / 1210) and the vS replays | 22 jobq | BLOCKED (sandbox, see below); staged | alpha per day x variant |
| A4r | A | RESULT (pmhost, 12-17, vs 224 SIG; v0 = 224's tables, vT = our 8 lake-family tables, same seed): 1202 v0 .6929 / vT .6943, 1210 .7067 / .7069, both exact 0 from the first row even with 224's tables; 1208 (control) v0 .9804 exact .409 (md5 74a905cf = the acceptance) / vT .9782 exact .010. So the tables are NOT what QD's live 1202 / 1210 lacked (the gap is global: lost first-version seed / inputs or the feed), and our lake-family build is still visibly off on a normal day. One-family swaps on 1208 (pearson of PM's alpha vs v0): ZZHL .99897 (43 % of rows move, NaN cells + n bias), ZZTS .99923, ZZXC .99946 (2-3 % of rows, by up to 5e-5), ZZSQ .99972 and ZZMS .99987 (63-71 % of rows by ~3-5e-7: these two cost the bit-exactness), ZZAL / ZZQO / ZZDS negligible. Lane C order: ZZHL -> ZZTS / ZZXC -> ZZSQ -> ZZMS q/n | 22 /work/pmrun/ph/<D>_{v0,vT,f<FAM>}, /work/gt79x/E/a4/fam_result.txt | DONE | lane C |
| A4 | A | vT-lake (after A1), then vT-full + vTS (after A2); dc_day.sh HSTATS_FROM hook (a5ed16b) | 22 jobq | waiting on A1 / A2 and the sandbox | alpha per day x variant |
| A5 | A | search 23 for other copies of the 1202 / 1210 / 1211 tables (ZZAC / ZZCR / ZZWA first) | 23 read-only | DONE 12-16: 75 files, all in the one mirrored tree, 75/75 byte-equal to 224 (the rewritten versions, mtimes = rewrite times); no backups / user dirs / other universes; no ZZAC / ZZCR on 23 at all. The pre-rewrite content is not on 23 | -- |
| N1 | F | 224 tonight: use-day 1217 tables + seed written? EOD 1216 .jz (layer1 1216)? usual finish time of the 19:30 job | 224 read-only | DONE 23:00: nothing for use-day 1217 yet (tables, seed) and no EOD 1216 .jz. Normal nights: EOD .jz ~19:25-19:35, tables ~19:40-19:55; the late / next-morning runs (1209 22:45, 1211 11:30-11:52, 1212 10:41-10:57) are exactly the rewrite days, so 1217 may be one | watch 1217 late sod + alpha |
| G1 | G | row gate: probe on 1208 600346, ZZAB slot 7 0xc3610 (the OUTPUT function; the hook logs caller ret chain, this, e, blen, return) | pmhost in-process 5-byte jmp detour (12-17: rip-relative movsd at c3616 rules out a 14-byte jmp; no gdb on 22); user OK 12-17 | building | ret chain + static read of the caller |
| G2 | G | zzeg rescale list | 22 jobq | DONE: dropping low = EXR=0 = worse (q0 up to 9.5e-3), only zzeg moves, only on ex-rights rows. PM rescales low and not high / rEma.sum: the list is right | -- |
| G2b | G | zzeg 1e-3 bump: also on 601136 without a rescale, so a common cause; fit PM's implied Ema per push (seed weight / time candidates a-d) on 601658 1211, 601136, and a non-ex-rights stock with a big overnight gap | 22 engine-only | running | the seed-carry rule -> engine change for review |
| G3 | G | zzqf 13:00 rows, then zzbs2.b | relay | after G2 | -- |
| C1 | C | union dump pass / union tables 0529..1021 | 22 | not started | lane C |

| P1 | A/G | pmhost: our own minimal PM host (CreatePolicy / Init / OnSetParam / OnSetStockMD(stub md), PM's policy thread calls OnStarted; snapshots + order/transactions from the lake fed straight into PM's OnNewStockMD / OnNewStockL2OT; seccomp AF_UNIX only); replaces the sandbox | crucible research/pm_daily/pmhost (a0fd033) | ACCEPTED 12-17 03:xx: 1208 alpha.parquet md5 74a905cf = the vendor-host replay (dc/20261208c), 1,381,249 rows, 6:04 wall, 3.9 GB, ~20 cores. Fixes on the way: OT type 12/13 -> SHMBuffer 1/2; OnStarted only from the policy thread (pmhost's own call doubled PM's set-up: random 'invalid price' / 'size mismatch'). Signals: UDS = chrono_wire type "udp" + path connects, but any need_connect=true makes PM throw _Map_base::at ~12 s in (open question for the user); off by default, alpha does not depend on it | also PASS: streaming from the lake with no ring files (run_day.sh, lake_rings peak 31 GB) and queue mode, both md5 74a905cf; the 1208 ring files are deleted. PM pins its 20 workers to CPUs n/2..n/2+19 (48..67 on 22) from code, so concurrent runs collide; taskset cannot hold them (threads widen their own masks), --cpu-base (fdca9e6) interposes PM's affinity calls and shifts each run to its own block: 1215 @2 + 1216 @26 in parallel at ~2000 % CPU each, 8.7 min for both, md5s identical to solo / contended runs (alpha deterministic across placement). vs 224 SIG: 1215 pearson .98746, 1216 .98432 (= the vendor-host nightly numbers), same row sets |
| P2 | G | PM-only rows: PM's scored-row set at two thread counts on 1208 (nondeterminism or a rule?) | pmhost | user OK 12-17. 12-17: 8 workers hangs (dispatcher waits on all 20 slots; rc=124, no alpha), so the pool size is fixed; next: 20 workers on 4 cores (timing test, no patch). Two clean 20w runs already identical (74a905cf) | grade as excluded rows if they move |

Blocker (12-16 ~22:45): on 22 user.max_user_namespaces was set to 0 at runtime by someone else (no reboot, nothing in
sysctl.d), so `unshare -rn` fails and every PM exec replay (sandboxed) stops: A3, A4, G1, the nightly alpha / layer 1.
We have no sudo and do not restore it; 22's admin decides. Engine- and lake-only work (A1, A2, G2) is unaffected.

## 0d. Parallel task list (main session keeps this current; every row can run beside the others)

Updated 12-19 23:20. VDI back 23:15. Running on 22: a6_r6, L4 full-day 1203 + 1207 (relaunched after ssh drop), SEED pj (zzjb fill) + K2-empty, then K2-prev2; nightly. Starting: L3-loop, L2-I1, CH. pK = file K trading days back everywhere (1min, index 1min, daily, index daily_eod); h/HS300/p1_intrading_dcp is a strategy-instance name, not a lag.
hugepages, so the usable ceiling is ~770 GB). 98: more headroom (research pending, task H1).

| id | goal | kind | state | blocks / needs |
| --- | --- | --- | --- | --- |
| S-ii | SZ order_no / biz_index = applSeqNum | pmhost 1208 | DONE: bit-identical to v0 (PM ignores both) | -- |
| SCR | screening mode: lake_rings --until 100000, score rows <= 10:00 vs 224 (la/ga inner join), fold 12, 3 runs per day job | code + pmhost | DONE: screening is the default for variant runs (~4.5 min per day, 3 runs; alpha from signal frames) | -- |
| DIFF | v0 staging 1120 vs 1123 vs 1208: cfg.json / BTE_MD.xml text diff EMPTY after normalising dates / run dirs; sids.txt identical. Scorer split checked: SH 188 / SZ 112 on every run (106 was a count error). Config, universe and scorer ruled out | read-only | DONE | -- |
| L1 | 224 deploy read 12-06 / 12-07 | read-only 224 | DONE: no deploy, no exec/cfg change, crontab = chrono_ctl only. Sun 12-06 19:30-20:38 = 1204's EOD batch two days late (CEDxr4d EOD, 1min_src 1204, seed h/HS300/p1_intrading_dcp/20261204.jz = start of 1207, hstats 1207 build, 1204 rewrite) + 1202 re-run. Seed = prime suspect | -- |
| L3 | PM's sampler generation logic: SCS daily -> SCS rolled .nc (rule found inside one producer), 49 vs 48 I bins, apply to old-23 = 224, then vs 224's staged tables; write docs/specs/SAMPLERS.md. L3-loop (user 12-19: SCS is self-contained): SCS book (snap + index, OurEpoch) -> our builders -> match SCS daily sampler.parquet -> roll -> match SCS .nc; snapshot families first (ZZAL ZZHL ZZMS ZZQO), then ZZXC / ZZTS from snapshot cum diffs + SCS vs old directions (user 12-19): C1 extra 49th bin + bin offset k-1/k/k+1; C2 value relation per var SH/SZ (spearman, ratio, slope); C3 data-day vs use-day naming by bin rank; C4 ZZMS / ZZWA size gap; C5 which 15 % of ZZDS cells differ; C6 nightly watch whether 224 tables switch to SCS | TOP PRIORITY 12-19: inputs = SCS book (snapshot families, OurEpoch, 6-digit sizes) + XTP lake (trade / order families); daily vs SCS sampler.parquet, harness grid to exact, then roll to SCS .nc | python | running | (a) oracle 1207: ZZMS q / n = snapshot totalVolume / totalValue (SH .9986; SZ .997 when taken in receive order); ZZAL / ZZHL match no snapshot column -> built from the L3 book: next = engine book dump at SCS src times. CH (16 days, half / half): best d = 22 ms on every channel (SH 1001-1008, SZ 2011-2014); per-channel / per-sid d no better out of sample. Misses repeat per stock (corr .969; worst SH 600584 600176 601138 600183 688082); SCS keeps the newer exchange time when streams interleave out of order. us cut fix: no-queue baseline at 22 ms SZ .9789 / SH .9896. Queue model (c_snap 0-200 us x c_tick 0-20 us) flat: a FIFO delays but never reorders, d absorbs it -> ruled out. Snapshot-vs-tick shift: SZ insensitive, SH best at 0: ruled out. Also null: channel sequence order (our recorder already in seq order), SZ trade vs order shift (best 0), max-exch-time / non-snapshot src definitions (last received wins). Residual = per (stock, bin) late reads +30..+600 ms in ~1-2 % of cells, rate persistent per stock, size not: ceiling ~.99 SH / .98 SZ for snapshot families with the fixed 22 ms rule. loop order null (jitter). Rules in docs/specs/SAMPLERS.md + RECV_CUT.md (33f2e45). ZZAL FOUND (1207): an / bn = sum price x qty over the whole resting book (no band, no cage), read at the ARRIVAL of the stock's last snapshot before L+22 (book is snapshot-triggered; src / rec epochs from last event): an SH .785 exact / .985 at 1e-6, SZ .660 / .838; bn SH .891 / .985, SZ .845 / .868; ratio 1.0000. Arithmetic: float64 price x qty summed level by level best price first -> an SH .947 exact (96 % of matched rows). SZ U at price<=0 only: no change (lake U carries a price). tickaudit SZSE rules ported (l3bk2.py): SZ an .842 / .893 (1e-6), bn .873 / .888; cage changes nothing at snapshot reads. ZZHL n PINNED: mean over the minute rows from the 09:26 label of the whole-book resting bid order count read at the L+22 CUT (per-row count backed out x_k = k y_k - (k-1) y_(k-1): equal at the cut SH .995 / SZ .919); n exact SH .147 / 1e-9 .653, SZ .055 / .216 (running mean carries row misses; SZ = late-read ceiling). ZZAL reads at snapshot arrival, ZZHL at the cut. ZZHL arithmetic bit-exact: n_k = (1-1/k) n_(k-1) + x_k / k in float64 (all rows 1207 / 1208 / 1218 from SCS's own x_k) -> only gap is our per-row count at the cut. Docs SAMPLERS.md + scripts research/pm_daily/scs_loop (9b8ce7f, 0b940ef). SZ ZZAL misses by stock (000988 .04, 300122 / 301165 .20; median .96) and 15:00 (close auction, no uncrossing) -> checked: our 000988 book is right (no persistent level gap), order-vs-snapshot shift peaks at 0, last snapshot is the trigger, no size rounding in ZZAL; ~7 % of SZ rows match no book state within +-300 events = SCS's SZ book content differs for some stocks: PARKED open. Order: 49-bin trade / order (ZZQO ZZTS ZZXC ZZWA) -> 236/240-bin book (ZZQI ZZUG ZZVC ZZGW) -> quantile (ZZAC ZZCR) -> 2-bin dailies; ZZQO (1207, XTP, rested-qty rule): SZ also on recv - 22 ms (exact .842 vs exchange-clock .839, recv .737), SH .929; 09:30 = 0 (call period dropped) -> ~.949 SH / .862 SZ; residual early-bar late reads. ZZXC q / n and ZZTS q vs SCS (1207): SH .997-.998 / SZ .982-.983 exact: sum price x qty one trade at a time in arrival order (pairwise .87-.93), recv - 22 ms bins, 09:30 = opening call trades for ZZXC and 0 for ZZTS (auction trades have no aggressor: closes the parked ZZTS 09:30), 15:00 bar open (.887) (dfd066c). ZZWA solved (d775c1f): qa / qb = whole-book resting ask / bid qty at the L+22 cut (SH .994 / .993, SZ .897 / .894), tq = day cumulative trade qty incl. opening auction (.981 / .988), ds = CED SOD freeshare (.987); open: 15:00 (.63) and 11:30 (.84) labels. Next book families ZZQI ZZUG ZZVC ZZGW; SZ an residual pattern; da / db |
| SCSX | relay | DONE a7d688d | SCS book = our prototype-landed XTP->TDF export, literally: 1207, 6 names, rows / OurEpoch=floor(LocalTime ms) / sizes=round(vol_wan*1e4) / totals+prices all 100%. docs/specs/SCS_SOURCE.md. New candidate for SZ ZZAL/ZZWA residual: .6g wan-share rounding of sizes (tested in book families). |
| NW | relay | DONE e5d728f | nightly.sh 3/3b wait-only, deployed to /work/gt79x/ff43 (bak_1219). tickaudit nightly v2 at /work/ta_ui (CED step k path mismatch hist vs live, tickaudit fixing). |
| XJ | relay | DONE for the SZ question (1584b21) | SZ break is NOT the feed: XTP SZ exact 0 from 1207 too, SZ pearson equal to DataYes within .001 (1207 .954/.955, 1217 .925/.925); SH healthy on both (.55-.75). 224 side diverges. Next: SZ time-key offset check, then residual vs time on both feeds. |
| BKF | relay | running | ZZGW/ZZQI/ZZUG/ZZVC = consumer state (zzfq/zzie/zzuc/zzhi2 dumps), ratio 1.000 on DataYes dumps; XTP rerun of the dumps (bkx) for exact. |
| CUT2 | relay | DONE d5bf8ca | ZZXC/ZZMS 1207: one shared receive seal per bin across SH+SZ at ~+22-23 ms (0/49 empty bins); const .9958/.9969; exchange-time cut .886 (wrong); stream-trigger/coverage seals worse. DataYes: 15 bins no single cut -> 24/31 ms are proxies. Late cells at session edges. |
| CUT3 | relay | DONE f7f7bf8 | 1207: seal sharp (10 bins < 1 ms), mostly L+21..23 ms, no drift; whole-bin late seals 09:30 +65, 09:35 +30, 10:30 +32; 11:30 = lunch-close event, ZZMS 15:00 = closing-auction snapshot; stream-triggered seal no better than constant. |
| DESIGN | main | first drafts done | User 12-19: goal = our own strategy on any feed. docs/design/: README, samplers, factors/{flow,book,price}, model, strategy. Spec conflicts sent to relay: ZZOP order side, ZZTS formula, ZZBA ex-rights p.sum, ZZSA/ZZZS/ZZHX carried keys, ZZEU/ZZYG/ZZOR/ZZLK sign/side, zzow vs zzow2 column. Next: our book spec (first component to build). |
| STALE | relay | REJECTED | 1211 replayed with all 194 dated prodfiles of 1209/1208: .703 pearson (worse than plain .736). Only the output folder date was stuck on 224. |
| SZB | relay | running (time-boxed) | SZ open-decay offset c(t) from 1207 on. All staged inputs (seed, hstats incl. 224's ZZSQ/ZZDS 1202, CED) are 224's bytes; fix2 changes nothing. SZ-only seed hybrid reproduces sign/shape at ~37 %, SH hybrid gives SH-only: per-stock additive start-state effect. Bisection over the 22 SZ key families running, then park. |
| LBL | relay | partial | run_s: weight 1.0, cr 4 bp, adur 12 s, reads alpha.1; median |pred| = 1.0-1.3x relative half spread (PM2 0.65) -> raw return scale, most alphas inside the no-trade band, only tails trade. Inventory episodes last hours (partial positions rarely return to exactly 0), so holding time does not measure the alpha horizon. |
| RS | relay | running | Cancel = fixed timer on every build 1203-1217 (rs_lbl.py, 224 chrono logs): age from send p10/p50/p90 6.08 / 6.49 / 6.91 s = ttHold 6.0 + the 1-s autoCxl sweep (U(0,1)); old '5.3 s' was wrong; re-place gap p50 2.7-8.5 s, 93-97 % same side. So kind-3 'hold' is not the cancel timer. Next: 1c4b54 strings / log formats, the 'time less than' WARNING (suspect: Check lower edge across two clocks), kind-3 meaning. |
| SAM | relay | jobq | Sampler open items, consumer-derived candidates: S1 ZZWA aq/bq/bn/an = ratio profiles qa/tq, qb/tq, qb/(ds-tq), qa/(ds-tq); S2 ZZAL da/db = log(bidQ/askQ) and qty imbalance; S3 over-days roll ZZXC ZZTS ZZQO ZZAL ZZMS (+49th bin); S4 11:30 / 15:00 labels; S5 ZZDS mb; S6 ZZMS bs/bm/bl unread (skip). |
| PAR | main | 12-19 | User: run BKF SAM RS LBL in parallel on jobq at 90 % of 22; SZB time-boxed (hA/hB then park); main writes our own order-book spec. |
| L4 | full-day R-0 1203 vs 1207 (confirm screening past 10:00) | pmhost x2 | running | -- |
| RFILE | CEDxr4d *_R | read-only | partial: every day D has D_EOD_R.nc, written evening of D+2 (0916..1030 back-filled 11-04; 1202_R Sunday batch; 1204_R 12-09 00:03, a day late); one var, ~5582 sids, 13 fields; R adds 2-3 sids, ~91 % of cells change on SH / SZ / BJ alike (med rel 2-5e-2) = full recompute ~2 days later, not SZ-specific; not read by the alpha path. Field breakdown + who reads it next -> docs/specs/CED_R_FILES.md | -- |
| ASOF | _R / look-ahead files | pmhost screening | DONE, null: 1207 without 20261204_EOD_R + 20261207_EOD_R = base exactly; plugin libCtePolicyBTE.so reads only daily SOD p0..p3 + index daily_eod p1 (no EOD, no _R); every SOD md5 equal across 23 / 224 copies / stagings. No as-of switch needed | -- |
| C2 | SCS book market data | python | DONE: SCS book = the XTP recording (user-converted to TDF): row set = XTP lake one to one on 1120 / 1207 (DataYes has +569..+1920 rows, all outside 09:15-15:00); OurEpoch = floor(local_xtp to ms) (diff in (-1, 0] ms at every time of day; vs DataYes -8..-9 ms SZ); CumVol / CumTo / prices exact; large sizes printed to 6 significant digits (85-99 % of size mismatches; rest unexplained). L3-loop inputs = XTP lake + local_xtp floored to ms | -- |
| SST | one sampler status table, SH / SZ split per table.var (exact, rel 1e-6, median ratio, NaN agree, builder), script-generated -> docs/specs/SAMPLER_STATUS.md, refreshed nightly; plus 'window from layout': max pK per dir tree and term -> pK paths from exec cfg.json, checked vs fitted windows (mean3 / median22) (user 12-19) | python | NEXT | -- |
| WIDE | assumptions not yet tested (12-19 step-back): R1 is 224's alpha.parquet = what 224 chrono received (trk SIG) on 1207 vs 1203, and who writes it; R2 break in live alone (SZ vs SH sd / mean / autocorr per day 1120..1218); R3 inputs PM reads by absolute path (/tmp/s stsfile, /tmp/zyq) and which date our pmhost gives it; R4 SZ on 1217 / 1218; R5 does live PM share chrono's policyserver + md subscriptions (whole-market sod.csv from 12-03 commit) -> replay 1207 with all SZ stocks | read-only + python + pmhost | R2 DONE: live SZ has NO step at 1207 (mean / sd / ac1 / cs-mean inside the Nov range, moves with SH) = live behaved normally, our replay deviates. R1 lead: reference type is alpha.parquet on 1204 / 1207 / 1208 (+ invalid 1201 / 1209), sig_alpha.parquet elsewhere, but 1210..1216 (sig_alpha) still SZ-broken; next compare from224 vs 224 chrono trk SIG on 1203 / 1207 / 1210 + who writes each. R5 running (1207 with +2125 SZ names fed). A running (EOD dump 1207 / 1203 vs 224 .jz; caveat 224 .jz is written by the ~19:30 batch). R3 / R4 next | -- |
| TGZ | PM intraday per-factor outputs | read-only | CLOSED: nothing on 224 dated 12-03 / 12-07 09:00-15:30 survives (rotated); our replay writes none (only dump_end.jz). Term-level route = SZR-A | -- |
| SZR | 1207 SZ cause, term level | pmhost + python | A DONE (1207): our end-of-day state vs 224 20261207.jz (written by 224's ~19:30 batch): SZ = SH agreement in every family (no SZ-only term). Our replay ~ 224 batch; live alone differs = arrival timing / process side. R5 DONE: +2125 SZ names fed = base (PM ignores off-universe). R3 DONE: PM reads no file outside staging. TT1 DONE: live rec_epoch - lake local for SZ snapshots p50 within +-1 ms, p1..p99 +-5 ms on every day 1117..1216, no step (snapshot arrival ruled out; TT2 dropped). Side: alpha.parquet days stamp SH src_epoch differently (different writer than sig_alpha). A 1203 control: same pattern as 1207 (no SZ-only term). TT3 scan running on 224 (trk SIG has md_recv_ts / send_ts). C3: same subscription (5569 vs 5568); new run_s warnings on 1207 (qAlgEngine::Check, Engine::toAlgo) are md-side guards in run_s, not about alpha (user 12-19): ignored. TT3 DONE: live PM lag send_ts - md_recv_ts p50 4-5 ms, p99 ~20 ms, SZ = SH on every day 1126..1218, no step at 1207: live timing (receive + processing) ruled out. LP DONE: lake ruled out (1120..1210 XSHE rebuilt together 12-15 by the same binary / config; DataYes only; tickaudit has no repair step). OC not possible (chrono on 224 subscribes snapshots only, no L2 orders / trades). No 224-side SZ order record exists for 12-07+. raw DataYes repo: 1203 and 1207 delivered the same way (day dirs written 15:45-15:50 on the day, never touched later; sizes track activity). Whole our-side chain identical in kind; only 224 live SZ order content unverified (no 224-side copy). R4: SZ 0 on every graded day 1207..1216 (lasting change from 1207). 1217 lake day missing (nightly lake step points at absent /work/tickaudit/cfg/u9_codes.txt = tickaudit's old local_22u job; tickaudit 12-19: relay builds 1217-1218 now with the 1201..1216 binary / config, new nightly to follow); 1217 + 1218 lake built 12-19 (restored u9 codes, 4069); 1217 full day: SZ exact 0 (med 1.47e-5, every 30-min bucket 0), SH by bucket .50 .. .96, all .4656 / pearson .9758: SZ break continues; 1218 no reference yet | -- |
| CM | SZ break shape: from 1207 on every SZ name carries a shared time-varying offset (1min common R2 .34-.39, SH <= .03; 1203 .003); 1207 adds a decaying scale (b .66 -> .96 by 10:00). Ruled out: 224 seed (prev2 / empty starts much worse; live loaded the same 20261204.jz), model (all 12 lgb files = ours, no change 12-03..12-07), SZ index feed. 1204-daily window hypothesis REJECTED (SOD window is p0..p3, files unchanged). (a) hstats day-dirs: same structure, staged = 23 originals, built before open: clean. (b) 1min_src 20261204 = 224 = 23, written before 1207 open: clean. (c) 2.23 224_shm_datayes only has 1111..1125: no 1207; only 224's own raw data could show what live received (needs user yes) | python + pmhost | running | -- |
| SEED | 1207 SZ break vs seed | read-only + pmhost | our seed = 224's byte for byte. 1207 to 10:00: zzjb/zzjb2 SZ nulls filled -> identical to base (ruled out); {} seed -> 0/0 both exchanges (224 started from a real state). Full-day 1207: SH .665 (med 0), SZ 0 (med 1.46e-5). SZ index inputs 1203 vs 1207 clean. Next: K2-prev2 (1203-end seed); CM common-mode test of SZ diff (cross-sectional SZ term?) + odd SZ sid on 1207; K1/K3 224 logs | -- |
| BIS | screening to 10:00, SZ / SH exact: 1123 .42/.41, 1124 .30/.31, 1126 .65/.64, 1127 .61/.59, 1130 .27/.17 (not rewrite; weak both), 1202 + 1204 rewrite 0/0, 1203 .47/.32, 1207 0/.39 (SZ med 9.7e-5 ~200x SH). 1201 / 1209 from224 refs mislabelled, 1125 ref broken. Feed ruled out on 1207: SZ from XTP lake 0, encodings 0 (1203: DataYes SZ .47 > XTP .37). Next: I1 SZ index inputs 1203 vs 1207; I2 transplant 1203 inputs into 1207 per class (hstats / sod / index / seed); 224 12-06 logs need user yes | pmhost screening + read-only | I2 class transplant (hstats / sod / index / h+seed from 1203) breaks SH, lifts no SZ: too blunt; superseded by SEED | -- |
| OLD23 | old 23 /data/share/data/prod/hstats re-pulled (22 hstats_repull_20261219): 2465/2465 equal to our earlier copy, 2448/2448 equal to 224, +1218 day; no daily files. old-23 = 224; vs SCS same as DAY row | copy | DONE | -- |
| DAY | SCS hstats-r = SCS REBUILD, not 224's inputs: 1208 sampler.nc vs 224 samplerS.nc cell exact ZZXC .0000 ZZTS .0013 ZZAL .0001 ZZQO .0002, ZZDS .85; SCS has 49 I bins vs 224's 48. Next: (a) sampler rec_epoch vs book OurEpoch on 1124; ZZHL align | python | running | -- |
| CLK | OurEpoch - lake p50 per day (clk.out): SZ -7.6..-14.3 ms every day 1116..1216, no step between 1120 (SZ ok) and 1208 (SZ 0); SH ~0 to 1208, ~-3..-6 from 1209; tails <= .002 from 1116 | python | DONE: clock does not explain the SZ break | -- |
| T1 | SZ recv: 224 shm LocalTime vs lake localtime, SZ trades 1120/1123/1124 (13.6-15.1M matched) | python | DONE: p50 within +-2 ms, no channel offset, but p1 = -2.1..-3.6 s (1 % of trades reach 224 seconds before our stamp, in bursts) | -- |
| T1a | where the recv tail sits (1120) | python | DONE: only at bursts, both exchanges: SH 09:25 224 +2.0 s later; 09:30 open SH -1.8 s / SZ -1.7 s (224 earlier, >90 % of trades); SZ 13:00; all other minutes p50 within +-2 ms. Fits G-A: every stock diverges at its first 09:30 row | -- |
| T4 | re-stamp from 224 shm LocalTime, 1120 screening to 10:00 vs 224 | pmhost x3 | DONE: worse. R-0 all .5589 (SZ .5714 / SH .5514); R-ts-sz SZ .1280; R-ts SH .2249. PM did not bin on shm LocalTime; our recorder stamp is closer. Dropped | -- |
| T2 | SZ order localtime shifted -20..+40 ms, scored vs 224 (SZ exact, med abs d) | pmhost 1208 x7 | CANCELLED 12-19 (T1 showed no constant lag; full-day fold-8 runs too slow) | -- |
| T3 | SH tick localtime +1 ms sensitivity (is localtime read on the SZ order path only?) | pmhost 1208 | DROPPED (SZ break traced to 1207, not timing) | R0 |
| S-i | SZ market / own-best order price forced to 0 | pmhost 1208 | DROPPED (feed + encodings ruled out on 1207) | -- |
| S-sens | sensitivity vs v0 (SH unchanged in all): drop SZ mkt orders SZ med 3.9e-7; SZ order recv +1 ms med 1.2e-6 (88% of SZ rows move); SZ snap recv +1 ms med 0 | pmhost 1208 | DONE: PM reads SZ order recv time; gap 1.4e-5 ~ 10x a 1 ms shift | -- |
| S4 | v0 inputs with no 224 copy (200 of 296): SZ-relevant first | read-only | superseded by DIFF / L1 / SEED | -- |
| SCS | 23 /data/share/scs/ (being rebuilt 12-19 18:21-20:16): book/<D> 1028-1218 snap + index only, TDF zip + PM book .gz (OurEpoch / SrcEpoch), 48 GB; prod/1min_src, index, hstats-r/HS300/<FAM>/<D> (272 files). Next: hstats-r daily or rolled vs 224 samplers; book OurEpoch vs our lake / shm stamps at 09:25 / 09:30 / 13:00 | read-only 23 | DONE: inventory + book copy (38 days) + hstats-r copy; follow-up in DAY / L3 | other copies need user yes |
| vH2D | vH2 with DataYes trade side | pmhost 1208 | DONE .98018 / .0063; alpha md5 and 3 of 8 ZZXC/ZZTS table md5s differ from vH2: swap applied, summary equal by chance | -- |
| CH | per-channel and per-(channel, symbol) recv offset, ZZXC / ZZTS, half-days fit / half test | harness | next | channel join in cache |
| CHX | cross-check CH vs tickaudit per_channel latency p50 (xtp) | python | after CH | -- |
| SINK | pmhost --signal-sink (88 B signal_v1 to sig.bin, in-process) | code | after SZ variants | -- |
| W1 | weekend: v0 + vH2 replays on every day with 224 alpha | pmhost batch | staged | weekend cap |
| W2 | weekend: r6 engine dump, then 1102..1210 sampler rebuild with vH2 builders | engine batch | r6 STOPPED 12-19 (superseded by the SCS L3 replay); tickaudit pipeline took its slot | A2 |
| W3 | weekend: SZ winner (if any) on 1215 / 1216 | pmhost | after S-* | S-* result |
| R0 | 12-19: 22 docker container restarted by accident, all jobs killed; survey /work, requeue in order (vH2D, S-ii, ...), restart runner; then harden (runner start script, dead-pid requeue, atomic outputs + done markers, per-day checkpoints) | ops | recovery DONE: a2_dump + a6_r6 requeued (A2 keeps its 108 finished days), runner up at 72c/700G; jobq memory accounting fixed (c3c5a17: page cache no longer counted as outside use; 22 free 66 cores / 678 GiB); (a) auto-start needs one supervisord line outside /work = user's yes | -- |
| H1 | hosts: NUMA map + keeping system load off our cores, 22 and 98, written up in docs/HOST.md | read-only probes | new 12-19 | -- |
| LAT | tickaudit latency tables | tickaudit | DONE 12-19: result/latency_{channel,symbol,minute} in the 22 DataYes lake, 1008-1218, both vendors; summary in RECV_CUT.md (XTP ~12.5 ms ahead of DataYes on SZ; SH tick ~180 ms behind exchange time for both) | -- |
| G-SH | SH warm-up: why SH diverges at the open and settles at ~.76 | analysis | after SZ | -- |

## 0b. How PM built it (the author's design, as the decode shows it)

This report also serves to understand HOW the author researched the system, not only how much we reproduced. The
patterns below are read from the decoded code and data, not from any PM document; each line names its evidence.

The chain: L2 / L3 events -> 73 factor families (124 terms) -> 209 model inputs -> 4 session LightGBM models x 3 fits ->
alpha per snapshot -> run_s turns alpha into T+0 orders around a CSI 300 base position.

Factor themes (families grouped by what they look at; one family per line in section 1):

| theme | families | idea |
|---|---|---|
| order flow and aggressors | ZZAV ZZKP ZZOE ZZSO ZZRB ZZWF ZZHO ZZSF ZZAA ZZQO ZZXC ZZTS ZZKO ZZHT ZZOP | who is pushing now: new orders, cancels and takers, signed buy minus sell, large orders by size quantile, order age at fill |
| book shape and depth | ZZEF ZZEU ZZHK ZZRI ZZRO ZZOW ZZWJ ZZYG ZZPZ ZZBO ZZWA ZZAL ZZMO ZZLF ZZCB | where the liquidity sits: multi-level imbalances, micro-price, queue growth at the touch, full-depth size against volume and free float |
| resting-order population | ZZAG ZZIE ZZPP ZZHI ZZLK ZZOR ZZXT ZZYJ ZZUC ZZDW | the make-up of the queue: size and age distributions of resting orders per side, against yesterday's same-minute values |
| price path, trend, volatility | ZZAB ZZSA ZZBA ZZPK ZZHX ZZMH ZZXU ZZVX ZZUP ZZZS ZZRG ZZQF ZZXO ZZJX ZZBS ZZBT ZZJB ZZHJ ZZEG ZZVM ZZFQ | where price is in its range and trend: Ema ratios, RSI, SuperTrend, ZigZag swings, drawdown, volume at price, VWAP |
| activity against history and market | ZZFB ZZJA ZZZL ZZGH | today's amount against prior days and the index; beta-hedged return against the CSI 300 |
| static risk and style | ZZPE ZZEL | Barra style exposures and specific risk, constant through the day |
| state only (no model column) | ZZBD ZZEB ZZQJ ZZTX ZZUI CDC | carried helpers whose state other runs read |

Design patterns that recur:
- Intraday seasonality removed per stock: most book / flow quantities are divided by the same stock's same-time-of-day
  value over the last ~22 days (samplerS medians; mean of 3 days for some tables). The prior-day tables are therefore part
  of the factor, not an input detail (section 3).
- One clock for all decay: Emas with half-lives on a lunch-free trading clock (09:30 = 0, 0..14400 s), cut past 20
  half-lives; slow quantities carry across days through the .jz (13 families load the previous day's state).
- Bounded signed signals: (buy - sell) / (buy + sell) imbalances, cube-root or signed-square-root compression, clipping.
- Several scales per idea: one type runs several terms with different half-lives, levels or bins (zzxt .. zzxt6,
  zzqf .. zzqf10, zzie .. zzie5, list keys in ZZYG / ZZUP), and the model picks among them.
- The model is split by time of day (to 09:40, 10:00, 14:30, close), each session trained on its own rows to a similar
  sample size; the label is most likely a short volume-clock forward VWAP return, normalized across sessions (section 4).
- The strategy trades only around the held base (T+1): a cost band before the target moves, a 15 % participation cap,
  and a penalty ramp into the close (section 5).

## 1. Factors (one row per family)

Config: every numeric and state key PM's exec config sets for a term is in our constants with the same value (G4);
"blen" is the bin length (the user's "blend"), loadCp the previous-day load, list keys (ZZQF forOut, ZZUP hls, ZZYG btsList / hls)
run one chain per entry.
Columns: what the family computes; its config keys and how many terms of the type run (a type can run several terms with
different keys, e.g. zzxt .. zzxt6); whether it carries state in the .jz and which prior-day tables it reads; the grade
of its model columns (our engine vs PM's captured inputs, 7 days 1201-1209); the carried-state grade (PM's exec replayed
on our lake vs QD's .jz, 23 days since 11-09; "fail days pre / post" = days failed before / after the 11-09 seed change);
the engine file (research/engine/cpp/families/ unless noted). "near-miss" = some column between .99 and .999 on some day.

| family | what it computes | cfg keys / terms | carried state; tables | model columns | carried state vs QD | engine |
|---|---|---|---|---|---|---|
| ZZAA | Buy-minus-sell all-day sums of cancelled orders' resting age (a) and cancel count (b) (cancels vs book) | no cfg keys documented; 1 term zzaa (outputs a, b) | jz: no; tables: none | near-miss: all-day cancel counts off by 1-3 from one event: 300122 1208 (book queue-ahead drop, probe CRUCIBLE_BOOK_AHEAD=nobo), 002384 1207 (open) | - (no carried state) | zzag.hpp |
| ZZAB | Binned last price over an Ema of last price, minus 1 (snapshot) | hl, blen, loadCp; 2 terms zzab, zzab2 | jz: yes (loadCp: <term>.r Ema); tables: none | solved | fail days pre / post 11-09: 14 -> 1 | zzab_pm.hpp |
| ZZAG | Mean/sd of resting order ages per side, or old/mid/young order-count bid-ask imbalance vs mean+-sd band (book) | lvlId (0 = mean/sd path, else band path); 2 terms zzag, zzag2 | jz: no (stateless); tables: none | near-miss: zzag.c / .a fixed at the 09:30:00 row (af031df: 0-4 rows a day left); zzag2: the 11:30 lunch boundary | - (no carried state) | zzag.hpp |
| ZZAL | Full-depth book vwap / size imbalances vs a ref price and vs yesterday's same-bin values (book + snapshot) | hl, ptdata, ptdata2, dump; 1 term zzal; dump variant (raw sums out, not in engine) | jz: no; tables: ZZAL samplerS (an, bn, da, db), ZZDS samplerS (mb) | near-miss: SH bar-end rows (601916 1209 09:34:59, 601698 1207 09:39:59, 601225 1208 09:59:59): PM's book at row X holds L3 records with exch < X+1 that arrive after the snapshot; probe CRUCIBLE_SNAP_HOLD (02c8c40 / 61d8c7c) in grading | - (no carried state) | zzal.hpp |
| ZZAV | Decayed Ema of buy-minus-sell new-order notional imbalance in the first fxs seconds of each minute (orders) | fxs, hl; 2 terms zzav, zzav2 | jz: no; tables: none | solved | - (no carried state) | outs.hpp |
| ZZBA | Ema of day range (snapshot high/low widened by trades) over Ema of snapshot price (snapshot + trades) | none (half-lives are code constants); 1 term zzba | jz: yes (zzba.p / zzba.r Emas); tables: none | solved | F every day since 11-09 | zzba.hpp |
| ZZBO | Ema of cbrt(per-bin net added qty / depth over lvlId levels) per side, and buy-sell diff (order flow + book) | hl, lvlId, blen; 1 term zzbo | jz: no (no zzbo keys in .jz); tables: none | solved | - (no carried state) | zzbo.hpp |
| ZZBS | Log distance of price from mean price of least- and most-traded notional price cells in a binned window (snap+trades) | blen, qbt; 2 terms zzbs, zzbs2 | jz: no; tables: none | solved | - (no carried state) | zzbs.hpp |
| ZZBT | Decayed buy/sell volume per traded price: level/volume share above-below mid, log dist to max-volume level (trades) | cutoff, hl, lhl (engine name for the level-Ema half-life); 2 terms zzbt, zzbt2 | jz: no; tables: none | solved: zzbt2.h exact on the rows both sides have (802f48e) | - (no carried state) | zzbt.hpp |
| ZZCB | Ema of summed level-1 ask size x ask price over cumulative sell-trade amount (snapshot + trades) | Ema half-life only (private, key name not given); 1 term zzcb | jz: yes (zzcb.r Ema); tables: none | solved | F every day since 11-09 | zzcb.hpp, decoded.hpp |
| ZZDW | cbrt of Ema (once per bin) of resting bid order count minus yesterday's same-minute count (book + SOD table) | type, hl, blen, ptdata; 1 term zzdw | jz: no; tables: ZZHL samplerS (n) | solved | - (no carried state) | zzdw.hpp |
| ZZEF | Decayed Ema of multi-level order-flow imbalance (bid vs ask qty change) while the touch is unchanged (snapshot) | hl, lvlIdxList; 2 terms zzef, zzef2 | jz: no; tables: none | solved | - (no carried state) | zzef.hpp |
| ZZEG | Price channel mid (H+L)/2 incl. prior days over its own Ema (snapshot + trades + prior-day highs/lows) | zzeg: hl, loadCp; zzeg2: prevDays, blen (blen use unknown); 2 terms zzeg, zzeg2 | jz: yes for zzeg (zzeg.c.high/low, rEma, span), no for zzeg2; tables: prior days' high/low (chan.bin), no hstats class | near-miss: zzeg ~1e-5 from 09:30 on ex-rights stock-days (601816 1203, 300999 1208, 300124 / 300832 1209) and the day after (601816 1204); the full rescale (EX_RIGHTS.md) is best of the variants tried | fail days pre / post 11-09: 6 -> 1 | zzeg_pm.hpp |
| ZZEL | Two start-of-day constants (guessed: ZZDS msr and barra specific risk of T-1) (start-of-day tables) | no cfg keys documented; 1 term zzel (outputs a, b) | jz: no; tables: ZZDS samplerS (msr, guessed), barra SRisk T-1 (guessed) | solved | - (no carried state) | research/engine/sod.py |
| ZZEU | Ask-minus-bid depth imbalance over selected levels, summed over last N snapshots, scaled by best-level size (snapshot) | bts, lvlIdxList; 2 terms zzeu, zzeu2 | jz: no; tables: none | near-miss: the 13:00 afternoon open | - (no carried state) | outs.hpp |
| ZZFB | 800 x stock cumulative amount over CSI300 + CSI500 index amounts, now and from yesterday's same bin (snapshot + index) | blen, forH; 2 terms zzfb, zzfb2 (zzfb2 uses 399300 only) | jz: yes for zzfb (zzfb.c / c3 / c5 bins), no for zzfb2; tables: none | solved: day-end state differs from PM's dump (SCOREBOARD, State grade) | fail days pre / post 11-09: 4 -> 1 | zzfb_out.hpp |
| ZZFQ | Ema buy/sell volume-at-price profile sums (qty and qty x price) vs yesterday's profile, scaled (trades/orders/cancels) | hl, blen, ptdata; 1 term zzfq | jz: no; tables: ZZGW samplerS (qab, qa, qb, nab, na, nb) | solved | - (no carried state) | zzfq.hpp |
| ZZGH | Buy-sell trade amount imbalance over completed bins, plus a time-bin x band code using yesterday's bin codes (trades) | type, blen, loadCp; 2 terms zzgh, zzgh2 | jz: yes (<name>.c.<i> codes, <name>.nb offset); tables: none | solved | F every day since 11-09 | zzgh.hpp |
| ZZHI | Mean and median resting order size per side (first lvlId levels) vs yesterday's per-bin size stats (book + SOD table) | lvlId, ptdata; 2 terms zzhi, zzhi2 | jz: no (stateless); tables: ZZVC samplerS | solved | - (no carried state) | zzhi.hpp |
| ZZHJ | Amount-weighted log(price / yesterday's slot mid) sum over Ema of per-slot traded amount (snapshot + prior-day mids) | Ema half-life only (private, key name not given); 1 term zzhj | jz: yes (zzhj.p Ema, zzhj.c.<k> slot mids); tables: none | solved | fail days pre / post 11-09: 1 -> 0 | zzhj.hpp, decoded.hpp |
| ZZHK | Log of largest-qty bid level price over best ask, plus depth imbalances over Ema-counted levels (full book) | hl, lvlId; 1 term zzhk | jz: no; tables: none | solved | - (no carried state) | zzhk.hpp |
| ZZHO | Buy-sell imbalance of decayed new-order + cancel activity weighted by depth from own best (orders/cancels + book) | hl; 2 terms zzho, zzho2 | jz: no; tables: none | near-miss: the 13:00 afternoon open | - (no carried state) | zzho.hpp |
| ZZHT | Buy-minus-sell trade notional imbalance over the last N snapshot intervals (trades + snapshot) | bts; 1 term zzht | jz: no; tables: none | solved | - (no carried state) | outs.hpp |
| ZZHX | Ema of an RSI built from Emas of binned last-price up/down moves (snapshot) | type, hl, hlf, hlr, factor, blen, loadCp; 1 term zzhx | jz: none in 224's .jz (code can load zzhx.uEma / dEma / rEma; production starts empty); tables: none | solved: day-end state differs from PM's dump (SCOREBOARD, State grade) | not in the fail list | zzuc.hpp |
| ZZIE | Bid-ask imbalance of old/mid/young resting orders by age vs yesterday's per-bin age thresholds (book) | lvlId, ptb, ptdata; 5 terms zzie .. zzie5 | jz: no (stateless); tables: ZZQI samplerS (s, m) | solved | - (no carried state) | zzie.hpp |
| ZZJA | Signed sqrt of cumulative amount over prior days' same-minute average amount, times their daily total (snapshot) | name, type, prevDays, forH; 1 term zzja | jz: no; tables: 1min_src dollarVolumeTotal + CEDxr4d daily tot over prevDays (framework sampler), no hstats class | solved | - (no carried state) | zzja.hpp |
| ZZJB | Last price return vs previous close, and a time-bin x return-band code (snapshot) | blen; 2 terms zzjb, zzjb2 | jz: yes (zzjb.c.<k> day-end codes feed out[0]; model column .b does not use them); tables: none | solved | fail days pre / post 11-09: 1 -> 0 | zzjb.hpp |
| ZZJX | Mean binned log return since pre-close for price cells nearest / farthest from the current last price (snapshot) | type, hl (not read), blen, qbt; 3 terms zzjx, zzjx2, zzjx3 | jz: no; tables: none | solved: the first row after 11:30 fixed (ae3ca6a: the morning freeze runs through exchange 11:30:01) | - (no carried state) | zzjx.hpp |
| ZZKO | Decayed Ema of buy-minus-sell trade notional imbalance in the first fxs seconds of each minute (trades) | type, fxs, hl; 1 term zzko | jz: no; tables: none | solved | - (no carried state) | zzko.hpp |
| ZZKP | cbrt-scaled imbalance of decayed buy vs sell new-order notional Ema sums (orders) | hl; 1 term zzkp | jz: no; tables: none | solved | - (no carried state) | outs.hpp |
| ZZLF | Bid-ask imbalance of recently placed resting volume within size-quantile bounds, near the book mid (book) | lvlId, lt, low, high, name, type, ptdata (not read by ctor); 1 term zzlf | jz: no (stateless); tables: ZZAC samplerR (as/bs quantiles), ZZDS sampler (vr) | solved | - (no carried state) | zzlf.hpp |
| ZZLK | Bid-ask imbalance of the count of resting orders larger than yesterday's size threshold, first lvlId levels (book) | lvlId, ptdata; 3 terms (names not given in spec) | jz: no (stateless); tables: ZZUG samplerSS (m) | solved | - (no carried state) | zzyj.hpp |
| ZZMH | Signed sqrt of Ema of squared scaled drawdown from the day's highest snapshot price (snapshot) | hl, m, s, loadCp (m / s binding inferred); 1 term zzmh | jz: yes (zzmh.r Ema, zzmh.hm); tables: none | solved | fail days pre / post 11-09: 18 -> 20 | zzxu_pm.hpp (state: zzmh.hpp) |
| ZZMO | Bid-ask imbalance of volume placed in the last lt seconds still resting within lvlId levels (book) | lt, lvlId, name, type; 1 term zzmo | jz: no (stateless); tables: none | solved | - (no carried state) | zzmo.hpp |
| ZZOE | Decayed Ema of +-1 for new orders larger than their side's per-bin size quantile, gated by rest level (orders) | lsq, lvlId, hl; 1 term zzoe | jz: no; tables: ZZAC samplerR | solved: .9999+ since 923b83d | - (no carried state) | zzoe.hpp |
| ZZOP | Emas of order age at fill (buy/sell/all), last-age deviations, imbalance, and prior means (trades) | hl; 2 terms zzop, zzop2 (10 outputs a..j each) | jz: no; tables: ZZSQ samplerS (ab, a, b priors) | solved | - (no carried state) | zzop.hpp (+ sod.py for i / j) |
| ZZOR | Bid-ask imbalance of resting orders above/inside/below today's order-size mean+-sd band (orders + book) | lvlId; 2 terms zzor, zzor2 | jz: no; tables: none | near-miss: only the 09:30:00 row (ours 0, PM a band; 16-33 stocks a day): which orders PM's stats hold there is open | - (no carried state) | zzor.hpp |
| ZZOW | Ema of bid-ask imbalance of level-index-weighted order counts or log1p(qty) over all levels (book) | hl, dir, ls (unused), name; 2 terms zzow (dir s: log1p qty), zzow2 (counts) | jz: no; tables: none | solved | - (no carried state) | zzko.hpp |
| ZZPE | Five barra style exposures (STREVRSL, RESVOL, MOMENTUM, LIQUIDTY, EARNYILD) held constant (start-of-day) | fn; 1 term zzpe (outputs a..e) | jz: no; tables: barra style file (CEDxr4d sod barra exp), no hstats class | solved | - (no carried state) | research/engine/sod.py |
| ZZPK | (2 x day range - |last - open|) over Ema of last price (snapshot) | hl, loadCp; 1 term zzpk | jz: yes (zzpk.high / low / open, zzpk.p Ema); tables: none | solved | fail days pre / post 11-09: 13 -> 1 | zzpk_pm.hpp |
| ZZPP | cbrt / scaled diff of resting order counts (both/asks/bids, first lvlId levels) vs yesterday's per-bin counts (book) | lvlId, ptdata; 2 terms zzpp, zzpp2 | jz: no (stateless); tables: ZZQI samplerS (ab, a, b, cd, c, d) | solved | - (no carried state) | zzhi.hpp |
| ZZPZ | Touch-queue growth over 2 lags of a 10-snapshot ring: bid-ask growth imbalance and decayed 2x-growth counts (snapshot) | none (cfg entry empty; private zzpz.lag.0/1, zzpz.hl.0/1); 1 term zzpz | jz: no; tables: none | near-miss: zzpz.b / d on a few STAR / high-price stocks (688506, 600519, 688072 ...) from mid-morning | - (no carried state) | zzpz.hpp |
| ZZQF | ZigZag swing stats (max swing, position, swing diffs) on a kernel-smoothed log mid (snapshot) | sthspan, sOrder, jumpval, ptdata, forOut (zzqf2 only); 10 terms zzqf .. zzqf10 | jz: no; tables: ZZDS samplerS (h, for int-jumpval terms) | solved | - (no carried state) | zzqf.hpp |
| ZZQO | Buy-minus-sell counts, qty and notional of orders coming to rest per interval; qty vs yesterday's bin (orders + book) | ptdata, dump; 1 term zzqo; dump variant (zzqo.q) | jz: no; tables: ZZQO samplerS (q) | near-miss: zzqo.a / b / e / f off by one order on STAR stocks (688506, 688082); zzqo.c 300122 1208: off by one rested order in 11:12:00-03 (input equals raw; probe CRUCIBLE_ZZQO_TRACE, 9337558) | - (no carried state) | zzyg.hpp |
| ZZRB | Decayed Ema of +-1 per aggressive order once it reaches mlc fills, clipped to [-5, 5] (trades) | hl, mlc; 1 term zzrb | jz: no; tables: none | solved | - (no carried state) | zzrb.hpp |
| ZZRG | Ema volatility of the mid around its own Ema, scaled by 1/sqrt(price level) (snapshot) | hl; 1 term zzrg | jz: no; tables: none | solved | - (no carried state) | zzrg.hpp |
| ZZRI | Weighted mean depth level per side (log1p qty or order count), its gap to the other best, and imbalance (full book) | type, dir; 2 terms zzri (dir s), zzri2 (dir ns) | jz: no (stateless); tables: none | solved | - (no carried state) | zzri.hpp |
| ZZRO | Depth micro-price over first lvlId levels vs mid and their Emas, plus Ema and sd of its log changes (book) | hl, lvlId; 2 terms zzro, zzro2 | jz: no; tables: none | solved | - (no carried state) | zzro.hpp |
| ZZSA | Binned day high and day low relative to an Ema of last price (snapshot) | hl, blen, loadCp, dumpCp; 2 terms zzsa, zzsa2 | jz: none in 224's .jz (loadCp / <term>.r Ema in code; production starts empty); tables: none | solved | not in the fail list | zzsa_pm.hpp |
| ZZSF | Ema of relative distance of cancelled live orders from the opposite best price, per side (cancels + book) | hl; 1 term zzsf | jz: no; tables: none | solved | - (no carried state) | zzjx.hpp |
| ZZSO | Decayed Ema of +-1 for large new orders (above size quantile) priced near the book mid, clipped (orders) | lsq, lvlId, hl; 1 term zzso | jz: no; tables: ZZAC samplerR, ZZDS sampler (vr) | solved | - (no carried state) | zzso.hpp |
| ZZTS | Buy-initiated trade notional since the previous output vs yesterday's same-time profile (trades) | dump, ptdata; 1 term zzts; dump variant (raw sums) | jz: no; tables: ZZTS samplerS (q) | solved | - (no carried state) | zzts.hpp |
| ZZUC | Emas of mean size of orders that came to rest today (both/ask/bid) vs yesterday's sizes, raw cbrt and scaled (orders) | type, hl, blen, ptdata; 1 term zzuc | jz: no; tables: ZZUG samplerS (ab, a, b, cd, c, d) | near-miss: stock 002384 on 1201 / 1207 | - (no carried state) | zzuc.hpp |
| ZZUP | Fast over slow Ema of snapshot price (snapshot) | none; 1 term zzup | jz: yes (zzup.pf / zzup.ps Emas); tables: none | solved | fail days pre / post 11-09: 14 -> 1 | zzup.hpp |
| ZZVM | Running VWAP (carried from prior days) over its own time-Ema (trades) | hl, loadCp; 2 terms zzvm, zzvm2 (zzvm2 held) | jz: yes (<term>.c.v / c.tpv, c.re Ema); tables: none | solved | F every day since 11-09 | outs.hpp (state: zzvm.hpp) |
| ZZVX | Double-Ema ratio chains of the day range: carried running range (a) and snapshot day range (snapshot) | hl; 1 term zzvx (outputs zzvx, zzvx.a) | jz: yes (six Emas, zzvx.high / low); tables: none | solved | fail days pre / post 11-09: 22 -> 14 | zzvx_pm.hpp |
| ZZWA | Full-depth resting qty and notional vs volume, free float and yesterday's profiles, with lagged diffs (book + trades) | ptdata0, ptdata, ptdata2, dump, useOb; 1 term zzwa (outputs a..k) | jz: no; tables: ZZWA samplerS (aq, bq, bn, an), ZZMS samplerS (n), CEDxr4d daily SOD (freeshare) | near-miss: as ZZAL (SH bar-end rows, CRUCIBLE_SNAP_HOLD in grading) | - (no carried state) | zzwa.hpp |
| ZZWF | Decayed Ema of +-1 per taker order whose cumulative fills reach its side's size quantile, clipped (trades) | hl, lq, mlc (unused); 1 term zzwf | jz: no; tables: ZZCR samplerR | solved | - (no carried state) | zzwf.hpp |
| ZZWJ | Multi-level step order-flow imbalance (bid minus ask) over 4 snapshot lookbacks, scaled by recent max (snapshot) | none (cfg has name / type only; private zzwj.lb.0..3); 1 term zzwj (outputs a..d) | jz: no; tables: none | near-miss: the 13:00 ring cluster; zzwj.a-c on the same STAR stocks as ZZPZ | - (no carried state) | zzwj.hpp |
| ZZXC | Per-interval buy-minus-sell trade counts, qty and amount; qty / amount vs yesterday's profile (trades) | ptdata, dump; 1 term zzxc; dump variant (raw sums) | jz: no; tables: ZZXC samplerS (q, n) | near-miss: as ZZAL (SH bar-end rows, CRUCIBLE_SNAP_HOLD in grading) | - (no carried state) | zzie.hpp |
| ZZXO | Minus the price-weighted mean bin index over the last 30 binned last prices (snapshot) | blen; 1 term zzxo (held in engine) | jz: yes (zzxo.last, zzxo.r.<i> tail); tables: none | solved | fail days pre / post 11-09: 3 -> 1 | zzxo.hpp |
| ZZXT | Bid-ask count of resting orders above an Ema size band, or today's mean order size vs its Ema in cd units (orders+book) | lvlId (sign selects mode), hl, ls (unused), name; 6 terms zzxt .. zzxt6 | jz: no; tables: ZZUG samplerSS (ab, cd) | solved | - (no carried state) | zzxt.hpp |
| ZZXU | SuperTrend on day (H+L)/2 with Ema-range width: sqrt(range Ema / price Ema) and band / price (snapshot) | type, hl, tm, loadCp; 1 term zzxu | jz: yes (zzxu.p / a Emas, high, low, lower, upper, last, dir); tables: none | solved | F every day since 11-09 | zzxu_pm.hpp |
| ZZYG | Decayed Emas of bid-ask imbalance of rising / falling touch-queue trends over lagged snapshots (snapshot) | hls, btsList (lists, one output pair per entry); 2 terms zzyg, zzyg2 | jz: no; tables: none | near-miss: the 13:00 afternoon open | - (no carried state) | zzyg.hpp |
| ZZYJ | Bid-ask imbalance of resting order age sums, bucketed by size vs an Ema band or yesterday's band (orders + book) | hl, lvlId, ptdata; 5 terms zzyj .. zzyj5 | jz: no; tables: ZZUG samplerSS (m, s) | near-miss: the 11:30 lunch boundary; zzyj*.a / .c through ZZUG's tables | - (no carried state) | zzyj.hpp |
| ZZZL | Beta-hedged log return of stock vs CSI300 against binned, minute and daily refs of last 3 days (snapshot + index) | prevDays, blen, forH, hl, lvlIdxList, name; 2 terms zzzl, zzzl2 | jz: no (not loadCp); tables: stsfile daily dicts, 1min_src minute refs, CEDxr4d SOD ret_adj, barra PBeta (no hstats class) | solved | - (no carried state) | zzzl.hpp |
| ZZZS | Ema(price - open) over Ema(day range), and its deviation from its own Ema (snapshot) | hl, loadCp; 1 term zzzs | jz: none in 224's .jz (loadCp of zzzs.c / h / r in code; production starts empty); tables: none | solved | not in the fail list | zzrg.hpp |
| CDC | State only: PM's common block, cdc.lp = the day's last trade price (trades) | no cfg keys documented; 1 family, no model column | jz: unknown (cdc.lp is in the .jz; whether it is loaded is not documented); tables: none | state only | not in the fail list | cdc.hpp |
| ZZBD | State only: log-price and log-return Emas on snapshot and trade clocks, plus sums of abs(return - mean) | hl, hlL (engine reads zzbd.hl / zzbd.hlL; PARAMS.md says none); 1 family, no model column | jz: yes (zzbd.pEma/rEma S/T, drSumS / drSumT); tables: none | state only | F every day since 11-09 | zzbd.hpp |
| ZZEB | State only: 100 s Ema of the mid (zzeb.p) and zzeb.r, an Ema of -p log2 p of price over that average (snapshot) | private half-lives only; 1 family, no model column | jz: yes (zzeb.p, zzeb.r Emas); tables: none | state only | fail days pre / post 11-09: 17 -> 6 | zzeb.hpp |
| ZZQJ | State only: 30 s trade-clock Ema of the day's running VWAP, plus volume / amount totals (trades) | no cfg keys documented; 1 family, no model column | jz: yes (zzqj.r Ema, zzqj.v / tpv); tables: none | state only | F every day since 11-09 | zzqj.hpp |
| ZZTX | State only: trade Ema zztx.r; engine reads it as cumulative sell VWAP minus buy VWAP, rule not fitted (trades) | private half-life only; 1 family, no model column | jz: yes (zztx.r Ema); tables: none | state only | F every day since 11-09 | zztx.hpp |
| ZZUI | State only: Kaufman adaptive average on a 10 s snapshot-price grid and its Ema (guessed) (snapshot) | private window, fast, slow, step, count, half (guessed); 1 family, no model column | jz: yes (zzui.r Ema, zzui.k; zzui.r.0..9 grid dumped); tables: none | state only | F every day since 11-09 | zzui.hpp |

Open across families (model columns):
- Rows: PM scores a snapshot when its cumulative amount, bid1 size or ask1 size changed (exact). It also scores 26-65
  quote-only snapshots a day that we skip; their rule is open. Forcing them (oracle) removes 74 % of the missed cells.
- The 13:00 afternoon open (zzho, zzyg, zzfe, zzeu, zzwj): misses for one ring length after 13:00.
- SH snapshot timing: an SSE row stamped X holds L3 records up to ~180 ms after the snapshot (zzal, zzwa, zzxc).
- STAR / high-price stocks (688506, 688082, 688072, 600519): one order counted differently per event (zzpz, zzwa, zzwj, zzqo).
- The first ten minutes on ex-rights days (zzeg, zzeg2).
Carried state: PM's end-of-day dump differs from the replay's state in three known ways (zzhx .t 180 s earlier and 7
extra keys; zzui small differences; zzfb's c5 table dumped one day behind, rounded to 100).

## 2. How the grades are made

- Model columns: PM's 209 model inputs per scored snapshot, captured by a LightGBM shim on a PM replay of the day (no
  dumpCp: a dumpCp run zeroes zzhj, floors zzxo, shifts zzfb.b). Our engine runs on the same rings, the same prod files
  and the same seed .jz, every knob at default. exact = float32(ours) == PM. Golden freeze: columns exact on every
  shared row are frozen per day; a regression fails (research/pm_daily/golden_check.py).
- Carried state: PM's exec (BTE library) replayed in a sandbox on our lake, seeded with QD's sod/<D>.jz, its end-of-day
  .jz compared key by key with QD's p1_intrading_dcp/<D>.jz (jzg). E exact, e Ema within tolerance, c counts only, F fail.
- Alpha: the exec replay's alpha against 224's live `trk SIG` alpha, joined on (sid, src_epoch): pearson, per stock-day
  spearman p50, exact share, |d| p50.
- Our alpha from our features (1204, PM's model): .9966 of rows within 1e-9 of PM's replay alpha, pearson 1.0000; the
  first ten minutes .977.

Model-column grade on 22 (engine 640348e0, PM's captures of the same replay, HS300, defaults):

| day | exact on every shared row | >= .999 | >= .99 | mean exact | missed cells | PM-only rows |
|---|---|---|---|---|---|---|
| 1202 | 173 | 209 | 209 | .99997 | 2,692 | 26 |
| 1208 | 172 | 208 | 209 | .99993 | 6,927 | 64 |
| 1210 | 170 | 207 | 209 | .99993 | 8,315 | 53 |
| 1211 | 173 | 208 | 209 | .99995 | 9,842 | 27 |

Missed cells by group (1208 / 1202 / 1210 / 1211): zzeg 1,172 / 0 / 1,689 / 7,211 and zzeg2 0 / 0 / 2,500 / 0 (ex-rights);
zzpz.d 1,622 / 637 / 933 / 928, zzpz.b 1,053 / 467 / 611 / 349, zzwa.f-k ~110-320 each, zzwj 40-242, zzqo 21-62 (STAR /
high-price); zzxc 1-45 (zzal exact); the 13:00 cluster nearly gone (zzho 1202 only); lunch zzyj.d / zzyj2.a 22-34; also
zzro.e 88-113, zzht 24-107, zzbs2.b 32-103.

Earlier grade (97, base1213a + f48eb53; rings: lake = rebuilt from the tick lake, verbatim = cut
from 97's shm):

| day | rings | columns exact >= .99 | >= .999 | mean exact | exact on every shared row |
|---|---|---|---|---|---|
| 1201 | lake | 209 | 193 | .9998 | 145 |
| 1202 | lake | 209 | 206 | .9999 | 151 |
| 1203 | lake | 209 | 205 | .9999 | 151 |
| 1204 | verbatim | 209 | 202 | .9998 | 149 |
| 1207 | lake | 209 | 204 | .9999 | 151 |
| 1208 | verbatim | 209 | 191 | .9998 | 111 |
| 1209 | - | 209 | 199 | .9998 | 132 |

7 days together: 39,364 missed cells, 164 / 209 columns exact on all 7. These grades ran on 97 (retired); they move to
22 once the alpha gate holds (G1 column "engine").

## 3. Sample tables fed before the open (PM's hstats, per day)

Every table below is read by the factors at start-up. The exec replays always load PM's / QD's own copy, so an open row
here does not touch the exec or alpha grades; it decides whether OUR engine can run without PM's files. Definitions,
candidates tried and numbers: specs/STATIC_INPUTS.md. Per-day match: section 7 (G3).

| table | kind | read by | rule state | our build vs PM |
|---|---|---|---|---|
| ZZDS h l c o ms msr | samplerS, 22-day median | ZZQF, ZZEL | solved | daily values exact; samplerS exact |
| ZZDS mb | samplerS | ZZAL | close | 15:00 row exact .45, rel 1e-3 .98 |
| ZZDS vr | sampler.nc (30 min) | ZZSO, ZZLF, run_s | parked | median ratio 1.000, 44-57 % within 1e-3; PM-side spikes not reproducible |
| ZZXC q n | samplerS | ZZXC | close | exact .97 (22 days) |
| ZZTS q | samplerS | ZZTS | close | exact .95 |
| ZZQO q | samplerS | ZZQO | parked | rule known, +-1 % per cell |
| ZZAL an bn | samplerS | ZZAL | close | spearman .9999, ratio .994-1.000, exact 0 |
| ZZAL da db | samplerS | ZZAL | unknown | -- |
| ZZMS q n | samplerS | ZZWA, ZZDW | close | snapshot cumulative fits, ratio 1.000, exact 0 |
| ZZWA aq bq an bn | samplerS | ZZWA | open | market-wide HS300 mean (pearson .98-.9997), level +-2-7 % |
| ZZUG (S) | samplerS | ZZUC | open | 3-day mean of zzuc dump, spearman .995-.999, level .94-.98 |
| ZZUG (SS cube) | samplerSS | ZZYJ, ZZXT, ZZLK | partly | m = p90, s = p50 of rested size (ratio 1.00); rest unknown |
| ZZGW | samplerS | ZZFQ | open | mean3 spearman .97-.98, level 6-10 % low |
| ZZVC ab a b ef e f | samplerS | ZZHI | close | median over ~22 days, exact .43-.54 (one lot step) |
| ZZVC cd c d | samplerS | ZZHI | solved (rule) | sd over all resting orders of the side; r50 1.003 / .979 / 1.031, spearman .96-.97 |
| ZZQI | samplerS | ZZPP, ZZIE | solved (rule) | mean3 of zzie dumps, ratio 1.0000, spearman .9993+, exact 0 |
| ZZHL n | samplerS | ZZDW | close | day-so-far mean, mean3 r50 1.017; on DataYes r50 1.0006 / sp .98 |
| ZZSQ ab a b | samplerS | ZZOP | parked | per fill mean3, ratio .977-.979 |
| ZZAC | samplerR (parquet) | ZZSO, ZZOE, ZZLF | open | population = all submitted orders (plain ac); sample seed = day; over-days step open |
| ZZCR | samplerR (parquet) | ZZWF | open | population = plain cr (each order once, single fills in); per-cell numpy midpoint of one sample; over-days step open |
| 1min_src, index/1min_src | minute bars | ZZZL, ZZJA | solved | stock fields exact; index cumVol / cumTo differ by PM's 100-unit rounding |
| CEDxr4d, Barra | daily reference | ZZPE, ZZEL, ZZZL, ZZWA | solved (Barra) | Barra in our CED store equals PM's CEDxr4d/sod/barra exactly (5 days, all 53 exposure and 10 stats fields, float64, every stock; PM's file D = our data of D-1); the daily SOD / EOD part still to compare |

Over-days rule per table and how PM's table was paired in the fit (23 names a table by its last data day t, 224 by the
day it is used, t + 1; every fit paired 23[t] with our days through t = lag 0, and also scored lag 1; lag 0 won):

| table | over-days rule | PM table paired | lag |
|---|---|---|---|
| ZZQI ab a b cd c d m | mean of 3 days | 23[t] = data through t | 0 |
| ZZUG / ZZUG samplerSS | mean of 3 days | 23[t] | 0 |
| ZZGW | mean of 3 days | 23[t] | 0 |
| ZZSQ ab a b | per-fill mean of 3 days | 23[t] | 0 |
| ZZHL n | day-so-far mean, then mean of 3 days | 23[t] | 0 |
| ZZAC / ZZCR / ZZVC | median of 22 days (ZZAC / ZZCR being refit) | 23[t] | 0 |
| engine start-of-day reads (sod.py ZZSQ / ZZDS) | - | 23[D-1] as the sod of D (fixed 12-17; it was 23[D]) | - |

samplerR decision flips with our one-day table (0929 table used on 0930): zzwf .011, zzso / zzoe .029, zzlf .034. The
over-days fit (pool / med over 22 days) runs in q22b on 22 after the DataYes rebuild.

## 4. Model

| item | state |
|---|---|
| what | LightGBM text models, monthly: tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}, four session sub-models (s1 to 09:40, s2 to 10:00, s3 to 14:30, s4 to the close), alpha = mean of the 3 fits; 209 inputs (lgb_fn_v1_209_cte) |
| our side | research/train predicts with PM's model files; on 1204 / 1208 our alpha from PM's inputs equals PM's replay alpha to 1e-13 |
| where | 224 live exec: prodfiles models/tk5m/<YYYYMM>/lgb/livev1_fit{1,2,3}/model_s{1..4}.txt (month folders are links); feature list lgb_fn_v1_209_cte.csv (224 only, mtime 08-31). 23 holds the same model files |
| fits in use | three distinct fits: 2026-08-02 (months 202509-202604), 2026-09-04 (202601.updated, 202605-202608), 2026-10-22 (202609-202612). Last change 10-22 |
| change watch | the nightly job on 22 records every model file's size / mtime / md5 on 224 and 23 and flags any change (section 7, G5) |
| why it matters | a new month's model or a retrain changes the alpha even when every feature is exact |
| how PM trains it (known) | read from the boosters (docs/TRAIN.md): learning rate .03, 2000 trees saved of num_iterations 3000 (selection rule unknown), bagging .9; each session trained on its own rows, sampled to ~45-53M rows per session; fit1 and fit3 are the same run (thread non-determinism only), fit2 differs in seeds; the label is a fraction, near zero mean, normalized across sessions |
| label (12-17 out of sample) | objective = plain L2 regression, 1 class, 2,000 trees in all 12 files. On 224's production alpha (1208 / 1215 / 1216, unseen by the 12-12 scan): a forward VWAP beats mid in every session (corr s1 .20-.21, s2 .25-.28, s3 .30-.35, s4 .32-.39) and the best volume-clock size grows by session (~100k yuan s1 / s2, 250k s3, 1M s4), as in TRAIN.md. Calibration test (alpha std / (corr x label std), uniform across sessions for the right scaling): raw labels are the most uniform (log-sd .12-.31); per-timestamp z-score (.37-.53) and vol-normalized (.58-1.12) are worse, so the label is a RAW short forward return and the slopes < 1 are ordinary out-of-sample over-dispersion. Left open: short fixed-time mid (t10 / vc50k mid fit the scale tests) vs a session-growing volume-clock VWAP (fits the ranking); only a retrain can split them. Files: 22 /work/gt79x/E/label/ |
| source of truth | PM's training config and program are not available to us (user, 12-15): the recipe is inferred from the model files alone (params block, leaf counts, feature_infos, tree counts, split gains) plus retrains that arbitrate between candidates |
| recipe across fits (36 files) | the three fits (08-02 / 09-04 / 10-22) use one identical parameter block; within a fit only the six seeds differ; exactly 2,000 trees in every file (a fixed count, no early stopping); bagging .9. Unbagged rows per session s1 / s2 / s3 / s4: 08-02 49.7 / 47.3 / 41.5 / 41.0 M, 09-04 50.2 / 48.0 / 42.4 / 41.7 M, 10-22 59.1 / 56.9 / 50.6 / 49.6 M: flat over the first month, then +18-21 % (the window grew from 63 to 75 days; the universe did not grow). Within a fit, fit1 and fit3 were trained on the same rows (identical feature ranges), fit2 on a different sample. Barra / CED-fed columns carry .24 / .20 / .13 / .12 of the split gain (s1..s4) in every fit; s3 / s4 are led by zzro2 in every fit; the 10-22 s1 ranking moves zzgh / zzgh2 / zzro2 / zzfb2 ahead of zzeg |
| window | a rolling window, not expanding: the s1 row counts fit the 9-index union (flat at ~3,950 names) x 200 slots over the last 63 trading days for the 08-02 and 09-04 fits (error .3 / .6 %) and 75 days for the 10-22 fit (.5 %, about 07-01 .. 10-21); no single length fits all three. feature_infos cannot pin the dates (exposure extremes recur on unrelated days, even on PM's own values) |
| how PM trains it (open) | the label: a retrain on PM's own inputs says a VOLUME-CLOCK forward VWAP return beats fixed-time ones, with the best horizon per session (s1 / s2 short, ~10 s / 10-50k yuan; s3 / s4 long, ~0.5-1M yuan), not pinned; training window, universe, sample filters, the tree-count selection |
| our trainer | research/train (train_tk5m.py / predict_tk5m.py) reproduces the shape (sessions, 3 fits, PM's params and seeds); run on synthetic data and on 7 days of PM's captured inputs; no panel builder yet (label price + index joined to the engine matrix) |
| next (user, 12-15) | learn how PM trains the model and train equivalent models: settle the label and window, build the panel from our engine's features, accept on the 3-fit mean vs PM's per session (PM's own 3-fit mean vs a single fit: pearson .98-.997) |

## 5. Strategy (run_s, libcatchRun.so)

| item | state |
|---|---|
| decoded | PM's 2026-12-04 build read function by function (specs/RUN_S_ALG.md); our plugin sht-demo feat/run-s-pm, `size_mode: "pm"` |
| checked | GTp bit-equal on 22 log rows; send-or-not on 20 rows; side / price / qty on 3 orders; vpen ramp and poscst on all stocks of a day (RUN_S_ALG 9-10) |
| builds on 224 | 2fa614 (content 11-27, live ~11-27..12-04, carries an offline trading stack), e6d437 (12-04..12-09), 1c4b54 (from 12-10, = /tmp/zyq) ; e6d437 and 1c4b54 have identical symbol sets. The later builds are stripped and only compared by anchors (specs/RUN_S_PLUGINS.md 6) |
| not done | a full-day parity run: the same alpha (224 trk SIG) and book into our plugin under the mock host, compared with 224's trk ORD / SEND / REJ / CXL / TRD per 30 minutes, per stock and per risk reject. Baseline counts from 224: section 7 (G6) |
| open decisions | Check's lower edge on an ALPHA event: an alpha stamped below the stored book's stamp - EPS is not acted on (two processes stamp the same book). Its rate on 224 is being measured; the ~1.5M Check lines a day are book events (normal flow). Also: which rules changed after 12-04 |

## 6. Inputs: ours vs PM / QD (provenance)

Hosts by label: "224" = QD production, "23" = PM's research share, "22" = ours.

| input | ours (22) | PM / QD | known differences |
|---|---|---|---|
| market data | DataYes L2 files -> tickaudit lake (build v2m, 9-index member union, per-day `_ready`); an XTP lake for stamp studies | QD: live DataYes shm rings on 224 (22's rings carry the same feed) | DataYes vs XTP receive stamps 45-57 ms; v2m equals the old v2u lake on min1 (97 of 98 days; 0930 differs only by universe) |
| min1 | research/pm_daily/min1_build.py -> min1store (Parquet) | 23 1min_src, index/1min_src (copied to 22 as reference) | see section 3 |
| CED / Barra | our CED store (WindDB), Barra from vendor files | the user's own CED production feeds PM (23 CEDxr4d) | Barra identical (file D = data of D-1); daily SOD / EOD to compare |
| sample tables | built from the lake (section 3) | 224 hstats sod/HS300/<FAM>/<D> = the tables used on day D; 23 holds the SAME file under <D-1> (checked 32 of 32) | audit: the chainA mirror read 23[D] as sod D (one day of look-ahead in the ZZSQ / ZZDS start-of-day inputs, i.e. zzop / zzel; being fixed, the D pilot reruns); the samplerR / samplerS fits score lag 0 and lag 1 and the hstats compares pair 23's naming correctly; the 97-era grades read 224's own tree (correct) |
| .jz seed | 224 sod/<D>.jz (QD's previous-day end state) | QD loads the previous day's .jz from Mon 11-09; before that it started each day from zero | grade pre-11-09 days against a zero-seed run |
| factor code | (a) PM's own exec (BTE library) replayed in a sandbox on our lake; (b) our C++ engine | the same BTE library family in QD's exec | -- |
| alpha | exec replay alpha, graded by la.py | 224 chrono `trk SIG` lines (alpha.parquet only for 1204 / 1207-1209) | 1202 / 1210 / 1211 low (.69-.73), cause open (late start refuted; on 1210 every stock differs from its first mark after 09:30); same 300 sids, same rows, no SIG gap > 60 s, lake normal |

## 7. Per day (generated on 22)

The full generated report (G1 days, G2 factor x day / layer 1, G4 param audit, G5 model) is /work/status/STATUS_GEN.md
on 22, rewritten by the nightly job (research/pm_daily/status_report.py). Only the G1 days table is copied here, one row
per night. Letters: E exact, e ema / near, c count only, F fail, w waiting for data, - not run.

<!-- BEGIN GENERATED (do not edit by hand) -->
### G1 Days

One row per day with any output, newest first. market = lake build (v2m / v2u; w = waiting); min1 = ours vs PM 1-min bars; sampler-in = our raw samplerR / PM's tables; late sod = QD start-of-day inputs (hstats sod + seed .jz) replaced on 224 after QD started (N rewr: md5 differs from the 09:20 copy in pm_ref/224/qd_inputs; N by mtime: no copy, source mtime after 09:15); seed = our replay seed (n prev-day 224 .jz, z day keys zeroed) / QD's regime; layer1 = end-of-day .jz family counts, then the rings the replay ran on (xtp = XTP lake for trades / orders AND snapshots, receive stamps floored to 1 ms, QD's own source; dy = DataYes lake, used when the XTP day is not ready); alpha = pearson of exec replay vs 224 SIG (QD plugin build); model = month folder and the fit it carries.

| day | market | min1 | sampler-in | late sod | seed | layer1 | engine-209 | alpha | model | strategy |
|---|---|---|---|---|---|---|---|---|---|---|
| 20261216 | v2m+xtp | - | -/ZZAC,ZZCR | 0 rewr | -/prev | - | pending | 0.984 (1c4b54) | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261215 | v2m+xtp | e | -/ZZAC,ZZCR | 0 by mtime | n/prev | E4 e9 c1 F8 xtp | pending | 0.987 (1c4b54) | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261214 | v2m+xtp | e | ours/ZZAC,ZZCR | 0 by mtime | z/prev | E4 e14 c2 F2 xtp | pending | 0.974 (1c4b54) | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261211 | v2m+xtp | e | ours/ZZAC,ZZCR | 18 by mtime | z/prev | E0 e5 c5 F12 dy | pending | 0.733 (1c4b54) | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261210 | v2m+xtp | e | ours/ZZAC,ZZCR | 2 by mtime | z/prev | E2 e6 c3 F11 dy | pending | 0.706 (1c4b54) | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261209 | v2m+xtp | e | ours/ZZAC,ZZCR | 0 by mtime | z/prev | E2 e7 c3 F10 dy | pending | - | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261208 | v2m+xtp | e | ours/ZZAC,ZZCR | 0 by mtime | z/prev | E5 e15 c1 F1 xtp | pending | 0.975 (e6d437) | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261207 | v2m+xtp | e | ours/ZZAC,ZZCR | 0 by mtime | z/prev | E2 e7 c1 F12 dy | pending | 0.976 (e6d437) | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261204 | v2m+xtp | e | ours/ZZAC,ZZCR | 0 by mtime | z/prev | E2 e7 c3 F10 dy | pending | 0.884 (2fa614(inlined)) | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261203 | v2m+xtp | e | ours/ZZAC,ZZCR | 0 by mtime | n/prev | E3 e4 c1 F14 dy | pending | 0.990 (2fa614(inlined)) | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261202 | v2m+xtp | e | ours/ZZAC,ZZCR | 18 by mtime | z/prev | E2 e2 c1 F17 dy | pending | 0.692 (2fa614(inlined)) | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261201 | v2m+xtp | e | ours/ZZAC,ZZCR | 0 by mtime | z/prev | E2 e5 c3 F12 dy | pending | - | tk5m/202612 = fit 10-22 | pending (G6) |
| 20261130 | v2m+xtp | e | ours/ZZAC,ZZCR | 0 by mtime | z/prev | E3 e4 c2 F13 dy | pending | 0.995 (2fa614(inlined)) | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261127 | v2m+xtp | e | ours/ZZAC,ZZCR | 0 by mtime | z/prev | E3 e6 c2 F11 dy | pending | 0.999 (2fa614(inlined)) | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261126 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E3 e7 c0 F12 dy | pending | 0.999 (unknown) | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261125 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E3 e5 c1 F13 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261124 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E2 e6 c3 F11 dy | pending | 0.991 (unknown) | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261123 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E2 e6 c2 F12 dy | pending | 0.996 (unknown) | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261120 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E1 e6 c3 F12 dy | pending | 0.998 (unknown) | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261119 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E3 e6 c2 F11 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261118 | v2m+xtp | e | ours/ZZAC,ZZCR | - | -/prev | - | pending | 0.996 (unknown) | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261117 | v2m+xtp | e | ours/ZZAC,ZZCR | - | -/prev | - | pending | 0.998 (unknown) | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261116 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E3 e5 c1 F13 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261113 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E2 e7 c1 F12 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261112 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E3 e7 c1 F11 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261111 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E2 e6 c2 F12 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261110 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E2 e4 c2 F14 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261109 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/prev | E3 e6 c1 F12 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261106 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E0 e5 c5 F12 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261105 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e0 c2 F18 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261104 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E0 e0 c3 F19 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261103 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E0 e0 c5 F17 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261102 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E0 e0 c1 F21 dy | pending | - | tk5m/202611 = fit 10-22 | pending (G6) |
| 20261030 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e0 c5 F15 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261029 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e0 c3 F17 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261028 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e0 c4 F16 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261027 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e0 c4 F16 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261026 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E1 e0 c6 F15 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261023 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e0 c5 F15 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261022 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e0 c5 F15 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261021 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E1 e0 c5 F16 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261020 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e0 c5 F15 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261019 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e0 c3 F17 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261016 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E0 e5 c4 F13 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261015 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E0 e4 c5 F13 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261014 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E3 e4 c2 F13 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261013 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E3 e4 c1 F14 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261012 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e5 c2 F13 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261009 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E3 e5 c2 F12 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |
| 20261008 | v2m+xtp | e | ours/ZZAC,ZZCR | - | z/zero | E2 e5 c3 F12 dy | pending | - | tk5m/202610 = fit 10-22 | pending (G6) |

Days before 20261008: 104 (20260506..20260930), not listed; fronts with output: market, min1, samplerR. Every day is in STATUS_GEN.md on 22.

<!-- END GENERATED -->
