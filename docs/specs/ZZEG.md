# ZZEG (cte::TermZZEG)

Source: vtable 0x1b1f10; slot 5 0xdbe20, slot 7 0xdc150.
Engine: families/zzeg_pm.hpp (zzeg_pm, zzeg2_pm), channel helpers and state keys in families/zzeg.hpp.
Terms zzeg and zzeg2, one output each. Config keys: zzeg: hl, loadCp; zzeg2: prevDays, blen (no hl, no loadCp).
Every engine run needs the prior days' high / low (chan.bin: --lake or --chan-hist).

## State
- Channel H [0x128] / L [0x130]; span [0x138]; Ema@0x148 (weight [0x158], sum [0x160], t [0x168]).

## Slot 5 (snapshot; session windows; trading clock e > 0 unless BYTE [0x179])
H / L are extended by today's high / low (rec+0x78 / rec+0x80).
Today's high / low = the snapshot's own high / low fields WIDENED BY THE TRADES received so far: a trade at a new low
(or high) moves the state at once, without waiting for the snapshot that carries it.
span = (H + L) * 0.5 (K 176480); Ema.push(e, span).

## Slot 7 (one output)
e <= 0 -> 0.
Ema weight == 0 or mean == 0 -> the output is not written (holds its previous value).
Else out = span / (Ema sum / weight).

## Term zzeg (carried)
- The channel is a running max / min that starts from the seed (.jz zzeg.c.high / zzeg.c.low; chan.bin when the seed
  has none).
- loadCp: the Ema and span are restored from yesterday's .jz zzeg.c.rEma.sum / .wgt / .t and zzeg.c.span (time = saved
  - 14220, PM_QUIRKS 12).
- State keys: zzeg.c.high / .low are the live values; zzeg.c.span is the value of the last push (the member written at
  a snapshot), not the channel's mid at dump time.

## Term zzeg2 (not carried)
- The channel starts each day from the previous prevDays days' snapshot high / low (chan.bin), not from the seed.
- The Ema starts empty; its half-life is the ctor default (the term has no hl key).

## PM quirks kept
- Ex-rights day: zzeg.c.high and zzeg.c.rEma.sum are not rescaled with the carried state (PM_QUIRKS 27).
- zzeg2: each previous day's bar is put on today's base with the adj_factor of the day before it (PM_QUIRKS 30;
  research/engine/lake.py chan_factors).

## Open
1. A handful of stocks at the end of the day (low / span, the average's sum): whether the trade high / low should leave
   out the opening auction or trades outside the session windows.
2. zzeg2's blen key: no use is known.
