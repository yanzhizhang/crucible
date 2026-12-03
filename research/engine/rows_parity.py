r"""Speed-change guard: two engine binaries must write the same --rows values on the same synthetic day, bit for bit.

    python research/engine/rows_parity.py <engine A> <engine B> [--stocks 40] [--events 20000] [--subset 209] [--seed 1]

Runs both binaries on random events (selftest.synth) twice: once asking for every mark key, once for a random --subset
of keys (the case the column plan skips family blocks for). Rows are compared per stock in event order (stocks finish in
any order across threads). CRUCIBLE_UNHOLD=1 so held families are compared too. Exit 1 on the first difference.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

from export import write_events  # noqa: E402
from selftest import synth  # noqa: E402


STEMS = ("zzaa zzab zzag zzal zzav zzbo zzbs zzbt zzcb zzdw zzeb zzef zzeu zzfe zzfq zzhi zzhj zzhk zzho zzht zzhx zzie zzjx zzkp "
         "zzko zzlk zzmh zzoe zzor zzow zzpp zzpz zzqf zzqo zzrb zzrg zzri zzro zzsf zzso zzts zztx zzuc zzvm zzwa zzwf zzwj "
         "zzxt zzyg zzyj zzzl zzzs").split()
SUFFIX = {"hl": 30, "hlf": 10, "hlr": 60, "lhl": 120, "blen": 60, "lvlId": 2, "bts": 8, "fxs": 5, "qbt": 0.5, "ptb": 1, "cutoff": 1,
          "sthspan": 60, "sOrder": 0, "jumpval": 0.001, "jumpval_int": 0, "mlc": 3, "lsq": 0.9, "lq": 0.9, "m": 3, "s": 2, "dump": 0,
          "pair": 1, "r.half": 20, "p.half": 20}


def fake_consts(dst: Path, skip: tuple[str, ...] = ()) -> None:
    """A made-up constants file (never PM's values) that switches every family on, so the test covers their blocks."""
    lines = ["window.am_open 0", "window.am_close 7200", "window.pm_open 7200", "window.pm_close 14400", "window.t_max 14400"]
    for stem in (x for x in STEMS if x not in skip):
        for term in (stem, stem + "2", stem + "3"):
            lines += [f"{term}.{k} {v}" for k, v in SUFFIX.items()]
            for j in range(3):
                lines += [f"{term}.lvlIdxList.{j} {j}", f"{term}.btsList.{j} {4 + 4 * j}", f"{term}.hls.{j} {10 * (j + 1)}"]
    for i in range(3):
        lines += [f"zzpz.hl.{i} {10 * (i + 1)}", f"zzpz.lag.{i} {i + 1}", f"zzwj.lb.{i} {2 * i + 2}"]
    lines += ["zzhj.p.count 16", "zzhj.p.half 20", "zzhj.p.step 10", "zzmh.hl 10"]
    dst.write_text("\n".join(lines) + "\n")


EXTRA: list[str] = []  # engine args every run here gets (--tab with the made-up tables)


def book_flow(ev: np.ndarray, rng: np.random.Generator) -> np.ndarray:
    """Give selftest.synth's order / trade / cancel records order numbers, so the order-level book (hob) fills up: limit and
    best-own adds near the price, SH-style deletes, cancels and trades between live orders. Made-up flow, never PM data."""
    ev = ev.copy()
    for sid in np.unique(ev["sid"]):
        idx = np.flatnonzero(ev["sid"] == sid)
        live: list[int] = []
        nxt = 1
        for i in idx:
            e = ev[i]
            k = int(e["kind"])
            if k == 2:
                if live and rng.random() < 0.25:  # delete a resting order (SH D)
                    no = live.pop(int(rng.integers(len(live))))
                    e["f"][2], e["f"][3] = no, 2
                    continue
                buy = rng.random() < 0.5
                px = round(float(e["price"]) + (-1 if buy else 1) * 0.01 * int(rng.integers(0, 6)), 2)
                e["price"] = px if px > 0 else 10.0
                e["f"][0], e["f"][1] = float(rng.integers(1, 30) * 100), 1.0 if buy else -1.0
                e["f"][2], e["f"][3], e["f"][4] = nxt, 1, 3.0 if rng.random() < 0.05 else 2.0
                live.append(nxt)
                nxt += 1
            elif k == 1 and len(live) >= 2:
                b, s = rng.choice(len(live), 2, replace=False)
                e["f"][2], e["f"][3] = live[int(b)], live[int(s)]
                e["f"][0] = float(rng.integers(1, 10) * 100)
            elif k == 3 and live:
                e["f"][2] = live.pop(int(rng.integers(len(live))))
                e["f"][0] = 0.0
    return ev


def fake_tables(dst: Path, sids: list[int]) -> None:
    """Made-up prior-day tables (tab.bin) for the book families: ZZQI (age bands), ZZVC (size profile), ZZUGSS (price band)."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from sod import write_tables  # noqa: PLC0415
    lab = list(np.arange(34200.0, 54000.0, 300.0))
    def tab(name: str, fields: dict[str, float]) -> tuple:
        row = list(fields.values())
        return (name, lab, list(fields), {s: row * len(lab) for s in sids})
    write_tables([tab("ZZQI", {"s": 60.0, "m": 900.0, "ab": 40.0, "a": 20.0, "b": 20.0, "cd": 5.0, "c": 3.0, "d": 3.0}),
                  tab("ZZVC", {"ab": 800.0, "a": 700.0, "b": 900.0, "ef": 500.0, "e": 400.0, "f": 600.0, "cd": 50.0, "c": 40.0, "d": 60.0}),
                  ("ZZUGSS", [34200.0], ["m", "s"], {s: [10.03, 9.97] for s in sids})], dst)


def mark_keys(exe: str, events: Path, tmp: Path) -> list[str]:
    """The engine's full key list, read from a one-mark --marks file header."""
    mk = tmp / "k.bin"
    subprocess.run([exe, str(events), "-", str(tmp / "s.json"), "--marks", "300", "--marks-out", str(mk), "--threads", "1"] + EXTRA,
                   check=True, stdout=subprocess.DEVNULL)
    b = mk.read_bytes()
    nm = int(np.frombuffer(b, "<u4", 1, 16)[0])
    o = 24 + 8 * nm
    kl = int(np.frombuffer(b, "<u8", 1, o)[0])
    return b[o + 8:o + 8 + kl].decode().splitlines()


def rows_by_sid(path: Path) -> dict[int, bytes]:
    """CRURW001 -> {sid: the stock's records concatenated in write order}."""
    b = path.read_bytes()
    nc = int(np.frombuffer(b, "<u4", 1, 8)[0])
    kl = int(np.frombuffer(b, "<u8", 1, 16)[0])
    o = 24 + kl + (nc + 7) // 8 * 8
    rec = np.frombuffer(b, "<f8", offset=o).reshape(-1, 4 + nc)
    sid = rec[:, 0].copy().view("<i8")
    return {int(s): rec[sid == s].tobytes() for s in np.unique(sid)}


def run(exe: str, events: Path, cols: list[str], tmp: Path, tag: str) -> dict[int, bytes]:
    c = tmp / f"cols_{tag}.txt"
    c.write_text("".join(k + "\n" for k in cols))
    r = tmp / f"rows_{tag}.bin"
    subprocess.run([exe, str(events), "-", str(tmp / f"s_{tag}.json"), "--rows", str(r), "--cols", str(c), "--threads", "4"] + EXTRA,
                   check=True, stdout=subprocess.DEVNULL)
    return rows_by_sid(r)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--stocks", type=int, default=40)
    ap.add_argument("--events", type=int, default=20000)
    ap.add_argument("--subset", type=int, default=209)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--skip", default="zzbs", help="families left off in the made-up constants (zzbs crashes on made-up values)")
    ap.add_argument("--drop", default="zzyg", help="families left out of --cols in the drop check (zzyg alone: its outputs() "
                    "resets zzqo.e's accumulators, so a skipped zzyg block would change zzqo.e)")
    ap.add_argument("--no-fake-consts", action="store_true", help="keep $CRUCIBLE_RUNTIME_CONSTS as it is")
    ap.add_argument("--no-book", action="store_true", help="no order numbers / tables: the order-level book stays empty")
    ap.add_argument("--deep", type=float, default=0.0, help="share of trade / cancel records turned into adds (0.85: a deep book)")
    a = ap.parse_args()
    os.environ["CRUCIBLE_UNHOLD"] = "1"
    rng = np.random.default_rng(a.seed)
    ev = np.concatenate([synth(rng, 600000 + i, int(a.events * rng.uniform(0.2, 1.8))) for i in range(a.stocks)])
    if not a.no_book:
        if a.deep > 0:  # turn that share of trade / cancel records into adds: thousands of resting orders, as on a real day
            k = ev["kind"]
            ev["kind"][((k == 1) | (k == 3)) & (rng.random(len(ev)) < a.deep)] = 2
        ev = book_flow(ev, rng)
    with tempfile.TemporaryDirectory() as d:
        tmp = Path(d)
        if not a.no_book:
            fake_tables(tmp / "tab.bin", [600000 + i for i in range(a.stocks)])
            EXTRA[:] = ["--tab", str(tmp / "tab.bin")]
        if not a.no_fake_consts:
            fake_consts(tmp / "consts.tsv", tuple(a.skip.split(",")))
            os.environ["CRUCIBLE_RUNTIME_CONSTS"] = str(tmp / "consts.tsv")
        events = tmp / "events.bin"
        write_events(ev, events)
        keys = mark_keys(a.a, events, tmp)
        subset = sorted(rng.choice(len(keys), min(a.subset, len(keys)), replace=False).tolist())
        for tag, cols in (("all", keys), ("subset", [keys[i] for i in subset] + ["not.a.key"])):
            ra, rb = run(a.a, events, cols, tmp, tag + "_a"), run(a.b, events, cols, tmp, tag + "_b")
            if ra.keys() != rb.keys():
                raise SystemExit(f"{tag}: stock sets differ")
            bad = [s for s in ra if ra[s] != rb[s]]
            if bad:
                raise SystemExit(f"{tag}: {len(bad)} stocks differ (first sid {bad[0]})")
            n = sum(len(v) for v in ra.values()) // 8 // (4 + len(cols))
            print(f"{tag}: {len(cols)} columns, {n} rows, {len(ra)} stocks: identical")
            if tag == "all" and not a.no_book:  # the book families must really compute here, or the test proves nothing
                m = np.concatenate([np.frombuffer(v, "<f8").reshape(-1, 4 + len(cols)) for v in ra.values()])[:, 4:]
                for fam in ("zzag", "zzie", "zzyj", "zzhi"):
                    ci = [i for i, k in enumerate(cols) if k.split(".")[0].rstrip("0123456789") == fam]
                    share = float(np.mean((m[:, ci] != 0) & np.isfinite(m[:, ci]))) if ci else 0.0
                    print(f"  {fam}: {len(ci)} columns, {share:.1%} of values nonzero")
                    if share == 0:
                        raise SystemExit(f"{fam} is all zero: the synthetic book does not exercise it")
        # Leaving whole families out of --cols must not change any other column: several outputs() push state (PM's slot 7
        # does too), so a skipped block would shift later values. Engine B, all keys vs the keys of every other family.
        def stem(k: str) -> str:
            s = k.split(".")[0]
            return s.rstrip("0123456789")
        stateful = set(a.drop.split(","))
        kept = [i for i, k in enumerate(keys) if stem(k) not in stateful]
        full, part = run(a.b, events, keys, tmp, "drop_full"), run(a.b, events, [keys[i] for i in kept], tmp, "drop_part")
        idx = np.r_[0:4, 4 + np.array(kept)]
        bad = [s for s in full if np.frombuffer(full[s], "<f8").reshape(-1, 4 + len(keys))[:, idx].tobytes() != part.get(s)]
        if bad:
            raise SystemExit(f"drop: leaving {sorted(stateful)} out changed other columns in {len(bad)} stocks (first sid {bad[0]})")
        print(f"drop: {len(keys) - len(kept)} columns of {sorted(stateful)} left out, the other {len(kept)} unchanged")


if __name__ == "__main__":
    main()
