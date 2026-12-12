"""reconcile.py on a SYNTHETIC chrono log and a SYNTHETIC mock run dir: counts, the latency join, the strategy filter.

The trk lines are built from the format strings of sht-demo chrono/cpp/chrono/core/analytics_core.cpp, copied
verbatim (line numbers in TRK_FMT), filled the way fmt fills them. Two log files: the second is an intraday restart,
so idx / sig / broker_idx restart and must be joined per file. Runs under pytest, or as
``python test_reconcile.py`` where pytest is not installed.
"""

from __future__ import annotations

import contextlib
import csv
import io
import re
import struct
import sys
from pathlib import Path

try:
    import pytest
except ImportError:  # plain runner at the bottom; only what this file uses
    import types

    @contextlib.contextmanager
    def _raises(exc: type[BaseException]):  # noqa: ANN202
        try:
            yield
        except exc:
            return
        raise AssertionError(f"{exc.__name__} not raised")

    pytest = types.SimpleNamespace(raises=_raises)  # type: ignore[assignment]

sys.path.insert(0, str(Path(__file__).resolve().parent))
import reconcile as R

# analytics_core.cpp format strings, verbatim
TRK_FMT = {
    # line 57
    "STRAT": "trk STRAT now={} day={} strategy={} capital={} accounts={} booked=0",
    # line 150-151
    "SIG": "trk SIG handle_ts={} sig={} recv_ts={} send_ts={} md_ts={} md_recv_ts={} symbol={} px={} vol={} prediction={} confidence={} "
    "listener={} name='{}'",
    # line 165
    "ORD": "trk ORD now={} idx={} sig={} strategy={} symbol={} side={} qty={} px={} bid1={} ask1={} last={}",
    # line 172
    "REJ": "trk REJ now={} idx={} sig={} reason='{}'",
    # line 178-179
    "SEND": "trk SEND now={} submit={} cmd_ts={} idx={} sig={} coid={} broker_idx={} account={} symbol={} side={} qty={} px={} "
    "strategy={} reason='{}' uuid={}",
    # line 192
    "CXL": "trk CXL now={} submit={} idx={} sig={} coid={} broker_idx={} cancel_id={} leaves={}",
    # line 204-205
    "INS_RSP": "trk INS_RSP now={} recv={} sig={} coid={} broker_idx={} status={} err={} account={} symbol={} side={} qty={} "
    "px={} insert_time={} update_time={} oms_id={} msg='{}' since_send={}",
    # line 211-212
    "INS_REJ": "trk INS_REJ now={} recv={} idx={} sig={} coid={} broker_idx={} status={} err={} account={} symbol={} side={} "
    "qty={} px={} insert_time={} update_time={} oms_id={} reason='{}' since_send={}",
    # line 221-222
    "CXL_RSP": "trk CXL_RSP now={} recv={} sig={} coid={} broker_idx={} cancel_id={} status={} err={} account={} ord_status={} "
    "update_time={} cancel_time={} msg='{}' since_send={}",
    # line 240-241
    "RPT": "trk RPT now={} recv={} sig={} coid={} broker_idx={} status={} traded={} left={} canceled={} insert_time={} "
    "update_time={} cancel_time={} oms_id={} since_send={}",
    # line 252-253
    "TRD": "trk TRD now={} recv={} coid={} broker_idx={} exec_id={} qty={} px={} applied={} trade_time={} cum={} idx={} sig={} "
    "strategy={} account={} symbol={} side={} exch_id={} report_index={} since_send={}",
}

US, MS, S = 10**3, 10**6, 10**9
T0 = (
    1_765_416_600 * S
)  # 2025-12-11 09:30:00 Beijing (any day works: only the time of day is printed)
T1 = T0 + 3600 * S  # 10:30:00, the restart
T_LATE = T0 + (5 * 3600 + 28 * 60) * S  # 14:58:00


def fmt_arg(a: object) -> str:
    """One argument as fmt "{}" prints it: integral doubles without a fraction."""
    if isinstance(a, float):
        return str(int(a)) if a.is_integer() else repr(a)
    return str(a)


def trk(kind: str, *args: object) -> str:
    """One log line: a logger prefix (not parsed) and the trk text."""
    it = iter(args)
    body = re.sub(
        r"\{(:\.2f)?\}",
        lambda m: f"{next(it):.2f}" if m.group(1) else fmt_arg(next(it)),
        TRK_FMT[kind],
    )
    assert next(it, None) is None, kind
    return f"[2026-12-11 09:30:00.000000] [chrono] [info] {body}\n"


def sig(ts: int, seq: int, sym: str) -> str:
    """Build a trk SIG line."""
    return trk(
        "SIG",
        ts + 5 * US,
        seq,
        ts,
        ts - US,
        ts - 3 * MS,
        ts - 2 * MS,
        sym,
        10.5,
        100,
        0.0012,
        1.0,
        0,
        "a1",
    )


def ord_(ts: int, idx: int, sq: int, strat: str, sym: str, side: str, qty: int) -> str:
    """Build a trk ORD line."""
    return trk("ORD", ts, idx, sq, strat, sym, side, qty, 10.5, 10.49, 10.5, 10.5)


def send(
    ts: int, idx: int, sq: int, bidx: int, acct: str, sym: str, side: str, qty: int, strat: str
) -> str:
    """Build a trk SEND line (sent: reason empty, uuid set)."""
    return trk(
        "SEND",
        ts + 10 * US,
        ts,
        ts - 50 * US,
        idx,
        sq,
        idx,
        bidx,
        acct,
        sym,
        side,
        qty,
        10.5,
        strat,
        "",
        "u-1",
    )


def trd(
    ts: int,
    bidx: int,
    exec_id: str,
    qty: int,
    idx: int,
    sq: int,
    strat: str,
    acct: str,
    sym: str,
    side: str,
) -> str:
    """Build a trk TRD line."""
    return trk(
        "TRD",
        ts,
        ts - US,
        idx,
        bidx,
        exec_id,
        qty,
        10.5,
        qty,
        ts - 2 * MS,
        qty,
        idx,
        sq,
        strat,
        acct,
        sym,
        side,
        "-",
        1,
        3 * MS,
    )


def rej(ts: int, idx: int, sq: int, reason: str) -> str:
    """Build a trk REJ line."""
    return trk("REJ", ts, idx, sq, reason)


def live_logs(d: Path) -> list[Path]:
    """Two log files of one day; run_s on acct1, other on acct2."""
    f1 = [
        trk("STRAT", T0 - 600 * S, "20261211", "run_s", 1e6, "acct1"),
        trk("STRAT", T0 - 600 * S, "20261211", "other", 5e5, "acct2"),
        sig(T0, 1, "600000.SH"),
        sig(T0 + S, 2, "000001.SZ"),
        sig(T0 + 2 * S, 3, "600000.SH"),
        # idx 1: sent, partly filled
        ord_(T0 + 100 * US, 1, 1, "run_s", "600000.SH", "BUY", 1000),
        send(T0 + 150 * US, 1, 1, 1001, "acct1", "600000.SH", "BUY", 1000, "run_s"),
        trk(
            "INS_RSP",
            T0 + MS,
            T0 + MS,
            1,
            1,
            1001,
            "0",
            0,
            "acct1",
            "600000.SH",
            "BUY",
            1000,
            10.5,
            0,
            0,
            "o1",
            "",
            800 * US,
        ),
        trd(T0 + 2 * S, 1001, "E1", 400, 1, 1, "run_s", "acct1", "600000.SH", "BUY"),
        # idx 5: sent, then refused by the broker
        ord_(T0 + 5 * MS, 5, 1, "run_s", "600000.SH", "BUY", 100),
        send(T0 + 5 * MS + 50 * US, 5, 1, 1003, "acct1", "600000.SH", "BUY", 100, "run_s"),
        trk(
            "INS_REJ",
            T0 + 9 * MS,
            T0 + 9 * MS,
            5,
            1,
            5,
            1003,
            "8",
            11000010,
            "acct1",
            "600000.SH",
            "BUY",
            100,
            10.5,
            0,
            0,
            "-",
            "price out of range, 1",
            3 * MS,
        ),
        # idx 2: sent, cancelled
        ord_(T0 + S + 200 * US, 2, 2, "run_s", "000001.SZ", "SELL", 500),
        send(T0 + S + 300 * US, 2, 2, 1002, "acct1", "000001.SZ", "SELL", 500, "run_s"),
        trk("CXL", T0 + S + MS, T0 + S + MS - US, 2, 2, 2, 1002, 77, 500),
        trk(
            "CXL_RSP",
            T0 + S + 3 * MS,
            T0 + S + 3 * MS,
            2,
            2,
            1002,
            77,
            "4",
            0,
            "acct1",
            "4",
            0,
            0,
            "",
            2 * MS,
        ),
        trk(
            "RPT",
            T0 + S + 4 * MS,
            T0 + S + 4 * MS,
            2,
            2,
            1002,
            "4",
            0,
            0,
            500,
            0,
            0,
            0,
            "o2",
            3 * MS,
        ),
        trk(
            "RPT",
            T0 + S + 5 * MS,
            T0 + S + 5 * MS,
            2,
            2,
            1002,
            "4",
            0,
            0,
            500,
            0,
            0,
            0,
            "o2",
            4 * MS,
        ),  # repeated
        # idx 3 / 4: rejected before the send
        ord_(T0 + S + 250 * US, 3, 2, "run_s", "000001.SZ", "SELL", 300),
        rej(T0 + S + 260 * US, 3, 2, "acct1: order_rate_exceeded (rule 'order_rate')"),
        ord_(T0 + S + 400 * US, 4, 0, "run_s", "600000.SH", "BUY", 200),
        rej(
            T0 + S + 410 * US, 4, 0, "buying power short, capacity=100 (strategy 'run_s' own share)"
        ),
        # strategy "other" on acct2: kept out by the filter and out of acct1's rate counts
        ord_(T0 + 2 * S + US, 6, 3, "other", "600000.SH", "BUY", 100),
        send(T0 + 2 * S + 2 * US, 6, 3, 2001, "acct2", "600000.SH", "BUY", 100, "other"),
        trd(T0 + 3 * S, 2001, "E9", 100, 6, 3, "other", "acct2", "600000.SH", "BUY"),
        ord_(T0 + 2 * S + 3 * US, 7, 3, "other", "000001.SZ", "BUY", 100),
        rej(T0 + 2 * S + 4 * US, 7, 3, "acct2: order_rate_exceeded (rule 'order_rate')"),
        "[2026-12-11 09:30:03.000000] [chrono] [info] account_gate[acct1]: some other line, not trk\n",
    ]
    f2 = [  # restart: idx 1 / 2 and sig 1 again, a fill of the first run repeated
        sig(T1, 1, "600000.SH"),
        ord_(T1 + 2 * MS, 1, 1, "run_s", "600000.SH", "SELL", 200),
        send(T1 + 3 * MS, 1, 1, 3001, "acct1", "600000.SH", "SELL", 200, "run_s"),
        trd(T1 + S, 3001, "E2", 200, 1, 1, "run_s", "acct1", "600000.SH", "SELL"),
        trd(T1 + S, 999, "E1", 400, 9, 0, "run_s", "acct1", "600000.SH", "BUY"),
        ord_(T_LATE, 2, 0, "run_s", "000001.SZ", "BUY", 100),
        rej(T_LATE + US, 2, 0, "acct1: outside_session (rule 'trading_window')"),
    ]
    paths = [d / "chrono_20261211_085500.log", d / "chrono_20261211_103000.log"]
    for p, body in zip(paths, (f1, f2)):
        p.write_text("".join(body), encoding="utf-8", newline="\n")
    return paths


HEAD = (
    "ts_ns,time,event,idx,symbol,side,px,qty,eff_qty,fill_px,fill_qty,cum_filled,leaves,sig,reason"
)


def mock_dir(d: Path) -> Path:
    """Write a mock run dir: orders.csv as host.cpp writes it (reason unquoted, may hold commas), summary.txt, sig.bin."""
    rows = [
        (T0, "NEW", 1, "600000.SH", "B", 1000, 0, "", 0, 0, 0, 1, ""),
        (T0, "ACK", 1, "600000.SH", "B", 1000, 1000, "", 0, 0, 1000, 1, ""),
        (T0 + S, "FILL", 1, "600000.SH", "B", 1000, 1000, "10.5", 1000, 1000, 0, 1, ""),
        (T0 + S, "FILLED", 1, "600000.SH", "B", 1000, 1000, "", 0, 1000, 0, 1, ""),
        (T0 + S, "NEW", 2, "000001.SZ", "S", 500, 0, "", 0, 0, 0, 2, ""),
        (T0 + S, "REJECT", 2, "000001.SZ", "S", 500, 0, "", 0, 0, 0, 2,
         "T+1 sellable short, capacity=0 (strategy 'run_s' own share)"),
        (T0 + 2 * S, "NEW", 3, "600000.SH", "S", 300, 0, "", 0, 0, 0, 2, ""),
        (T0 + 2 * S, "ACK", 3, "600000.SH", "S", 300, 300, "", 0, 0, 300, 2, ""),
        (T0 + 3 * S, "CXL", 3, "600000.SH", "S", 300, 300, "", 0, 0, 300, 2, ""),
        (T0 + 3 * S, "CANCELED", 3, "600000.SH", "S", 300, 300, "", 0, 0, 0, 2, ""),
        (T0 + 3 * S, "NEW", 4, "000001.SZ", "B", 100, 0, "", 0, 0, 0, 0, ""),
        (T0 + 3 * S, "REJECT", 4, "000001.SZ", "B", 100, 0, "", 0, 0, 0, 0, "order_rate_exceeded (rule 'order_rate')"),
    ]  # fmt: skip
    d.mkdir()
    lines = [HEAD]
    for ts, ev, idx, sym, side, qty, eff, fpx, fq, cum, lv, sq, why in rows:
        lines.append(
            f"{ts},09:30:00.000,{ev},{idx},{sym},{side},10.5,{qty},{eff},{fpx},{fq},{cum},{lv},{sq},{why}"
        )
    (d / "orders.csv").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    (d / "summary.txt").write_text("md 10\nsignals 2\norders 4\nworking_at_end 0\n", newline="\n")
    recs = [(T0 - MS, "600000.SH"), (T0 + S - 2 * MS, "000001.SZ")]
    body = b"".join(struct.pack("<qqq16sd16s", t, t, t, s.encode(), 0.001, b"a1") for t, s in recs)
    (d / "sig.bin").write_bytes(b"CMHS" + struct.pack("<III", 1, 64, 0) + body)
    return d


def run(tmp_path: Path, *extra: str) -> tuple[dict[str, dict[str, str]], list[list[str]], str]:
    """Run reconcile; the symbols table by symbol, the rejects csv rows, the summary text."""
    live_logs(tmp_path)
    mock = mock_dir(tmp_path / "run")
    out = tmp_path / "out"
    with contextlib.redirect_stdout(io.StringIO()):
        R.main(
            [
                "--live",
                str(tmp_path / "chrono_20261211_*.log"),
                "--mock",
                str(mock),
                "--out",
                str(out),
                *extra,
            ]
        )
    with (out / "reconcile_symbols.csv").open(encoding="utf-8") as fh:
        table = {r["symbol"]: r for r in csv.DictReader(fh)}
    with (out / "reconcile_rejects.csv").open(encoding="utf-8") as fh:
        rejects = list(csv.reader(fh))
    return table, rejects, (out / "reconcile_summary.txt").read_text(encoding="utf-8")


def test_parse_trk_quoted_values() -> None:
    """A quoted value keeps its inner quotes; the keys after it still parse."""
    line = trk(
        "SEND",
        1,
        2,
        3,
        4,
        5,
        6,
        0,
        "acct1",
        "600000.SH",
        "BUY",
        100,
        10.5,
        "run_s",
        "no 'session', x=1",
        "-",
    )
    kind, f = R.parse_trk(line)  # type: ignore[misc]
    assert kind == "SEND"
    assert f["reason"] == "no 'session', x=1"
    assert f["uuid"] == "-"
    assert f["broker_idx"] == "0"
    assert R.parse_trk("[x] [info] nothing here\n") is None


def test_counts(tmp_path: Path) -> None:
    """Per-symbol counts and qty of both sides, the diff, the day total; restart lines joined in their own file."""
    t, _, _ = run(tmp_path, "--strategy", "run_s")
    a, b, tot = t["600000.SH"], t["000001.SZ"], t["TOTAL"]
    # live 600000.SH: ORD 1 / 5 / 4 (buy 1000 + 100 + 200) and the restart's idx 1 (sell 200)
    assert (
        a["live_ord_n"],
        a["live_ord_buy_qty"],
        a["live_ord_sell_n"],
        a["live_ord_sell_qty"],
    ) == ("4", "1300", "1", "200")
    assert (a["live_send_n"], a["live_send_qty"]) == ("3", "1300")
    assert (a["live_rej_n"], a["live_rej_buy_n"]) == ("2", "2")  # REJ idx 4 + INS_REJ idx 5
    # fills: E1 once (repeated in the second log), E2; other's E9 is not counted
    assert (a["live_fill_n"], a["live_fill_buy_qty"], a["live_fill_sell_qty"]) == (
        "2",
        "400",
        "200",
    )
    assert (
        a["mock_ord_n"],
        a["mock_send_n"],
        a["mock_fill_qty"],
        a["mock_cxl_n"],
        a["mock_cxl_qty"],
    ) == ("2", "2", "1000", "1", "300")
    assert (a["diff_ord_n"], a["diff_fill_qty"], a["diff_cxl_n"]) == ("2", "-400", "-1")
    # 000001.SZ: the cancel of the first log's idx 2 is a SELL (the restart's idx 2 is a BUY)
    assert (
        b["live_cxl_n"],
        b["live_cxl_sell_qty"],
        b["live_canceled_n"],
        b["live_canceled_qty"],
    ) == ("1", "500", "1", "500")
    assert (b["live_rej_n"], b["live_rej_sell_n"], b["live_rej_buy_n"]) == ("2", "1", "1")
    assert (b["mock_rej_n"], b["mock_rej_qty"]) == ("2", "600")
    assert (tot["live_ord_n"], tot["live_send_n"], tot["live_rej_n"], tot["live_fill_n"]) == (
        "7",
        "4",
        "4",
        "2",
    )
    assert (tot["mock_ord_n"], tot["mock_send_n"], tot["mock_rej_n"], tot["mock_fill_n"]) == (
        "4",
        "2",
        "2",
        "1",
    )
    assert tot["diff_send_n"] == "2"


def test_latency_join(tmp_path: Path) -> None:
    """SIG recv_ts -> ORD now / SEND submit per (file, sig); mock: sig.bin delivery -> NEW / ACK."""
    t, _, _ = run(tmp_path, "--strategy", "run_s")
    a, tot = t["600000.SH"], t["TOTAL"]
    # live sig_ord: 100, 5000 (600000.SH, log 1), 2000 (log 2), 200, 250 (000001.SZ); idx 4 has sig 0
    assert (tot["live_sig_ord_n"], tot["live_sig_ord_p50_us"]) == ("5", "250.0")
    assert (a["live_sig_ord_n"], a["live_sig_ord_p50_us"]) == ("3", "2000.0")
    # live sig_send: 150, 5050, 3000 (600000.SH), 300 (000001.SZ)
    assert (tot["live_sig_send_n"], tot["live_sig_send_p50_us"]) == ("4", "1650.0")
    assert tot["live_sig_send_p90_us"] == "4435.0"
    # mock: idx 1 sig 1 at T0 - 1 ms -> 1000 us; idx 3 sig 2 at T0 + 1 s - 2 ms, placed T0 + 2 s -> 1002000 us
    assert (a["mock_sig_send_n"], a["mock_sig_send_p50_us"]) == ("2", "501500.0")
    assert t["000001.SZ"]["mock_sig_ord_p50_us"] == "2000.0"
    assert a["diff_sig_ord_p50_us"] == "-499500.0"


def test_strategy_filter(tmp_path: Path) -> None:
    """--strategy keeps one strategy's lines; without it a two-strategy log is refused."""
    t, _, text = run(tmp_path, "--strategy", "other")
    tot = t["TOTAL"]
    assert (tot["live_ord_n"], tot["live_send_n"], tot["live_fill_n"], tot["live_rej_n"]) == (
        "2",
        "1",
        "1",
        "1",
    )
    assert tot["live_cxl_n"] == "0"
    assert "account(s) acct2" in text
    with pytest.raises(SystemExit):
        R.main(
            [
                "--live",
                str(tmp_path / "*.log"),
                "--mock",
                str(tmp_path / "run"),
                "--out",
                str(tmp_path / "o2"),
            ]
        )
    with pytest.raises(SystemExit):
        R.main(
            [
                "--live",
                str(tmp_path / "*.log"),
                "--strategy",
                "nope",
                "--mock",
                str(tmp_path / "run"),
            ]
        )


def test_reject_histogram_and_inference(tmp_path: Path) -> None:
    """Reasons normalized on both sides (account prefix, strategy name, numbers); rate / window inferred from live."""
    _, rows, text = run(tmp_path, "--strategy", "run_s")
    total = {r[1]: (r[2], r[3]) for r in rows[1:] if r[0] == "TOTAL"}
    assert total == {
        "order_rate_exceeded (rule 'order_rate')": ("1", "1"),
        "T+# sellable short, capacity=# (own share)": ("1", "0"),
        "buying power short, capacity=# (own share)": ("0", "1"),
        "price out of range, #": ("0", "1"),
        "outside_session (rule 'trading_window')": ("0", "1"),
    }
    assert ["000001.SZ", "order_rate_exceeded (rule 'order_rate')", "1", "1", "0"] in rows
    hist = text[text.index("reject reasons") : text.index("risk settings")]
    assert re.search(r"\n\s+1\s+1\s+order_rate_exceeded", hist)
    assert re.search(r"\n\s+0\s+1\s+outside_session", hist)
    live = text[text.index("  live: order_rate") :]
    # acct1 sends at +0.16 ms, +5.06 ms, +1.00031 s (+ the restart); the cancel at +1.001 s; acct2's send not counted
    assert "order_rate rejects 1; most sends in any 1 s = 2," in live
    assert "sends + cancels in any 1 s = 3," in live
    assert "window closes in (10:30:00.003, 14:58:00.000]" in live
    assert "top 20 symbols" in text


if __name__ == "__main__":
    import tempfile

    for name, fn in list(globals().items()):
        if not name.startswith("test_") or not callable(fn):
            continue
        with tempfile.TemporaryDirectory() as d:
            args = {"tmp_path": Path(d)}
            fn(**{k: args[k] for k in fn.__code__.co_varnames[: fn.__code__.co_argcount]})
        print(f"PASS {name}")
