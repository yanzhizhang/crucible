r"""Check of the C++ engine's front doors on synthetic days: the binary, ``pyengine.run_day`` and an event-by-event feed.

    python research/engine/pyengine_check.py --work /work/build/pyengine_check [--ref <engine built at an older commit>]
                                             [--ref-flat <the same with the flat book>] [--seeds 1,2,3,4] [--time]

Per seed a random day is written as the engine's input files: ``selftest.synth`` snapshots / trades / orders / cancels
(zero prices, auction / lunch / after-close stamps, stamp ties), given consistent order numbers so the book works (adds
that cross, fills, cancels, SH deletes, market and best-own orders, unknown numbers), level-1 sizes, depth rows, index
records, a previous state (prev.bin), carried values (seed.bin, a few stocks on an ex-rights base), a channel, a band,
start-of-day constants, 5-minute marks and a cols.txt for the scored rows.

Then, per case (threads, env knobs, node or flat book), the state JSON, the marks file and the rows file must be the same
BYTES from

* the binary built from the working tree (and from ``--ref``, an older binary, when given: a refactor changed nothing),
* ``pyengine.run_day`` (one feed call per stock), and for the default case an event-by-event feed.

With several threads the rows file holds the stocks in finishing order, so its records are compared grouped by stock.
The book views (best / levels / queue / order) are dumped during a feed from the node-book and the flat-book library and
must agree. Prints PASS, or per failure the first differing key, and exits 1. ``--time`` adds events per second of the
three ways to run a day. Everything is built into ``--work``; each run is its own process (the knobs are read once).

This replaces ``selftest.py`` for the C++ side (its Python reference engine is stale).
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

sys.path.append(str(HERE.parent))  # research/: hostinfo

import sod as SOD  # seed.bin / sod.bin writer
from export import EVENT_DTYPE, write_band, write_chan, write_events, write_levels
from pyengine import CPP, EVENT_DTYPE as PY_EVENT_DTYPE, ensure_library, lib_srcs, src_hash
from selftest import synth, tc
import hostinfo as H

assert EVENT_DTYPE == PY_EVENT_DTYPE
FIVE = np.arange(300.0, 14101.0, 300.0)  # trading-clock seconds 09:35 ... 14:55 (run_cpp.FIVE)
PREV_DTYPE = np.dtype([("sid", "<i4"), ("rule", "<i4"), ("sum", "<f8"), ("wgt", "<f8")])
BIN_FLAGS = ["-std=c++20", "-O2", "-DNDEBUG", "-ffp-contract=off", "-pthread"]  # run_cpp.ensure_binary's one-TU build
# carried scalars next to the rule Emas (a subset of run_cpp.SEED_KEYS); zzxu.last is what the ex-rights rescale compares
SEED_SCALARS = ["zzxu.last", "zzxu.high", "zzxu.low", "zzxu.upper", "zzxu.lower", "zzxu.dir", "zzpk.high", "zzpk.low", "zzpk.open",
                "zzvm.c.v", "zzvm.c.tpv", "zzqj.v", "zzqj.tpv", "zzmh.hm", "zzeg.c.high", "zzeg.c.low", "zzeg.c.span", "zzvx.high",
                "zzvx.low", "zzbd.drSumS", "zzbd.drSumT", "zzui.k"]


def book_numbers(rng: np.random.Generator, ev: np.ndarray, sh: bool, first_no: int) -> None:
    """Give one stock's orders, trades and cancels order numbers that fit together (f[2..4], lake.py's layout), in place.

    A rough model of who is alive is enough: the engine's book also crosses at order time, so some of these trades hit
    orders it already matched, some cancels hit nothing -- the paths a real feed takes too.
    """
    live: list[list[int]] = [[], []]  # order numbers believed alive: [sells], [buys]
    rem: dict[int, float] = {}
    px_of: dict[int, float] = {}
    no = first_no
    kind, price, f = ev["kind"], ev["price"], ev["f"]
    u = rng.random((len(ev), 3))
    pick = rng.integers(0, 1 << 30, (len(ev), 2))
    off = rng.integers(-2, 7, len(ev))  # ticks away from the price; negative = through it (crosses)

    def take(side: int, i: int, j: int) -> int:
        q = live[side]
        return q[pick[i, j] % len(q)] if q else 0

    def near_best(side: int, i: int, j: int) -> int:  # the best-priced of a few: most trades hit the front of the book
        q = live[side]
        if not q:
            return 0
        some = [q[(pick[i, j] + 7919 * m) % len(q)] for m in range(6)]
        return max(some, key=px_of.__getitem__) if side else min(some, key=px_of.__getitem__)

    def drop(n: int) -> None:
        for q in live:
            if n in q:
                q.remove(n)
        rem.pop(n, None)

    for i in range(len(ev)):
        k = kind[i]
        if k == 2:
            if sh and u[i, 0] < 0.06:  # an SH delete record
                n = take(int(u[i, 1] < 0.5), i, 0)
                f[i, 2], f[i, 3], f[i, 0] = n, 2.0, rem.get(n, 100.0)
                drop(n)
                continue
            buy = f[i, 1] > 0 if f[i, 1] != 0 else u[i, 1] < 0.5
            if u[i, 2] < 0.9:
                f[i, 1] = 1.0 if buy else -1.0  # the rest keep side 0: counted, never booked
            no += int(pick[i, 0] % 3) + 1
            p = round(max(price[i], 0.05) + (-off[i] if buy else off[i]) * 0.01, 2)
            price[i] = p
            f[i, 2], f[i, 3] = no, 1.0
            f[i, 4] = 0.0 if sh else (1.0 if u[i, 0] < 0.03 else 3.0 if u[i, 0] < 0.08 else 2.0)
            if f[i, 1] != 0:
                live[int(buy)].append(no)
                rem[no], px_of[no] = f[i, 0], p
        elif k == 1:
            if u[i, 0] < 0.4:
                continue  # numbers 0: no book
            b, s = (near_best(1, i, 0), near_best(0, i, 1)) if u[i, 2] < 0.75 else (take(1, i, 0), take(0, i, 1))
            if u[i, 0] < 0.45:
                b = no + 1000003  # a number the book never saw
            q = min(f[i, 0], rem.get(b, f[i, 0]), rem.get(s, f[i, 0]))
            f[i, 0], f[i, 2], f[i, 3] = q, b, s
            if price[i] > 0 and u[i, 1] < 0.7:
                price[i] = px_of.get(s if u[i, 2] < 0.5 else b, price[i])
            for n in (b, s):
                if n in rem:
                    rem[n] -= q
                    if rem[n] <= 0:
                        drop(n)
        elif k == 3 and u[i, 0] < 0.4:
            n = take(int(u[i, 1] < 0.5), i, 0)
            f[i, 2] = n
            f[i, 0] = rem.get(n, 100.0) if u[i, 2] < 0.85 else 100.0  # mostly the whole remainder
            f[i, 1] = 1.0 if n in live[1] else -1.0
            if u[i, 2] < 0.85:
                drop(n)


def make_stock(rng: np.random.Generator, sid: int, n: int, lv0: int) -> tuple[np.ndarray, np.ndarray]:
    """One stock's day (selftest.synth + book numbers, level-1 sizes, depth rows, index records) and its levels.bin rows."""
    ev = synth(rng, sid, n)
    sh = 600000 <= sid < 700000
    ev["mkt"] = 1 if sh else 2
    book_numbers(rng, ev, sh, first_no=int(rng.integers(1000, 5000)))
    snap = np.flatnonzero(ev["kind"] == 0)
    ev["f"][snap, 7] = np.where(rng.random(snap.size) < 0.9, rng.integers(1, 80, snap.size) * 100.0, np.nan)
    ev["f"][snap, 8] = np.where(rng.random(snap.size) < 0.9, rng.integers(1, 80, snap.size) * 100.0, np.nan)
    has = snap[rng.random(snap.size) < 0.8]  # a depth row for most snapshots
    lv = np.full((has.size, 42), np.nan)
    px = ev["price"][has][:, None]
    step = np.arange(1, 11)[None, :] * 0.01
    lv[:, 0:10], lv[:, 10:20] = (px + step).round(2), (px - step).round(2)
    lv[:, 20:40] = rng.integers(1, 90, (has.size, 20)) * 100.0
    lv[rng.random(lv.shape) < 0.03] = np.nan
    lv[:, 40], lv[:, 41] = np.cumsum(rng.integers(0, 5000, has.size)) * 100.0, ev["f"][has, 6]
    ev["f"][has, 9] = lv0 + np.arange(has.size)
    ix = np.zeros(max(n // 100, 1), dtype=EVENT_DTYPE)  # index records: level and amount, some amount-only
    ix["sid"], ix["mkt"], ix["kind"] = sid, ev["mkt"][0], 4
    ix["lsod"] = np.sort(rng.integers(33000, 54200, ix.size).astype(float))
    ix["s"] = ix["lsod"] - 1.0
    ix["t"] = [tc(x) for x in ix["lsod"]]
    ix["price"] = np.where(rng.random(ix.size) < 0.8, 3000.0 + np.cumsum(rng.normal(0, 1, ix.size)).round(2), 0.0)
    ix["f"][:, 0] = np.cumsum(rng.integers(1, 9, ix.size)) * 1e8
    ix["f"][:, 1] = rng.choice([1.0, 300.0, 399001.0], ix.size)
    ix["f"][:, 2], ix["f"][:, 3] = ix["price"], rng.choice([1.0, 2.0], ix.size)
    both = np.concatenate([ev, ix])
    return both[np.argsort(both["lsod"], kind="stable")], lv


def make_day(seed: int, d: Path, stocks: int, events: int, exe: Path) -> dict[str, Path]:
    """Write one seed's input files into d (kept when already there); returns name -> path."""
    names = ["events.bin", "levels.bin", "rules.tsv", "prev.bin", "seed.bin", "chan.bin", "band.bin", "sod.bin", "cols.txt"]
    inp = {n.split(".")[0]: d / n for n in names}
    tag = d / "made"
    want = f"{seed} {stocks} {events} v5"
    if tag.exists() and tag.read_text() == want:
        return inp
    d.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(seed)
    sids = sorted([600000 + 7 * i for i in range(stocks // 2)] + [1 + 3 * i for i in range(stocks // 4)]
                  + [300001 + 5 * i for i in range(stocks - stocks // 2 - stocks // 4)])
    evs, lvs, n_lv = [], [], 0
    for s in sids:  # uneven days: the binary runs the largest stock first
        e, lv = make_stock(rng, s, int(events * rng.uniform(0.6, 1.4)), n_lv)
        evs.append(e)
        lvs.append(lv)
        n_lv += len(lv)
    write_events(np.concatenate(evs), inp["events"])
    write_levels(np.concatenate(lvs), inp["levels"])
    rules_tsv = subprocess.run([str(exe), "--print-rules"], check=True, capture_output=True, text=True).stdout
    inp["rules"].write_text(rules_tsv, newline="\n")
    rules = [ln.split("\t") for ln in rules_tsv.splitlines()]
    prev = [(s, i, float(rng.normal(1000, 10)), float(rng.integers(0, 3) * 50)) for s in sids[::2] for i, r in enumerate(rules) if r[4] != "-"]
    with inp["prev"].open("wb") as f:
        f.write(b"CRUPV001" + np.uint64(len(prev)).tobytes() + np.array(prev, dtype=PREV_DTYPE).tobytes())
    plain = [r[0] for r in rules if "|" not in r[0]]
    keys = [f"{p}.{x}" for p in plain for x in ("sum", "wgt", "t")] + SEED_SCALARS
    vals = {}
    for j, s in enumerate(sids[::3] + sids[1::3]):  # two thirds of the stocks carry state; some Emas are missing (NaN)
        row = []
        for p in plain:
            w = float(rng.integers(1, 40))
            row += [float(rng.normal(10, 0.2)) * w, w, 14220.0 - float(rng.integers(0, 300))] if rng.random() < 0.8 else [np.nan] * 3
        last = 9.9 if j % 5 else 11.0  # synth's pre_close is 9.9: every fifth stock is on an ex-rights base
        row += [last, last + 0.3, last - 0.3, last + 0.2, last - 0.2, float(rng.choice([1.0, -1.0])), last + 0.3, last - 0.3, last,
                float(rng.integers(1, 9)) * 1e5, float(rng.integers(1, 9)) * 1e6, float(rng.integers(1, 9)) * 1e5, float(rng.integers(1, 9)) * 1e6,
                last + 0.3, last + 0.6, last - 0.6, 1.2, last + 0.3, last - 0.3, float(rng.normal()), float(rng.normal()), last]
        vals[s] = row
    SOD.write(keys, vals, inp["seed"])
    write_chan({s: (float(rng.normal(12, 1)), float(rng.normal(8, 1))) for s in sids[1::3]}, inp["chan"])
    write_band({s: {"zzxu.upper": float(rng.normal(10.3, 0.1)), "zzxu.lower": float(rng.normal(9.7, 0.1)), "zzxu.dir": float(rng.choice([1.0, -1.0]))}
                for s in sids[::4]}, inp["band"])
    SOD.write(["zzwa.fs", "zzop.h", "zzop.i", "zzop.j", "sod.x"], {s: [float(x) for x in rng.uniform(0.1, 9.0, 5)] for s in sids[::2]}, inp["sod"])
    cols = [f"{r[0]}.sum" for r in rules[::3]] + ["zzpk.high", "zzxu.last", "zzqj.v", "zzgh.nb", "zzgh.nsnap", "zzjb.b", "zzjb.a", "zzhj",
                                                 "zzba", "zzeg", "zzcb", "zzup", "idx.last", "sod.x", "zzwa.fs", "no.such.key"]
    inp["cols"].write_text("".join(c + "\n" for c in cols), newline="\n")
    tag.write_text(want)
    return inp


def build_binary(build: Path, flat: bool) -> Path:
    """The working tree's engine, one translation unit, into build (rebuilt when the sources' md5 changes)."""
    exe = build / ("engine_flat" if flat else "engine")
    stamp = exe.with_name(exe.name + ".srcmd5")
    h = src_hash(lib_srcs(CPP), CPP)
    if not (exe.exists() and stamp.exists() and stamp.read_text().strip() == h):
        print(f"building {exe} ...", flush=True)
        build.mkdir(parents=True, exist_ok=True)
        subprocess.run(["g++", *BIN_FLAGS, *([] if flat else ["-DCRUCIBLE_HOB_NODE"]), str(CPP / "main.cpp"), "-o", str(exe)], check=True)
        stamp.write_text(h + "\n")
    return exe


def engine_args(inp: dict[str, Path], out: Path) -> list[str]:
    """The arguments after the program, the same for the binary and for pyengine.py."""
    return [str(inp["events"]), str(inp["rules"]), str(out / "state.json"), "--prev", str(inp["prev"]), "--seed", str(inp["seed"]),
            "--chan", str(inp["chan"]), "--band", str(inp["band"]), "--levels", str(inp["levels"]), "--sod", str(inp["sod"]),
            "--marks", ",".join(repr(float(x)) for x in FIVE), "--marks-out", str(out / "marks.bin"),
            "--rows", str(out / "rows.bin"), "--cols", str(inp["cols"])]


def run(cmd: list[str], out: Path, env: dict[str, str]) -> tuple[str, str, str]:
    """Run one engine process into out; returns (stdout, stderr) with paths and timings masked for comparison, and the raw stdout."""
    out.mkdir(parents=True, exist_ok=True)
    e = {k: v for k, v in os.environ.items() if not k.startswith("CRUCIBLE_") or k == "CRUCIBLE_ENGINE_BUILD"}
    e.update({k: v.replace("{out}", str(out)) for k, v in env.items()})
    p = subprocess.run(cmd, env=e, capture_output=True, text=True)
    if p.returncode:
        raise SystemExit(f"FAILED ({p.returncode}): {' '.join(cmd)}\n{p.stdout}\n{p.stderr}")
    # timings vary: a profile / latency line keeps its first two words (once), any other line loses its closing seconds
    so = "\n".join(sorted({" ".join(ln.split()[:2]) if ln.startswith(("profile:", "latency:")) else re.sub(r"[\d.]+s$", "#s", ln.replace(str(out), "<out>"))
                           for ln in p.stdout.splitlines()}))
    return so, p.stderr.replace(str(out), "<out>"), p.stdout


def diff_state(a: Path, b: Path) -> str | None:
    """None when the two state files hold the same bytes, else the first differing key."""
    x, y = a.read_bytes(), b.read_bytes()
    if x == y:
        return None
    jx, jy = json.loads(x), json.loads(y)
    if list(jx) != list(jy):
        return f"state: stocks differ ({len(jx)} vs {len(jy)})"
    for s in jx:
        if list(jx[s]) != list(jy[s]):
            return f"state: sid {s}: keys differ, first {next((k for k, q in zip(jx[s], jy[s]) if k != q), 'extra key')}"
        for k in jx[s]:
            if jx[s][k] != jy[s][k]:
                return f"state: sid {s} key {k}: {jx[s][k]!r} vs {jy[s][k]!r}"
    return "state: same values, different bytes"


def diff_marks(a: Path, b: Path) -> str | None:
    """None when the two marks files hold the same bytes, else the first differing (sid, mark, key)."""
    x, y = a.read_bytes(), b.read_bytes()
    if x == y:
        return None
    if len(x) != len(y):
        return f"marks: {len(x)} vs {len(y)} bytes"
    ns, (nm, nk) = int(np.frombuffer(x, "<u8", 1, 8)[0]), (int(v) for v in np.frombuffer(x, "<u4", 2, 16))
    o = 24 + 8 * nm
    kl = int(np.frombuffer(x, "<u8", 1, o)[0])
    if x[: o + 8 + kl] != y[: o + 8 + kl]:
        return "marks: headers differ"
    keys = x[o + 8: o + 8 + kl].decode().splitlines()
    dt = np.dtype([("sid", "<i8"), ("v", "<u8", (nm, nk))])
    ra, rb = np.frombuffer(x, dt, ns, o + 8 + kl), np.frombuffer(y, dt, ns, o + 8 + kl)
    i, j, k = (int(v[0]) for v in np.nonzero(ra["v"] != rb["v"]))
    fa, fb = ra["v"].view("<f8")[i, j, k], rb["v"].view("<f8")[i, j, k]
    return f"marks: sid {ra['sid'][i]} mark {np.frombuffer(x, '<f8', nm, 24)[j]:.0f} key {keys[k]}: {fa!r} vs {fb!r}"


def rows_records(b: bytes) -> tuple[bytes, list[str], np.ndarray]:
    """rows.bin -> (header bytes, column names, records as uint64 words: sid, s, t, lsod, values)."""
    nc = int(np.frombuffer(b, "<u4", 1, 8)[0])
    kl = int(np.frombuffer(b, "<u8", 1, 16)[0])
    h = 24 + kl + (nc + 7) // 8 * 8
    return b[:h], b[24: 24 + kl].decode().splitlines(), np.frombuffer(b, "<u8", offset=h).reshape(-1, 4 + nc)


def diff_rows(a: Path, b: Path, by_stock: bool) -> str | None:
    """None when the two rows files agree (same bytes; by_stock = same records once grouped by stock), else the first difference."""
    x, y = a.read_bytes(), b.read_bytes()
    if x == y:
        return None
    (hx, cols, rx), (hy, _, ry) = rows_records(x), rows_records(y)
    if hx != hy or rx.shape != ry.shape:
        return f"rows: header or record count differ ({rx.shape[0]} vs {ry.shape[0]} rows)"
    if by_stock:
        rx, ry = rx[np.argsort(rx[:, 0], kind="stable")], ry[np.argsort(ry[:, 0], kind="stable")]
        if np.array_equal(rx, ry):
            return None
    i, k = (int(v[0]) for v in np.nonzero(rx != ry))
    name = (["sid", "s", "t", "lsod"] + cols)[k]
    return f"rows: record {i} (sid {rx[i, 0]}, s {rx[i, 1:2].view('<f8')[0]}) column {name}: {rx[i, k: k + 1].view('<f8')[0]!r} vs {ry[i, k: k + 1].view('<f8')[0]!r}"


def diff_run(a: Path, b: Path, by_stock: bool) -> str | None:
    """The first difference between two runs' output files, None when all three agree."""
    return diff_state(a / "state.json", b / "state.json") or diff_marks(a / "marks.bin", b / "marks.bin") or diff_rows(a / "rows.bin", b / "rows.bin", by_stock)


def views_dump(inp: dict[str, Path], flat: bool, build: Path, dst: Path) -> None:
    """(a child process) Feed three stocks in small batches and write every book view at each stop, as text."""
    from pyengine import Engine  # noqa: PLC0415

    eng = Engine(inp["events"], inp["rules"], levels=inp["levels"], seed=inp["seed"], flat=flat, build=build)
    assert eng.flat_book == flat
    with dst.open("w") as f:
        for sid in (eng.sids[0], eng.sids[len(eng.sids) // 2], eng.sids[-1]):
            ev, st = eng.events(sid), eng.stock(sid)
            for a in range(0, len(ev), 257):
                st.feed(ev[a: a + 257])
                f.write(f"{sid} {a} best {st.best()!r}\n")
                for side in ("bid", "ask"):
                    lv = st.levels(side)
                    assert np.array_equal(lv[:5], st.levels(side, 5))
                    f.write(f"{side} {lv.tolist()!r}\n")
                    for px, _, cnt in lv[:4].tolist():
                        q = st.queue(side, px)
                        assert len(q) == cnt, (sid, a, side, px, len(q), cnt)
                        f.write(f"  {px} {q.tolist()!r}\n")
                        for o in q[:3]:
                            assert st.order(int(o["no"]))["rem"] == o["rem"]
                nos = [int(x) for x in ev["f"][a: a + 257: 16, 2] if x == x]
                f.write(f"orders {[st.order(n) for n in nos]!r}\n")
            st.finish()


def param_check_case(exe: Path, py: list[str], pargs: list[str], inp: dict[str, Path], d: Path) -> list[str]:
    """The unread-key check (cpp/param_check.hpp) on synthetic constants: one wrong value per entry kind must stop the binary
    and the library with one line per key, =warn and =off must run, right values and absent keys must be silent."""
    d.mkdir(parents=True, exist_ok=True)
    wrong = {"zzzl.prevDays": 7, "zzgh.blen": 7, "zzjb2.blen": 7, "zzeg2.prevDays": 7, "zzlf.high": 5, "zzow.ls": 1, "zzxt3.ls": 0,
             "zzgh2.loadCp": 0, "zzxu.loadCp": 0}
    right = {"zzzl.prevDays": 3, "zzgh.blen": 15, "zzgh2.blen": 10, "zzjb.blen": 15, "zzjb2.blen": 10, "zzeg2.prevDays": 3, "zzlf.high": 0,
             "zzgh.loadCp": 1, "zzpk.loadCp": 1}
    note = {"zzhx.hlr": 5, "zzhx.factor": 2}  # report-only: never a mismatch
    files = {}
    for nm, kv in (("wrong", {**wrong, **note}), ("right", {**right, **note})):
        files[nm] = d / f"{nm}.consts"
        files[nm].write_text("".join(f"{k}\t{v}\n" for k, v in kv.items()), newline="\n")
    base = {k: v for k, v in os.environ.items() if not k.startswith("CRUCIBLE_")}

    def go(cmd: list[str], consts: str, mode: str | None, sub: str) -> tuple[int, str]:
        (d / sub).mkdir(exist_ok=True)
        e = {**base, "CRUCIBLE_RUNTIME_CONSTS": str(files[consts])} | ({"CRUCIBLE_PARAM_CHECK": mode} if mode else {})
        r = subprocess.run([*cmd, *engine_args(inp, d / sub), "--threads", "1"], env=e, capture_output=True, text=True)
        return r.returncode, r.stderr

    bad = []
    hit = lambda err: sorted(re.findall(r"param check: (\S+) is set to a value", err))  # noqa: E731
    for who, cmd in (("binary", [str(exe)]), ("library", [*py, *pargs])):
        rc, err = go(cmd, "wrong", None, who)
        if rc == 0 or hit(err) != sorted(wrong):
            bad.append(f"param check ({who}): wrong constants gave exit {rc}, keys {hit(err)}")
        if re.search(r"param check:.*\b[75]\b", err):  # the wrong values above
            bad.append(f"param check ({who}): a config value is in the message")
    rc, err = go([str(exe)], "wrong", "warn", "warn")
    if rc != 0 or hit(err) != sorted(wrong) or sum("param check: note: " in ln for ln in err.splitlines()) != len(note):
        bad.append(f"param check: =warn gave exit {rc}, keys {hit(err)}")
    for consts, mode in (("wrong", "off"), ("right", None)):
        rc, err = go([str(exe)], consts, mode, f"{consts}_{mode}")
        if rc != 0 or "param check" in err:
            bad.append(f"param check: {consts} constants, mode {mode}: exit {rc}, stderr {err[-300:]!r}")
    return bad


# name, env, flat book, threads
CASES = [
    ("default", {}, False, 1),
    ("threads", {}, False, 0),
    ("ahead_off", {"CRUCIBLE_BOOK_AHEAD": "off"}, False, 0),
    ("purge_off", {"CRUCIBLE_BOOK_PURGE": "off"}, False, 0),
    ("end_cut", {"CRUCIBLE_END_SZ": "50000", "CRUCIBLE_END_SH": "53000", "CRUCIBLE_END_SNAP": "1"}, False, 0),
    ("row_all", {"CRUCIBLE_ROW_ALL": "1", "CRUCIBLE_DAY_RESET": "1"}, False, 0),
    ("profile", {"CRUCIBLE_PROFILE": "1", "CRUCIBLE_LAT": "1", "CRUCIBLE_PIN": "1", "CRUCIBLE_PREFAULT": "1"}, False, 0),
    ("trace", {"CRUCIBLE_TRACE_OUT": "{out}/trace.txt", "CRUCIBLE_TRACE_SIDS": "600000,1,300001", "CRUCIBLE_TRACE_PX": "all"}, False, 1),
    ("flat", {}, True, 1),
    ("flat_prefault", {"CRUCIBLE_PREFAULT": "1", "CRUCIBLE_PIN": "1"}, True, 0),
]


def main() -> None:
    """CLI entry point."""
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--work", type=Path, required=True, help="build outputs, inputs and run outputs go here (not in the repo)")
    ap.add_argument("--ref", type=Path, help="an older engine binary: the working tree's must write the same bytes")
    ap.add_argument("--ref-flat", type=Path, help="the same for the flat book (-DCRUCIBLE_HOB_FLAT on a commit before it became the default)")
    ap.add_argument("--seeds", default="1,2,3,4")
    ap.add_argument("--stocks", type=int, default=40)
    ap.add_argument("--events", type=int, default=13000, help="mean events per stock")
    ap.add_argument("--threads", type=int, default=min(6, H.usable_cpus()), help="for the cases that use several")
    ap.add_argument("--cases", help="comma list of case names (default all)")
    ap.add_argument("--time", action="store_true", help="also time the binary, run_day and the event-by-event feed (1 thread, best of 3)")
    ap.add_argument("--views", nargs=3, metavar=("DIR", "FLAT", "DST"), help=argparse.SUPPRESS)  # the child of the views check
    a = ap.parse_args()
    build = a.work / "bin"
    names = ["events", "levels", "rules", "prev", "seed", "chan", "band", "sod", "cols"]
    if a.views:
        d = Path(a.views[0])
        views_dump({n: next(d.glob(n + ".*")) for n in names}, a.views[1] == "1", build, Path(a.views[2]))
        return
    exe = {False: build_binary(build, False), True: build_binary(build, True)}
    for fl in (False, True):
        ensure_library(build=build, flat=fl)
    ref = {False: a.ref, True: a.ref_flat}
    py = [sys.executable, str(HERE / "pyengine.py")]
    cases = [c for c in CASES if not a.cases or c[0] in a.cases.split(",")]
    bad: list[str] = []
    n_ev = n_cmp = 0
    for seed in (int(x) for x in a.seeds.split(",")):
        d = a.work / f"seed{seed}"
        inp = make_day(seed, d, a.stocks, a.events, exe[False])
        ne = (inp["events"].stat().st_size - 16) // EVENT_DTYPE.itemsize
        n_ev += ne
        print(f"seed {seed}: {ne} events, {a.stocks} stocks", flush=True)
        for name, env, flat, thr in cases:
            thr = thr or a.threads
            runs = d / name
            targs = ["--threads", str(thr)]
            so, se, _ = run([str(exe[flat]), *engine_args(inp, runs / "bin"), *targs], runs / "bin", env)
            notes = []

            def cmp(what: str, other: Path, base: Path = runs / "bin", thr: int = thr) -> None:
                nonlocal n_cmp
                n_cmp += 1
                r = diff_run(base, other, by_stock=thr > 1)
                if r:
                    bad.append(f"seed {seed} case {name}: {what}: {r}")
                notes.append(f"{what} {'DIFF' if r else 'same'}")

            if ref[flat]:
                ro, re_, _ = run([str(ref[flat]), *engine_args(inp, runs / "ref"), *targs], runs / "ref", env)
                cmp("binary vs ref", runs / "ref")
                if (so, se) != (ro, re_):
                    bad.append(f"seed {seed} case {name}: stdout / stderr differ from the ref binary's:\n{so}\n{se}\n--- ref\n{ro}\n{re_}")
                if "CRUCIBLE_TRACE_OUT" in env and (runs / "bin" / "trace.txt").read_bytes() != (runs / "ref" / "trace.txt").read_bytes():
                    bad.append(f"seed {seed} case {name}: trace files differ")
            pargs = [*targs, "--build", str(build)] + ([] if flat else ["--node"])
            penv = {k: v for k, v in env.items() if k != "CRUCIBLE_TRACE_OUT"}  # one trace file per process
            run([*py, *engine_args(inp, runs / "py"), *pargs], runs / "py", penv)
            cmp("run_day vs binary", runs / "py")
            if name in ("default", "flat"):
                run([*py, *engine_args(inp, runs / "py1"), *pargs, "--batch", "1"], runs / "py1", penv)
                cmp("event-by-event vs binary", runs / "py1")
                run([*py, *engine_args(inp, runs / "py999"), *pargs, "--batch", "999"], runs / "py999", penv)
                cmp("batches of 999 vs binary", runs / "py999")
            if name != "default" and not flat and (d / "default" / "bin").exists():  # the knob must bite, or the case proves nothing
                same = diff_run(d / "default" / "bin", runs / "bin", by_stock=True) is None
                notes.append("outputs = default's" if same else "outputs differ from default's (the knob bites)")
            print(f"  {name:14s} {thr} thread(s): " + "; ".join(notes), flush=True)
        pc = param_check_case(exe[False], py, ["--build", str(build), "--node"], inp, d / "param_check")
        n_cmp += 1
        bad += [f"seed {seed}: {x}" for x in pc]
        print(f"  param_check    unread keys against the engine's literals: {'DIFF' if pc else 'same'}", flush=True)
        v = []
        for fl in (False, True):  # the book views: node book vs flat book
            dst = d / f"views_{int(fl)}.txt"
            run([sys.executable, str(Path(__file__).resolve()), "--work", str(a.work), "--views", str(d), str(int(fl)), str(dst)], d / "views", {})
            v.append(dst.read_bytes())
        n_cmp += 1
        if v[0] != v[1]:
            bad.append(f"seed {seed}: book views differ between the node book and the flat book ({d}/views_*.txt)")
        print(f"  views          node vs flat book: {'same' if v[0] == v[1] else 'DIFF'} ({len(v[0])} bytes)", flush=True)
    if a.time:  # in-process seconds: the binary's own closing line, run_day's load + feed + write (no interpreter start-up)
        sec = lambda cmd, d, pat: min(float(re.search(pat, run(cmd, d / "time", {})[2]).group(1)) for _ in range(3))  # noqa: E731
        for label, rows in (("marks, no rows", False), ("marks + rows", True)):
            tb = td = t1 = 0.0
            for seed in a.seeds.split(","):
                d = a.work / f"seed{seed}"
                args = engine_args(make_day(int(seed), d, a.stocks, a.events, exe[False]), d / "time")
                args = args if rows else args[: args.index("--rows")]
                tb += sec([str(exe[False]), *args, "--threads", "1"], d, r"threads, ([\d.]+)s")
                td += sec([*py, *args, "--build", str(build)], d, r"= ([\d.]+)s")
                t1 += sec([*py, *args, "--build", str(build), "--batch", "1"], d, r"= ([\d.]+)s")
            print(f"time ({label}; {n_ev} events, 1 thread, best of 3 per seed): binary {tb:.2f}s = {n_ev / tb:,.0f} ev/s; run_day {td:.2f}s = "
                  f"{n_ev / td:,.0f} ev/s ({(td / tb - 1) * 100:+.1f}%); event by event {t1:.2f}s = {n_ev / t1:,.0f} ev/s (x{t1 / tb:.1f})", flush=True)
    for b in bad:
        print("FAIL", b)
    print(f"{'FAIL' if bad else 'PASS'}: {n_ev} events over {len(a.seeds.split(','))} seeds, {n_cmp} comparisons, {len(bad)} differences"
          + ("" if a.ref else " (no --ref: the binary was only compared with the library)"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
