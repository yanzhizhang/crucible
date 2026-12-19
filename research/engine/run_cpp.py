r"""Run the C++ engine over one day: the same CLI and the same output file as ``run.py``, one process, stock chunks on threads.

    python research/engine/run_cpp.py --date 20261009 --universe pm:<jz> --prev <prev jz> --threads 16

Steps: export the day's events (``export.py``, one DuckDB query) + ``rules.tsv`` (from ``rules.EMAS``) + ``prev.bin``
into ``<work>/<date>/``, build ``cpp/build/engine`` if it is missing or older than its sources, run it, gzip its JSON to
``<out>/engine_<date>.json.gz``. ``verify.py`` reads that file unchanged.

``--marks five`` (or a comma list of trading-clock seconds) also writes the state as of each 5-minute mark (09:35 ... 14:55,
every event received by the mark applied) to ``<out>/marks_<date>.parquet``: one row per (sid, mark), each rule as
``<name>.sum`` with ``<name>.wgt`` = 1, the running scalars, and event counts since 09:30.

``--rings <L2 data file>,<L3 data file>`` reads the day's events straight from the MDGateway DataYes shm rings PM's runtime
replays (97: /mnt/huge/datayes_shares_buffer,/mnt/huge/datayes_shares_order_transaction_buffer; ring_export, the same event
conventions as lake.py) instead of the lake or the catalog -- the input for bit-exact grading against PM. Only possible while
the day is still in the rings.

``--matrix <featFile csv>`` also writes PM's model matrix (``matrix.py``): the featFile's columns in order at every snapshot
with exchange time 09:30:00 .. 14:56:59, keyed (sid, src_epoch), NaN where the engine has no such key, to
``<out>/matrix_<date>.parquet`` + ``<out>/coverage_<date>.tsv``.
"""

from __future__ import annotations

import argparse
import gzip
import os
import re
import shlex
import shutil
import subprocess
import sys
import time
from pathlib import Path

import duckdb
import numpy as np
import polars as pl

sys.path.insert(0, str(Path(__file__).resolve().parent))

import lake as L  # --lake: tickaudit's merged ticks
import matrix as MX  # --matrix: PM's model matrix on its snapshot grid
import hostinfo as H  # container-aware defaults (on the path through lake)
import sod as SOD  # --sod-prod: start-of-day constants
from export import load_events, write_band, write_chan, write_events, write_levels, write_prev, write_rules
from rules import EMAS
from run import CATALOG, DEFAULT_STOP, load_prev
from stream import universe_from_state

CPP = Path(__file__).resolve().parent / "cpp"
# yesterday's .jz keys the decoded families seed from (ZZXU's slot-12 save)
SEED_KEYS = [f"zzxu.{k}" for k in ("p.sum", "p.wgt", "p.t", "a.sum", "a.wgt", "a.t", "high", "low", "lower", "upper", "last", "dir")]
SEED_KEYS += [f"zzpk.{k}" for k in ("high", "low", "open", "p.sum", "p.wgt", "p.t")]  # ZZPK loadCp (families/zzpk_pm.hpp)
SEED_KEYS += [f"zzab2.r.{k}" for k in ("sum", "wgt", "t")]  # ZZAB zzab2 loadCp (families/zzab_pm.hpp)
SEED_KEYS += [f"zzeg.c.{k}" for k in ("rEma.sum", "rEma.wgt", "rEma.t", "span", "high", "low")]  # ZZEG loadCp (families/zzeg_pm.hpp)
SEED_KEYS += ["zzvm.c.v", "zzvm.c.tpv", "zzvm.c.re.sum", "zzvm.c.re.wgt", "zzvm.c.re.t", "zzqj.v", "zzqj.tpv", "zzvx.high", "zzvx.low", "zzmh.hm"]
SEED_KEYS += ["zzbd.drSumS", "zzbd.drSumT"]  # ZZBD's carried running sums (families/zzbd.hpp)
SEED_KEYS += ["zzui.k"]  # ZZUI's carried Kaufman level (families/decoded.hpp seed_emas)
SEED_KEYS += [f"zzvx.{e}{c}.{k}" for e in ("trEma", "trDEma", "rEma") for c in "OD" for k in ("sum", "wgt", "t")]  # ZZVX loadCp (families/zzvx_pm.hpp)  # day totals PM carries into today (main.cpp, unless CRUCIBLE_DAY_RESET=1)
FIVE = np.arange(300.0, 14101.0, 300.0)  # trading-clock seconds 09:35 ... 14:55, as feature_intraday.MARKS


def mark_grid(spec: str) -> np.ndarray:
    """'five', 'rand:N[:seed]' (N random trading-clock seconds in (0, 13800), the same list as dcp_build.mark_grid) or a comma list."""
    if spec == "five":
        return FIVE
    if spec.startswith("rand:"):
        n, *seed = (int(x) for x in spec[5:].split(":"))
        return np.sort(np.random.default_rng(seed[0] if seed else 0).choice(np.arange(1, 13800), n, replace=False)).astype(float)
    return np.array([float(x) for x in spec.split(",")])


def read_marks(path: Path) -> pl.DataFrame:
    """marks.bin -> one row per (sid, mark): sid, mark, then every key (rules as <name>.sum / <name>.wgt = 1)."""
    b = path.read_bytes()
    if b[:8] != b"CRUMK001":
        raise SystemExit(f"bad marks header in {path}")
    ns = int(np.frombuffer(b, "<u8", 1, 8)[0])
    nm, nk = (int(x) for x in np.frombuffer(b, "<u4", 2, 16))
    marks = np.frombuffer(b, "<f8", nm, 24)
    o = 24 + 8 * nm
    kl = int(np.frombuffer(b, "<u8", 1, o)[0])
    keys = b[o + 8: o + 8 + kl].decode().splitlines()
    rec = np.frombuffer(b, np.dtype([("sid", "<i8"), ("v", "<f8", (nm, nk))]), ns, o + 8 + kl)
    v = rec["v"].reshape(ns * nm, nk)
    cols = {"sid": np.repeat(rec["sid"], nm), "mark": np.tile(marks, ns)}
    for i, k in enumerate(keys):
        cols[k] = v[:, i]
        if k.endswith(".sum"):
            cols[k[:-4] + ".wgt"] = np.ones(ns * nm)
    return pl.DataFrame(cols)


def prev_channel(date: str, sids: list[int], hist: str, catalog: Path) -> dict[int, tuple[float, float]]:
    """sid -> (max high, min low) over the previous 3 trading days with data (featgen/zzeg_channel.day_hl, cached per day)."""
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "featgen"))
    from zzeg_channel import DATA, day_hl  # noqa: PLC0415

    if hist == "auto":
        hist = "dysl2_raw,feitu_raw" if "dysl2" in catalog.name else "feitu_raw,dysl2_raw"
    raws = [DATA / x for x in hist.split(",") if x]
    days = sorted({p.name[5:] for r in raws for k in ("quotation", "transaction") for p in (r / f"kind={k}").glob("date=*") if p.name[5:] < date})
    got = []
    for d in reversed(days):
        hl = day_hl(d, sids, raws)
        if hl is not None and hl.height > 0.5 * len(sids):
            got.append(hl)
        if len(got) == 3:
            break
    if not got:
        return {}
    g = pl.concat(got).group_by("symbol_id").agg(pl.col("h").max(), pl.col("l").min())
    return {int(r[0]): (float(r[1]), float(r[2])) for r in g.iter_rows() if r[1] is not None and r[2] is not None}


def src_hash(srcs: list[Path], root: Path = CPP) -> str:
    """md5 of the sorted 'md5 relpath' lines of the given sources: the build's identity, independent of file mtimes."""
    import hashlib

    lines = sorted(f"{hashlib.md5(s.read_bytes()).hexdigest()}  {s.relative_to(root)}" for s in srcs)
    return hashlib.md5("\n".join(lines).encode()).hexdigest()


def engine_srcs(cpp: Path = CPP) -> list[Path]:
    """Every source of cpp/build/engine."""
    return list(cpp.glob("*.hpp")) + list(cpp.glob("families/*.hpp")) + list(cpp.glob("*.cpp")) + [cpp / "CMakeLists.txt"]


def _stale(exe: Path, h: str) -> bool:
    """A binary is current only when its stamp (<exe>.srcmd5) holds the hash of the sources it was built from. mtimes are
    not used: a tar / cp -p / rsync install keeps old mtimes and would leave a stale binary that grades plausibly."""
    stamp = exe.with_name(exe.name + ".srcmd5")
    return not exe.exists() or not stamp.exists() or stamp.read_text().strip() != h


def ensure_binary(cpp: Path = CPP) -> Path:
    """Build cpp/build/engine unless its stamp matches the source hash; return its path."""
    exe = cpp / "build" / "engine"
    h = src_hash(engine_srcs(cpp), cpp)
    if not _stale(exe, h):
        return exe
    print(f"building {exe} (src md5 {h[:12]}) ...", flush=True)
    exe.parent.mkdir(exist_ok=True)
    if shutil.which("cmake"):
        subprocess.run(["cmake", "-S", str(cpp), "-B", str(cpp / "build"), "-DCMAKE_BUILD_TYPE=Release"], check=True, stdout=subprocess.DEVNULL)
        # --clean-first: cmake's own dependency check is mtime-based too
        subprocess.run(["cmake", "--build", str(cpp / "build"), "--clean-first", "-j4"], check=True, stdout=subprocess.DEVNULL)
    else:  # no cmake on the box: the one-TU build with the same flags
        subprocess.run(["g++", "-std=c++20", "-O2", "-DNDEBUG", "-ffp-contract=off", "-pthread", str(cpp / "main.cpp"), "-o", str(exe)], check=True)
    exe.with_name(exe.name + ".srcmd5").write_text(h + "\n")
    return exe


def ensure_ring_export(cpp: Path = CPP) -> Path:
    """Build cpp/build/ring_export unless its stamp matches the hash of its sources."""
    exe = cpp / "build" / "ring_export"
    h = src_hash([cpp / "ring_export.cpp", cpp / "event.hpp", cpp / "CMakeLists.txt"], cpp)
    if not _stale(exe, h):
        return exe
    exe.parent.mkdir(exist_ok=True)
    subprocess.run(["g++", "-std=c++20", "-O2", "-DNDEBUG", str(cpp / "ring_export.cpp"), "-o", str(exe)], check=True)
    exe.with_name(exe.name + ".srcmd5").write_text(h + "\n")
    return exe


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--date", required=True)
    ap.add_argument("--universe", required=True, help="pm:<state .jz> | thr:<samplerR parquet> | all")
    ap.add_argument("--stop", type=float, help="local second of day PM stopped at (default: from the state file, else 15:02:30)")
    ap.add_argument("--catalog", type=Path, default=CATALOG)
    ap.add_argument("--threads", type=int, default=H.default_threads(2),
                    help="engine threads (stock chunks); default the container's usable CPUs but 2 (cpuset + quota, research/hostinfo.py)")
    ap.add_argument("--prev", type=Path, help="previous day's state (PM .jz or engine file) for the |c<N> carry variants")
    ap.add_argument("--seed-all", default="", help="c<N> / w<N> / wt<N>: seed EVERY ema from --prev (N s of decay), not only the |c<N> variants")
    ap.add_argument("--out", type=Path, default=Path("data/engine"))
    ap.add_argument("--work", type=Path, default=Path("data/engine/work"), help="where events.bin / rules.tsv / prev.bin go")
    ap.add_argument("--keep", action="store_true", help="keep the work files (default: delete events.bin after the run)")
    ap.add_argument("--chan-hist", default="auto", help="where the previous days' highs / lows come from (zzeg.c): auto = the catalog's source first, "
                    "or a comma list of raw dirs under /work/crucible_data; 'none' = no channel")
    ap.add_argument("--marks", help="'five' (09:35 ... 14:55), 'rand:N[:seed]' or trading-clock seconds a,b,...: also the state at each mark")
    ap.add_argument("--matrix", type=Path, help="featFile csv (lgb_fn_v1_209_cte.csv): also write the model matrix + coverage report")
    ap.add_argument("--alias", type=Path, help="--matrix: 'featFile name<TAB>engine key' lines for a decoded name that differs")
    ap.add_argument("--gain", type=Path, help="--matrix: 'col<TAB>gain' per column, adds gain shares to the coverage report")
    ap.add_argument("--sod-prod", type=Path, help="PM's prod root: load the start-of-day constants (sod.py) for the day")
    ap.add_argument("--sod-i-slot", type=int, default=0, help="--sod-prod: I index read from samplerS (still open)")
    ap.add_argument("--pm-mp", type=Path, help="PM's own feed: the decoded .mp cache dir (mp_load.py) instead of the catalog's ticks")
    ap.add_argument("--lake", type=Path, help="read tickaudit's lake (e.g. /work/tickaudit_lake) instead of --catalog: merged ticks + one source's snapshots")
    ap.add_argument("--rings", help="'<L2 data file>,<L3 data file>': events from the shm rings (ring_export), not the lake")
    ap.add_argument("--events-from", type=Path, help="a saved ring export dir (events.bin + levels.bin): rerun a day after its rings rolled")
    ap.add_argument("--save-events", type=Path, help="copy this run's events.bin / levels.bin (+ md5) into this dir")
    ap.add_argument("--matrix-only", action="store_true", help="grade rounds: skip the day-end state dump (state.json + gzip); "
                    "--matrix output is unchanged")
    ap.add_argument("--grade", type=Path, help="PM's rows (<capture>.pm.bin, from grade.py once per capture): the engine grades "
                    "in place and writes <out>/grade_<date>.tsv, no matrix parquet (add --write-matrix to keep it); needs --matrix")
    ap.add_argument("--write-matrix", action="store_true", help="--grade: also write matrix_<date>.parquet")
    ap.add_argument("--snap-source", default="datayes", help="--lake: the tick/ source the snapshots come from (not merged yet)")
    ap.add_argument("--local-source", default="datayes", help="--lake: whose receive stamp orders the events (local_<src>), or 'first'")
    a = ap.parse_args()
    t0 = time.perf_counter()
    exe = ensure_binary()
    con = None if (a.lake or a.rings or a.events_from) else duckdb.connect(str(a.catalog), read_only=True)
    kind, _, src = a.universe.partition(":")
    stop = a.stop
    if kind == "pm":
        sids, pm_stop = universe_from_state(Path(src))
        stop = stop or pm_stop
    elif kind == "thr":
        sids = sorted({int(x) for x in pl.read_parquet(src)["sid"].to_list()})  # one row per (stock, bar) in samplerR: dedupe
    elif a.lake:
        sids = L.universe(int(a.date), a.snap_source, a.lake)
    else:
        sids = [int(r[0]) for r in con.sql(f"SELECT DISTINCT symbol_id FROM raw_quotation WHERE date = {int(a.date)} ORDER BY 1").fetchall()]
    stop = stop or DEFAULT_STOP
    work = a.work / str(a.date)
    work.mkdir(parents=True, exist_ok=True)
    (work / "levels.bin").unlink(missing_ok=True)  # depth rows only belong to this run's lake events
    names = write_rules(EMAS, work / "rules.tsv", a.seed_all)
    prev_state = load_prev(a.prev)
    n_prev = write_prev(prev_state, names, work / "prev.bin", a.seed_all)
    n_band = write_band(prev_state, work / "band.bin")
    seed_keys = [k for k in SEED_KEYS if any(k in kv for kv in prev_state.values())]
    gh = sorted({k for kv in prev_state.values() for k in kv if re.fullmatch(r"zzgh2?\.(c\.\d+|nb)|zzxo\.r\.\d+|zzhj\.c\.\d+|zzfb\.c[35]?\.\d+", k)})
    seed_keys += sorted({k for kv in prev_state.values() for k in kv if re.search(r"\.(sum|wgt|t)$", k)} - set(seed_keys))  # every carried Ema (PM loadCp), for the rule Emas (main.cpp)
    seed_keys += gh  # ZZGH's carried table T / offset, ZZXO's tail zzxo.r.*, ZZFB's yesterday bins zzfb.c / c3 / c5 (PM .jz keys; with an engine-made --prev, zzgh.nb means something else)
    if seed_keys:  # the decoded families' carried state (families/zzxu_pm.hpp): one row per stock, NaN = not in the file
        SOD.write(seed_keys, {s: [kv.get(k, float("nan")) for k in seed_keys] for s, kv in prev_state.items()}, work / "seed.bin")
    if a.events_from:  # the exact engine input of an earlier ring export; the sid / stop filter was applied when it was made
        for f in ("events.bin", "levels.bin"):  # linked, not copied: the saved files are GBs and never written to
            (work / f).unlink(missing_ok=True)
            if (a.events_from / f).exists():
                try:
                    os.symlink((a.events_from / f).resolve(), work / f)
                except OSError:
                    shutil.copyfile(a.events_from / f, work / f)
        print(f"{a.date}: events from {a.events_from} (saved ring export)", flush=True)
        ev = None
    elif a.rings:
        md, ot = a.rings.split(",")
        (work / "sids.txt").write_text("".join(f"{s}\n" for s in sids))
        rx = ensure_ring_export()
        subprocess.run([str(rx), "--md", md, "--ot", ot, "--sids", str(work / "sids.txt"), "--stop", repr(float(stop)),
                        "--events", str(work / "events.bin"), "--levels", str(work / "levels.bin")], check=True)
        ev = None  # events.bin is already written
    elif a.lake:
        # coverage of the merged tables is tickaudit's job (already in the lake): no extra full scan here (L.missed for a manual look)
        print(f"{a.date}: lake {a.lake}, snapshots from {a.snap_source}", flush=True)
        lv: list = []
        ev = L.load_events(int(a.date), sids, stop, a.snap_source, a.local_source, a.lake, levels=lv)
        if lv:
            write_levels(lv[0], work / "levels.bin")
    elif a.pm_mp:
        from export_mp import constants, load_events_mp  # noqa: PLC0415
        from export_mp import hybrid  # noqa: PLC0415
        if os.environ.get("PM_MP_MODE", "all") == "snap":
            ev = hybrid(load_events_mp(a.pm_mp, sids, stop, constants(con, int(a.date), sids), trades=False), load_events(con, int(a.date), sids, stop))
        else:
            ev = load_events_mp(a.pm_mp, sids, stop, constants(con, int(a.date), sids))
        con.close()
        print(f"{a.date}: PM feed {a.pm_mp}", flush=True)
    else:
        ev = load_events(con, int(a.date), sids, stop)
        con.close()
    if ev is not None:
        write_events(ev, work / "events.bin")
    n_chan = 0
    if a.chan_hist != "none":
        chan = L.prev_channel(str(a.date), sids, a.lake, a.sod_prod) if a.lake and a.chan_hist == "auto" else \
            prev_channel(str(a.date), sids, a.chan_hist, a.catalog)
        n_chan = write_chan(chan, work / "chan.bin")
    n_eg = 0
    if a.lake and os.environ.get("CRUCIBLE_EG_OPEN", "1") == "1":  # zzeg's open channel the day after an ex-date (lake.eg_open; default on)
        # CRUCIBLE_EG_OPEN_SRC: snap (default, two days of lake snapshots) | ced (CED EOD rows, no lake scan) |
        # both (compute both, report any difference, use snap) -- ced becomes the default once 'both' shows no difference
        src = os.environ.get("CRUCIBLE_EG_OPEN_SRC", "snap")
        eg = L.eg_open_ced(str(a.date), sids, a.sod_prod) if src in ("ced", "both") else None
        if src == "both":
            es = L.eg_open(str(a.date), sids, a.snap_source, a.lake)
            diff = sorted(set(es) ^ set(eg or {})) + [s_ for s_ in set(es) & set(eg or {}) if es[s_] != eg[s_]]
            print(f"{a.date}: EG_OPEN snap vs ced: {len(es)} / {len(eg or {})} stocks, {len(diff)} differ {diff[:10]}", flush=True)
            eg = es
        elif eg is None:
            eg = L.eg_open(str(a.date), sids, a.snap_source, a.lake)
        n_eg = write_chan(eg, work / "egopen.bin")
        print(f"{a.date}: CRUCIBLE_EG_OPEN: {n_eg} stocks the day after an ex-date", flush=True)
    t1 = time.perf_counter()
    print(f"{a.date}: {len(ev) if ev is not None else 'ring'} events, {len(sids)} stocks wanted, {len(names)} rules, {n_prev} carry seeds, {n_chan} channel rows exported ({t1 - t0:.0f}s)", flush=True)
    cmd = [str(exe), str(work / "events.bin"), str(work / "rules.tsv"), str(work / "state.json"), "--prev", str(work / "prev.bin"),
           "--threads", str(a.threads)] + (["--no-state"] if a.matrix_only else []) + (["--chan", str(work / "chan.bin")] if n_chan else []) + (["--eg-open", str(work / "egopen.bin")] if n_eg else []) + (["--band", str(work / "band.bin")] if n_band else [])         + (["--levels", str(work / "levels.bin")] if (work / "levels.bin").exists() else [])         + (["--seed", str(work / "seed.bin")] if seed_keys else [])
    marks = mark_grid(a.marks) if a.marks else None
    if marks is not None:
        cmd += ["--marks", ",".join(repr(float(x)) for x in marks), "--marks-out", str(work / "marks.bin")]
    if a.sod_prod:
        keys, vals, notes = SOD.load(int(a.date), a.sod_prod, a.sod_i_slot)
        for n in notes:
            print(f"{a.date}: sod {n}", flush=True)
        if keys:
            SOD.write(keys, vals, work / "sod.bin")
            cmd += ["--sod", str(work / "sod.bin")]
        tabs, tnotes = SOD.load_tables(int(a.date), a.sod_prod)
        for n in tnotes:
            print(f"{a.date}: sod {n}", flush=True)
        if tabs:
            SOD.write_tables(tabs, work / "tab.bin")
            cmd += ["--tab", str(work / "tab.bin")]
    names = MX.feature_names(a.matrix) if a.matrix else None
    if a.grade and names is None:
        raise SystemExit("--grade needs --matrix (the featFile: the column order)")
    rows_file = names is not None and (not a.grade or a.write_matrix)
    if names is not None:
        MX.write_cols(names, MX.read_alias(a.alias), work / "cols.txt")
        cmd += ["--cols", str(work / "cols.txt")] + (["--rows", str(work / "rows.bin")] if rows_file else [])
    if a.grade:
        a.out.mkdir(parents=True, exist_ok=True)
        cmd += ["--grade", str(a.grade.resolve()), "--grade-out", str((a.out / f"grade_{a.date}.tsv").resolve()), "--grade-date", str(a.date)]
    # the exact engine call: later rounds on the same day (after an engine rebuild) rerun just this, no Python (keep the work dir)
    env = "".join(f"export {k}={shlex.quote(os.environ[k])}\n" for k in ("CRUCIBLE_RUNTIME_CONSTS",) if k in os.environ)
    (work / "engine_cmd.sh").write_text("#!/bin/bash\nset -e\n" + env + shlex.join(cmd) + "\n")
    print(f"{a.date}: engine call saved -> {work / 'engine_cmd.sh'} (rerun it for the next round of the same day; needs --keep)", flush=True)
    subprocess.run(cmd, check=True)
    if rows_file:
        MX.build(work / "rows.bin", int(a.date), names, a.out, a.gain)
        (work / "rows.bin").unlink()
    if marks is not None:
        a.out.mkdir(parents=True, exist_ok=True)
        mk = read_marks(work / "marks.bin")
        mk.write_parquet(a.out / f"marks_{a.date}.parquet")
        (work / "marks.bin").unlink()
        print(f"{a.date}: state at {marks.size} marks x {mk['sid'].n_unique()} stocks -> {a.out / f'marks_{a.date}.parquet'}")
    a.out.mkdir(parents=True, exist_ok=True)
    if getattr(a, "pm_mp", None):
        from export_mp import index_grids, inject_index  # noqa: PLC0415
        raw = Path(str(a.pm_mp).replace("pm_mp_cache", "pm_mp"))
        g = index_grids(raw)
        print(f"{a.date}: index grids {sorted(g)} from {raw} -> {inject_index(work / 'state.json', g)} stocks", flush=True)
    dst = a.out / f"engine_{a.date}.json.gz"
    if a.matrix_only:  # the state is not dumped in a grade round: no gzip of an empty file
        dst = a.out / f"matrix_{a.date}.parquet"
    else:
        # level 6 (zlib default): same bytes after gunzip as 9, near its size, clearly faster
        with (work / "state.json").open("rb") as f, gzip.open(dst, "wb", compresslevel=6) as g:
            shutil.copyfileobj(f, g)
    if a.save_events:
        import hashlib
        a.save_events.mkdir(parents=True, exist_ok=True)
        for f in ("events.bin", "levels.bin"):
            if (work / f).exists():
                shutil.copyfile(work / f, a.save_events / f)
                print(f"saved {a.save_events / f} md5 {hashlib.md5((a.save_events / f).read_bytes()).hexdigest()}", flush=True)
    if not a.keep and not a.events_from:  # links to a saved export cost nothing: kept, so engine_cmd.sh stays runnable
        (work / "events.bin").unlink()
        (work / "levels.bin").unlink(missing_ok=True)
    print(f"{a.date}: stop {stop:.3f} -> {dst} ({time.perf_counter() - t0:.0f}s total)")


if __name__ == "__main__":
    main()
