"""Backs: docs/specs/SAMPLERS.md ZZAL (first replay: summation order, bands, read point). Runs on 22 (XTP lake + SCS dailies under /work).
L3 book replay (XTP lake) per HS300 stock; read the book at each SCS ZZAL/ZZHL row's cut (last event received before
L + 22 ms). Writes /work/gt79x/E/c/l3bk/<D>.parquet: sid, L (ms), per side q / pq / n plain, zero-price (sentinel) q / n,
q / pq / n within +-10 % and +-2 % of the last trade price, best bid / ask, last price. Raw units: SZ px 1e-4 qty 1e-2,
SH px 1e-3 qty 1e-3 (amount = pq * 1e-6 on both)."""
import os, sys, duckdb, numpy as np, polars as pl
import multiprocessing as mp
R = "/work/pm_ref/23/scs_hstats_r/HS300"; X = "/work/tickaudit_lake_xtp/merged"; D = sys.argv[1]; MODE = sys.argv[2] if len(sys.argv) > 2 else "cut"; O = "/work/gt79x/E/c/l3bk"
NULL = -(2 ** 63)

def rows_for(sid):
    return sorted({int(round(r)) for f in ("ZZAL", "ZZHL") for r in pl.read_parquet(f"{R}/{f}/{D}/sampler.parquet").filter(pl.col("sid") == sid)["rec_epoch"] * 1000})

def work(sids):
    con = duckdb.connect(); con.sql("SET threads=2")
    out = []
    srows = {}
    for f in ("ZZAL", "ZZHL"):
        t = pl.read_parquet(f"{R}/{f}/{D}/sampler.parquet", columns=["sid", "rec_epoch"])
        for s, r in zip(t["sid"].cast(pl.Int64).to_list(), (t["rec_epoch"] * 1000).round().cast(pl.Int64).to_list()):
            srows.setdefault(s, set()).add(r)
    for sid in sids:
        n_before = len(out)
        if sid < 600000:
            ev = con.sql(f"""SELECT applSeqNum seq, first_local_ns // 1000 lus, transactTimeNs // 1000000 ems, 0 k, CASE WHEN side = '1' THEN 1 ELSE 2 END sd, price px, orderQty q, applSeqNum k1, 0 k2, CASE ordType WHEN '1' THEN 1 WHEN 'U' THEN 2 ELSE 0 END ot
                FROM '{X}/XSHE/szse_order/day={D}/data.parquet' WHERE securityId = {sid}
                UNION ALL SELECT applSeqNum, first_local_ns // 1000, transactTimeNs // 1000000, CASE WHEN execType = 'F' THEN 1 ELSE 2 END, 0, lastPx, lastQty, bidApplSeqNum, offerApplSeqNum, 0
                FROM '{X}/XSHE/szse_trade/day={D}/data.parquet' WHERE securityId = {sid} ORDER BY seq""").fetchnumpy()
        else:
            ev = con.sql(f"""SELECT bizIndex seq, first_local_ns // 1000 lus, tickTimeNs // 1000000 ems, CASE type WHEN 'A' THEN 0 WHEN 'T' THEN 1 ELSE 2 END k, CASE WHEN flag = 'B' THEN 1 WHEN flag = 'S' THEN 2 ELSE 0 END sd,
                price px, qty q, coalesce(buyOrderNo, 0) k1, coalesce(sellOrderNo, 0) k2, 0 ot FROM '{X}/XSHG/sse_tick/day={D}/data.parquet' WHERE securityId = {sid} AND type IN ('A', 'D', 'T') ORDER BY seq""").fetchnumpy()
        n = len(ev["seq"]); lus = ev["lus"]
        cuts = sorted(srows.get(sid, ()))
        st = "XSHE/szse_snap" if sid < 600000 else "XSHG/sse_snap"
        slus = con.sql(f"SELECT first_local_ns // 1000 l FROM '{X}/{st}/day={D}/data.parquet' WHERE securityId = {sid} ORDER BY 1").fetchnumpy()["l"]
        cc = np.array(cuts, dtype=np.int64) * 1000 + 22000
        if MODE == "snap":
            j = np.searchsorted(slus, cc, side="left") - 1
            t = np.where(j >= 0, slus[np.maximum(j, 0)], -1)
            idx = np.searchsorted(lus, t, side="right")  # events received at or before the last snapshot's receive time
        else:
            idx = np.searchsorted(lus, cc, side="left")
        orders = {}; lv = ({}, {}, {})  # side 1 bid, 2 ask: price -> [qty, count]
        TA = np.zeros(n + 1); TB = np.zeros(n + 1); ta = tb = 0.0; EM = (ev['seq'] * 0).astype(np.int64)
        meta = {}; EMS = ev['ems']
        last = 0; ci = 0; K, SD, PX, Q, K1, K2, OT = ev["k"], ev["sd"], ev["px"], ev["q"], ev["k1"], ev["k2"], ev["ot"]
        PS, QS = (1e-4, 1e-2) if sid < 600000 else (1e-3, 1e-3)
        def rm(key, qty):
            o = orders.get(key)
            if o is None: return
            nonlocal ta, tb
            p, s, r = o; d = min(qty, r) if qty > 0 else r
            if p > 0:
                if s == 2: ta -= p * d
                else: tb -= p * d
            L = lv[s][p]; L[0] -= d
            if r - d <= 0: L[1] -= 1; del orders[key]
            else: o[2] = r - d
            if L[1] <= 0 and L[0] <= 0: del lv[s][p]
        def read(L):
            rec = {"sid": sid, "L": L, "last": last, "i": i}
            for s, nm in ((1, "b"), (2, "a")):
                lvs = lv[s]; ps = np.fromiter(lvs.keys(), dtype=np.float64, count=len(lvs)); qa = np.array([v[0] for v in lvs.values()], dtype=np.float64); na = np.array([v[1] for v in lvs.values()], dtype=np.float64)
                z = ps == 0; nz = ~z
                rec[nm + "q"] = qa[nz].sum(); rec[nm + "pq"] = (ps[nz] * qa[nz]).sum(); rec[nm + "n"] = na[nz].sum(); rec[nm + "q0"] = qa[z].sum(); rec[nm + "n0"] = na[z].sum()
                for tag, w in (("10", .10), ("02", .02)):
                    m = nz & (np.abs(ps - last) <= w * last) if last else nz & False
                    rec[nm + "q" + tag] = qa[m].sum(); rec[nm + "pq" + tag] = (ps[m] * qa[m]).sum(); rec[nm + "n" + tag] = na[m].sum()
                rec[nm + "best"] = (ps[nz].max() if s == 1 else ps[nz].min()) if nz.any() else 0
                o = np.argsort(-ps if s == 1 else ps, kind="stable"); o = o[nz[o]]
                f = (ps[o] * PS) * (qa[o] * QS)
                rec[nm + "pq_lvb"] = float(np.cumsum(f)[-1]) if len(f) else 0.0; rec[nm + "pq_lvw"] = float(np.cumsum(f[::-1])[-1]) if len(f) else 0.0
                for t in (5, 10): rec[nm + f"n_top{t}"] = float(na[o[:t]].sum()); rec[nm + f"q_top{t}"] = float(qa[o[:t]].sum())
                rec[nm + "lv"] = int(len(o))
                acc = 0.0
                for pp, ss, rr in orders.values():
                    if ss == s and pp > 0: acc += (pp * PS) * (rr * QS)
                rec[nm + "pq_ord"] = acc
                cu = ca = cp = 0
                for kk, (pp, ss, rr) in orders.items():
                    if ss != s or pp <= 0 or rr <= 0: continue
                    q0, et = meta.get(kk, (rr, 0))
                    if rr == q0: cu += 1
                    else: cp += 1
                    if (et // 1000 + 8 * 3600) % 86400 < 9 * 3600 + 25 * 60 + 30: ca += 1
                rec[nm + "n_untouched"] = cu; rec[nm + "n_partial"] = cp; rec[nm + "n_auct"] = ca; rec[nm + "n_cont"] = cu + cp - ca
            return rec
        for i in range(n + 1):
            TA[i] = ta; TB[i] = tb  # state after events [0, i)
            while ci < len(cuts) and idx[ci] == i:
                out.append(read(cuts[ci])); ci += 1
            if i == n: break
            k = K[i]
            if False: pass
            if k == 0:
                key = int(K1[i]) if sid < 600000 else int(K1[i] if SD[i] == 1 else K2[i])
                if key <= 0 or Q[i] <= 0: continue
                p = float(PX[i]); s = int(SD[i])
                if OT[i] == 2 and p <= 0:  # SZ own-best: best price on its own side at entry, cancelled if that side is empty
                    own = [x for x in lv[s] if x > 0]
                    if not own: continue
                    p = max(own) if s == 1 else min(own)
                orders[key] = [p, s, int(Q[i])]; meta[key] = (int(Q[i]), int(EMS[i]))
                L = lv[s].setdefault(p, [0, 0]); L[0] += int(Q[i]); L[1] += 1
                if p > 0:
                    if s == 2: ta += p * int(Q[i])
                    else: tb += p * int(Q[i])
            elif k == 1:
                last = float(PX[i])
                for key in (int(K1[i]), int(K2[i])):
                    if key > 0: rm(key, int(Q[i]))
            else:
                if sid < 600000:
                    key = int(K1[i]) if K1[i] > 0 else int(K2[i])
                else:
                    key = int(K1[i] if SD[i] == 1 else K2[i])
                if key > 0: rm(key, int(Q[i]))
        ems = ev["ems"]
        for r in out[n_before:]:
            i0 = r["i"]; lo = max(0, i0 - 200); hi = min(n, i0 + 30)
            r["wa"] = TA[lo:hi + 1].tolist(); r["wb"] = TB[lo:hi + 1].tolist(); r["w0"] = lo - i0
            r["wems"] = ems[max(0, lo - 1):hi].tolist() if n else []; r["wl"] = lus[max(0, lo - 1):hi + 1].tolist() if n else []; r["i0"] = lo
    return out

if __name__ == "__main__":
    os.makedirs(O, exist_ok=True)
    sids = sorted({int(s) for f in ("ZZAL", "ZZHL") for s in pl.read_parquet(f"{R}/{f}/{D}/sampler.parquet", columns=["sid"])["sid"].to_list()})
    chunks = [sids[i::40] for i in range(40)]
    with mp.get_context("spawn").Pool(40) as p: res = p.map(work, chunks)
    df = pl.DataFrame([r for c in res for r in c]); df.write_parquet(f"{O}/{D}{'_snap' if MODE == 'snap' else ''}.parquet"); print(D, df.shape, flush=True)
