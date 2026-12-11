# run_s decision core -- cts::sol::Alg and what drives it (PM's 2026-12-04 build)

The decision, sizing and order-bookkeeping code of PM's run_s plugin, read function by function from the unstripped
2026-12-04 build of libcatchRun.so. It is the base of `size_mode: "pm"` in sht-demo
`chrono/cpp/strategy_plugins/run_s/` (alg.hpp = sections 1-7, 19-20; live_es.hpp = sections 11-18; run_s.cpp = sections
6, 21). Structure and expressions only; no config values. Offsets are hex, relative to `Alg*` unless another object is
named. Member names come from the log format strings and the call signatures. Every function below was read in full
unless section 8 lists it. Section numbers are cited from code comments and other docs: do not renumber.

Overview and data flow: docs/RUN_S.md. Builds and config keys: docs/specs/RUN_S_PLUGINS.md. Key -> code line:
docs/specs/PARAM_AUDIT_STRATEGY.md.

## 1. Alg::onInnerMsg (667 instructions, source alg.cpp)

`bool Alg::onInnerMsg(sBook* book, ExtraInfo* info, double hs, double mp, double x3)`; returns true on every path.

### Members
- ints: [0] aIdx, [18] sid, [1c] sidIdx. No vtable.
- [10] W, the owner (AlgW): W[80] vector<double>, per sidIdx the TIME of the stock's current book (msg[18], epoch
  seconds; "A" below); W[118] Estitp*; W[140] the position object (virtual; LiveEs, section 11); W[e8] end time; W[f8]
  now; W[188] the alpha sources, W[1a0] their weights.
- doubles: [48] vr, [50] c50, [58] poscst, [60] adur, [68] tqub (int64), [70] nmvcst, [78] L, [80] c80, [88] T (ramp
  start), [90] asf, [98] vpen. Writers: sections 2 and 7.
- bytes: [a0] the quantity-clamp switch (STAR), [a1] (ChiNext).
- written here: [a8] tp, [b0] executp (also read), [b8] A at the last order sent, [c0] A at the last refused hand-on,
  [c8] EMS*, [d0] the book. [d8] PosClzer*.
- ExtraInfo: [0] is_alpha (bool), [4] seq, [8] enqueueTs, [10] popTs, [18] getOrderTs (written here).
- The position object's virtual slots: slot 2 (sid, aIdx) -> (pos, pp_); slot 5 (sid, aIdx) -> int asq; slot 6
  (order*, aIdx) -> bool, the hand-on where the order leaves.
- order: [8] qty (int64), [40] aIdx, [48] fa, [50] seq.

### Body, in order
1. Log "Alg::onInnerMsg seq in message {}" <- info.seq.
2. Inputs: A = W[80][sidIdx]; [d0] = book; fa = GAlpha(sid, A); emsOurVol = EMS([c8])->Calc(book[58])[0] (the book's
   time, the same clock as the market-volume pool and W[80]); T = [88]; emsMktVol =
   GMktVolPool(sidIdx)->GEeMktVol(aIdx).
3. If is_alpha: log "sidIdx = {}, aIdx = {}, fa = {}, info->is_alpha = {}, emsOurVol = {}, emsMktVol = {}".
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
    is false but order is not nullptr! CHECK Alg::OnInnerMsg" (the order still goes out); order.seq = info.seq; ok =
    slot6(order, aIdx).
    ok: (pos2, pp2) = slot2(sid, aIdx); SyncP(W[118], aIdx, sid, pos2 + pp2); EMS([c8])->Update(book[58], (double)
    order.qty); [b8] = A. Not ok: [c0] = A.
18. Log "Alg::onInnerMsg seq={}, sid={}, enqueueTs={}, popTs={}, getOrderTs={}, afterPoTs={}"; return.

### What this settles
- lthr is a ramp in TIME: 0 until T, then linear to -([80] + [50]) = -(cr + msr / 2) at the end of the session. The
  half spread does not enter it; hs goes only into GTp and cOrd.
- The send gate is three things: step 11 (state 0, the executable target equal to the current position, before T), cOrd
  returning no order, and the clamp of step 15.
- winsdQty exists only past the 15 % check; the exits of steps 4-6 come before the decision log lines, so a logged row
  has already passed them.
- In the last 60 s the target is 0 and GTp is not called; liid 1 / 2 are the last 60 / 30 s, liid 3 is a position
  against a move x3 beyond L.
- The constants of this function are 0.15, 0.85, 60, 30, 1e-6, 1 and a sign mask. Nothing in it is a fitted
  coefficient.

## 2. Constructor and small functions

Constructor, key -> member: "tqub" -> [68] (int64), "nmvcst" -> [70], "asf" -> [90] (default 0), "vpen" -> [98],
"adur" -> [60], "rvts" -> [88] through TimeInt2SecSinceOpen (T, seconds since the open), [78] = the literal 0.09 (L).
Then: registers the market-volume window AEeMktVol(aIdx, 300); [c8] = new EMS({300}); [d8] = new PosClzer(vpen, T, end =
W[e8]). NOT set by the constructor (zeroed): [48] vr, [50], [58] poscst, [80], [a0], [a1]; their writers are in
section 7.

- roundBy(x, n) = floor(x / n) * n.
- onWins(q, px): q * px > 5000000 -> 5000000 / px, else q (a notional cap per order).
- oqWins(q): [a0] set: q < 200 -> 0, q > 90000 -> 90000, else q. Else [a1] set: q > 270000 -> 270000. Else q > 900000 ->
  900000.
- GVpen(now) = PosClzer([d8])->GVpen(now) (throws if the object is missing); section 20.
- OVld(sidIdx) = not (W[80][sidIdx] - [c0] < 0): the book is not older than the one of the last refused hand-on. A
  hand-on is refused only for an unknown stock (section 12).
- GAlpha(sid, unused): s = 0; for each registered alpha source k (W[188], weights W[1a0]): (v, t) = source k's value and
  time for sid; if adur > W[80][sidIdx] - t: s = weight_k * v + s. Returns s: the weighted sum of the alphas younger
  than adur (seconds) against the book's time.

## 3. GTp -- the target position

GTp(mp, fa, vpen, vr, poscst, cpos, asq, hs):

    a = hs / 1.5;  b = [80] / 1.5;  c = vr / 3
    r = 0
    if vr > 0:
        den = ((vpen + vpen) * c) * mp
        s = ((fa - a) - b) / den - cpos
        u = ((fa + a) + b) / den - cpos
        r = s if s > 0, else u if u < 0, else 0
    t = cpos + r;  clamp t to [-poscst, poscst]
    d = t - cpos
    m = asq - cpos if d > 0, else asq
    clamp d to [-m, m]
    return cpos + d

Reading: a no-trade band. The alpha less a cost (hs + cr) / 1.5, divided by a risk price 2 vpen (vr / 3) mp, gives a
desired position; the position moves only as far as the nearer edge of the band [u, s] asks, never past poscst, and by
at most asq (buys: asq - cpos).

## 4. cFtp -- the executable target

cFtp(tp, cpos, nmv, nmvcst): d = tp - cpos; bp, sp = Estitp's GBp(aIdx), GSp(aIdx); tot = bp + sp.
If d > 0: nmv > nmvcst -> d = 0; else if tot > nmvcst - nmv -> d = d * (((nmvcst - nmv) - sp) / bp).
executp = d + cpos. Only buys are scaled: nmvcst caps the book's net market value.

## 5. cOrd -- the order (671 instructions)

cOrd(aIdx, sid, fa, pos, pp_, executp, asq, lthr, hs, liid, winsdQty, asf); book = [d0]; ask, bid, their sizes asz, bsz,
mid from the book.

    fs = fa * asf
    if 0 > pp_ * fs: no order                      (a pending order against the signal)
    afs = |fs|;  p = pos + pp_
    if p > executp: winsdQty = min(winsdQty, asq)

    BUY(q):  q = oqWins(q); q = onWins(q, ask); q = min(q, asz); q = roundBy(q, 100);
             q > 0 -> order(buy, (long) q, price = ask), else no order
    SELL(q): the same with bid and bsz, price = bid

    liid 3:  r = mid / book[e8] - 1
             r < 0 and pos > 0:  pp_ > 0 -> no order;  SELL(min(max(0, p), asq))
             r > 0 and pos < 0:  pp_ < 0 -> no order;  BUY(max(0, -p))
             else no order
    liid 1, 2:
             p != 0 and 0 > p * fs:                 (the position is against the signal)
                 fs > 0:  BUY(0 if p * pos < 0 else -pos)
                 else:    SELL(min(0 if p * pos < 0 else pos, asq))
             else p != 0 and liid 2:                (flatten into the close)
                 p < 0:   BUY(-pos if pos < 0 else 0)
                 else:    SELL(min(pos if pos > 0 else 0, asq))
             else no order
    liid 0:  if not (afs >= ([80] + hs) + lthr): no order
             g = executp - p
             g = min(g, winsdQty) if g > 0, else -min(-g, winsdQty)
             fs > 0:  g > 0 -> BUY(g), else no order
             else:    g < 0 -> SELL(-g), else no order

Every order is at the far touch (buy at the ask, sell at the bid), no tick offset, at most the touch's size, a multiple
of 100. min / max are the library's (min(a, b) = b if b < a else a), in the argument order written.

asq is NOT a function of winsdQty: it is an int read from the position object (slot 5), the sellable quantity still
free (section 11). It caps a buy move at asq - cpos and a sell move at asq in GTp, and the sells in cOrd.

## 6. AlgW::onInnerMsg -- the caller (source w.cpp)

`bool AlgW::onInnerMsg(const FBB<SExt>* msg, ExtraInfo* info)`, once per book handed on by Engine::toAlg (section 21);
false on every early exit. Caller: AlgW::OnMsg.

1. exT = EpochToExTimeInt(msg[20]) (an HHMMSSmmm int). Log "seq in message".
2. Return (warn) if exT <= 92999999, or exT > sim_et, or 113000000 < exT <= 129999999 (lunch), or (sim_st > 0 and
   sim_st > exT). Return (warn) if the start-up is not complete.
3. sid = msg[10]; sidIdx from the map; book = the stock's sBook (created on first use).
4. If not book->Update(msg): return. If prod and not book->IsInTrading(): warn "book->IsInTrading() is false", return.
5. If book[c0] != 0: MktVolPool(sidIdx)->Update(book[58], book[c8]) (the market-volume window is fed here).
6. If book[58] - book[50] > 10 (epoch - srcEpoch, seconds): warn "book->epoch {} - book->srcEpoch {} > 10", return.
7. W[f0] = TimeInt2SecSinceMid(exT); W[f8] (now) = TimeInt2SecSinceOpen(exT). W[80][sidIdx] = msg[18] (the time A).
8. s = book.GS(); mid = book.GMid(); if s == 0 or mid == 0: return.
   hs = s / mid (GS is the HALF spread, section 19).  mp = mid.
   x3 = 0; if book[e8] != 0: x3 = mid / book[e8] - 1; if x3 is NaN, infinite or |x3| > 0.25: x3 = 0.
9. Estitp->HandleSpf(sid, mid). For each Alg of the stock: alg->onInnerMsg(book, info, hs, mp, x3).

x3 is the mid's move from the previous close book[e8] (the same expression as liid 3's r in cOrd, with the guard).

Times: sim_st, sim_et are HHMMSSmmm ints; end = TimeInt2SecSinceOpen(sim_et); now = TimeInt2SecSinceOpen(exT); T =
TimeInt2SecSinceOpen(rvts). The 60 / 30 of onInnerMsg are seconds on that clock, which has lunch removed (section 19).

## 7. Who writes the Alg members

| member | value | written by |
|---|---|---|
| [48] vr | GlobalConfig sid2vr[sid] | AlgW::loadDaily |
| [40] | roundBy(GlobalConfig sid2mb[sid], 10) | AlgW::loadDaily |
| [50] | 0.5 * GlobalConfig sid2msr[sid] | AlgW::loadDaily |
| [58] poscst | trunc(max(0, min(roundBy(5 * [40], 100), tqub))) when 5 * [40] is finite, else 0 | AlgW::setPosLimit |
| [80] | the config's `cr`, read once and stored into every Alg after its construction | AlgW::loadCfgs |
| [a0] | true for a stock whose code starts with 688 or 689 (STAR) | AlgW::describeSid |
| [a1] | true for a stock whose code starts with 30 (ChiNext), when [a0] is not set | AlgW::describeSid |

Consequences: the cost in GTp is (hs + cr) / 1.5; the state-0 test in cOrd is |fa asf| >= cr + hs + lthr; the threshold
ramps to -(cr + msr / 2); `tqub` is the cap of poscst (shares), not a daily traded-quantity cap. The two flags are the
board: on STAR stocks oqWins drops an order under 200 shares and caps it at 90000, and onInnerMsg's 199 / 100000 clamp
applies; on ChiNext the cap is 270000; elsewhere 900000 and no clamp. These are the only writers of the two bytes in the
library. AlgW::setInProd is an empty function in this build.

## 8. Open / not read

- Constructors of Estitp and MktVs; EpochToExTimeInt; NewOrder's OS / OT.
- GlobalConfig::Lmb / Lvr / Lmsr: which variable of the stats/sod file each reads (the values are identified, section
  10).
- The config keys behind `dur` (per alpha source, qAlpEngine) and Engine's aDur, against the Alg's adur (section 21).
- How runS maps the host's callbacks onto OnEOM / OnECM / OnFOM / OnFCM, and where sBook's IsInTrading byte is set.
- Branches no log row has exercised: section 9.
- The offline classes of the same build (sTrader, EE, eSys, pqAlpha, PLTr): docs/specs/RUN_S_PLUGINS.md section 7.
- Everything the later builds changed: docs/specs/RUN_S_PLUGINS.md section 6.

## 9. Checked against PM's own decision log (224, values kept on 97)

The log's lines 3 and 4 give a decision's inputs and results; the config's `cr` is not logged and is solved for.
- GTp, buy branch: 12 rows of one stock; the implied `cr` is the same on every row to 4e-16.
- GTp, sell branch: 10 rows; GTp with that `cr` equals the logged executp bit for bit. cFtp does not touch sells.
- Send or not: 20 rows (10 sells, 10 after the ramp time); the rule of sections 1 and 5 agrees with the logged
  "order is nullptr" on all 20 (3 sent, 17 not).
- cOrd end to end, the 3 orders sent: the side is the sign of executp - p; the price is the bid of the order's own book
  line; the quantity equals roundBy(onWins(oqWins(|g|), px), 100) with g = executp - p cut by min(winsdQty, asq), exactly.
- The first rows with lthr != 0 are at 13:00:03: the ramp starts at the afternoon open.
- GVpen (earlier day): the logged vpen is the config's value before rvts, the same for every stock each second, and
  follows the square-root ramp of section 20 on all 23 five-minute medians to 0.1 %.
- poscst (earlier day, 300 of 300 stocks): min(floor(5 mb / 100) 100, cap) with mb from that day's stats/sod.
- pos = holding - base on 99.9 % of logged decisions; cpos = pos + pp on all.

Not exercised by any row: GTp's clamps at +-poscst and by asq, cFtp's scaling, the touch-size cap, liid 1 / 2 / 3, the STAR clamp,
and the ramp's slope from a single stock (msr and the ramp are checked in section 10 instead).

## 10. The strategy's daily inputs are the factor side's ZZDS table (checked)

- vr: for every logged stock that is in the HS300 ZZDS table (11 stocks), the logged vr equals samplerS `vr` of the table
  dated D-1, bit for bit (the table dated D differs on 7 of them). So sid2vr = ZZDS samplerS vr of D-1.
- msr: [50] solved from 20 afternoon rows of one stock as -lthr (end - T) / (now - T) - cr gives 0.998 x (0.5 x ZZDS
  samplerS `msr` of D-1), within the jitter of the log's time stamp; no other ZZDS field is within orders of magnitude.
  So sid2msr = ZZDS samplerS msr of D-1.
- The ramp: lthr / (now - 13:00:00) is constant over the afternoon; T = rvts = the afternoon open, end = sim_et.
- These tables are 22-day medians of the daily values (docs/specs/STATIC_INPUTS.md).
- The file PM loads them from, and its date label: docs/specs/RUN_S_PLUGINS.md section 8.

Open: the stocks the strategy logs that are not in the HS300 table (where their vr / msr / mb come from); mb against
the ZZDS table (only vr and msr were compared).

## 11. The position object: cts::qlive::LiveEs (W[140])

- slot 5 GAsq(sid, aIdx): the int at the stock's index of the asq array; 0 for a stock not in the universe. aIdx unused.
- slot 2 GPpp(sid, aIdx): (pos, pp_) from two double arrays, under the object's mutex.
- The feed: runS::on_position(position_view) -> PosM -> LiveEs::OnPosM. From chrono's position_view: current.qty =
  yesterday_qty - base_qty, qty.avl = sellable_qty, reserve.qty = frozen_qty, target.qty = 0, open qty = 0.
- OnPosM: if reserve > 0, target, current and avl are each reduced by it (set to 0 when smaller). Then
  pos = current - target, pp_ += open, asq += avl -- on EVERY call: the branch is guarded by a per-stock bit that is
  never set (section 12), so a second position message for a stock would add its sellable quantity to asq again. chrono
  sends the position once per stock at start-up.

So at the start: pos = (yesterday - base) - frozen, pp_ = 0, asq = sellable - frozen. Afterwards they move only through
sections 13-16.

## 12. The hand-on: LiveEs::Po and dOrd

- Po(order, aIdx) (slot 6), under the mutex: returns false only for a sid that is not in the symbol map or not in the
  universe. Otherwise order.id = the next value of a per-LiveEs counter; children = dOrd(i, order); for each child: a
  missing child logs "Po not available"; else it logs the "Po nowTs" line and, if the child's qty is not 0, calls
  PlaceExOrd(i, order, child). Returns true.
- dOrd(i, order): always ONE child, a copy of the order (sid, qty, price, side, type, book time A, aIdx, seq) with id =
  order.id * 100 + 1. The child's qty would be zeroed if the stock's bit in the vector<bool> at [88] were set.
- That vector is sized by the constructor with every bit false, and nothing in the library ever writes a bit (no
  assignment through a bit reference anywhere in PM's code): the bit is a dead switch. So dOrd always passes the qty
  through, and Po places every order it is given for a known stock.
- onInnerMsg's "refused" branch ([c0] = A) happens only for an unknown stock.
- There is therefore NO one-order-per-stock guard at this level: what keeps a second order from going out while one is
  live is the decision itself (cOrd returns nothing when a pending quantity is against the signal; the target is measured
  on pos + pp_).

## 13. LiveEs::OnFOM -- an order is final without a cancel

Under the mutex: find the order's record by the exchange order id of the message (missing: a log line, return). q = the
record's quantity word ([18], int: the quantity SENT, which the fill handler does not reduce), k = its stock index, side
= the child order's side byte.
- buy: pp_[k] -= q.  sell: pp_[k] += q and asq[k] += q.
- erase the record.
pos is not touched; the message contributes only the id. The whole sent quantity is given back, so this leg fits an
order that never traded.

## 14. LiveEs::OnECM -- the exchange confirms a cancel

Message: sid, exchange order id, cq (cancelled quantity). The order's record: k (stock index), the child order, exSoQ
(quantity sent), exFq (quantity filled so far).
1. Under the mutex; a missing record logs and returns.
2. If exSoQ - exFq != cq (the cancel leaves a different remainder than our fills imply):
   - exSoQ - cq > exFq: an implied fill d = (exSoQ - cq) - exFq: the order's filled quantity += d; buy: pos += d,
     pp_ -= d; sell: pos -= d, pp_ += d (asq untouched); exFq = exSoQ - cq.
   - exSoQ - cq < exFq: log "OnECM exSoQ - Cq < exFq" and set cq = exSoQ - exFq.
3. The order's cancelled quantity += cq. buy: pp_ -= cq. sell: pp_ += cq and asq += cq.
4. Log and erase the record.
No time or state gate. A sell's shares come back to asq only for what was cancelled; filled shares do not (asq was
taken when the order was sent).

## 15. LiveEs::PlaceExOrd -- the order goes out

PlaceExOrd(k, o1 = the Alg order, o2 = its child):
1. qty = (int) child qty, px = child price, side = child side byte (1 = buy).
2. exOid = runS::place_order(wind symbol of the stock, qty, px, side type 1 buy / 2 sell, the Alg order's seq): the
   plugin's own order call into chrono; the return value is the order's id.
3. At send: buy: pp_ += qty. sell: pp_ -= qty and asq -= qty.
4. A record is stored under exOid: k, the Alg order's id and pointer, exSoQ = qty, exFq = 0, [30] ttl, [38] the order's
   time (the child's [20] = A), [40] a cancel-in-flight byte, [48] a cancel fail count.
No log line, no gate. With sections 13, 14 and 16 the bookkeeping closes: pp_ is the signed open quantity (+ buys,
- sells); asq is taken when a sell is sent and returned for what is cancelled or left at the end, never for what is
filled; pos moves on fills only.

## 16. LiveEs::OnEOM -- a fill

Message: sid, exchange order id, cumQty (CUMULATIVE filled quantity), fPrc (fill price), status.
1. Under the mutex; a missing record logs "is missing" and returns.
2. cumQty > exSoQ: log, and cumQty = exSoQ.
3. d = cumQty - exFq; exFq = cumQty. d <= 0: return (nothing else, not even the erase test).
4. The order's filled quantity += d, its last fill price = fPrc. Two more per-stock totals: filled quantity += d, filled
   notional += d * fPrc. buy: pos += d, pp_ -= d. sell: pos -= d, pp_ += d. asq untouched.
5. Erase the record when status is 3 ("F", filled) or 4 ("PTPC", partly traded and partly cancelled), or when
   exFq + exCq >= exSoQ; otherwise keep it.
The fill is taken from the CUMULATIVE quantity, so a repeated or late message adds nothing and a missed one is caught up
by the next. A status 3 / 4 message that brings no new quantity returns at step 3 and leaves the record in the map.

## 17. LiveEs::OnFCM -- a cancel failed

Under the mutex; a missing record logs and returns. Otherwise: in-flight ([40]) = 0; fail count ([48]) n += 1; ttl
([30]) += 2 while n <= 9, += 10 while n <= 19, += 20 after; log "cxl failed {} times, ttl: {}".
No position state changes: a failed cancel only postpones the next try, with a growing step.

## 18. LiveEs::autoCxl and cancelExOrd -- when a cancel is sent

- autoCxl(), under the mutex: at most once a second (now - the last sweep >= 1). For every order record with no cancel in
  flight: if (now - the order's time [38]) > its ttl [30]: log "cxl ords" and cancelExOrd.
- cancelExOrd(record, k, exOid): runS::cancel_order(exOid); in flight = 1; log "cancelExOrd, sid, exOid, prc, exSoQ". No
  position state moves until the answer (OnECM erases, OnFCM clears the flag and lengthens the ttl).
- The order's time [38] is A = W[80][sidIdx] = msg[18]: the receive time (epoch seconds) of the book the order was
  decided on.
- The ttl starts at the LiveEs member [138] = the config's `ttHold`, read with the built-in default 6.0 (seconds). The
  key is in neither of PM's config files, so every order lives 6 s from its book's time before the first cancel.
- autoCxl is called by Engine::Manage, the event loop, after EVERY market-data event (event type 0: onMdMsg, then
  autoCxl; type 2: onAlpEvent). It throttles itself to once a second. With no market data it never runs.
- nowTs() is the wall clock in epoch seconds (system_clock, as a double); the order's age is wall time less the book's
  receive time. A rewrite on an event-driven host takes both from the event's own clock.

The order's life: send (PlaceExOrd) -> fills (OnEOM) -> aged out (autoCxl, once a second) -> cancel confirmed
(OnECM) or failed (OnFCM, retried later) -> or final without trading (OnFOM).

## 19. sBook getters and the clock

- Levels: a vector of (price, size) pairs; the bids start at index 0, the asks at a stored index (`depth`). GBid /
  GBSize and GAsk / GASize are level 1. A level price below 0 is stored as 0.
- GS() = (ask - bid) / 2 when both are > 0, else 0: the HALF spread. So hs = half spread / mid.
- GMid() = (ask + bid) / 2 when both are > 0, else the one side that is > 0, else 0.
- IsInTrading() = a byte of the book (0 at construction).
- TimeInt2SecSinceOpen(HHMMSSmmm): t = seconds since midnight; t <= 34200 -> 0; t <= 41400 -> t - 34200; t <= 54000 ->
  t - 39600 (lunch removed); else 14400. So 11:30:00 and 13:00:00 both give 7200. Inside the lunch break it is not held:
  it returns t - 39600 (1800 .. 7200); the caller drops lunch-time books before using it.

sBook::Update(msg) returns false for a message that goes backwards (its time below the last one's, or its cumulative
volume below the last one's). Otherwise it keeps the previous time, cumulative volume, cumulative amount and levels,
takes the new ones, and:
- [e8] = the FIRST positive value of the message's pre-close field, set once for the day: the reference price of x3 and
  of liid 3 is the previous close.
- [c8] = the cumulative volume's increase since the previous message, [c0] = that interval's VWAP (the cumulative
  amount's increase over it). Both are 0 before 09:25:00 and when the increase is not above 1e-6.
- The market-volume window is fed by the caller with (the book's time [58], [c8]) whenever [c0] != 0: the volume traded
  between two consecutive books. [50] is the book's srcEpoch.

## 20. PosClzer::GVpen, the volume windows, the net-value figures

- GVpen(now): s = 0; if now > T: s = sqrt(min((now - T) / (end - T), 1)). Returns (1 - s) * vpen + s * 0.001. The
  config's vpen until T, then on the square root of time to 0.001 at the end.
- ct::EMA / EMS (one span of 300 here): a DECAYED SUM with a half-life of `span` seconds, never divided by a weight.
  Add(v, t): t is not allowed to go back; g = exp(-(dt / span) ln 2), or 0 when dt / span > 20; S = S g + v, flushed to 0
  when |S| < 1e-10 (a squared-sum and a weight are kept the same way and not used here). Calc(t) = S decayed to t.
  Layout: `ct::EMA {vector<int> hlfs_, dim_, sums_, sqrSums_, weights_, lastEpoch_}`, `EMS : EMA {ret_}`.
- Our own window: EMS({300}); onInnerMsg reads Calc(book time)[0] and adds each handed-on order's quantity (sent, not
  filled).
- MktVolPool: one EMS per window; Update(t, v) feeds every EMS and caches Calc(t)[0]; GEeMktVol(aIdx) returns the CACHED
  value of the last Update, not decayed to now. So the participation test compares our sum decayed to now with the
  market's sum as of the last book that traded.
- MktVs (per account a, stock j): price px[j], position pos[a][j], NMV[a], GMV[a], kept incrementally. HandleSpf(sid, px):
  NMV[a] += pos[a][j] (px - old px), GMV[a] += |pos[a][j]| (px - old px). GetNMV(a) = NMV[a]. HandleSpf is called with
  the book's mid.
- MktVs::SyncP(a, sid, cpos): d = cpos - old; d == 0 -> return; GMV[a] += px (|cpos| - |old|); NMV[a] += px d;
  pos = cpos.
- Estitp: tgt[a][i] (the last target), BP[a] / SP[a] = the sums of the positive / non-positive notional gaps
  (tgt - pos) px over the stocks (SP is a negative number). Calc(a, sid, tp) replaces the stock's gap with (tp - pos) px;
  SyncP(a, sid, cpos) stores the position (MktVs) and re-bases the gap (SyncBs); HandleSpf re-prices every account's gap.
  GBp / GSp return BP / SP. So in cFtp, bp + sp is the book's NET notional still to trade, and a buy is scaled when it
  would not fit under nmvcst - nmv.
- data::InTrading(msg): exchange time in (09:29:59.999, 11:30:00.000] or (12:59:59.999, 15:00:00.000].

## 21. Engine: when the decision runs

Two event kinds reach the Alg, both through Engine::toAlg(idx, info) on the stock's LAST STORED book message:
- onMdMsg(msg): store the message as the stock's last book; qAlpEngine notes its time t0 = msg[18]; if Check(idx):
  toAlg with is_alpha = 0; else if aDur > 0: queue a deferred run at msg[18] + aDur.
- onAlpEvent(ev): qAlpEngine::OnAlphaMsg stores (value, time) for the alpha's source and stock; if Check(idx): toAlg
  with is_alpha = 1 (and the alpha's seq / queue stamps). An alpha message carries no book: it re-runs the decision on
  the last stored book.
- toAlg: with prod, a book whose time is not above the last one dispatched for the stock (+ EPS) is dropped (warn
  "Engine::toAlgo msg->OurEpoch {} <= lastTs[sidIdx {}] {} + EPS {}"): each book reaches the Alg at most once, by
  whichever event first passes Check. Before the first accepted message it warns "invalid msg".
- qAlpEngine::Check(idx): without prod, true. With prod: a value <= 0 (taken to be t0) -> false; |wall clock - t0| > 5 s -> false; for every
  alpha source: its alpha's time must lie in [t0 - EPS, t0 + dur + EPS], else false. EPS = 1e-5 s.
  Confirmed 2026-12-10 from a photo of the source (a colleague's): Check returns false when alp.OurEpoch < pe_ - EPS
  (the alpha is older than the book stamp pe_) or alp.OurEpoch > pe_ + dur + EPS.
- The deferred run: Engine::TimerLoop (its own thread) waits on the WALL clock and, when due, posts a timer event to
  the main queue. Engine::Manage, on that event: if the queued book's time is above the last dispatched one for the
  stock, toAlg(is_alpha = 0) on the stock's CURRENT stored book; else nothing.

So with prod the normal sequence is: book arrives (no alpha for it yet: Check fails, a deferred run is queued), the alpha
computed on that book arrives (Check passes: the decision runs once, is_alpha = 1); if no alpha comes, the deferred run
decides without one. Without prod every book and every alpha runs the decision.

The plugin's two converters (chrono's own structs give the field names):
- runS::signal2alpha: value = signal.prediction; the two times = signal.md_ts_ns / 1e9 and signal.md_recv_ts_ns / 1e9;
  the stock from the symbol; the source name; the seq. The time Check uses is md_recv_ts_ns: the emitter's receive time
  of the book the alpha was built on.
- runS::book2msg: msg[18] = lv2.local_ts / 1e9 (the host's receive time: t0, W[80], the clock of both volume windows
  and of the order's age); msg[20] = lv2.exchange_ts / 1e9 (the hours test, InTrading, the 09:25 cut); cumulative
  volume and amount; [58] = pre_close; [60] = last_price; [70] = open; level i of the bids and asks (price, quantity).
  A book with fewer levels than the configured depth is not sent at all.

So Check's window, in chrono's stamps: signal.md_recv_ts_ns in [lv2.local_ts - EPS, lv2.local_ts + dur + EPS]. The two
stamps are taken by two processes (the emitter and chrono), each on its own receipt of the same book, so the lower edge
can reject an alpha that was built on exactly this book. Consequence and options: docs/RUN_S.md section 5.
