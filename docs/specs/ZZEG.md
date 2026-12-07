# ZZEG (cte::TermZZEG)

Status: matched. zzeg exact .997 / .999 and zzeg2 .996 / .999 on 1203 / 1204. Terms zzeg and zzeg2, one output each.
Engine: every run must pass --lake (or --chan-hist): the channel needs the prior days' high / low (chan.bin).
Source: slot 7 0xdc150.

## Slot 7 (one output)
Zero before the open (trading clock <= 0). E = [0x160] / [0x158] (Ema mean; the rEma).
out = [0x138] / E, falling back to [0x138] unchanged when the Ema weight [0x158] is 0 or E is 0 / NaN.

## Today's high and low
The channel's high / low for today are the snapshot's own high / low fields WIDENED BY THE TRADES received so far: a trade
at a new low (or high) moves the state at once, without waiting for the snapshot that carries it. Checked on PM's cut
dumps: with a trade at a new low 1 s before a cut and the snapshot holding that low arriving 1.5 s after it, PM's low is
already the trade's price. The spans pushed in between differ from a snapshot-only reading and stay in the average, which
is how the column drifted on stocks making new extremes.
State keys: high and low are the live values; span is the value of the last push (the member written at a snapshot), not
the channel's mid at dump time.

## Open
1. A handful of stocks at the end of the day (low / span on about one, the average's sum on about four of 300): whether the
   trade high / low should leave out the opening auction or trades outside the session windows.
