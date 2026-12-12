r"""Reconcile a mock-host run of a strategy plugin with the live chrono log of the same day.

Live side: the ``trk <KIND> key=value ...`` lines of chrono's log (a fixed script contract, emitted by sht-demo
``chrono/cpp/chrono/core/analytics_core.cpp``). Mock side: ``orders.csv`` (+ ``summary.txt``, and the ``sig.bin`` the
run was fed, for the signal times) of a mock_host run dir. Per symbol, mock vs live side by side with live - mock:

    ord      strategy orders            live trk ORD               mock NEW
    send     orders sent to the broker  live trk SEND broker_idx!=0 mock ACK (eff_qty)
    rej      rejected orders            live trk REJ + INS_REJ + SEND broker_idx=0 (send failed on the spot)  mock REJECT
    cxl      cancels sent to the broker live trk CXL (leaves)      mock CANCELED + CXL_REJECT + CXL_LOST
    fill     fills                      live trk TRD applied>0     mock FILL
    canceled orders ended canceled      live trk RPT status=4      mock CANCELED

each as count and qty, all / buy / sell; plus the median and p90 of signal -> order and signal -> send latency
(live: SIG recv_ts -> ORD now -> SEND submit, joined by sig = the signal's seq; mock: signal delivery -> NEW -> ACK,
logical time) and a day TOTAL row. Rejects are also counted per normalized reason (numbers -> #, the account prefix
and the strategy name dropped). The live risk settings are private, so the summary infers them from the log: the
order_rate / trading_window reject counts, the most orders (and orders + cancels, which share the token bucket) sent
in any 1 s / 100 ms window by the strategy's account, and the span of the sends against the outside_session rejects.

    uv run python research/strategy/mock_host/reconcile.py --live "chrono_logs/*_20261211_*.log" \
        --strategy run_s --mock /work/mh/20261211/run [--mock-signals /work/mh/20261211/sig.bin] [--out DIR]

Outputs in --out (default <mock>/reconcile): reconcile_symbols.csv, reconcile_rejects.csv, reconcile_summary.txt
(also printed). Several log files of one day (intraday restarts) are joined per file: idx / sig / broker_idx restart.
"""

from __future__ import annotations

import argparse
import csv
import glob
import re
import sys
from collections import Counter, defaultdict
from collections.abc import Iterable
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

import numpy as np

BJ_OFFSET_S = 8 * 3600
CATS = ("ord", "send", "rej", "cxl", "fill", "canceled")
CAT_NAMES = {
    "ord": "strategy orders (ORD / NEW)",
    "send": "orders sent (SEND / ACK)",
    "rej": "rejects (REJ+INS_REJ / REJECT)",
    "cxl": "cancels sent (CXL / CANCELED+CXL_REJECT+CXL_LOST)",
    "fill": "fills (TRD / FILL)",
    "canceled": "orders canceled (RPT 4 / CANCELED)",
}
METRICS = tuple(
    f"{c}_{m}" for c in CATS for m in ("n", "qty", "buy_n", "buy_qty", "sell_n", "sell_qty")
)
LATS = ("sig_ord", "sig_send")
SCORE_METRICS = ("ord_n", "send_n", "rej_n", "cxl_n", "fill_n")
MIC_TO_SUFFIX = {"XSHG": "SH", "XSHE": "SZ"}
SIG_MAGIC = b"CMHS"
SIG_RECORD = 64  # md.hpp sig_record; recv_ns is its first int64
MOCK_COLUMNS = 15  # orders.csv: ts_ns,time,event,idx,symbol,side,px,qty,eff_qty,fill_px,fill_qty,cum_filled,leaves,sig,reason


def fail(msg: str) -> None:
    """Exit with an error message."""
    sys.exit(f"ERROR in reconcile: {msg}")


# -- live: trk lines ---------------------------------------------------------------------------------------------

# Copied from sht-demo chrono/tools/pnl_report.py read_trk_lines (also used by roll_holding.py): the trk / key=value
# regexes. One change: a quoted value ends at a quote followed by the next key= or the line end, because REJ reasons
# carry inner quotes ("(strategy 'x' own share)", "(rule 'order_rate')") where the original '([^']*)' stops early.
TRK = re.compile(r"\btrk (\w+) (.*)$")
KV = re.compile(r"(\w+)=('(.*?)'(?=\s+\w+=|\s*$)|(\S*))")


def parse_trk(line: str) -> tuple[str, dict[str, str]] | None:
    """One log line -> (kind, {key: value}), None when it is not a trk line."""
    m = TRK.search(line.rstrip("\r\n"))
    if not m:
        return None
    fields = {
        k.group(1): k.group(3) if k.group(3) is not None else k.group(4)
        for k in KV.finditer(m.group(2))
    }
    return m.group(1), fields


def live_files(patterns: Iterable[str]) -> list[Path]:
    """Expand the --live globs / paths, sorted by name (chrono names them <name>_YYYYMMDD_HHMMSS.log)."""
    out: set[Path] = set()
    for p in patterns:
        hits = glob.glob(p)  # noqa: PTH207 -- absolute patterns, which Path.glob refuses
        if not hits and Path(p).is_file():
            hits = [p]
        out.update(Path(h) for h in hits)
    files = sorted(out, key=lambda f: f.name)
    if not files:
        fail(f"no live log matches {list(patterns)}")
    return files


def read_trk_lines(files: list[Path]) -> list[tuple[str, dict[str, str], int]]:
    """Every trk line of the files as (kind, fields, file number)."""
    lines = []
    for n, f in enumerate(files):
        with f.open(encoding="utf-8", errors="replace") as fh:
            for line in fh:
                r = parse_trk(line)
                if r:
                    lines.append((r[0], r[1], n))
    return lines


# -- common ------------------------------------------------------------------------------------------------------


def norm_symbol(s: str) -> str:
    """600000.SH / 600000.XSHG / SH600000 -> 600000.SH; anything else unchanged."""
    s = s.strip().upper()
    m = re.fullmatch(r"(\d{6})\.(SH|SZ|BJ|XSHG|XSHE)", s) or re.fullmatch(r"(SH|SZ|BJ)(\d{6})", s)
    if not m:
        return s
    a, b = m.groups()
    code, ex = (a, b) if a.isdigit() else (b, a)
    return code + "." + MIC_TO_SUFFIX.get(ex, ex)


def side_of(s: str) -> str:
    """BUY / B -> B, SELL / S -> S."""
    return "B" if s.upper().startswith("B") else "S"


def reason_key(r: str) -> str:
    """Normalize a reject reason so both sides bucket together: no account prefix, no strategy name, numbers -> #."""
    r = r.strip()
    r = re.sub(
        r"^[A-Za-z0-9_.\-]+: (?=\D)", "", r
    )  # gate rejects are '<account>: <why>' (execution_core)
    r = re.sub(r"\(strategy '[^']*' own share\)", "(own share)", r)
    return re.sub(r"\d+(\.\d+)?", "#", r)


def bj_time(ns: int) -> str:
    """Epoch ns -> Beijing HH:MM:SS.mmm."""
    s = (ns // 10**9 + BJ_OFFSET_S) % 86400
    return f"{s // 3600:02d}:{s // 60 % 60:02d}:{s % 60:02d}.{ns // 10**6 % 1000:03d}"


@dataclass
class Ev:
    """One counted event of either side."""

    cat: str
    symbol: str
    side: str
    qty: int
    ts: int
    reason: str = ""


@dataclass
class Side:
    """Everything one side contributes to the comparison."""

    events: list[Ev] = field(default_factory=list)
    lat: dict[str, dict[str, list[float]]] = field(
        default_factory=lambda: {k: defaultdict(list) for k in LATS}
    )  # kind -> symbol -> us
    rate_sends: list[int] = field(
        default_factory=list
    )  # send times of the account (rate inference)
    rate_cancels: list[int] = field(default_factory=list)
    notes: list[str] = field(default_factory=list)
    signals: int | None = None
    working_at_end: int | None = None

    def add(
        self, cat: str, symbol: str, side: str, qty: object, ts: object, reason: str = ""
    ) -> None:
        """Append one event."""
        self.events.append(
            Ev(cat, norm_symbol(symbol), side_of(side), int(qty), int(ts or 0), reason)
        )

    def latency(self, kind: str, symbol: str, ns: int) -> None:
        """Record one latency sample in us."""
        self.lat[kind][norm_symbol(symbol)].append(ns / 1e3)


# -- live side ---------------------------------------------------------------------------------------------------


def strategies_in(lines: list[tuple[str, dict[str, str], int]]) -> set[str]:
    """Strategies named by ORD / STRAT lines."""
    return {x["strategy"] for k, x, _ in lines if k in ("ORD", "STRAT") and x.get("strategy")}


def load_live(lines: list[tuple[str, dict[str, str], int]], strategy: str) -> Side:
    """Count the live side of one strategy; lines without a strategy are tied to it through ORD (idx) / SEND."""
    side = Side()
    ords = {(n, x["idx"]): x for k, x, n in lines if k == "ORD"}
    sent = [(n, x) for k, x, n in lines if k == "SEND" and x.get("broker_idx", "0") != "0"]
    send_by_bidx = {(n, x["broker_idx"]): x for n, x in sent}
    send_by_idx = {(n, x["idx"]): x for n, x in sent}
    sigs = {(n, x["sig"]): x for k, x, n in lines if k == "SIG"}
    accounts = {x["account"] for _, x in sent if x.get("strategy") == strategy}
    side.signals = sum(1 for k, _, _ in lines if k == "SIG")
    lost: Counter[str] = Counter()
    seen_fill: set[tuple[str, ...]] = set()
    seen_cxl: set[tuple[int, str]] = set()
    n_dup = 0

    def owner(n: int, x: dict[str, str]) -> dict[str, str] | None:
        # the ORD of this line (by idx), else its SEND (by broker_idx); either carries strategy and symbol
        return ords.get((n, x.get("idx", ""))) or send_by_bidx.get((n, x.get("broker_idx", "")))

    for kind, x, n in lines:
        if kind == "ORD":
            if x.get("strategy") == strategy:
                side.add("ord", x["symbol"], x["side"], x["qty"], x["now"])
        elif kind == "SEND":
            if x.get("account") in accounts and x.get("broker_idx", "0") != "0":
                side.rate_sends.append(int(x["now"]))
            if x.get("strategy") != strategy:
                continue
            if x.get("broker_idx", "0") != "0":
                side.add("send", x["symbol"], x["side"], x["qty"], x["now"])
            else:
                side.add(
                    "rej",
                    x["symbol"],
                    x["side"],
                    x["qty"],
                    x["now"],
                    "send failed: " + x.get("reason", ""),
                )
        elif kind in ("REJ", "INS_REJ") or (
            kind == "INS_RSP" and x.get("err", "0") not in ("0", "")
        ):
            o = owner(n, x)
            if o is None:
                lost[kind] += 1
            elif o.get("strategy") == strategy:
                reason = x.get("reason", x.get("msg", ""))
                side.add("rej", o["symbol"], o["side"], o["qty"], x["now"], reason)
        elif kind == "CXL":
            o = owner(n, x)
            s = send_by_bidx.get((n, x.get("broker_idx", "")))
            if s is not None and s.get("account") in accounts:
                side.rate_cancels.append(int(x["now"]))
            if o is None:
                lost[kind] += 1
            elif o.get("strategy") == strategy:
                side.add("cxl", o["symbol"], o["side"], x.get("leaves", 0), x["now"])
        elif kind == "RPT" and x.get("status") == "4":
            if (n, x["broker_idx"]) in seen_cxl:
                continue
            seen_cxl.add((n, x["broker_idx"]))
            s = send_by_bidx.get((n, x["broker_idx"]))
            if s is None:
                lost[kind] += 1
            elif s.get("strategy") == strategy:
                side.add("canceled", s["symbol"], s["side"], x.get("canceled", 0), x["now"])
        elif kind == "TRD":
            if x.get("strategy") != strategy or int(x.get("applied", 0) or 0) <= 0:
                continue
            # dedup as pnl_report.collect_fills / clorder_manager::trade_key: (account, market, side, exec_id)
            key: tuple[str, ...] = (x["account"], x["symbol"][-3:], x["side"], x["exec_id"])
            if not x.get("exec_id") or x["exec_id"] == "-":
                key = (
                    "broker_idx",
                    str(n),
                    x["broker_idx"],
                    x.get("trade_time", ""),
                    x.get("applied", ""),
                )
            if key in seen_fill:
                n_dup += 1
                continue
            seen_fill.add(key)
            side.add("fill", x["symbol"], x["side"], x["applied"], x["now"])
        elif kind == "LIVE_EXIT" and x.get("strategy") == strategy:
            side.working_at_end = (side.working_at_end or 0) + 1

    # latency: SIG recv_ts -> ORD now -> SEND submit, joined by (file, sig) and (file, idx)
    no_sig = 0
    for (n, idx), o in ords.items():
        if o.get("strategy") != strategy or o.get("sig", "0") in ("0", ""):
            continue
        g = sigs.get((n, o["sig"]))
        if g is None:
            no_sig += 1
            continue
        t0 = int(g["recv_ts"])
        side.latency("sig_ord", o["symbol"], int(o["now"]) - t0)
        s = send_by_idx.get((n, idx))
        if s is not None:
            side.latency("sig_send", o["symbol"], int(s.get("submit") or s["now"]) - t0)
    if no_sig:
        side.notes.append(
            f"live: {no_sig} order(s) carry a sig with no SIG line in the same log (no latency)"
        )
    if n_dup:
        side.notes.append(f"live: {n_dup} fill(s) repeated across logs, counted once")
    if lost:
        side.notes.append(
            f"live: {sum(lost.values())} line(s) not tied to an order, not counted: {dict(lost)}"
        )
    if not accounts:
        side.notes.append("live: no SEND of this strategy, account-wide rate unknown")
    else:
        side.notes.append(
            f"live: account(s) {', '.join(sorted(accounts))} (rate counts are account-wide)"
        )
    return side


# -- mock side ---------------------------------------------------------------------------------------------------


def read_mock_orders(path: Path) -> list[dict[str, str]]:
    """orders.csv rows; reason is the last column and is written unquoted, so it may contain commas."""
    rows = []
    with path.open(encoding="utf-8", errors="replace") as fh:
        head = fh.readline().strip().split(",")
        if len(head) != MOCK_COLUMNS or head[-1] != "reason":
            fail(f"{path}: unexpected header {head}")
        for line in fh:
            line = line.rstrip("\r\n")
            if line:
                rows.append(dict(zip(head, line.split(",", MOCK_COLUMNS - 1))))
    return rows


def read_sig_times(path: Path) -> np.ndarray:
    """recv_ns of every record of a mock sig.bin (md.hpp layout); seq k is record k-1."""
    raw = path.read_bytes()
    if raw[:4] != SIG_MAGIC or int.from_bytes(raw[8:12], "little") != SIG_RECORD:
        fail(f"{path}: not a mock_host signal file")
    return np.frombuffer(raw, dtype="<i8", offset=16).reshape(-1, SIG_RECORD // 8)[:, 0]


def load_mock(run_dir: Path, sig_path: Path | None) -> Side:
    """Count the mock side from a run dir."""
    side = Side()
    orders = run_dir / "orders.csv"
    if not orders.is_file():
        fail(f"no orders.csv in {run_dir}")
    rows = read_mock_orders(orders)
    summary = run_dir / "summary.txt"
    if summary.is_file():
        kv = dict(ln.split(" ", 1) for ln in summary.read_text().splitlines() if " " in ln)
        side.signals = int(kv["signals"]) if kv.get("signals", "").isdigit() else None
        side.working_at_end = (
            int(kv["working_at_end"]) if kv.get("working_at_end", "").isdigit() else None
        )
    leaves: dict[str, str] = {}
    new: dict[str, dict[str, str]] = {}
    ack: dict[str, int] = {}
    for r in rows:
        e, idx, ts = r["event"], r["idx"], r["ts_ns"]
        if e == "NEW":
            new[idx] = r
            side.add("ord", r["symbol"], r["side"], r["qty"], ts)
        elif e == "ACK":
            ack[idx] = int(ts)
            side.rate_sends.append(int(ts))
            side.add("send", r["symbol"], r["side"], r["eff_qty"], ts)
        elif e == "REJECT":
            side.add("rej", r["symbol"], r["side"], r["qty"], ts, r["reason"])
        elif e == "CXL":
            leaves[idx] = r[
                "leaves"
            ]  # the CXL row is the plugin's call; the leaves it would cancel
        elif e in (
            "CANCELED",
            "CXL_REJECT",
            "CXL_LOST",
        ):  # one per cancel that reached the "broker"
            side.rate_cancels.append(int(ts))
            side.add("cxl", r["symbol"], r["side"], leaves.get(idx, 0), ts)
            if e == "CANCELED":
                side.add("canceled", r["symbol"], r["side"], leaves.get(idx, 0), ts)
        elif e == "FILL":
            side.add("fill", r["symbol"], r["side"], r["fill_qty"], ts)
    if sig_path is None:
        side.notes.append("mock: no sig.bin (--mock-signals), no latency")
        return side
    recv = read_sig_times(sig_path)
    for idx, r in new.items():
        k = int(r["sig"] or 0)
        if not 1 <= k <= len(recv):
            continue
        t0 = int(recv[k - 1])
        side.latency("sig_ord", r["symbol"], int(r["ts_ns"]) - t0)
        if idx in ack:
            side.latency("sig_send", r["symbol"], ack[idx] - t0)
    return side


# -- comparison --------------------------------------------------------------------------------------------------


def counts(side: Side) -> dict[str, Counter[str]]:
    """Count each metric per symbol (symbol -> metric -> value), with a TOTAL entry."""
    out: dict[str, Counter[str]] = defaultdict(Counter)
    for e in side.events:
        bs = "buy" if e.side == "B" else "sell"
        for sym in (e.symbol, "TOTAL"):
            c = out[sym]
            c[f"{e.cat}_n"] += 1
            c[f"{e.cat}_qty"] += e.qty
            c[f"{e.cat}_{bs}_n"] += 1
            c[f"{e.cat}_{bs}_qty"] += e.qty
    return out


def pct(v: list[float], q: float) -> float | None:
    """Percentile (linear), None when empty."""
    return float(np.percentile(v, q)) if v else None


def lat_stats(side: Side, sym: str) -> dict[str, float | int | None]:
    """p50 / p90 / n of each latency for one symbol (TOTAL = all)."""
    out: dict[str, float | int | None] = {}
    for k in LATS:
        v = (
            [x for s in side.lat[k].values() for x in s]
            if sym == "TOTAL"
            else side.lat[k].get(sym, [])
        )
        out[f"{k}_p50_us"], out[f"{k}_p90_us"], out[f"{k}_n"] = pct(v, 50), pct(v, 90), len(v)
    return out


def reject_hist(side: Side) -> dict[tuple[str, str], int]:
    """(symbol, reason key) -> count, with TOTAL rows."""
    h: Counter[tuple[str, str]] = Counter()
    for e in side.events:
        if e.cat == "rej":
            k = reason_key(e.reason)
            h[(e.symbol, k)] += 1
            h[("TOTAL", k)] += 1
    return h


def max_in_window(ts: list[int], window_ns: int) -> int:
    """Most events in any [t, t + window) span."""
    t = sorted(ts)
    best = j = 0
    for i in range(len(t)):
        while t[i] - t[j] >= window_ns:
            j += 1
        best = max(best, i - j + 1)
    return best


def _f(x: float | None) -> str:
    return "" if x is None else f"{x:.1f}"


def build_rows(mock: Side, live: Side) -> list[dict[str, Any]]:
    """Build the per-symbol table (TOTAL last)."""
    cm, cl = counts(mock), counts(live)
    syms = sorted(
        (set(cm) | set(cl) | set(mock.lat["sig_ord"]) | set(live.lat["sig_ord"])) - {"TOTAL"}
    )
    rows = []
    for sym in [*syms, "TOTAL"]:
        row: dict[str, Any] = {"symbol": sym}
        for m in METRICS:
            a, b = cm[sym][m], cl[sym][m]
            row[f"mock_{m}"], row[f"live_{m}"], row[f"diff_{m}"] = a, b, b - a
        lm, ll = lat_stats(mock, sym), lat_stats(live, sym)
        for k in lm:
            a, b = lm[k], ll[k]
            if k.endswith("_n"):
                row[f"mock_{k}"], row[f"live_{k}"], row[f"diff_{k}"] = (
                    a,
                    b,
                    int(b or 0) - int(a or 0),
                )
                continue
            row[f"mock_{k}"], row[f"live_{k}"] = _f(a), _f(b)
            row[f"diff_{k}"] = _f(b - a) if a is not None and b is not None else ""
        row["score"] = sum(abs(int(row[f"diff_{m}"])) for m in SCORE_METRICS)
        rows.append(row)
    return rows


def infer_settings(name: str, side: Side) -> list[str]:
    """Lines on the order_rate / trading_window settings one side shows."""
    rej = [e for e in side.events if e.cat == "rej"]
    rate = [e for e in rej if "order_rate" in e.reason]
    win = [e for e in rej if "outside_session" in e.reason]
    both = side.rate_sends + side.rate_cancels
    out = [
        f"  {name}: order_rate rejects {len(rate)}; most sends in any 1 s = "
        f"{max_in_window(side.rate_sends, 10**9)}, 100 ms = {max_in_window(side.rate_sends, 10**8)}; "
        f"sends + cancels in any 1 s = {max_in_window(both, 10**9)}, 100 ms = {max_in_window(both, 10**8)}"
    ]
    if rate:
        out.append(
            f"    order_rate is on: first reject {bj_time(min(e.ts for e in rate))}, last "
            f"{bj_time(max(e.ts for e in rate))}; max_orders_per_sec + burst is about the sends + cancels per 1 s above"
        )
    if not side.rate_sends:
        out.append(f"    no sends; outside_session rejects {len(win)}")
        return out
    first, last = min(side.rate_sends), max(side.rate_sends)
    line = f"    sends {bj_time(first)} .. {bj_time(last)}; outside_session rejects {len(win)}"
    before = [e.ts for e in win if e.ts < first]
    after = [e.ts for e in win if e.ts > last]
    if before:
        line += f"; window opens after {bj_time(max(before))} (last reject before the first send)"
    if after:
        line += f"; window closes in ({bj_time(last)}, {bj_time(min(after))}]"
    out.append(line)
    return out


def summary_text(
    strategy: str, mock: Side, live: Side, rows: list[dict[str, Any]], top: int, src: str
) -> str:
    """Write the short text summary."""
    tot = rows[-1]
    out = [
        f"reconcile strategy={strategy}  {src}",
        "",
        "day totals         mock / live / diff (live - mock)",
    ]
    for c in CATS:
        parts = []
        for m, lab in (("n", "n"), ("qty", "qty"), ("buy_n", "buy n"), ("buy_qty", "buy qty"),
                       ("sell_n", "sell n"), ("sell_qty", "sell qty")):  # fmt: skip
            k = f"{c}_{m}"
            parts.append(f"{lab} {tot[f'mock_{k}']}/{tot[f'live_{k}']}/{tot[f'diff_{k}']}")
        out.append(f"  {CAT_NAMES[c]}")
        out.append("    " + "  ".join(parts))
    out.append(f"  signals (live SIG lines are process-wide) {mock.signals}/{live.signals}")
    out.append(
        f"  working at end (mock summary / live LIVE_EXIT) {mock.working_at_end}/{live.working_at_end or 0}"
    )
    out.append("")
    out.append(
        "latency us (p50 / p90 / n)  mock: signal delivery -> NEW / ACK; live: SIG recv_ts -> ORD now / SEND submit"
    )
    for k in LATS:
        out.append(
            f"  {k:9s} mock {tot[f'mock_{k}_p50_us'] or '-'} / {tot[f'mock_{k}_p90_us'] or '-'} / "
            f"{tot[f'mock_{k}_n'] or 0}   live {tot[f'live_{k}_p50_us'] or '-'} / {tot[f'live_{k}_p90_us'] or '-'} / "
            f"{tot[f'live_{k}_n'] or 0}"
        )
    out.append("")
    hm, hl = reject_hist(mock), reject_hist(live)
    reasons = sorted(
        {r for s, r in (*hm, *hl) if s == "TOTAL"},
        key=lambda r: -(hm[("TOTAL", r)] + hl[("TOTAL", r)]),
    )
    out.append("reject reasons      mock   live   reason")
    out.extend(f"  {hm[('TOTAL', r)]:16d} {hl[('TOTAL', r)]:6d}   {r}" for r in reasons)
    if not reasons:
        out.append("  (none)")
    out.append("")
    out.append("risk settings shown by the orders (the live config is not read)")
    out.extend(infer_settings("mock", mock))
    out.extend(infer_settings("live", live))
    out.append("")
    ranked = sorted(
        (r for r in rows[:-1] if r["score"]), key=lambda r: (-int(r["score"]), str(r["symbol"]))
    )
    out.append(
        f"top {top} symbols by |diff| (sum of |live - mock| over ord/send/rej/cxl/fill counts), mock/live"
    )
    out.append(
        f"  {'symbol':10s} {'score':>5s} {'ord':>9s} {'send':>9s} {'rej':>9s} {'cxl':>9s} {'fill':>9s} {'fill qty':>15s}"
    )
    for r in ranked[:top]:
        cell = [
            f"{r[f'mock_{c}_n']}/{r[f'live_{c}_n']}" for c in ("ord", "send", "rej", "cxl", "fill")
        ]
        out.append(
            f"  {r['symbol']!s:10s} {r['score']!s:>5s} "
            + " ".join(f"{x:>9s}" for x in cell)
            + f" {r['mock_fill_qty']!s:>7s}/{r['live_fill_qty']!s:<7s}"
        )
    if not ranked:
        out.append("  (no difference)")
    notes = mock.notes + live.notes
    if notes:
        out.append("")
        out.extend(f"note {n}" for n in notes)
    return "\n".join(x.rstrip() for x in out) + "\n"


def write_outputs(out: Path, rows: list[dict[str, Any]], mock: Side, live: Side, text: str) -> None:
    """reconcile_symbols.csv, reconcile_rejects.csv, reconcile_summary.txt."""
    out.mkdir(parents=True, exist_ok=True)
    cols = [k for k in rows[0] if k != "score"]
    with (out / "reconcile_symbols.csv").open("w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=cols, extrasaction="ignore", lineterminator="\n")
        w.writeheader()
        w.writerows(rows)
    hm, hl = reject_hist(mock), reject_hist(live)
    keys = sorted(set(hm) | set(hl), key=lambda k: (k[0] == "TOTAL", k))
    with (out / "reconcile_rejects.csv").open("w", newline="", encoding="utf-8") as fh:
        w2 = csv.writer(fh, lineterminator="\n")
        w2.writerow(["symbol", "reason", "mock_n", "live_n", "diff_n"])
        w2.writerows([s, r, hm[(s, r)], hl[(s, r)], hl[(s, r)] - hm[(s, r)]] for s, r in keys)
    (out / "reconcile_summary.txt").write_text(text, encoding="utf-8", newline="\n")


def main(argv: list[str] | None = None) -> int:
    """Command line entry."""
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    ap.add_argument(
        "--live", nargs="+", required=True, help="live chrono log file(s) of the day, globs allowed"
    )
    ap.add_argument("--strategy", help="strategy id to keep (default: the only one in the log)")
    ap.add_argument("--mock", required=True, type=Path, help="mock_host run dir (orders.csv)")
    ap.add_argument(
        "--mock-signals",
        type=Path,
        help="the sig.bin the mock ran on (default <mock>/sig.bin if there)",
    )
    ap.add_argument("--out", type=Path, help="output dir (default <mock>/reconcile)")
    ap.add_argument("--top", type=int, default=20, help="symbols in the text summary")
    a = ap.parse_args(argv)
    files = live_files(a.live)
    lines = read_trk_lines(files)
    names = strategies_in(lines)
    strategy = a.strategy
    if strategy is None:
        if len(names) != 1:
            fail(f"--strategy needed: the log names {sorted(names) or 'no strategy'}")
        strategy = next(iter(names))
    elif strategy not in names:
        fail(f"strategy '{strategy}' not in the log (it names {sorted(names)})")
    sig_path = a.mock_signals or (a.mock / "sig.bin" if (a.mock / "sig.bin").is_file() else None)
    mock = load_mock(a.mock, sig_path)
    live = load_live(lines, strategy)
    rows = build_rows(mock, live)
    src = f"live {len(files)} file(s) ({len(lines)} trk lines): {', '.join(f.name for f in files)}  mock {a.mock}"
    text = summary_text(strategy, mock, live, rows, a.top, src)
    out = a.out or a.mock / "reconcile"
    write_outputs(out, rows, mock, live, text)
    sys.stdout.write(text)
    sys.stdout.write(
        f"\nwrote {out / 'reconcile_symbols.csv'}, reconcile_rejects.csv, reconcile_summary.txt\n"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
