# docs -- current state only

Every file here describes how things are now. History (round reports, dated logs, superseded readings) lives in git.
When a fact changes, edit the sentence that states it; do not append a dated note.

## PM alpha reproduction
| file | what it holds |
|---|---|
| PM_DAILY_PIPELINE.md | One PM trading day end to end: static files + yesterday's state -> day-end alpha; the evidence to keep per run; the static / market data error table |
| PM_DATA.md | PM's data and model formats: .mp market data, 1min_src, samplerR / samplerS, the day-end .jz, the tk5m models, CED inputs |
| PM_RUNTIME_RUN.md | How to run PM's own runtime on 97 (staging, sandbox, capture), with each rule's reason |
| specs/SCOREBOARD.md | The current per-column grade against PM, the open causes, and how the grade is made |
| specs/STATUS.md | Per-family status: solved / spec complete / partial / not built, engine file, grade |
| specs/ZZ*.md | One decoded spec per PM factor family (slots, state, outputs, open items) |
| specs/INPUTS.md | Every input the engine reads, its source and whether 97 has it |
| specs/PARAMS.md | The cfg keys per family and what they mean (names only; values stay on 97) |
| specs/LEVELS.md, specs/QTAPI_LAYOUT.md, specs/TABLES.md | PM's in-memory record layouts, book levels and start-of-day tables |
| specs/LOGIC_CONFIG.md | PM's cfg structure |
| RUN_S.md | PM's execution plugin runS, reconstructed (the production rewrite lives in sht-demo) |

## Grading tools (97, research/pm_daily/)
| tool | what it prints |
|---|---|
| grade_loop.sh | `grade_loop.sh <tag> [days]`: engine at the installed tree on each day, graded against PM's capture (exact / pearson / spearman per column, alpha, state per term) |
| static_match.py | per column: share of stocks constant / stepped (60 / 300 / 900 / 1800 s) / varying, PM vs engine |
| fingerprint.py | `--pm <capture>.pm.parquet --matrix <matrix> --date D --cols 'globs' [--family]`: one block per column, lines `pm` / `en` side by side, aggregates only: value shape (quantiles, zero / negative share, bounds, grid, small-rational test for count ratios), cadence (change share per row, given a trade / only orders or cancels / no event in the interval), memory (acf at 1 / 10 / 100 rows and the implied half-life), time of day (half-hour mean / sd, first row, jump at 13:00), scale (slopes of log median abs value on log price / spread / day volume / order size), event response (t-values of the row change on buy / sell trades, bid / ask adds and cancels, up / down ticks), family Spearman |

## Other crucible components
| file | what it holds |
|---|---|
| BACKTEST.md | The event-driven backtest |
| MD_QUALITY.md | Market-data quality checks |
| PERF.md | Performance notes for the decoders and engine |
| EXTRAS.md | Optional dependency groups (pyproject extras) |

## Writing rules
- State the current fact; no "as of", no round numbers, no "update <date>" sections.
- Evidence = asm addresses, commit hashes, grade numbers, file paths.
- English, ASCII only (files are pasted into the 97 VDI, which mangles other characters).
- Never config values, credentials or host addresses.
