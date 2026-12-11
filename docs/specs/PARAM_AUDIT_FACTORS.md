# Parameter audit -- FACTOR side (pointer file)

The 2026-12-09 inventory that stood here (config keys per family, hard-coded constants per family with file:line and
quoted code comments, probe knobs) went stale with the 12-10 fixes and the knob cleanup: its line numbers, status quotes
and knob table no longer match the code. The full text is in git history. What it covered now lives in:

| topic | current source |
|---|---|
| config key NAME -> meaning -> where read, per class | PARAMS.md sections 1 and 2 |
| keys the engine holds as literals and checks | PARAMS.md section 2b, research/engine/cpp/param_check.hpp |
| environment knobs | KNOBS.md, research/engine/cpp/knobs.hpp |
| PM behaviours copied on purpose | PM_QUIRKS.md |
| constants PM does not write in its config | the code: state.hpp (shared Ema, session length), families/*.hpp header comments, the family's ZZxx.md |

Findings of the audit that still hold (checked against the code on 2026-12-10), names only:

- Engine defaults when a key is absent: zzmh.hl and zzmh.s (both differ from the ctor defaults ZZMH.md gives), fxs
  (zzav, zzko), zzxo.blen, zzjx.qbt, zzyj.hl, zzvx.hl, zzbt lhl (= the term's hl), zzag lvlId (= all levels). zzop.hl
  has no engine default.
- Keys PM reads that the engine does not apply: zzja.forH, zzfb.forH, zzow.dir / zzri.dir (fixed per term name),
  zzeg2.blen, dump of zzal / zzwa / zzxo / zzqo / zzxc.
- Names whose PM key is unread: zzab hl / blen, zzfb blen, zzbt lhl, bts of zzht / zzeu / zzfe, zzie ptb, zzmh m / s,
  zzhk hl / lvlId.
- The session end is written as different literals in different files, not one constant: the local-time snapshot
  window (outs.hpp, zzbd.hpp, zzfb_out.hpp, zzqf.hpp, zzso.hpp, rules.hpp), an earlier exchange-time cut (zzgh.hpp,
  zzjx.hpp, zzxo.hpp, rules.hpp, runner.hpp, hob.hpp), the exchange close (rules.hpp, zzso.hpp), a trading-clock literal
  (zzbd.hpp) and the private `window.t_max` (outs.hpp, zzor.hpp, zzie.hpp, decoded.hpp). The morning window end is
  inclusive in the snapshot window and exclusive in the ring gate of ZZPZ / ZZYG / ZZWJ (both in outs.hpp).
- `held_families` (runner.hpp) still lists 32 stems; every grade sets CRUCIBLE_UNHOLD=1.
- PM_QUIRKS 26 (end-of-day L3 cut) is not applied by default.
