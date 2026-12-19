r"""RS 2 + LBL from 224's chrono logs: order life (send -> cancel -> re-place) and T+0 holding periods.

Backs: STATUS 0d rows RS (step 2) and LBL. Reads chrono's `trk` lines (sht-demo chrono/cpp/chrono/core/analytics_core.cpp
formats: SEND / CXL / RPT / TRD / SIG / ORD, all key=value, epoch ns), so it works on any log of those builds; a key a
build does not print is simply missing.

    python research/pm_daily/rs_lbl.py --root /work/pm_ref/224/chrono_logs [--days 20261203,20261204,...] [--out out.txt]

Per day (a day = a subdirectory of --root named YYYYMMDD; every *.log under it is read, in name order):
- RS2  per broker order: cancel age = CXL.submit - SEND.submit; age from the decision = CXL.submit - SEND.cmd_ts;
       re-place gap = next SEND of the same symbol after the cancel (same side share); final status from RPT.
       Grouped by build period: <=1204 (2fa614), 1207-1209 (e6d437), >=1210 (1c4b54).
- LBL  per symbol, signed position from TRD fills (BUY +, SELL -, applied != 0), starting at 0 = base: episodes from
       leaving 0 to returning to 0 (or the day end); duration median / p90 by session (open time AM / PM), share closed.
- FA   |prediction| of SIG lines by session (AM1 09:30-09:40, AM2 -10:00, AM3 -11:30, PM1 13:00-14:30, PM2 -15:00)
       and the relative half spread (ask1 - bid1) / (ask1 + bid1) of ORD lines in the same sessions.
"""

from __future__ import annotations

import argparse
import re
import statistics as st
from collections import defaultdict
from datetime import datetime, timedelta, timezone
from pathlib import Path

KV = re.compile(r"(\w+)=('[^']*'|\S+)")
TRK = re.compile(r"\btrk (SEND|CXL|RPT|TRD|SIG|ORD|CXL_RSP|INS_RSP|INS_REJ) (.*)$")
CST = timezone(timedelta(hours=8))


def parse_line(line: str):
    m = TRK.search(line)
    if not m:
        return None
    return m.group(1), {k: v.strip("'") for k, v in KV.findall(m.group(2))}


def num(d: dict, k: str) -> float | None:
    v = d.get(k)
    if v in (None, "", "-"):
        return None
    try:
        return float(v)
    except ValueError:
        return None


def hms(ns: float) -> float:
    t = datetime.fromtimestamp(ns / 1e9, CST)
    return t.hour * 3600 + t.minute * 60 + t.second + t.microsecond / 1e6


def session(ns: float) -> str:
    s = hms(ns)
    if s < 9.5 * 3600:
        return "pre"
    if s < 9 * 3600 + 40 * 60:
        return "AM1"
    if s < 10 * 3600:
        return "AM2"
    if s < 11.5 * 3600:
        return "AM3"
    if s < 13 * 3600:
        return "lunch"
    if s < 14.5 * 3600:
        return "PM1"
    return "PM2"


def period(day: str) -> str:
    return "<=1204" if day <= "20261204" else ("1207-1209" if day <= "20261209" else ">=1210")


def q(xs: list[float], p: float) -> float:
    xs = sorted(xs)
    return xs[min(len(xs) - 1, int(p * (len(xs) - 1) + 0.5))] if xs else float("nan")


def summ(xs: list[float]) -> str:
    if not xs:
        return "n=0"
    return f"n={len(xs)} p10={q(xs, .1):.3f} p50={q(xs, .5):.3f} p90={q(xs, .9):.3f} mean={st.fmean(xs):.3f}"


def read_day(d: Path):
    ev = defaultdict(list)
    for f in sorted(d.rglob("*.log")):
        with open(f, encoding="utf-8", errors="replace") as fh:
            for line in fh:
                if "trk " not in line:
                    continue
                r = parse_line(line)
                if r:
                    ev[r[0]].append(r[1])
    return ev


def rs2(day: str, ev, agg) -> list[str]:
    send = {}
    sends_by_sym = defaultdict(list)
    for s in ev["SEND"]:
        b = s.get("broker_idx")
        t = num(s, "submit") or num(s, "now")
        if not b or b == "0" or t is None:
            continue
        send[b] = s
        sends_by_sym[s.get("symbol")].append((t, s.get("side"), b))
    for v in sends_by_sym.values():
        v.sort()
    final = {}
    for r in ev["RPT"]:
        final[r.get("broker_idx")] = r.get("status")
    ages, ages_dec, gaps, same_side = [], [], [], 0
    for c in ev["CXL"]:
        b = c.get("broker_idx")
        s = send.get(b)
        tc = num(c, "submit") or num(c, "now")
        if s is None or tc is None:
            continue
        ts = num(s, "submit") or num(s, "now")
        ages.append((tc - ts) / 1e9)
        cmd = num(s, "cmd_ts")
        if cmd:
            ages_dec.append((tc - cmd) / 1e9)
        for t2, side2, b2 in sends_by_sym[s.get("symbol")]:
            if t2 > tc and b2 != b:
                gaps.append((t2 - tc) / 1e9)
                same_side += side2 == s.get("side")
                break
    n_send = len(send)
    fstat = defaultdict(int)
    for b in send:
        fstat[final.get(b, "?")] += 1
    p = period(day)
    agg[p]["age"] += ages
    agg[p]["age_dec"] += ages_dec
    agg[p]["gap"] += gaps
    return [
        f"RS2 {day} sends={n_send} cancels={len(ages)} final_status={dict(fstat)}",
        f"    cancel age from send  : {summ(ages)}",
        f"    cancel age from cmd_ts: {summ(ages_dec)}",
        f"    re-place gap          : {summ(gaps)} same_side={same_side}/{len(gaps)}",
    ]


def lbl(day: str, ev, agg) -> list[str]:
    fills = []
    for t in ev["TRD"]:
        if t.get("applied", "1") == "0":
            continue
        tt = num(t, "trade_time") or num(t, "recv") or num(t, "now")
        qty = num(t, "qty")
        if tt is None or qty is None:
            continue
        sgn = 1 if t.get("side") == "BUY" else -1
        fills.append((t.get("symbol"), tt, sgn * qty))
    fills.sort(key=lambda x: (x[0], x[1]))
    eps = defaultdict(list)
    open_left = 0
    pos, start, sym_prev = 0.0, None, None
    for sym, t, dq in fills:
        if sym != sym_prev:
            if sym_prev is not None and pos != 0 and start is not None:
                open_left += 1
            pos, start, sym_prev = 0.0, None, sym
        before = pos
        pos += dq
        if before == 0 and pos != 0:
            start = t
        elif before != 0 and pos == 0 and start is not None:
            eps[session(start)].append((t - start) / 1e9)
            start = None
        elif before != 0 and pos != 0 and (before > 0) != (pos > 0):
            if start is not None:
                eps[session(start)].append((t - start) / 1e9)
            start = t
    if sym_prev is not None and pos != 0:
        open_left += 1
    out = [f"LBL {day} fills={len(fills)} symbols={len({f[0] for f in fills})} episodes_open_at_end={open_left}"]
    for s in ("AM1", "AM2", "AM3", "PM1", "PM2"):
        out.append(f"    {s} holding s: {summ(eps.get(s, []))}")
        agg["lbl"][s] += eps.get(s, [])
    return out


def fa(day: str, ev, agg) -> list[str]:
    pred, hs = defaultdict(list), defaultdict(list)
    for s in ev["SIG"]:
        p, t = num(s, "prediction"), num(s, "md_recv_ts") or num(s, "recv_ts")
        if p is not None and t:
            pred[session(t)].append(abs(p))
    for o in ev["ORD"]:
        b, a, t = num(o, "bid1"), num(o, "ask1"), num(o, "now")
        if b and a and t and a > b:
            hs[session(t)].append((a - b) / (a + b))
    out = [f"FA {day}"]
    for s in ("AM1", "AM2", "AM3", "PM1", "PM2"):
        mp, mh = q(pred[s], .5), q(hs[s], .5)
        out.append(f"    {s} |pred| p50={mp:.3e} p90={q(pred[s], .9):.3e} n={len(pred[s])}  hs p50={mh:.3e} "
                   f"n={len(hs[s])}  ratio={mp / mh if mh == mh and mh else float('nan'):.3f}")
        agg["fa_pred"][s] += pred[s]
        agg["fa_hs"][s] += hs[s]
    return out


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", type=Path, required=True)
    ap.add_argument("--days", default="")
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    days = [d for d in sorted(p.name for p in a.root.iterdir() if p.is_dir() and p.name.isdigit() and len(p.name) == 8)]
    if a.days:
        keep = set(a.days.split(","))
        days = [d for d in days if d in keep]
    agg = defaultdict(lambda: defaultdict(list))
    lines = []
    for d in days:
        ev = read_day(a.root / d)
        lines += rs2(d, ev, agg) + lbl(d, ev, agg) + fa(d, ev, agg)
    lines.append("== RS2 by build period ==")
    for p in ("<=1204", "1207-1209", ">=1210"):
        if p in agg:
            lines.append(f"{p}: age {summ(agg[p]['age'])}")
            lines.append(f"{p}: age_from_cmd {summ(agg[p]['age_dec'])}")
            lines.append(f"{p}: re-place gap {summ(agg[p]['gap'])}")
    lines.append("== LBL all days ==")
    for s in ("AM1", "AM2", "AM3", "PM1", "PM2"):
        lines.append(f"{s}: holding s {summ(agg['lbl'][s])}")
    lines.append("== FA all days ==")
    for s in ("AM1", "AM2", "AM3", "PM1", "PM2"):
        mp, mh = q(agg["fa_pred"][s], .5), q(agg["fa_hs"][s], .5)
        lines.append(f"{s}: |pred| p50={mp:.3e}  hs p50={mh:.3e}  ratio={mp / mh if mh == mh and mh else float('nan'):.3f}")
    text = "\n".join(lines)
    print(text)
    if a.out:
        a.out.write_text(text + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
