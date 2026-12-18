"""Backs: docs/specs/SAMPLERS.md ZZWA (whole-book ask / bid qty read at L + d ms). l3bk2 with qty totals, ZZWA rows; writes
/work/gt79x/E/c/l3bk/<D>_wa.parquet with aq / bq at the snapshot read and qa_<d> / qb_<d> (+ all-price qa0_<d>) at receive <= L + d ms.
L3 book replay with tickaudit's rules (tickaudit/book/CrossCheck.cpp, d3c9fdf): SZ own-best 'U' rests at its own-side
best at arrival (Price field ignored), market orders float until their first fill, price cage (continuous trading:
orders beyond max(102 %, +10 ticks) of the buy ref / min(98 %, -10 ticks) of the sell ref are held, promoted when the refs
move; a fill referencing a held order puts it in the book). Book read at the last snapshot's arrival before L + 22 ms.
usage: l3bk2.py <D> <cage 0|1>. Writes /work/gt79x/E/c/l3bk/<D>_r<cage>.parquet."""
import os, sys, heapq, duckdb, numpy as np, polars as pl
import multiprocessing as mp
R = "/work/pm_ref/23/scs_hstats_r/HS300"; X = "/work/tickaudit_lake_xtp/merged"; D = sys.argv[1]; CAGE = int(sys.argv[2]); O = "/work/gt79x/E/c/l3bk"; HOOK = None; HOOK2 = None

class Side:
    def __init__(s, buy): s.buy = buy; s.lv = {}; s.h = []; s.cnt = 0; s.pq = 0; s.qt = 0; s.qa = 0
    def add(s, p, q):
        L = s.lv.get(p)
        s.cnt += 1; s.pq += p * q if p > 0 else 0; s.qt += q if p > 0 else 0; s.qa += q
        if L is None: s.lv[p] = [q, 1]; heapq.heappush(s.h, -p if s.buy else p)
        else: L[0] += q; L[1] += 1
    def reduce(s, p, q, gone):
        L = s.lv[p]; L[0] -= q; s.pq -= p * q if p > 0 else 0; s.qt -= q if p > 0 else 0; s.qa -= q
        if gone: L[1] -= 1; s.cnt -= 1
        if L[1] <= 0: del s.lv[p]
    def best(s):
        while s.h:
            p = -s.h[0] if s.buy else s.h[0]
            if p in s.lv: return p
            heapq.heappop(s.h)
        return 0

def tod(ems): return (ems // 1000 + 8 * 3600) % 86400
def cont(ems): t = tod(ems); return 34200 <= t < 41400 or 46800 <= t < 53820
def pause(ems): t = tod(ems); return 41400 <= t < 46800

def work(sids):
    con = duckdb.connect(); con.sql("SET threads=2")
    srows = {}
    for f in ("ZZWA",):
        t = pl.read_parquet(f"{R}/{f}/{D}/sampler.parquet", columns=["sid", "rec_epoch"])
        for s_, r in zip(t["sid"].cast(pl.Int64).to_list(), (t["rec_epoch"] * 1000).round().cast(pl.Int64).to_list()): srows.setdefault(s_, set()).add(r)
    out = []
    for sid in sids:
        n_before = len(out)
        sz = sid < 600000; tick = 100 if sz else 10; PS, QS = (1e-4, 1e-2) if sz else (1e-3, 1e-3)
        if sz:
            ev = con.sql(f"""SELECT applSeqNum seq, first_local_ns // 1000 lus, transactTimeNs // 1000000 ems, 0 k, CASE side WHEN '1' THEN 1 WHEN '2' THEN 2 ELSE 0 END sd, price px, orderQty q,
                    applSeqNum k1, 0 k2, CASE ordType WHEN '1' THEN 1 WHEN 'U' THEN 2 ELSE 0 END ot FROM '{X}/XSHE/szse_order/day={D}/data.parquet' WHERE securityId = {sid}
                UNION ALL SELECT applSeqNum, first_local_ns // 1000, transactTimeNs // 1000000, CASE WHEN execType = 'F' THEN 1 ELSE 2 END, 0, lastPx, lastQty, bidApplSeqNum, offerApplSeqNum, 0
                FROM '{X}/XSHE/szse_trade/day={D}/data.parquet' WHERE securityId = {sid} ORDER BY seq""").fetchnumpy()
            snap = "XSHE/szse_snap"
        else:
            ev = con.sql(f"""SELECT bizIndex seq, first_local_ns // 1000 lus, tickTimeNs // 1000000 ems, CASE type WHEN 'A' THEN 0 WHEN 'T' THEN 1 ELSE 2 END k,
                CASE flag WHEN 'B' THEN 1 WHEN 'S' THEN 2 ELSE 0 END sd, price px, qty q, coalesce(buyOrderNo, 0) k1, coalesce(sellOrderNo, 0) k2, 0 ot
                FROM '{X}/XSHG/sse_tick/day={D}/data.parquet' WHERE securityId = {sid} AND type IN ('A', 'D', 'T') ORDER BY seq""").fetchnumpy()
            snap = "XSHG/sse_snap"
        n = len(ev["seq"]); lus = ev["lus"]
        cuts = sorted(srows.get(sid, ()))
        _sn = con.sql(f"SELECT first_local_ns // 1000 l, timeNs t, totalVolume v FROM '{X}/{snap}/day={D}/data.parquet' WHERE securityId = {sid} ORDER BY 1").fetchnumpy(); slus = _sn["l"]
        _t = _sn["t"]; _v = _sn["v"]
        newt = np.r_[True, _t[1:] > np.maximum.accumulate(_t)[:-1]] if len(_t) else np.array([], bool)
        newv = np.r_[True, _v[1:] != _v[:-1]] if len(_v) else np.array([], bool)
        dup = np.r_[False, (_t[1:] == _t[:-1])] if len(_t) else np.array([], bool)
        cc = np.array(cuts, dtype=np.int64) * 1000 + 22000
        j = np.searchsorted(slus, cc, side="left") - 1
        idx = np.searchsorted(lus, np.where(j >= 0, slus[np.maximum(j, 0)], -1), side="right")
        K, SD, PX, Q, K1, K2, OT, EMS = (ev[c] for c in ("k", "sd", "px", "q", "k1", "k2", "ot", "ems"))
        bid, ask = Side(True), Side(False); orders = {}; held = {1: [], 2: []}; st = {"last": 0, "rb": None, "rs": None}
        sideof = lambda buy: bid if buy else ask
        def buyref():
            return ask.best() or bid.best() or st["last"]
        def sellref():
            return bid.best() or ask.best() or st["last"]
        def outside(buy, p):
            if p <= 0: return False
            ref = buyref() if buy else sellref()
            if ref <= 0: return False
            return (p * 100 > ref * 102 and p > ref + 10 * tick) if buy else (p * 100 < ref * 98 and p < ref - 10 * tick)
        def add_order(key, p, q, buy, inb, floating, cagenow):
            o = {"p": p, "r": q, "buy": buy, "in": inb, "fl": floating, "held": False}
            if CAGE and inb and cagenow and outside(buy, p): o["in"] = False; o["held"] = True
            if key in orders: return
            orders[key] = o
            if o["held"]: held[1 if buy else 2].append(key)
            elif o["in"]: sideof(buy).add(p, q)
        def enter(o): o["held"] = False; o["in"] = True; sideof(o["buy"]).add(o["p"], o["r"])
        def ensure(key):
            o = orders.get(key)
            if o is not None and o["held"]: enter(o)
        def promote():
            if not held[1] and not held[2]: return
            rb, rs = buyref(), sellref()
            if rb == st["rb"] and rs == st["rs"]: return
            st["rb"], st["rs"] = rb, rs
            for sd in (1, 2):
                keep = []
                for key in held[sd]:
                    o = orders.get(key)
                    if o is None or not o["held"]: continue
                    if outside(o["buy"], o["p"]): keep.append(key); continue
                    enter(o)
                held[sd] = keep
        def remove(key):
            o = orders.pop(key, None)
            if o is not None and o["in"]: sideof(o["buy"]).reduce(o["p"], o["r"], True)
        def fill(key, px, qty):
            o = orders.get(key)
            if o is None: return
            q = min(qty, o["r"]); sb = sideof(o["buy"])
            if o["in"]:
                if o["fl"] and o["p"] != px:
                    sb.reduce(o["p"], o["r"], True); o["r"] -= q; o["p"] = px
                    if o["r"] > 0: sb.add(px, o["r"])
                    else: o["in"] = False
                else:
                    o["r"] -= q; sb.reduce(o["p"], q, o["r"] == 0)
            else:
                o["r"] -= q
                if o["fl"] and o["r"] > 0: o["p"] = px; o["in"] = True; sb.add(px, o["r"])
            if o["r"] <= 0: orders.pop(key, None)
        def read(L):
            rec = {"sid": sid, "L": L, "last": st["last"] * PS}
            for sb, nm in ((bid, "b"), (ask, "a")):
                ps = sorted((p for p in sb.lv if p > 0), reverse=sb.buy)
                acc = 0.0; q = 0; c = 0
                acc6 = 0.0; acc6f = 0.0
                for p in ps:
                    v = sb.lv[p]; acc += (p * PS) * (v[0] * QS); q += v[0]; c += v[1]
                    sh = v[0] * QS; acc6 += (p * PS) * float(f"{sh:.6g}"); acc6f += (p * PS) * float(np.float32(sh))
                rec[nm + "pq6"] = acc6; rec[nm + "pqf32"] = acc6f
                rec[nm + "pq"] = acc; rec[nm + "q"] = q * QS; rec[nm + "n"] = c; rec[nm + "lv"] = len(ps); rec[nm + "best"] = (ps[0] * PS) if ps else 0.0
                hk = [orders[k] for k in held[1 if sb.buy else 2] if k in orders and orders[k]["held"]]
                rec[nm + "nh"] = len(hk); rec[nm + "pqh"] = sum((o["p"] * PS) * (o["r"] * QS) for o in hk)
            return rec
        sidx = np.searchsorted(lus, slus, side="right"); SC = np.zeros(len(slus)); si = 0; CNT = np.zeros(n + 1, dtype=np.int64); QA = np.zeros(n + 1); QB = np.zeros(n + 1); QA0 = np.zeros(n + 1); QB0 = np.zeros(n + 1); PQA = np.zeros(n + 1); PQB = np.zeros(n + 1)
        ev_s = {"925": [0.0, 0], "930": [0.0, 0]}; first_rows = []
        ei = 0; sems_o = np.array([]); so_ = np.array([])
        if HOOK2 is not None:
            se = con.sql(f"SELECT timeNs // 1000000 e FROM '{X}/{snap}/day={D}/data.parquet' WHERE securityId = {sid} ORDER BY first_local_ns").fetchnumpy()["e"]
            so_ = np.argsort(se, kind="stable"); sems_o = se[so_]
        ci = 0
        for i in range(n + 1):
            if HOOK2 is not None:
                while ei < len(sems_o) and (i == n or sems_o[ei] < int(EMS[i])): HOOK2(sid, int(so_[ei]), bid, ask, orders, held, i); ei += 1
            QA[i] = ask.qt * QS; QB[i] = bid.qt * QS; QA0[i] = ask.qa * QS; QB0[i] = bid.qa * QS
            CNT[i] = bid.cnt; PQA[i] = ask.pq * PS * QS; PQB[i] = bid.pq * PS * QS
            while si < len(slus) and sidx[si] == i:
                SC[si] = bid.cnt + 0.0
                if HOOK is not None: HOOK(sid, si, bid, ask, orders, held, i)
                si += 1
            while ci < len(cuts) and idx[ci] == i:
                r = read(cuts[ci]); r["j"] = int(j[ci]); r["i"] = i; r["ev925"] = ev_s["925"][0] / max(ev_s["925"][1], 1); r["ev930"] = ev_s["930"][0] / max(ev_s["930"][1], 1); out.append(r); ci += 1
            if i < n:
                t_ = tod(int(EMS[i]))
                if t_ >= 33900: ev_s["925"][0] += bid.cnt; ev_s["925"][1] += 1
                if t_ >= 34200: ev_s["930"][0] += bid.cnt; ev_s["930"][1] += 1
            if i == n: break
            k = K[i]; em = int(EMS[i]); c_ = cont(em)
            if sz:
                if k == 0:
                    if SD[i] in (1, 2):
                        buy = SD[i] == 1; p = int(PX[i]); ot = OT[i]
                        if ot == 0: add_order(int(K1[i]), p, int(Q[i]), buy, p > 0, False, c_ or pause(em))
                        elif ot == 2: bp = sideof(buy).best(); add_order(int(K1[i]), bp, int(Q[i]), buy, bp > 0, False, c_ or pause(em))
                        else: add_order(int(K1[i]), p, int(Q[i]), buy, False, True, c_ or pause(em))
                elif k == 2:
                    remove(int(K1[i]) if K1[i] != 0 else int(K2[i]))
                else:
                    bk, sk = int(K1[i]), int(K2[i]); ensure(bk); ensure(sk)
                    fill(bk, int(PX[i]), int(Q[i])); fill(sk, int(PX[i]), int(Q[i])); st["last"] = int(PX[i])
            else:
                if k == 0:
                    if SD[i] in (1, 2):
                        buy = SD[i] == 1; p = int(PX[i])
                        add_order(int(K1[i] if buy else K2[i]), p, int(Q[i]), buy, p > 0, False, c_ or pause(em))
                elif k == 2:
                    remove(int(K2[i]) if SD[i] == 2 else int(K1[i]))
                else:
                    bk, sk = int(K1[i]), int(K2[i]); ensure(bk); ensure(sk)
                    fill(bk, int(PX[i]), int(Q[i])); fill(sk, int(PX[i]), int(Q[i])); st["last"] = int(PX[i])
            if c_: promote()
        st_ = (slus // 1000000 + 8 * 3600) % 86400
        for r in out[n_before:]:
            for d_ in (-22, 0, 10, 22, 30, 50, 100, 1000):
                ix = int(np.searchsorted(lus, r["L"] * 1000 + d_ * 1000, side="right")) if n else 0
                r[f"qa_{d_}"] = float(QA[ix]); r[f"qb_{d_}"] = float(QB[ix]); r[f"qa0_{d_}"] = float(QA0[ix]); r[f"qb0_{d_}"] = float(QB0[ix])
            jj = r.pop("j"); i0 = r.pop("i"); lo = max(0, i0 - 300); hi = min(n, i0 + 300)
            r["wc"] = CNT[lo:hi + 1].tolist(); r["wa"] = PQA[lo:hi + 1].tolist(); r["wb"] = PQB[lo:hi + 1].tolist(); r["sl"] = int(slus[jj]) - r["L"] * 1000 if jj >= 0 else None; r["sl_prev"] = int(slus[jj - 1]) - r["L"] * 1000 if jj >= 1 else None
            r["sl_next"] = int(slus[jj + 1]) - r["L"] * 1000 if 0 <= jj + 1 < len(slus) else None
            for nm_, msk in (("sl_newt", newt), ("sl_newv", newv)):
                ii = np.nonzero(msk[: jj + 1])[0] if jj >= 0 else []
                r[nm_] = int(slus[ii[-1]]) - r["L"] * 1000 if len(ii) else None
            r["sdup"] = bool(dup[jj]) if jj >= 0 else None; r["w0"] = lo - i0; r["wl"] = (lus[max(0, lo - 1):hi + 1] - r["L"] * 1000).tolist() if n else []; r["wlo"] = lo
            for nm, m_ in (("s0", st_ >= 0), ("s925", st_ >= 33900), ("s930", st_ >= 34200), ("s930nl", (st_ >= 34200) & ((st_ < 41400) | (st_ >= 46800))), ("s926", st_ >= 33960)):
                mm = m_[: jj + 1] if jj >= 0 else m_[:0]; v = SC[: jj + 1][mm]
                r["bn_" + nm] = float(v.sum() / len(v)) if len(v) else float("nan")
    return out

if __name__ == "__main__":
    os.makedirs(O, exist_ok=True)
    sids = sorted({int(s) for f in ("ZZWA",) for s in pl.read_parquet(f"{R}/{f}/{D}/sampler.parquet", columns=["sid"])["sid"].to_list()})
    chunks = [sids[i::40] for i in range(40)]
    with mp.get_context("spawn").Pool(40) as p: res = p.map(work, chunks)
    df = pl.DataFrame([r for c in res for r in c]); df = df.drop([c for c in df.columns if c in ("wc", "wa", "wb", "wl")]); df.write_parquet(f"{O}/{D}_wa.parquet"); print(D, CAGE, df.shape, flush=True)
