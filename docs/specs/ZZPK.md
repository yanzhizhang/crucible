# ZZPK (cte::TermZZPK): output

Sources: relay 2026-11-30 (slot 7 0xfdfa0, 41 rows). State at feed level in the engine. Status: **spec** for the output.
Slot 7: zero before the open. With a = [0xf8], b = [0x100], c = [0x108], d = [0x110]:
  num = 2 · (a - b) - |c - d|
  out = num / [0x128], or num / [0x130] when [0x128] is 0 / NaN.
(Read a / b and c / d as two price pairs from slot 5, e.g. close vs open and high vs low of the session: a candle-body
vs range shape statistic; label them from the engine's existing zzpk state.)
