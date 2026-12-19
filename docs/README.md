# docs -- current state only

Every file here describes how things are now. History (round reports, dated logs, superseded readings) lives in git.
When a fact changes, edit the sentence that states it; do not append a dated note.

## Our own strategy
| file | what it holds |
|---|---|
| design/README.md | What we build, layer by layer (samplers, factors, model, strategy): purpose, PM's implementation, our source-independent definition, PM artefacts, verification |

## PM alpha reproduction (the active work)
| file | what it holds |
|---|---|
| STATUS.md | THE progress report, latest state only: every factor, sample table, model, alpha and strategy front, plus the per-day grades generated on 22 |
| PM_DAILY_PIPELINE.md | One PM trading day end to end: static files + yesterday's state -> day-end alpha; the evidence to keep per run; the static / market data error table |
| PM_DATA.md | PM's data and model formats: .mp market data, 1min_src, samplerR / samplerS, the day-end .jz, the tk5m models, CED inputs |
| TRAIN.md | The tk5m training / prediction skeleton (research/train): config keys, label registry, commands, what is still unknown |
| PM_RUNTIME_RUN.md | How to run PM's own runtime on 97 (staging, sandbox, capture), with each rule's reason |
| specs/ZZ*.md | One decoded spec per PM factor family (slots, state, outputs, open items) |
| specs/PARAM_CATALOG.md + .tsv | Every PM parameter, all layers (825 rows): cfg keys, hard-coded literals, structural choices, and which are tunable |
| specs/PARAMS.md | The cfg keys per family and what they mean (names only; values stay on 97) |
| specs/PARAM_AUDIT_STRATEGY.md | Every run_s parameter against our plugin |
| specs/KNOBS.md | The engine's environment knobs (CRUCIBLE_*) |
| specs/PM_QUIRKS.md | PM behaviour reproduced as is, candidates for a later improved version |
| specs/INPUTS.md | Every input the engine reads and its source; day-level keys and the Ema carry |
| specs/STATIC_INPUTS.md | How each static table is made and whether we can rebuild it |
| specs/SAMPLERS.md | How each SCS daily sampler row is built from XTP market data, per family |
| specs/SCS_SOURCE.md | SCS market data is our own XTP -> TDF export (row-by-row mapping and evidence) |
| specs/RECV_CUT.md | The sampler's receive-time cut (22 ms on XTP), its evidence and its ceiling |
| specs/STARTUP_READS.md | Each term's static read, the engine next to PM |
| specs/BOOK.md | PM's per-order order book (misc::ob) |
| specs/EX_RIGHTS.md | The carried state on an ex-rights day |
| specs/LEVELS.md, specs/QTAPI_LAYOUT.md, specs/TABLES.md | PM's in-memory record layouts, book levels, the table time axis and seek |
| specs/LOGIC_CONFIG.md | PM's cfg structure and who reads it |
| RUN_S.md, specs/RUN_S_ALG.md, specs/RUN_S_PLUGINS.md | PM's execution plugin runS, reconstructed (the production rewrite lives in sht-demo) |
| HOST.md | Using each host's hardware: the host profile (hostinfo), the resource-accounting job queue (jobq), NUMA binding, the native build, 22's hardware and budget |
| PERF.md | Engine timings and the speedups; early decoder / quality / bar numbers |
| ../research/pm_daily/README.md | The replay, evidence and grading scripts |
| ../research/pm_factors/NAMING.md | Readings of PM's two-letter names; the naming rule for our own factors |

## Grading tools (97, research/pm_daily/)
| tool | what it prints |
|---|---|
| grade_loop.sh | `grade_loop.sh <tag> [days]`: engine at the installed tree on each day, graded against PM's capture (exact / pearson / spearman per column, alpha, state per term) |
| golden_check.py | fails a grade run that takes a column off exact |
| static_match.py | per column: share of stocks constant / stepped (60 / 300 / 900 / 1800 s) / varying, PM vs engine |
| fingerprint.py | `--pm <capture>.pm.parquet --matrix <matrix> --date D --cols 'globs' [--family]`: one block per column, lines `pm` / `en` side by side, aggregates only: value shape (quantiles, zero / negative share, bounds, grid, small-rational test for count ratios), cadence (change share per row, given a trade / only orders or cancels / no event in the interval), memory (acf at 1 / 10 / 100 rows and the implied half-life), time of day (half-hour mean / sd, first row, jump at 13:00), scale (slopes of log median abs value on log price / spread / day volume / order size), event response (t-values of the row change on buy / sell trades, bid / ask adds and cancels, up / down ticks), family Spearman |

## Dormant: the early research pipeline
Not being worked on; the code exists and the docs match it.
| file | what it holds |
|---|---|
| BACKTEST.md | The event-driven backtest (research/bt) |
| MD_QUALITY.md | Market-data quality checks (src/quarry/quality.py, research/md_quality) |

## Writing rules
- State the current fact; no "as of", no round numbers, no "update <date>" sections.
- Evidence = asm addresses, commit hashes, grade numbers, file paths.
- English, ASCII only (files are pasted into the 97 VDI, which mangles other characters).
- Never config values, credentials or host addresses.
