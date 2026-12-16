"""Central PM-reproduction status: one row per day and front, rebuilt from every existing output on 22.

Writes /work/status/STATUS.md (rollup + newest day first) and /work/status/daily/<D>.tsv (front, key=value ...).
Fronts: market (lake build / ready / quality), min1 (ours vs PM 1min), samplerR (ours vs PM tables), layer1
(exec .jz vs QD .jz), alpha (exec vs 224 trk SIG), engine (our C++ features vs exec; pending until the alpha gate holds).
Read-only on every input; rerun any time (the nightly job calls it last). No host addresses, no config values.
"""
from __future__ import annotations

import glob
import hashlib
import json
import os
import re
import sys
from collections import defaultdict
from datetime import datetime
from pathlib import Path

W = Path("/work")
E = W / "gt79x/E"
ST = W / "status"
LAKE, XTP = W / "tickaudit_lake", W / "tickaudit_lake_xtp"
REGIME_DAY = "20261109"  # QD exec loads the previous day's .jz from this day on (before: zeroed state)
FRONTS = ("market", "min1", "samplerR", "layer1", "alpha", "engine")


def build_tag(d: str) -> str:
    """224 producer (chrono plugin libcatchRun.so) in use on day d, by md5 prefix."""
    if d < "20261127":
        return "unknown"
    if d <= "20261204":
        return "2fa614(inlined)"
    if d <= "20261209":
        return "e6d437"
    return "1c4b54"


def lines(paths):
    for p in paths:
        try:
            with open(p, errors="replace") as fh:
                for ln in fh:
                    yield p, ln.rstrip("\n")
        except OSError:
            continue


def num(s):
    try:
        return float(s)
    except ValueError:
        return None


def market(days, rows):
    for d in days:
        r = {}
        j = LAKE / "_ready" / f"day={d}.json"
        if j.exists():
            m = json.loads(j.read_text())
            b = m.get("binary", "")
            r.update(datayes="ready", build="v2m" if "/v2m/" in b else ("v2u" if "/v2u/" in b else "?"),
                     exit=m.get("exit"), finished=m.get("finished", "")[:16])
        else:
            r["datayes"] = "missing"
        r["xtp"] = "ready" if (XTP / "_ready" / f"day={d}.json").exists() else "-"
        lg = W / "tickaudit_out/_batch" / f"tickaudit_{d}.log"
        if lg.exists():
            t = lg.read_text(errors="replace")
            r.update(warn=t.count("WARN"), holes=t.count("hole"), err=t.count("ERROR"))
        rows[d]["market"] = r


M1 = re.compile(r"^M1 (\d{8}) (stock|index) (\S+) n_sid=(\d+) cells=(\d+) max=(\S+) p99=(\S+)")


def min1(rows):
    per = defaultdict(dict)
    for p, ln in lines(sorted(glob.glob(str(E / "m1cmp/*.txt"))) + sorted(glob.glob(str(ST / "raw/m1_*.txt")))):
        m = M1.match(ln)
        if m:
            d, k, v, _, _, mx, p99 = m.groups()
            per[d][f"{k}.{v}"] = (num(mx), num(p99))
    for d, f in per.items():
        mx = {k: v[0] for k, v in f.items() if v[0] is not None}
        if all(v == 0 for v in mx.values()):
            verdict = "exact"
        elif all((f[k][1] or 0) == 0 for k in f if "Price" in k) and all((f[k][1] or 0) <= 100 for k in f):
            verdict = "rounding"
        else:
            verdict = "diff"
        worst = sorted(((v, k) for k, v in mx.items()), reverse=True)[:3]
        rows[d]["min1"] = {"verdict": verdict, "fields": len(f), "worst": ";".join(f"{k}={v:.3g}" for v, k in worst)}
    for d, ln in ((ln.split("\t")[0], ln) for _, ln in lines([E / "m1v2u.tsv"]) if ln):
        rows[d].setdefault("min1", {})["v2u_vs_v2m"] = "equal" if "EQUAL" in ln else "universe/diff"


def sampler(days, rows):
    raw = W / "zqtc/static/samplerr"
    pmt = W / "pm_ref/224/prodfiles/hstats/sod/HS300"
    for d in days:
        r = {"ours_raw": "yes" if (raw / f"ac_{d}.parquet").exists() else "no"}
        r["pm_tables"] = ",".join(f for f in ("ZZAC", "ZZCR") if (pmt / f / d / "samplerR.parquet").exists()) or "-"
        r["flip"] = "pending(q22b dg2)"
        rows[d]["samplerR"] = r
    for _, ln in lines([E / "q22b.out"]):
        m = re.match(r"Q22B CMP (\d{8}) (\S+) (EQUAL|DIFF)", ln)
        if m:
            rows[m.group(1)].setdefault("samplerR", {})["v2m_recheck"] = m.group(3).lower()


JZS = re.compile(r"^\s*JZG\s+(\d{8}):\s*(.*)")
JZF = re.compile(r"^\s*JZG\s+(\d{8})\s+FAIL\s+(\S+)")


JZT = re.compile(r"jz_\d{8}(\w*)\.txt$")  # nightly tag: "" / nj DataYes + prev seed, xj XTP + prev, nzj DataYes + z14, xzj XTP + z14


def layer1(rows):
    """Newest grade per day wins: files sort "" < nzj < xj < xzj, so the settled regime (XTP rings, z14 seed) is read last.
    A day's FAIL list comes from the same file as its counts."""
    seen = {}
    for p, ln in lines(sorted(glob.glob(str(E / "exd*.out"))) + sorted(glob.glob(str(ST / "raw/jz_*.txt")))):
        t = JZT.search(p)
        tag = t.group(1) if t else None  # None: an experiment .out (DataYes rings, sod-14zeroed seed)
        seed = "sod-14zeroed" if tag is None or tag.endswith("zj") else "prev-jz(224 sod)"
        m = JZS.match(ln)
        if m:
            d = m.group(1)
            kv = dict(re.findall(r"([A-Za-z]+) (\d+)", m.group(2)))
            prev = seen.get(d, {})
            keep = prev.get("fail_list", []) if prev.get("src") in (None, p) else []
            seen[d] = {"qd_regime": "prev-jz" if d >= REGIME_DAY else "zero", "our_seed": seed,
                       "rings": "xtp" if tag and tag.startswith("x") else "dy",
                       **{k.lower(): int(v) for k, v in kv.items()}, "fail_list": keep, "src": p}
        m = JZF.match(ln)
        if m:
            prev = seen.get(m.group(1))
            if prev is None or prev.get("src") not in (None, p):
                seen[m.group(1)] = prev = {"fail_list": [], "src": None}
            prev["fail_list"].append(m.group(2))
    for d, r in seen.items():
        r.pop("src", None)
        r["fail_list"] = ",".join(sorted(set(r["fail_list"])))
        rows[d]["layer1"] = r


LA = re.compile(r"LA (\d{8}) rows replay (\d+) live (\d+) joined (\d+).*?exact (\S+) .*?p50 (\S+) \| pearson (\S+) \| spearman per stock-day p50 (\S+)")


def alpha(rows):
    exp = re.compile(r"(cut|c10|seed|ad\d?)\w*\.out$")  # experiment replays (cut rings, other seeds) are not the day's grade
    files = [str(E / "alr.tsv")] + sorted((p for p in glob.glob(str(E / "*.out")) if not exp.search(p)), key=os.path.getmtime) + sorted(glob.glob(str(ST / "raw/la_*.txt")))
    for p, ln in lines(files):
        m = LA.search(ln)
        if m:
            d, _, _, n, ex, d50, pe, sp = m.groups()
            rows[d]["alpha"] = {"pearson": pe, "spearman_p50": sp, "exact": ex, "absd_p50": d50, "n": n,
                                "build": build_tag(d), "src": "nightly" if "/status/raw/" in p else Path(p).name}


def state(rows):
    for _, ln in lines(sorted(glob.glob(str(ST / "raw/state_*.txt")))):
        m = re.match(r"STATE (\d{8}) (\S+) (.*)", ln)
        if m:
            d, front, v = m.groups()
            rows[d].setdefault(front, {})["state"] = v


def fmt(r: dict) -> str:
    return " ".join(f"{k}={v}" for k, v in r.items() if v not in (None, "", [])) if r else "-"


def main():
    rows = defaultdict(dict)
    days = sorted({p.name[4:12] for p in (LAKE / "_ready").glob("day=*.json")} | {p.name[4:12] for p in (XTP / "_ready").glob("day=*.json")})
    min1(rows); layer1(rows); alpha(rows); state(rows)
    days = sorted(set(days) | set(rows))
    market(days, rows); sampler(days, rows)
    for d in days:
        rows[d].setdefault("engine", {"state": "pending (alpha gate first)"})
    (ST / "daily").mkdir(parents=True, exist_ok=True)
    for d in days:
        (ST / "daily" / f"{d}.tsv").write_text("".join(f"{f}\t{fmt(rows[d].get(f, {}))}\n" for f in FRONTS))
    last10 = [d for d in reversed(days) if any(f in rows[d] for f in ("min1", "layer1", "alpha"))][:10]
    out = [f"# PM reproduction status (rebuilt {datetime.now():%Y-%m-%d %H:%M} by research/pm_daily/status_report.py)", "",
           "## Rollup", "", "| front | latest day | last 10 graded days (newest first) |", "|---|---|---|"]
    for f, key in (("min1", "verdict"), ("layer1", "fail"), ("alpha", "pearson"), ("samplerR", "flip"), ("market", "datayes")):
        have = [d for d in reversed(days) if key in rows[d].get(f, {})]
        trend = " ".join(f"{d[4:]}:{rows[d][f][key]}" for d in have[:10])
        out.append(f"| {f} | {have[0] if have else '-'} | {trend or '-'} |")
    always = None
    for d in days:
        fl = rows[d].get("layer1", {}).get("fail_list")
        s = set((fl or "").split(",")) - {""}
        if s and d >= REGIME_DAY:  # days with a FAIL list only (a bare summary line carries no names)
            always = s if always is None else always & s
    out += ["", "Open items:", f"- layer1 families failing every graded day since {REGIME_DAY}: {', '.join(sorted(always or [])) or '-'}",
            "- engine (our C++ 209 features vs exec): pending until the alpha gate holds",
            "- samplerR flip rate vs PM tables: pending q22b dg2"]
    oi = ST / "OPEN_ITEMS.md"  # hand-kept findings, one "- " line each
    if oi.exists():
        out += [ln for ln in oi.read_text().splitlines() if ln.startswith("- ")]
    out += ["", "## By day (newest first)", ""]
    for d in reversed(days):
        r = rows[d]
        if not any(f in r for f in ("min1", "layer1", "alpha")) and r.get("market", {}).get("datayes") == "missing":
            continue
        out.append(f"### {d}")
        out += [f"- **{f}**: {fmt(r.get(f, {}))}" for f in FRONTS]
        out.append("")
    (ST / "STATUS.md").write_text("\n".join(out))
    print(f"STATUS {len(days)} days, graded {len(last10)} recent; wrote {ST / 'STATUS.md'}")
    return rows, days


# ---- generated sections for docs/STATUS.md section 7 (letters: E exact, e ema/near, c count-only, F fail, - not run, w waiting) ----
GEN_BEGIN, GEN_END = "<!-- BEGIN GENERATED (do not edit by hand) -->", "<!-- END GENERATED -->"
REPO_STATUS = W / "crucible/docs/STATUS.md"


def table(head, rows):
    return ["| " + " | ".join(head) + " |", "|" + "---|" * len(head)] + ["| " + " | ".join(str(x) for x in r) + " |" for r in rows]


def g4():
    """Param audit: PM exec cfg term keys vs our runtime constants, per family. Counts and key NAMES only (raw/g4.tsv from g4.py)."""
    p = ST / "raw/g4.tsv"
    if not p.exists():
        return ["### G4 Param audit", "", "not run yet", ""]
    rows = [ln.split("\t") for ln in p.read_text().splitlines()[1:] if ln]
    tot = [sum(int(r[i]) for r in rows) for i in range(1, 8)]
    out = ["### G4 Param audit", "",
           f"PM exec cfg (term list) vs our runtime constants (`<term>.<key>`), {len(rows)} families / {tot[0]} terms / {tot[1]} cfg keys: "
           f"{tot[2]} present in ours, {tot[3]} missing, {tot[4]} present with a different value; {tot[6]} literal engine reads. "
           "Values are compared on 22 and never printed. prev_day = keys loading the previous day's state; multi_chain = list-valued keys; "
           "bin_len = has the blen key.", ""]
    bad = [r for r in rows if r[4] != "0" or r[5] != "0"]
    out += table(["family", "terms", "cfg keys", "in ours", "missing", "differs", "engine reads", "prev_day", "multi_chain", "missing keys"],
                 [[r[0], r[1], r[2], r[3], r[4], r[5], r[7], r[8], r[9], r[10]] for r in bad])
    ok = [r[0] for r in rows if r not in bad]
    flags = [(r[0], r[8], r[9], r[11] if len(r) > 11 else "-") for r in rows if r[8] != "-" or r[9] != "-" or (len(r) > 11 and r[11] != "-")]
    out += ["", "State / chain / bin-length keys per family:", ""] + table(["family", "prev_day", "multi_chain", "bin_len"], flags)
    out += ["", f"Complete (all cfg keys present, none differs): {len(ok)} families: {' '.join(ok) or '-'}", ""]
    return out


def g5():
    """Model files on 224 (live exec prodfiles, links followed) and 23 (models dir): per month, files / newest mtime / content signature."""
    import hashlib
    out = ["### G5 Model", ""]
    snap = {}
    for h in ("224", "23"):
        p = ST / f"raw/g5_{h}_last.tsv"
        if p.exists():
            snap[h] = [ln.split("\t") for ln in p.read_text().splitlines() if ln.count("\t") >= 3]
    if not snap:
        return out + ["not run yet", ""]
    def month(path):
        m = re.search(r"(?:^|/)(20\d{4}[^/]*)/", path)
        return m.group(1) if m else "-"
    per = defaultdict(lambda: defaultdict(list))
    for h, rows in snap.items():
        for path, size, mt, md5 in rows:
            if path.endswith(".txt"):
                per[month(path)][h].append((re.sub(r"^.*?20\d{4}[^/]*/", "", path), mt, md5))
    sig = {(h, m): hashlib.md5("".join(f"{a}{c}" for a, _, c in sorted(per[m].get(h, []))).encode()).hexdigest()[:8]
           if per[m].get(h) else "-" for m in per for h in ("224", "23")}
    rows = []
    for m in sorted(per, reverse=True):
        r = [m]
        for h in ("224", "23"):
            fs = per[m].get(h, [])
            r += [len(fs), max((b for _, b, _ in fs), default="-"), sig[(h, m)]]
        same = sorted(x for (h, x), s in sig.items() if h == "224" and x != m and s == r[3] and s != "-")
        r += ["E" if r[3] == r[6] and r[3] != "-" else ("-" if "-" in (r[3], r[6]) else "F"), ",".join(same) or "-"]
        rows.append(r)
    feat = sorted({(h, c) for h, rs in snap.items() for path, _, _, c in rs if path.endswith(".csv")})
    chg = ST / "raw/g5_changes.txt"
    last = chg.read_text().strip().splitlines()[-3:] if chg.exists() and chg.read_text().strip() else []
    out += ["The exec loads `tk5m/<YYYYMM of the day>/lgb/livev1_fit{1,2,3}/model_sSESSION.txt` (3 weighted fits x 4 sessions) and the "
            "feature list `lgb_fn_v1_209_cte.csv`. signature = md5 over the month's file md5s; 'same content as' = months that are links to "
            "the same fit.", ""]
    out += table(["month", "224 files", "224 newest", "224 sig", "23 files", "23 newest", "23 sig", "224 = 23", "same content as"], rows)
    out += ["", "feature list md5 (host:md5): " + " ".join(f"{h}:{c}" for h, c in feat),
            "last changes seen: " + (" / ".join(last) if last else "none since the first snapshot"), ""]
    return out


G2_JZ = re.compile(r"^\s*JZG\s+(\d{8})(:|\s+(exact|ema|count|FAIL)\s+(\S+))")
LETTER = {"exact": "E", "ema": "e", "count": "c", "FAIL": "F"}


def term_types():
    """term name -> family type, from the newest exec cfg.json replayed on 22 (names only)."""
    cs = sorted(glob.glob(str(W / "pmrun/dc/*/exec/cfg.json")), key=os.path.getmtime)
    return {t.get("name", "?").lower(): t.get("type", "?") for t in json.load(open(cs[-1]))["term"]} if cs else {}


def g2():
    """Layer-1 (.jz end-of-day state) grade per term x day. A day's per-term lines list only non-exact terms, so a graded day's
    unlisted cfg term = E. Source per day: nightly (prev-day seed) when present, else the older zeroed-seed runs (exd*.out)."""
    src = {"nightly": defaultdict(dict), "exd": defaultdict(dict)}
    for p, ln in lines(sorted(glob.glob(str(E / "exd*.out")), key=os.path.getmtime) + sorted(glob.glob(str(ST / "raw/jz_*.txt")))):
        m = G2_JZ.match(ln)
        if not m:
            continue
        s = src["nightly" if "/status/raw/" in p else "exd"]
        d = m.group(1)
        if m.group(2) == ":":
            s[d] = {"__graded__": "1"}  # a new summary line starts the day's grade afresh
        elif m.group(4) != "outliers":  # "count outliers <term>: ..." lines carry detail, not a grade
            s[d][m.group(4).lower()] = LETTER[m.group(3)]
    days = sorted(set(src["nightly"]) | set(src["exd"]), reverse=True)
    pick = {d: (src["nightly"][d] if d in src["nightly"] else src["exd"][d], "n" if d in src["nightly"] else "z") for d in days}
    tt = term_types()
    names = sorted(set(tt) | {k for g, _ in pick.values() for k in g if k != "__graded__"}, key=lambda k: (tt.get(k, "~"), k))
    show = days[:15]
    since = [d for d in days if d >= REGIME_DAY]
    rows = []
    for k in names:
        let = [pick[d][0].get(k, "E" if k in tt else "-") for d in show]
        nf = sum(pick[d][0].get(k, "E" if k in tt else "-") == "F" for d in since)
        rows.append([k, tt.get(k, "state-only")] + let + [f"{nf}/{len(since)}"])
    out = ["### G2 Factor x day (layer 1)", "",
           "End-of-day .jz state, ours (PM exec replayed on our lake) vs QD's. E exact, e within the ema bound, c count-only (>= share within "
           "bound), F fail, - not graded. Day header suffix: n = nightly run seeded with the previous day's 224 .jz, z = older run with "
           f"the day keys zeroed. Last column: F days since {REGIME_DAY} (QD loads the previous day's state from then on).", ""]
    keep = [r for r in rows if any(x != "E" for x in r[2:-1]) or not r[-1].startswith("0/")]
    allE = [r[0] for r in rows if r not in keep]
    out += table(["term", "family"] + [f"{d[4:]}{pick[d][1]}" for d in show] + [f"F since {REGIME_DAY[4:]}"], keep)
    return out + ["", f"E on every shown day and no F since {REGIME_DAY[4:]}: {len(allE)} terms (not listed).", ""]


def month_fit():
    """YYYYMM -> date (MM-DD) of the fit its 224 model files carry (newest file mtime in that month's folder)."""
    p = ST / "raw/g5_224_last.tsv"
    out = {}
    if p.exists():
        for ln in p.read_text().splitlines():
            f = ln.split("\t")
            m = re.search(r"(?:^|/)(20\d{4})/", f[0]) if len(f) > 3 and f[0].endswith(".txt") else None
            if m:
                out[m.group(1)] = max(out.get(m.group(1), ""), f[2][5:10])
    return out


def late_sod(d: str) -> str:
    """QD start-of-day inputs rewritten on 224 after QD started (qdsnap.sh check -> raw/qdsnap_<d>.tsv): 'N rewr' when a 09:20 copy
    exists (md5 differs from the copy), else 'N by mtime' (source mtime after d 09:15); '-' when not checked."""
    p = ST / f"raw/qdsnap_{d}.tsv"
    if not p.exists():
        return "-"
    rs = [ln.split("\t") for ln in p.read_text().splitlines()[1:] if ln]
    if any(r[5] != "NOSNAP" for r in rs):
        return f"{sum(r[5] == 'REWRITTEN' for r in rs)} rewr"
    return f"{sum(r[4] == '1' for r in rs)} by mtime"


def g1(rows, days, since=None):
    """One row per day that has any output: where each front stands. Letters: E exact, e near, F fail, w waiting, - not run.
    since: days before it are not rows but one summary line (count, range, which fronts have output)."""
    mf = month_fit()
    body = []
    early = []
    for d in reversed(days):
        r = rows[d]
        if not any(f in r for f in ("min1", "layer1", "alpha")) and r.get("market", {}).get("datayes") != "ready":
            continue
        if since and d < since:
            early.append(d)
            continue
        mk = r.get("market", {})
        market = (mk.get("build", "?") if mk.get("datayes") == "ready" else "w") + ("+xtp" if mk.get("xtp") == "ready" else "")
        m1 = {"exact": "E", "rounding": "e", "diff": "F"}.get(r.get("min1", {}).get("verdict"), "-")
        sm = r.get("samplerR", {})
        samp = ("ours" if sm.get("ours_raw") == "yes" else "-") + "/" + (sm.get("pm_tables", "-") if sm.get("pm_tables") not in (None, "-") else "noPM")
        l1 = r.get("layer1", {})
        seed = ("n" if l1.get("our_seed", "").startswith("prev") else "z" if l1 else "-") + "/" + ("prev" if d >= REGIME_DAY else "zero")
        lay = f"E{l1.get('exact', '?')} e{l1.get('ema', '?')} c{l1.get('count', '?')} F{l1.get('fail', '?')} {l1.get('rings', 'dy')}" if l1 else "-"
        al = r.get("alpha", {})
        alpha = f"{al['pearson'][:5]} ({al.get('build', '?')})" if al else ("w" if "state" in al else "-")
        model = f"tk5m/{d[:6]} = fit {mf[d[:6]]}" if d[:6] in mf else "-"
        body.append([d, market, m1, samp, late_sod(d), seed, lay, "pending", alpha, model, "pending (G6)"])
    tail = []
    if early:
        fr = [f for f in ("market", "min1", "samplerR", "layer1", "alpha") if any(f in rows[d] for d in early)]
        tail = [f"Days before {since}: {len(early)} ({early[-1]}..{early[0]}), not listed; fronts with output: {', '.join(fr)}. "
                "Every day is in STATUS_GEN.md on 22.", ""]
    return ["### G1 Days", "",
            "One row per day with any output, newest first. market = lake build (v2m / v2u; w = waiting); min1 = ours vs PM 1-min bars; "
            "sampler-in = our raw samplerR / PM's tables; late sod = QD start-of-day inputs (hstats sod + seed .jz) replaced on 224 "
            "after QD started (N rewr: md5 differs from the 09:20 copy in pm_ref/224/qd_inputs; N by mtime: no copy, source mtime "
            "after 09:15); seed = our replay seed (n prev-day 224 .jz, z day keys zeroed) / QD's regime; "
            "layer1 = end-of-day .jz family counts, then the rings the replay ran on (xtp = XTP lake for trades / orders AND snapshots, "
            "receive stamps floored to 1 ms, QD's own source; dy = DataYes lake, used when the XTP day is not ready); "
            "alpha = pearson of exec replay vs 224 SIG (QD plugin build); model = month folder "
            "and the fit it carries.", ""] + table(
        ["day", "market", "min1", "sampler-in", "late sod", "seed", "layer1", "engine-209", "alpha", "model", "strategy"], body) + [""] + tail


def ascii_text(body):
    return "\n".join(body).encode("ascii", "replace").decode() + "\n"


G1_SINCE = "20261008"  # first day with a layer1 or alpha grade; docs/STATUS.md lists days from here


def write_gen(rows=None, days=None, g1_only=False, since=G1_SINCE):
    """STATUS_G1.md = the G1 days table from `since` (no timestamp: its md5 changes only when a row does); it is what
    docs/STATUS.md section 7 carries. STATUS_GEN.md = G1 (every day) + G2 + G4 + G5, stays on 22 (skipped with --g1-only)."""
    g1t = ascii_text(g1(rows, days, since) if rows is not None else [])
    (ST / "STATUS_G1.md").write_text(g1t)
    if not g1_only:
        text = ascii_text(["## Generated " + f"{datetime.now():%Y-%m-%d %H:%M}", ""] + (g1(rows, days) if rows is not None else [])
                          + g2() + g4() + g5())
        (ST / "STATUS_GEN.md").write_text(text)
        print(f"GEN wrote {ST / 'STATUS_GEN.md'} ({len(text)} B)")
    if REPO_STATUS.exists():
        doc = REPO_STATUS.read_text()
        a, b = doc.find(GEN_BEGIN), doc.find(GEN_END)
        if a >= 0 and b > a:
            REPO_STATUS.write_text(doc[: a + len(GEN_BEGIN)] + "\n" + g1t + doc[b:])
    print(f"G1 wrote {ST / 'STATUS_G1.md'} ({len(g1t)} B, md5 {hashlib.md5(g1t.encode()).hexdigest()})")


if __name__ == "__main__":
    args = sys.argv[1:]
    since = next((a.split("=", 1)[1] for a in args if a.startswith("--g1-since=")), G1_SINCE)
    write_gen(*main(), g1_only="--g1-only" in args, since=since)
