# run_s decision core -- cts::sol::Alg (read from PM's 2026-12-04 build)

The function-by-function read of PM's run_s decision code, the base of the rewrite in sht-demo
`chrono/cpp/strategy_plugins/run_s/`. Structure and expressions only; no config values. Offsets are relative to `Alg*`
(hex). Member names come from the log format strings and the call signatures. Each section says whether the function is
read in full.

## 1. Alg::onInnerMsg -- read in full (667 instructions, source alg.cpp)

`bool Alg::onInnerMsg(sBook* book, ExtraInfo* info, double hs, double mp, double x3)`; returns true on every path.

### Members
- ints: [0] aIdx, [18] sid, [1c] sidIdx. No vtable.
- [10] W, the owner: W[80] vector<double> (alpha by sidIdx), W[118] Estitp*, W[140] the position object (virtual),
  W[e8] end time, W[f8] now.
- doubles: [48] vr, [50] c50, [58] poscst, [70] c70, [78] L, [80] c80, [88] T (ramp start), [90] asf.
- [a0] bool: the quantity-clamp switch.
- written here: [a8] tp, [b0] executp (also read), [b8] the alpha at the last send, [c0] the alpha at the last call that
  did not send, [c8] EMS*, [d0] the book.
- ExtraInfo: [0] is_alpha (bool), [4] seq, [8] enqueueTs, [10] popTs, [18] getOrderTs (written here), [58] the time fed
  to the EMS.
- The position object's virtual slots: slot 2 (sid, aIdx) -> (pos, pp_); slot 5 (sid, aIdx) -> int asq; slot 6
  (order*, aIdx) -> bool, the hand-on where the order leaves.
- order: [8] qty (int64), [40] aIdx, [48] fa, [50] seq.

### Body, in order
1. Log "Alg::onInnerMsg seq in message {}" <- info.seq.
2. Inputs: A = W[80][sidIdx]; [d0] = book; fa = GAlpha(sid, A); emsOurVol = EMS([c8])->Calc(info[58])[0];
   T = [88]; emsMktVol = GMktVolPool(sidIdx)->GEeMktVol(aIdx).
3. If is_alpha: log "sidIdx = {}, aIdx = {}, fa = {}, info->is_alpha = {}, emsOurVol = {}, emsMktVol = {}" <- sidIdx,
   aIdx, fa, is_alpha, emsOurVol, emsMktVol.
4. Participation gate. winsdQty = 0. If emsMktVol == 0: return. If not (emsOurVol / emsMktVol < 0.15): return.
   winsdQty = (0.15 * emsMktVol - emsOurVol) / 0.85 (multiply, subtract, divide).
5. Position. asf = [90]. (pos, pp_) = slot2(sid, aIdx); cpos = pp_ + pos. asq = (double) slot5(sid, aIdx). If asq < 0:
   return.
6. Estitp::SyncP(W[118], aIdx, sid, cpos). If not OVld(sidIdx): return.
7. Time gate. tp = 0; now = W[f8]; end = W[e8]. If now > end - 60: tp stays 0 and step 8 is skipped.
8. Otherwise: vpen = GVpen(now); tp = GTp(mp, fa, vpen, vr, poscst, cpos, asq, hs). If is_alpha: log "mp: {}, fa: {},
   vpen: {}, vr: {}, poscst: {}, cpos: {}, asq: {}, hs: {}" <- the same eight.
9. Target. [a8] = tp; Estitp::Calc(W[118], aIdx, sid, tp); nmv = MktVs(W[118][88])->GetNMV(aIdx). If |tp - cpos| > 1e-6:
   cFtp(tp, cpos, nmv, [70], aIdx, sidIdx, now); else executp = cpos.
10. liid: 3 if (x3 > L and pos < 0) or (x3 < -L and pos > 0), L = [78]; else 2 if now > end - 30; else 1 if now >
    end - 60; else 0.
11. Send gate: if liid <= 0 and executp == cpos and now <= T: return (no order is built).
12. lthr = 0; if now > T: frac = (now - T) / (end - T); lthr = 0 * (1 - frac) + (-frac) * ([80] + [50]), evaluated as
    s = [80] + [50]; m = (-frac) * s; z = 0 * (1 - frac); lthr = z + m.
13. order = cOrd(aIdx, sid, fa, pos, pp_, executp, asq, lthr, hs, liid, winsdQty, asf).
14. If is_alpha: log "aIdx = {}, sid = {}, fa = {}, pos = {}, pp_ = {}, this->executp = {}, asq = {}, lthr = {}, hs =
    {}, liid = {}, winsdQty = {}, asf = {}" <- in that order, then "order is nullptr : {}".
15. Quantity clamp: if order and [a0]: qty <= 199 -> no order; qty > 100000 -> qty = 100000.
16. No order: return.
17. Hand-on: info.getOrderTs = now in ns; order.aIdx = aIdx; order.fa = fa; if not is_alpha: log error "info->is_alpha
    is false but order is not nullptr! CHECK Alg::OnInnerMsg"; order.seq = info.seq; ok = slot6(order, aIdx).
    ok: (pos2, pp2) = slot2(sid, aIdx); SyncP(W[118], aIdx, sid, pos2 + pp2); EMS([c8])->Update(info[58], (double)
    order.qty); [b8] = A. Not ok: [c0] = A.
18. Log "Alg::onInnerMsg seq={}, sid={}, enqueueTs={}, popTs={}, getOrderTs={}, afterPoTs={}"; return.

### What this settles
- lthr is a ramp in TIME: 0 until T, then linear to -([80] + [50]) at the end of the session. The half spread does not
  enter it; hs goes only into GTp and cOrd.
- The send gate is three things: step 11 (state 0, the executable target equal to the current position, before T), cOrd
  returning no order, and the clamp of step 15 (under 200 shares).
- winsdQty exists only past the 15 % check; the exits of steps 4-6 come before the decision log lines, so a logged row has
  already passed them.
- In the last 60 s the target is 0 and GTp is not called; liid 1 / 2 are the last 60 / 30 s, liid 3 is a position against
  a move x3 beyond L.
- The constants of this function are 0.15, 0.85, 60, 30, 1e-6, 1 and a sign mask. No fitted coefficient of the earlier
  research (docs/RUN_S.md section 3) is in it.

## 2. To read
Alg's constructor (which config key fills [48] [50] [58] [70] [78] [80] [88] [90] [a0]), GVpen, GAlpha, OVld, GTp, cFtp,
cOrd (671 instructions, the order builder); then the inputs' definitions: Estitp::Calc / SyncP, EMS::Calc / Update,
MktVolPool::GEeMktVol, MktVs::GetNMV; then who calls onInnerMsg and with what hs, mp, x3.
