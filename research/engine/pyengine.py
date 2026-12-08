r"""The C++ engine from Python: the same code as ``cpp/build/engine``, fed by the caller (``cpp/capi.cpp``, ctypes + numpy).

    eng = Engine("events.bin", prev="prev.bin", seed="seed.bin", marks=FIVE, cols="cols.txt")
    st = eng.stock(600000)
    rows = st.feed(eng.events(600000))      # one event or a batch; rows = the scored snapshots of this call
    st.best(); st.levels("bid", 5); st.queue("ask", 10.02); st.order(1234567)
    state = st.finish()                     # the day-end state, as the binary's JSON for this stock

    python research/engine/pyengine.py events.bin - out.json --prev prev.bin --marks 300,600 --marks-out marks.bin

C++ stays the only implementation: ``Engine`` takes the binary's input files and options (``runner.hpp`` parses them for
both), ``Stock.feed`` runs exactly the binary's per-event loop, and ``run_day`` (the command line above, same arguments
as the binary) writes byte-identical ``out.json`` / ``marks.bin`` / ``rows.bin``. ``pyengine_check.py`` proves that.

Limits that come from the engine, not from this module:

* ONE ``Engine`` per process. The engine keeps its key lists as process globals and reads its ``CRUCIBLE_*`` knobs once,
  some of them when the library is loaded: set the environment before the first ``Engine`` and use a new process for
  another configuration.
* Scoring a row changes later values (several families update state when their outputs are read, as PM's do), so rows
  are on only when ``cols`` is given, as with the binary's ``--rows``.
* The ex-rights rescale of the seeds and the flat book's ``CRUCIBLE_PREFAULT`` sizing read the event file: an ``Engine``
  built without one (``events=None``, the caller brings the events) has neither.

The library is built on first use into ``cpp/build`` (or ``$CRUCIBLE_ENGINE_BUILD``) and rebuilt when the md5 of the
sources changes, as ``run_cpp.ensure_binary`` does for the binary.

Speed (``pyengine_check.py --time``: WSL2, 1 thread, four synthetic days of 40 stocks, 2,106,336 events in all, 46 marks;
in-process seconds, best of 3 per day):

    =========================  ==================  ===================  ========================
    .                          binary              run_day, one feed    run_day, event by event
                                                   call per stock       (--batch 1)
    =========================  ==================  ===================  ========================
    marks, no rows             1.17 s, 1.80 M ev/s  1.26 s (+7.5 %)       7.51 s, 0.28 M ev/s (x6.4)
    marks + rows (24 columns)  2.60 s, 0.81 M ev/s  2.70 s (+3.7 %)      10.06 s, 0.21 M ev/s (x3.9)
    =========================  ==================  ===================  ========================

The batch overhead is fixed, about 20 ms per run (loading the library, the key list, copying each stock's marks), not
per event: on these half-second days it shows, on a real day it does not. Fed event by event, each event pays one
ctypes call and one numpy slice, about 3 microseconds -- several times the engine's own work per event. Feed batches
when the book is not looked at in between. Calls release the GIL, so ``run_day`` scales with threads.
"""

from __future__ import annotations

import argparse
import ctypes
import hashlib
import json
import os
import subprocess
import sys
import tempfile
import threading
import time
from collections.abc import Iterable, Sequence
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

CPP = Path(__file__).resolve().parent / "cpp"
# one event, as cpp/event.hpp and export.EVENT_DTYPE
EVENT_DTYPE = np.dtype([("sid", "<i4"), ("mkt", "<i2"), ("kind", "<i2"), ("t", "<f8"), ("s", "<f8"), ("lsod", "<f8"),
                        ("price", "<f8"), ("f", "<f8", (10,))])
# one order of the book views, as capi.cpp ce_order_info: price in yuan, arrival t (trading clock) and s (exchange second)
ORDER_DTYPE = np.dtype([("no", "<i8"), ("px", "<f8"), ("qty", "<f8"), ("rem", "<f8"), ("t", "<f8"), ("s", "<f8"),
                        ("buy", "<i4"), ("in_book", "<i4")])
LEVEL_DTYPE = np.dtype([("px", "<f8"), ("qty", "<f8"), ("cnt", "<i8")])
CXXFLAGS = ["-std=c++20", "-O2", "-DNDEBUG", "-ffp-contract=off", "-fPIC", "-shared", "-pthread"]  # as CMakeLists.txt
SIDES = {"bid": 0, "ask": 1, 0: 0, 1: 1}


class EngineError(RuntimeError):
    """A call into the library failed; the message is the library's last-error string."""


def lib_srcs(cpp: Path = CPP) -> list[Path]:
    """Every source of the library (the binary's, as run_cpp.engine_srcs)."""
    return list(cpp.glob("*.hpp")) + list(cpp.glob("families/*.hpp")) + list(cpp.glob("*.cpp")) + [cpp / "CMakeLists.txt"]


def src_hash(srcs: list[Path], root: Path = CPP) -> str:
    """md5 of the sorted 'md5 relpath' lines of the sources (run_cpp.src_hash): the build's identity, not mtimes."""
    lines = sorted(f"{hashlib.md5(s.read_bytes()).hexdigest()}  {s.relative_to(root)}" for s in srcs)
    return hashlib.md5("\n".join(lines).encode()).hexdigest()


def ensure_library(cpp: Path = CPP, build: Path | None = None, flat: bool = True) -> Path:
    """Build libengine_flat.so (the default flat book; libengine.so = the node book, -DCRUCIBLE_HOB_NODE) unless its stamp holds the source hash; return its path."""
    build = Path(build or os.environ.get("CRUCIBLE_ENGINE_BUILD") or cpp / "build")
    lib = build / ("libengine_flat.so" if flat else "libengine.so")
    stamp = lib.with_name(lib.name + ".srcmd5")
    h = src_hash(lib_srcs(cpp), cpp)
    if lib.exists() and stamp.exists() and stamp.read_text().strip() == h:
        return lib
    print(f"building {lib} (src md5 {h[:12]}) ...", file=sys.stderr, flush=True)
    build.mkdir(parents=True, exist_ok=True)
    tmp = lib.with_name(f"{lib.name}.{os.getpid()}.tmp")  # another process may be building the same file
    subprocess.run(["g++", *CXXFLAGS, *([] if flat else ["-DCRUCIBLE_HOB_NODE"]), str(cpp / "capi.cpp"), "-o", str(tmp)], check=True)
    os.replace(tmp, lib)
    stamp.write_text(h + "\n")
    return lib


def _load(path: Path) -> ctypes.CDLL:
    """dlopen the library and declare its functions."""
    lib = ctypes.CDLL(str(path))
    c, P, i64, i32, dbl = ctypes, ctypes.c_void_p, ctypes.c_int64, ctypes.c_int32, ctypes.c_double
    sig = {
        "ce_last_error": (c.c_char_p, []),
        "ce_event_size": (i64, []),
        "ce_flat_book": (c.c_int, []),
        "ce_engine_new": (c.c_int, [c.c_int, c.POINTER(c.c_char_p), c.POINTER(P)]),
        "ce_engine_free": (None, [P]),
        "ce_n_keys": (i64, [P]), "ce_key": (c.c_char_p, [P, i64]),
        "ce_n_marks": (i64, [P]), "ce_marks": (c.POINTER(dbl), [P]),
        "ce_n_cols": (i64, [P]), "ce_col": (c.c_char_p, [P, i64]), "ce_col_known": (c.c_int, [P, i64]),
        "ce_row_len": (i64, [P]),
        "ce_n_stocks": (i64, [P]),
        "ce_stock_events": (c.c_int, [P, i64, c.POINTER(i32), c.POINTER(P), c.POINTER(i64)]),
        "ce_seed_counts": (None, [P, c.POINTER(i64), c.POINTER(i64)]),
        "ce_stock_new": (c.c_int, [P, i32, c.POINTER(P)]),
        "ce_stock_free": (None, [P]),
        "ce_feed": (i64, [P, P, i64, P, i64, c.POINTER(i64)]),
        "ce_finish": (c.c_int, [P, c.POINTER(P), c.POINTER(i64)]),
        "ce_mark_rows": (P, [P]),
        "ce_best": (c.c_int, [P, c.POINTER(dbl), c.POINTER(dbl)]),
        "ce_levels": (i64, [P, c.c_int, i64, i64, P, P, P]),
        "ce_queue": (i64, [P, c.c_int, dbl, i64, P]),
        "ce_order": (c.c_int, [P, i64, P]),
    }
    for name, (res, args) in sig.items():
        f = getattr(lib, name)
        f.restype, f.argtypes = res, args
    if lib.ce_event_size() != EVENT_DTYPE.itemsize:
        raise EngineError(f"{path}: event is {lib.ce_event_size()} bytes, EVENT_DTYPE {EVENT_DTYPE.itemsize}")
    return lib


class Engine:
    """One run's shared context: the binary's inputs and options, read once. ``stock(sid)`` starts a stock's day.

    ``events`` is the binary's events.bin (``None`` = the caller brings the events); ``rules`` a rules.tsv or "-" for the
    built-in table; ``prev`` / ``chan`` / ``band`` / ``levels`` / ``sod`` / ``tab`` / ``seed`` the binary's files of the
    same names. ``marks`` = trading-clock seconds whose state ``Stock.marks`` reports. ``cols`` turns the scored rows
    on: a cols.txt path, a list of mark keys, or "*" for every key; ``rows_window`` = (a, b) exchange seconds.
    """

    def __init__(self, events: str | Path | None = None, rules: str | Path = "-", *, prev: str | Path | None = None,
                 chan: str | Path | None = None, band: str | Path | None = None, levels: str | Path | None = None,
                 sod: str | Path | None = None, tab: str | Path | None = None, seed: str | Path | None = None,
                 marks: Iterable[float] | None = None, cols: str | Path | Sequence[str] | None = None,
                 rows_window: tuple[float, float] | None = None, no_state: bool = False, flat: bool = True,
                 build: Path | None = None, lib: Path | None = None) -> None:
        self._h = None
        self._lib = _load(Path(lib) if lib else ensure_library(build=build, flat=flat))
        argv = [str(events) if events is not None else "-", str(rules), "-"]
        for flag, p in (("--prev", prev), ("--chan", chan), ("--band", band), ("--levels", levels), ("--sod", sod),
                        ("--tab", tab), ("--seed", seed)):
            if p is not None:
                argv += [flag, str(p)]
        if marks is not None:
            argv += ["--marks", ",".join(repr(float(x)) for x in marks)]
        if rows_window is not None:
            argv += ["--rows-window", f"{float(rows_window[0])!r},{float(rows_window[1])!r}"]
        if no_state:
            argv.append("--no-state")
        tmp = None
        if cols is not None and not isinstance(cols, (str, Path)):  # a list of keys: the library reads a cols.txt
            fd, tmp = tempfile.mkstemp(suffix=".cols.txt")
            with os.fdopen(fd, "w", newline="\n") as f:
                f.write("".join(f"{k}\n" for k in cols))
            cols = tmp
        if cols is not None:
            argv += ["--cols", str(cols)]
        try:
            arr = (ctypes.c_char_p * len(argv))(*(a.encode() for a in argv))
            h = ctypes.c_void_p()
            self._check(self._lib.ce_engine_new(len(argv), arr, ctypes.byref(h)))
            self._h = h
        finally:
            if tmp:
                os.unlink(tmp)
        L = self._lib
        self.keys: list[str] = [L.ce_key(h, i).decode() for i in range(L.ce_n_keys(h))]
        """Every key of a mark row, in order."""
        self.columns: list[str] = [L.ce_col(h, i).decode() for i in range(L.ce_n_cols(h))]
        """The columns of a scored row (empty = rows are off)."""
        self.known: np.ndarray = np.array([L.ce_col_known(h, i) for i in range(len(self.columns))], dtype=bool)
        """Per column: the engine has that key (an unknown column is always NaN)."""
        nm = L.ce_n_marks(h)
        self.marks: np.ndarray = np.ctypeslib.as_array(L.ce_marks(h), (nm,)).copy() if nm else np.zeros(0)
        self.row_len: int = L.ce_row_len(h)
        self.row_dtype = np.dtype([("sid", "<i8"), ("s", "<f8"), ("t", "<f8"), ("lsod", "<f8"), ("v", "<f8", (len(self.columns),))])
        """One scored row: sid, exchange second, trading clock, local second, the column values."""
        self.flat_book: bool = bool(L.ce_flat_book())
        self._events: dict[int, np.ndarray] = {}
        sid, p, n = ctypes.c_int32(), ctypes.c_void_p(), ctypes.c_int64()
        for i in range(L.ce_n_stocks(h)):  # the mapped event file: one read-only view per stock, no copy
            self._check(L.ce_stock_events(h, i, ctypes.byref(sid), ctypes.byref(p), ctypes.byref(n)))
            buf = (ctypes.c_char * (n.value * EVENT_DTYPE.itemsize)).from_address(p.value)
            a = np.frombuffer(buf, dtype=EVENT_DTYPE)
            a.flags.writeable = False
            self._events[sid.value] = a

    def _check(self, rc: int) -> int:
        """Raise on a negative return code."""
        if rc < 0:
            raise EngineError(self._lib.ce_last_error().decode(errors="replace"))
        return rc

    @property
    def sids(self) -> list[int]:
        """The stocks of the event file, file order."""
        return list(self._events)

    def events(self, sid: int) -> np.ndarray:
        """One stock's events in the mapped file (read-only view, valid while the Engine lives)."""
        return self._events[sid]

    def stock(self, sid: int) -> Stock:
        """A stock at the start of its day, seeded from the context."""
        return Stock(self, sid)

    def seed_counts(self) -> tuple[int, int]:
        """(rule Emas seeded from seed.bin, stocks created) so far: the binary's closing stderr line."""
        a, b = ctypes.c_int64(), ctypes.c_int64()
        self._lib.ce_seed_counts(self._h, ctypes.byref(a), ctypes.byref(b))
        return a.value, b.value

    def close(self) -> None:
        """Free the context. Only after every Stock of it is gone; the process cannot make another Engine."""
        if self._h is not None:
            self._lib.ce_engine_free(self._h)
            self._h = None
            self._events.clear()

    def __del__(self) -> None:
        self.close()


class Stock:
    """One stock's day. Feed its events in arrival order, look at the book in between, finish once."""

    def __init__(self, eng: Engine, sid: int) -> None:
        self._h = None
        self.eng, self.sid = eng, sid  # the reference keeps the context alive
        self._lib = eng._lib
        h = ctypes.c_void_p()
        eng._check(self._lib.ce_stock_new(eng._h, sid, ctypes.byref(h)))
        self._h = h
        self._done = ctypes.c_int64()
        self._done_ref = ctypes.byref(self._done)
        self._cap = 0
        self._rows = np.zeros(0, dtype=eng.row_dtype)
        self._rows_p = None
        self._grow(64 if eng.row_len else 0)
        self.state_json: bytes | None = None
        """The day-end state exactly as the binary writes it for this stock (set by finish)."""

    def _grow(self, cap: int) -> None:
        """Make the row buffer hold cap records."""
        if cap > self._cap:
            self._rows = np.empty(cap, dtype=self.eng.row_dtype)
            self._rows_p = self._rows.ctypes.data
            self._cap = cap

    def feed(self, events: np.ndarray) -> np.ndarray:
        """Apply events (EVENT_DTYPE, one or many) in order; return the rows of the snapshots scored in this call.

        The rows are a view of this stock's row buffer (``Engine.row_dtype``; no copy): valid until the next feed.
        """
        n = events.shape[0]
        if events.dtype != EVENT_DTYPE or not events.flags.c_contiguous:
            events = np.ascontiguousarray(events, dtype=EVENT_DTYPE)
        if n > self._cap and self.eng.row_len:  # at most one row per snapshot
            self._grow(int(np.count_nonzero(events["kind"] == 0)))
        k = self._lib.ce_feed(self._h, events.ctypes.data, n, self._rows_p, self._cap, self._done_ref)
        if k < 0 or self._done.value != n:
            raise EngineError(self._lib.ce_last_error().decode(errors="replace") if k < 0 else "row buffer too small")
        return self._rows[:k]

    def finish_json(self) -> bytes:
        """Close the day (the marks no event reached, the state dump) and return the state as the binary's JSON bytes."""
        p, n = ctypes.c_void_p(), ctypes.c_int64()
        self.eng._check(self._lib.ce_finish(self._h, ctypes.byref(p), ctypes.byref(n)))
        self.state_json = ctypes.string_at(p.value, n.value)
        return self.state_json

    def finish(self) -> dict[str, float | None]:
        """Close the day and return the state: key -> value, NaN as None."""
        return json.loads(self.finish_json())

    @property
    def marks(self) -> np.ndarray:
        """The state at each mark: (marks, keys) values, NaN rows for the marks not passed yet (all set after finish)."""
        nm, nk = len(self.eng.marks), len(self.eng.keys)
        p = self._lib.ce_mark_rows(self._h)
        if not p or not nm:
            return np.zeros((0, nk))
        return np.frombuffer((ctypes.c_double * (nm * nk)).from_address(p), dtype="<f8").reshape(nm, nk).copy()

    def best(self) -> tuple[float, float]:
        """(best bid, best ask) in yuan; 0.0 for an empty side."""
        b, a = ctypes.c_double(), ctypes.c_double()
        self.eng._check(self._lib.ce_best(self._h, ctypes.byref(b), ctypes.byref(a)))
        return b.value, a.value

    def levels(self, side: str | int, n: int = -1) -> np.ndarray:
        """The first n price levels of "bid" / "ask" (all by default), best first: px, qty, cnt (LEVEL_DTYPE)."""
        sd = SIDES[side]
        cap = n if n >= 0 else self.eng._check(self._lib.ce_levels(self._h, sd, -1, 0, None, None, None))
        px, qty, cnt = np.empty(cap), np.empty(cap), np.empty(cap, dtype="<i8")
        k = self.eng._check(self._lib.ce_levels(self._h, sd, n, cap, px.ctypes.data, qty.ctypes.data, cnt.ctypes.data))
        out = np.empty(min(k, cap), dtype=LEVEL_DTYPE)
        out["px"], out["qty"], out["cnt"] = px[: len(out)], qty[: len(out)], cnt[: len(out)]
        return out

    def queue(self, side: str | int, price: float) -> np.ndarray:
        """The resting orders of the level at a price, queue order (ORDER_DTYPE); empty when there is no such level."""
        sd = SIDES[side]
        k = self.eng._check(self._lib.ce_queue(self._h, sd, price, 0, None))
        out = np.empty(k, dtype=ORDER_DTYPE)
        if k:
            self.eng._check(self._lib.ce_queue(self._h, sd, price, k, out.ctypes.data))
        return out

    def order(self, no: int) -> dict[str, float | int | bool] | None:
        """One order by number (it may have left the book: in_book False); None when the book does not know it."""
        o = np.empty(1, dtype=ORDER_DTYPE)
        if not self.eng._check(self._lib.ce_order(self._h, no, o.ctypes.data)):
            return None
        r = o[0]
        return {"no": int(r["no"]), "px": float(r["px"]), "qty": float(r["qty"]), "rem": float(r["rem"]), "t": float(r["t"]),
                "s": float(r["s"]), "buy": bool(r["buy"]), "in_book": bool(r["in_book"])}

    def close(self) -> None:
        """Free the stock."""
        if self._h is not None:
            self._lib.ce_stock_free(self._h)
            self._h = None

    def __del__(self) -> None:
        self.close()


def run_day(events: str | Path, rules: str | Path, out: str | Path, *, threads: int = 1, batch: int | None = None,
            marks: Iterable[float] | None = None, marks_out: str | Path | None = None, rows: str | Path | None = None,
            cols: str | Path | None = None, **inputs) -> dict[str, float]:
    """The batch program from Python: every stock of events.bin fed through ``Stock.feed``, the binary's output files.

    ``batch`` = events per feed call (``None`` = a stock's whole day in one call, 1 = event by event). ``inputs`` are
    Engine's other arguments (prev, chan, band, levels, sod, tab, seed, rows_window, no_state, flat, build, lib).
    ``out`` / ``marks_out`` / ``rows`` are byte-identical to the binary's (rows.bin holds the stocks in the order they
    finish, as the binary's: the same order with one thread). Returns counts and the seconds spent.
    """
    lib = inputs.pop("lib", None) or ensure_library(build=inputs.pop("build", None), flat=inputs.pop("flat", True))
    t0 = time.perf_counter()  # after the build check (it hashes every source): the seconds below are the run's own
    marks = None if marks is None else [float(x) for x in marks]
    eng = Engine(events, rules, marks=marks, cols=cols if rows is not None else None, lib=lib, **inputs)
    t1 = time.perf_counter()
    sids = eng.sids
    order = sorted(range(len(sids)), key=lambda i: -len(eng.events(sids[i])))  # largest first, as the binary (stable)
    state: list[bytes] = [b""] * len(sids)
    mk: list[np.ndarray | None] = [None] * len(sids)
    lock = threading.Lock()
    n_rows = 0
    rows_f = open(rows, "wb") if rows is not None else None  # noqa: SIM115 -- written from the workers, closed below
    if rows_f:  # the binary's rows.bin header
        keys = "".join(c + "\n" for c in eng.columns).encode()
        flags = eng.known.astype(np.uint8).tobytes()
        rows_f.write(b"CRURW001" + np.array([len(eng.columns), 0], "<u4").tobytes() + np.uint64(len(keys)).tobytes() + keys
                     + flags + b"\0" * (-len(flags) % 8))

    def one(i: int) -> None:
        nonlocal n_rows
        ev = eng.events(sids[i])
        st = eng.stock(sids[i])
        got = []
        step = batch or max(len(ev), 1)
        for a in range(0, len(ev), step):
            r = st.feed(ev[a: a + step])
            if rows_f and len(r):
                got.append(r.tobytes())
        state[i] = st.finish_json()  # not parsed: json.loads would cost a sixth of the run
        if marks:
            mk[i] = st.marks
        st.close()
        if got:
            with lock:
                rows_f.write(b"".join(got))
                n_rows += sum(len(g) for g in got) // (8 * eng.row_len)

    if threads <= 1:
        for i in order:
            one(i)
    else:
        with ThreadPoolExecutor(threads) as pool:
            list(pool.map(one, order))
    t2 = time.perf_counter()
    with open(out, "wb") as f:
        f.write(b"{" + b",".join(b'"%d":%s' % (s, state[i]) for i, s in enumerate(sids)) + b"}\n")
    if marks:  # the binary's marks.bin
        keys = "".join(k + "\n" for k in eng.keys).encode()
        with open(marks_out, "wb") as g:
            g.write(b"CRUMK001" + np.uint64(len(sids)).tobytes() + np.array([len(marks), len(eng.keys)], "<u4").tobytes()
                    + np.array(marks, "<f8").tobytes() + np.uint64(len(keys)).tobytes() + keys)
            for i, s in enumerate(sids):
                g.write(np.int64(s).tobytes() + mk[i].tobytes())
    if rows_f:
        rows_f.close()
    n_ev = sum(len(eng.events(s)) for s in sids)
    return {"stocks": len(sids), "events": n_ev, "rows": n_rows, "rule_emas_seeded": eng.seed_counts()[0],
            "load_s": t1 - t0, "feed_s": t2 - t1, "total_s": time.perf_counter() - t0}


def main() -> None:
    """CLI entry point: the binary's command line, run through the library."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("events", type=Path)
    ap.add_argument("rules", help="rules.tsv, or - for the built-in table")
    ap.add_argument("out", type=Path, help="the day-end state JSON")
    for k in ("prev", "chan", "band", "levels", "sod", "tab", "seed", "cols", "rows"):
        ap.add_argument(f"--{k}", type=Path)
    ap.add_argument("--marks", help="trading-clock seconds a,b,...")
    ap.add_argument("--marks-out", type=Path)
    ap.add_argument("--rows-window", help="a,b exchange seconds of day")
    ap.add_argument("--no-state", action="store_true")
    ap.add_argument("--threads", type=int, default=1)
    ap.add_argument("--batch", type=int, help="events per feed call (default: a stock's day in one call; 1 = event by event)")
    ap.add_argument("--node", dest="flat", action="store_false", help="the node book (-DCRUCIBLE_HOB_NODE) instead of the default flat one")
    ap.add_argument("--build", type=Path, help="where the library is built (default cpp/build or $CRUCIBLE_ENGINE_BUILD)")
    a = ap.parse_args()
    if (a.marks is None) != (a.marks_out is None):
        raise SystemExit("--marks and --marks-out go together")
    if (a.rows is None) != (a.cols is None):
        raise SystemExit("--cols goes with --rows")
    r = run_day(a.events, a.rules, a.out, threads=a.threads, batch=a.batch,
                marks=[float(x) for x in a.marks.split(",")] if a.marks else None, marks_out=a.marks_out, rows=a.rows, cols=a.cols,
                prev=a.prev, chan=a.chan, band=a.band, levels=a.levels, sod=a.sod, tab=a.tab, seed=a.seed,
                rows_window=tuple(float(x) for x in a.rows_window.split(",")) if a.rows_window else None,
                no_state=a.no_state, flat=a.flat, build=a.build)
    print(f"rule Emas seeded: {r['rule_emas_seeded']}", file=sys.stderr)
    if a.rows:
        print(f"pyengine: {r['rows']} rows -> {a.rows}")
    print(f"pyengine: {r['stocks']} stocks, {r['events']} events, {a.threads} threads, batch {a.batch or 'day'}: "
          f"load {r['load_s']:.3f}s + feed {r['feed_s']:.3f}s + write = {r['total_s']:.3f}s")


if __name__ == "__main__":
    main()
