# ZZBA (cte::TermZZBA)

Source: slot 7 0xc9db0.
Engine: rule Emas zzba.p / zzba.r in families/zzba.hpp (rules.hpp), output zzba_out in runner.hpp.

## State
Two Emas, both pushed by snapshots and by trades (the "both" clock):
- A = zzba.p (weight [0x120], sum [0x128]): the snapshot price.
- B = zzba.r (weight [0x150], sum [0x158]): the day range = max(snapshot high, trades' high) - min(snapshot low,
  trades' low), i.e. the snapshot's own high / low fields widened by the trades seen since.
A trade pushes only after the stock's first snapshot inside the session.

## Slot 7 (one output)
- both weights non-zero: out = (B_sum / B_w) / (A_sum / A_w) when A's mean is > 0, else B's mean alone;
- A weight 0: out = B mean; B weight 0: out = A mean; both 0: out = 0.

## PM quirks kept
On an ex-rights day zzba.p.sum and zzba.r.sum are both rescaled with the carried state; each alone is worse, the two
together exact (EX_RIGHTS.md, PM_QUIRKS 27, runner.hpp key list).

## Open
1. The range input and the half-life are fitted to PM's state dumps, not read: the range's offsets in slots 3 / 5 are
   still to read.
