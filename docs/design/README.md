# design -- what we build, layer by layer

The goal is a strategy of our own that does what PM's does. The reproduction work (docs/specs, STATUS.md) answers
"what did PM do"; this directory answers "what do we build, and why". Every piece is described here in our own terms so
that it can run on any market data source, not only on the feed PM happened to use.

Two steps per piece:

1. Understand PM: decode it, then reproduce it cell for cell. The match is the test that we understood it, not the goal.
2. Build ours: a definition that states its purpose and does not depend on one vendor, one host or one latency. Where
   PM's numbers carry an artefact of its implementation (a receive-time constant, a rounding, a special bin), we name the
   artefact and decide: copy it while we verify against PM, drop it in our own version.

## Principle

Good factors, features and models are simple, effective and general (user 2026-12-19). PM's constructions are the
starting point, not the target: every detail that is not clearly needed for the purpose is a candidate to drop, and a
drop is judged by IC / model performance, not by the match to PM.

## The chain

```
market data (L2 snapshots, L3 orders / trades)        any source, one receive clock per host
  -> samplers: per stock x time-of-day profiles        built from the previous days' data (samplers.md)
  -> factor families (73 families, 124 terms)          live state per stock, most read a sampler profile (factors/)
  -> features (209 model inputs)                       the terms' outputs as the model sees them (model.md)
  -> model: 4 time-of-day LightGBM sessions x 3 fits   -> alpha per snapshot (model.md)
  -> strategy: alpha -> T+0 orders around a base position (strategy.md)
```

## Page template

Each piece (one sampler, one factor family, the model, the strategy) gets the same five parts:

| part | content |
|---|---|
| Purpose | what it measures or decides, in one or two sentences; read off how its consumers use it |
| PM's implementation | what PM computes, with a link to the evidence (docs/specs/*, commits); the match rate we reached |
| Our definition | how we compute it in our own engine, source-independent; inputs named by meaning, not by vendor field |
| PM artefacts | details that come from PM's implementation, not from the purpose: copy for verification, drop or keep in ours, with the reason |
| Verification | how we check ours: against PM's cells (while PM is the reference) and on a second market data source |

Open questions stay in the page, marked open, until answered.

## Index

| page | covers | state |
|---|---|---|
| book.md | our per-order order book: data model, per-exchange event rules, views, PM artefacts dropped | draft |
| samplers.md | all sampler tables (ZZMS ZZAL ZZHL ZZQO ZZXC ZZTS ZZWA ZZGW ZZQI ZZUG ZZVC ZZSQ ZZDS ZZAC ZZCR) | draft |
| factors/flow.md | order flow and aggressor families | draft |
| factors/book.md | book shape, depth and resting-order population families | draft |
| factors/price.md | price path, activity vs history, static risk, state-only families | draft |
| model.md | features and the session models | draft |
| strategy.md | run_s: alpha -> orders | draft |
