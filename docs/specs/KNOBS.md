# Engine knobs (CRUCIBLE_* environment names)

Every name lives in `research/engine/cpp/knobs.hpp`. At load the engine stops (exit 3) on a `CRUCIBLE_*` name in its
environment, or a K inside a `CRUCIBLE_VARIANTS` entry, that the table does not list -- a typo or a removed probe was
silently ignored before. `CRUCIBLE_PARAM_CHECK=warn` prints the lines and goes on, `=off` skips the check (the same switch
as the config-key check in param_check.hpp). Unset = PM's behaviour everywhere; every grade runs with the defaults.

Kinds: infra (inputs, rows, checks), quirk (a PM behaviour reproduced by default; the knob turns it off or picks the old
form -- PM_QUIRKS.md), probe (a column still under investigation), trace (dumps), perf (no effect on any output),
python (read only by research/**.py; listed so the check passes them through).

| Name | Kind | Default | Meaning |
|---|---|---|---|
| CRUCIBLE_RUNTIME_CONSTS | infra | unset (decoded family inert) | private constants file of the decoded family, kept off git |
| CRUCIBLE_PARAM_CHECK | infra | stop on mismatch | warn / off: relax the config-key check and the knob check |
| CRUCIBLE_IMPROVE | infra | unset | name,... or all: PM_QUIRKS improvements on |
| CRUCIBLE_VARIANTS | infra | unset | fam@tag:K=V[,K=V];...: extra instances of a family with knobs overridden |
| CRUCIBLE_UNHOLD | infra | unset | 1: held families are output too (grade_loop.sh / cut_engine.sh set it) |
| CRUCIBLE_ALLCOLS | infra | unset | 1: every column, not only cols.txt's |
| CRUCIBLE_ROW_ALL | infra | unset | 1: a row on every snapshot |
| CRUCIBLE_ROW_L1PX | probe | unset | 1: a moved bid1 / ask1 price also makes a snapshot scored. Refuted 2026-12-10 (kc4: 44 of 45 PM-only rows fixed on 1204, but 1461 extra rows) |
| CRUCIBLE_ROW_DEDUP | infra | unset | 1: one row per stock and second |
| CRUCIBLE_ROW_GRID | infra | 0 | 0..3: the clock of the 3-second row grid |
| CRUCIBLE_NOSEED | infra | unset | sid,...: these stocks start without carried state |
| CRUCIBLE_NOSEED_CHAN | infra | unset | 1: with NOSEED, the channel and band seeds too |
| CRUCIBLE_SEED_SCALE | infra | unset | sid:ratio:key\|key*;...: scale a stock's carried keys |
| CRUCIBLE_DAY_RESET | infra | unset | 1: only for grading against 224's .jz |
| CRUCIBLE_END_SNAP | infra | unset | 1: the end-of-day cut applies to snapshots too |
| CRUCIBLE_BOOK_AHEAD | quirk | queue-ahead drop on | off: no drop (PM_QUIRKS 24) |
| CRUCIBLE_BOOK_PURGE | quirk | purge on | off / trade: the purge of emptied levels (PM_QUIRKS 22) |
| CRUCIBLE_END_SH / CRUCIBLE_END_SZ | quirk | no cut | second of day: PM's end-of-day cut (PM_QUIRKS 26) |
| CRUCIBLE_EXR | quirk | rescale on | 0: no ex-rights rescale of the carried state (PM_QUIRKS 27) |
| CRUCIBLE_EXR_CHAN | quirk | rescale on | 0: the previous days' channel is not rescaled on an ex-rights day |
| CRUCIBLE_EXR_KEYS | quirk | built-in list | key,...: the carried keys the ex-rights rescale touches |
| CRUCIBLE_ONE_SIDE | quirk | PM's handling | 0: the engine's old one-sided book handling (PM_QUIRKS 28) |
| CRUCIBLE_ZZHO | quirk | PM's 0.9 | cx1 and probes: zzho cancel handling (PM_QUIRKS 29) |
| CRUCIBLE_TIE | quirk | tick first | snap: a snapshot sorts before the ticks of its receive stamp (also export.py / lake.py) |
| CRUCIBLE_DECAY_T | probe | the row clock | floor / ceil / round / floor1: the time the Ema read-out decays to |
| CRUCIBLE_ZZIE | probe | unset | zzie probes |
| CRUCIBLE_ZZXC | probe | unset | zzxc probes (open: zzxc e / f) |
| CRUCIBLE_ZZPK_D / CRUCIBLE_ZZPK_PRE | probe | unset | zzpk probes (open: [0x150]) |
| CRUCIBLE_ZZPK_SEED | probe | all | all / nod / ema / 0: what zzpk restores from the .jz |
| CRUCIBLE_ZZYJ | probe | unset | prior / lunch: zzyj probes (open: the 11:30 row) |
| CRUCIBLE_TRACE_OUT / _SIDS / _PX / _T0 / _T1 | trace | off | push trace and book trace for the diff against PM's probes |
| CRUCIBLE_ZZGH_BINS_T | trace | off | trading clock: dump zzgh's bins once |
| CRUCIBLE_ZZPP_DBG | trace | off | sid: zzhi / zzpp debug rows |
| CRUCIBLE_PROFILE / CRUCIBLE_LAT | perf | off | per-family time / per-event latency |
| CRUCIBLE_PIN / CRUCIBLE_PREFAULT | perf | off | pin worker threads / prefault the book and buffers |
| CRUCIBLE_CHAN_ADJ | python | 1 | 0: lake.prev_channel leaves the bars unscaled |
| CRUCIBLE_ENGINE_BUILD, _DUCKDB_MEM / _THREADS / _TMP, _DATA, _SOURCE, _TRADING_DAYS, _SHTCOMMON, _BARRA_REPO, _DB_USER, _DB_PASSWORD, _WIND_URL, _JY_URL, _ZY_URL | python | - | paths, connections and limits of the Python drivers |

`CRUCIBLE_HOB_FLAT` / `CRUCIBLE_HOB_NODE` are compile-time macros (`-D`), not environment names.

## Removed 2026-12-10 (defaults unchanged, byte-identical on the synthetic check)

Old-behaviour toggles of rules that are now the graded default, and refuted probes. The commit that settled each:

| Knob | Settled by |
|---|---|
| CRUCIBLE_ZZOE_REST | 923b83d (the level the order rests on) |
| CRUCIBLE_ZZGH_FILL | ed72100 (sampler gap fill) |
| CRUCIBLE_ZZBS_K | 3a85418 (window [s, k - 1)) |
| CRUCIBLE_ZZBT_EQ, CRUCIBLE_ZZBT_FB | b80656a (level at the price counts; the fallbacks lost on every day) |
| CRUCIBLE_ZZXT, CRUCIBLE_ZZXT0, CRUCIBLE_ZZXT_PRIOR, CRUCIBLE_ZZXT_EMA0 | a3d2541, e47f3ed (prior observation and prior push) |
| CRUCIBLE_ZZEG_OLD, CRUCIBLE_ZZEG_HL, CRUCIBLE_ZZEG_ALL, CRUCIBLE_ZZEG_W0, CRUCIBLE_ZZEG2_HL | 2ef3559, 5ae2fc3, 4ac037b (zzeg / zzeg2 exact) |
| CRUCIBLE_EXCH_EXACT | 133e337 (PM's epoch rounding of the exchange second) |
| CRUCIBLE_DECAY_OUT | 5405097 (the coded factor form won the vote) |
| CRUCIBLE_RINGGATE | 92b4358 (the gate read from the code) |
| CRUCIBLE_ZZJX, _ZZJX_PX, _BINS, _BINV, _GATE, _LAG, _SKIP0 | 228f6dc (last price, completed bins, pre-close reference, gate 2) |
| CRUCIBLE_ZZLF, _ZZLF_S, _MULT, _ABS, _NLV, _TICK | 6d2b3de, 3a85418 (30-minute vr, the book's mid) |
| CRUCIBLE_ZZQF_CLOCK, _THR_MULT, _H_MULT, _CAP, _NODE_WINDOW | 7c0fb63, 65d6dc8 (unit probes, none adopted) |
| CRUCIBLE_ZZWF_B, CRUCIBLE_ZZWF_S | f57be0f (ab / as) |
| CRUCIBLE_ZZSO, CRUCIBLE_ZZSO_Q | f57be0f, e7074ee (probes, none adopted; grade_par.sh's comment used ZZSO only as an example) |
| CRUCIBLE_ZZWA | ef07e1d (probes, none adopted) |
| CRUCIBLE_ZZFQ, CRUCIBLE_ZZFQ_SEEK | 318328e, 6e792a5 (only limit orders touch; local-stamp seek) |
| CRUCIBLE_TAB_AHEAD, _TAB_CEIL, _TAB_FLOOR, _TAB_GT | f0840a7, 6e792a5 (seek by label convention) |
| CRUCIBLE_ZZCB_SIDE | 62fe2d2 (ask side) |
| CRUCIBLE_ZZJB | 32039c5 (the snapshot's last price) |
| CRUCIBLE_ZZAG | 21f43fd (two times) |
| CRUCIBLE_HJ_PREV | d9dce11 (zzhj.c.* seeded from the .jz) |

Older specs may still name some of these; the code and this table are current.
