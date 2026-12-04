r"""Hand-made DataYes rings from a small script file: unit tests for PM's runtime (and the engine) on a few records.

    python research/pm_daily/synth_rings.py --date 20261204 --script cases/clock.txt --out /work/pmrun/synth/clock/rings

Script: one record per line, '#' comments, fields separated by blanks. Times are local hh:mm:ss.mmm; a second time after
'@' sets the exchange time (default = the local time). Stocks and indices are Wind ids (code + market).
    S <t>[@<x>] <id> last bid ask [key=value ...]     snapshot. Keys: bq aq (level-1 qty), vol amt (cumulative), open high low
                                                      pc (pre close), up dn (limits), n (trades); bid2..bid10 / ask2..ask10 as
                                                      px:qty. Unset cumulative fields carry the stock's previous snapshot.
    I <t>[@<x>] <id> last amt [vol=.. pc=.. open=..]  index snapshot (cumulative amount)
    O <t>[@<x>] <id> <B|S> px qty no [kind=A]         order (SH kind A = add, D = delete; SZ kind 2 = limit, 1 = market, U = own best)
    T <t>[@<x>] <id> <B|S> px qty bidno askno         trade (B / S = the aggressor)
    C <t>[@<x>] <id> <B|S> qty no                     SZ cancel of order no (SH cancels are 'O ... kind=D')
Records keep the script's order among equal local times. The layouts and type codes are lake_rings' (the real 1202 rings).
"""

from __future__ import annotations

import argparse
import sys
from datetime import datetime, timedelta, timezone
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "engine"))
from lake_rings import MD_DTYPE, ORDER_DTYPE, TRADE_DTYPE, hms_ms, record_circle, write_ring  # noqa: E402

CST = timezone(timedelta(hours=8))


def ns_of(date: int, t: str) -> int:
    """Local hh:mm:ss[.mmm[uuu]] on the day -> epoch ns."""
    hh, mm, ss = t.split(":")
    sec, _, frac = ss.partition(".")
    d = datetime(date // 10000, date // 100 % 100, date % 100, int(hh), int(mm), int(sec), tzinfo=CST)
    return int(d.timestamp()) * 1_000_000_000 + int((frac + "000000000")[:9])


def wind(x: str) -> tuple[int, bytes]:
    code, _, mkt = x.partition(".")
    if len(code) != 6 or not code.isdigit() or mkt not in ("SH", "SZ"):
        raise SystemExit(f"{x!r}: need a Wind id such as 600000.SH / 000001.SZ")
    return int(code), x.encode()


def parse(date: int, path: Path) -> tuple[list, list]:
    """(md records as (local ns, row), ot records as (local ns, 120 raw bytes))."""
    md, ot, carry = [], [], {}
    day = str(date).encode()
    for ln_no, raw in enumerate(path.read_text().splitlines(), 1):
        ln = raw.split("#")[0].split()
        if not ln:
            continue
        try:
            kind, tt, iid = ln[0], ln[1], ln[2]
            lt, _, xt = tt.partition("@")
            ls, xs = ns_of(date, lt), ns_of(date, xt or lt)
            sid, wid = wind(iid)
            kv = dict(x.split("=", 1) for x in ln[3:] if "=" in x)
            pos = [x for x in ln[3:] if "=" not in x]
            if kind in ("S", "I"):
                r = np.zeros(1, dtype=MD_DTYPE)[0]
                r["timestamp_s"], r["timestamp_ns"] = ls // 1_000_000_000, ls % 1_000_000_000
                et = int(hms_ms(np.array([xs]))[0])
                r["exchange_time"], r["instrument_id"], r["trading_day"] = et, wid, day
                r["update_time"] = b"%02d:%02d:%02d" % (et // 10_000_000, et // 100_000 % 100, et // 1000 % 100)
                r["milli_seconds"] = et % 1000
                c = carry.setdefault(wid, {})
                r["last_price"] = float(pos[0])
                if kind == "I":
                    c["amt"] = float(pos[1])
                else:
                    r["bid_price"][0], r["ask_price"][0] = float(pos[1]), float(pos[2])
                    r["bid_volume"][0], r["ask_volume"][0] = float(kv.get("bq", 100)), float(kv.get("aq", 100))
                    for side in ("bid", "ask"):
                        for k in range(2, 11):
                            if f"{side}{k}" in kv:
                                px, q = kv[f"{side}{k}"].split(":")
                                r[f"{side}_price"][k - 1], r[f"{side}_volume"][k - 1] = float(px), float(q)
                for key in ("vol", "amt", "open", "high", "low", "pc", "up", "dn", "n"):
                    if key in kv:
                        c[key] = float(kv[key])
                last = float(r["last_price"])
                c.setdefault("open", last)
                c["high"], c["low"] = max(c.get("high", last), last), min(c.get("low", last), last)
                r["volume"], r["amount"] = c.get("vol", 0.0), c.get("amt", 0.0)
                r["open_price"], r["highest_price"], r["lowest_price"] = c["open"], c["high"], c["low"]
                r["pre_close_price"], r["turn_num"] = c.get("pc", last), c.get("n", 0.0)
                r["upper_limit_price"], r["lower_limit_price"] = c.get("up", 0.0), c.get("dn", 0.0)
                r["total_bid_volume"], r["total_ask_volume"] = float(np.sum(r["bid_volume"])), float(np.sum(r["ask_volume"]))
                md.append((ls, r))
            elif kind == "O":
                side, px, qty, no = pos[0], float(pos[1]), int(pos[2]), int(pos[3])
                r = np.zeros(1, dtype=ORDER_DTYPE)[0]
                r["type"], r["code"], r["localtime"], r["exchange_time"] = 12, sid, ls, int(hms_ms(np.array([xs]))[0])
                r["price"], r["volumn"], r["function_code"], r["instrument_id"], r["trading_day"] = px, qty, side.encode(), wid, day
                sh = wid.endswith(b".SH")
                r["order_kind"] = kv.get("kind", "A" if sh else "2").encode()
                if sh:
                    r["order_no"], r["biz_index"] = no, len(ot) + 1
                else:
                    r["order"] = no
                ot.append((ls, r.tobytes()))
            elif kind in ("T", "C"):
                r = np.zeros(1, dtype=TRADE_DTYPE)[0]
                r["type"], r["code"], r["localtime"], r["exchange_time"] = 13, sid, ls, int(hms_ms(np.array([xs]))[0])
                r["instrument_id"], r["trading_day"], r["order_kind"] = wid, day, b"0"
                sz = wid.endswith(b".SZ")
                r["is_szse"] = int(sz)
                if kind == "T":
                    side, px, qty, bno, sno = pos[0], float(pos[1]), int(pos[2]), int(pos[3]), int(pos[4])
                    r["price"], r["volumn"], r["amount"] = px, qty, int(round(px * qty))
                    r["bid_order"], r["ask_order"], r["bs_flag"], r["function_code"] = bno, sno, side.encode(), b"F"
                else:
                    if not sz:
                        raise SystemExit("C is an SZ cancel; an SH cancel is 'O ... kind=D'")
                    side, qty, no = pos[0], int(pos[1]), int(pos[2])
                    r["volumn"], r["function_code"], r["bs_flag"] = qty, b"C", b"N"
                    r["bid_order" if side == "B" else "ask_order"] = no
                r["index"], r["biz_index"] = len(ot) + 1, len(ot) + 1
                ot.append((ls, r.tobytes()))
            else:
                raise ValueError(f"unknown record kind {kind!r}")
        except (ValueError, IndexError, KeyError) as e:
            raise SystemExit(f"{path}:{ln_no}: {raw!r}: {e}") from e
    return md, ot


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--date", type=int, required=True)
    ap.add_argument("--script", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--md-type", type=int, default=0)
    ap.add_argument("--ot-type", type=int, default=14)
    ap.add_argument("--record-circle-base", type=int, default=81380546552813537)
    a = ap.parse_args()
    md, ot = parse(a.date, a.script)
    if not md:
        raise SystemExit("the script has no S / I record (PM needs at least the index snapshots)")
    md.sort(key=lambda x: x[0])
    ot.sort(key=lambda x: x[0])
    m = np.array([r for _, r in md], dtype=MD_DTYPE)
    m["record_circle"] = record_circle(np.array([ls for ls, _ in md], dtype=np.int64), a.record_circle_base)
    o = np.frombuffer(b"".join(b for _, b in ot), dtype=np.dtype([("b", "u1", 120)])) if ot else np.zeros(0, np.dtype([("b", "u1", 120)]))
    a.out.mkdir(parents=True, exist_ok=True)
    write_ring(a.out / "datayes_shares_buffer", m, a.md_type)
    write_ring(a.out / "datayes_shares_order_transaction_buffer", o, a.ot_type)
    ids = sorted({bytes(x).rstrip(b"\0").decode() for x in m["instrument_id"]})
    print(f"md {len(m)} records, ot {len(o)} records, ids {ids} -> {a.out}")


if __name__ == "__main__":
    main()
