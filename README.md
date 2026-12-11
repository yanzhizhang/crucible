# crucible

Research code for a Chinese A-share quant system. Two bodies of work live here:

| | what | where | state |
| --- | --- | --- | --- |
| **PM alpha reproduction** | reproduce a portfolio manager's high-frequency alpha bit for bit: a C++ engine computes his 209 model columns from L2 / L3 market data and is graded against captures of his own runtime | `research/engine/` (C++ in `research/engine/cpp`), `research/pm_capture/`, `research/pm_daily/`, `research/pm_factors/`, docs in `docs/` and `docs/specs/` | **active** (branch `feat/pm-repro`) |
| **Shared data layer** | raw exchange standard and IO, calendar / alignment, transaction costs, used by the research scripts | `src/` (4 packages), `tests/` | maintained as needed |

Start with [docs/README.md](docs/README.md): it indexes every document. The current grade is
[docs/specs/SCOREBOARD.md](docs/specs/SCOREBOARD.md). Working rules for this repo are in [CLAUDE.md](CLAUDE.md).

## PM alpha reproduction

- **Truth**: PM's own runtime replayed on an intranet host ("97") with an LD_PRELOAD shim recording his 209 LightGBM
  inputs per scored snapshot ([docs/PM_RUNTIME_RUN.md](docs/PM_RUNTIME_RUN.md)).
- **Engine**: `research/engine/run_cpp.py` builds and runs `research/engine/cpp` on the same market-data rings, the same
  static files and the same carried state, one factor family per header under `cpp/families/`. Each family has a decoded
  spec `docs/specs/ZZ<XX>.md`.
- **Grade**: per column, the share of rows where float32(engine) equals PM's value
  (`research/pm_capture/grade.py`, `research/pm_daily/grade_loop.sh`).
- **Inputs and formats**: [docs/PM_DATA.md](docs/PM_DATA.md), [docs/PM_DAILY_PIPELINE.md](docs/PM_DAILY_PIPELINE.md),
  [docs/specs/INPUTS.md](docs/specs/INPUTS.md).
- Config values, credentials and host addresses never enter this repo. Raw PM data stays on the intranet.

## Packages (`src/`)

| package    | role        | what it owns                                                           |
| ---------- | ----------- | ---------------------------------------------------------------------- |
| `crucible` | shared core | polars/pandas bridge, invariant errors, determinism helpers            |
| `quarry`   | data access | raw exchange standard, DuckDB/Parquet IO, `factor_frame` + fingerprint, md quality checks |
| `almanac`  | alignment   | trading calendar, 3s/1min slot grids, PIT universe, masks, adjustment, industry labels |
| `toll`     | costs       | stamp duty, commission, square-root impact, analytic deadband (used by `research/bt`) |

The August general pipeline (labels, evaluation, screening, models, portfolio, accounting and reporting packages, their
examples and the daily / 3-second study scripts) was removed on 2026-12-11; it is in git history before that date.

### Invariants

1. **Point-in-time.** Features read only data at or before `t`; labels only after.
2. **Determinism.** Fixed seeds; same inputs, byte-identical outputs. No wall-clock in any computation.

### `quarry.raw` -- the data contract

Field names, types, scaling and enums follow the **exchange** specs (SSE 行情网关 BINARY IS120 v0.61; SZSE Binary 行情),
not any vendor encoding. Vendor feeds are adapters onto this standard.

Venue scaling differs and is never a module constant:

| field    | SSE            | SZSE           | if crossed          |
| -------- | -------------- | -------------- | ------------------- |
| price    | `N13(5)`, 1e5  | `N13(4)`, 1e4  | 10x price error     |
| quantity | `N15(3)`, 1e3  | `N15(2)`, 1e2  | 10x size error      |
| amount   | `N16(2)`, 1e2  | `N18(4)`, 1e4  | 100x notional error |

- **Cancels arrive on different streams.** SSE cancels are order records (`ExecType='4'`); SZSE cancels are trade
  records (`ExecType='4'` vs `'F'` trade). `RecordType` normalises both.
- **Sequence is the replay order, not timestamp.** `(ChannelNo, ApplSeqNum)` is contiguous within a channel. Orders and
  trades share one sequence space, so gap detection must use `merged_sequence_gaps`.
- **Timestamps** are `exchange_ts <= broker_ts <= arrival_ts`. Features gate on `arrival_ts` (`PIT_TIMESTAMP`).
- `from_vendor_float_price()` is the only sanctioned crossing from a vendor `Float64` back to exchange integers, and it
  rounds.

### Storage and frames

Parquet partitioned `date=YYYYMMDD/symbol=NNNNNN/`; DuckDB registers views over the tree; hive key types are pinned to
VARCHAR so `symbol=000001` stays a string. `load_ticks` refuses an unbounded full-day read unless passed
`allow_full_day=True`; `iter_ticks` streams in bounded batches. polars-native throughout.

### Early `research/` stages (dormant)

| stage | scripts | doc |
| --- | --- | --- |
| industry labels | `fetch_industry.py` (feeds `almanac.industry`) | -- |
| tick decode, quality gate, 1-minute bars | `decode_feitu_day.py` (C++ kernel in `kernels/`), `md_quality/run.py`, `build_bars_from_l2.py` | [docs/MD_QUALITY.md](docs/MD_QUALITY.md), [docs/PERF.md](docs/PERF.md) |
| MBO replay | `mbo_book.py` | -- |
| event-driven backtest | `bt/` | [docs/BACKTEST.md](docs/BACKTEST.md) |
| CED rebuild from Wind SQL | `ced/`, `run_ced.py` | [docs/PM_DATA.md](docs/PM_DATA.md) section 8 |
| data browser | `catalog.py`, `notebooks/overview.py`, `tools/crucible_ui.sh` | CLAUDE.md |

## Install and checks

```bash
uv sync --extra dev                 # mainland: add --default-index https://pypi.tuna.tsinghua.edu.cn/simple
uv run pytest -q
uv run ruff check . && uv run ruff format .
uv run mypy
```

Intranet hosts use conda: `environment.yml` is generated by `tools/gen_conda_env.py`, never edited by hand. Optional
extras are listed in `pyproject.toml`. Lint config is in `ruff.toml`.
