# ZZSA (cte::TermZZSA): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 5 0x111f50 rows 1-136, sampler member 0x133d50, slot 7 0x111870 rows 1-97,
slot 12 0x1121c0 rows 1-21). Status: **spec**; open points at the end. Three terms; no ptdata (uses the shared end-of-day
state through slot 12).

## Sampler member 0x133d50 (time-binned series)
Object B: DWORD [+0] = bin width w (seconds of trading clock), DWORD [+4] = number of bins n, double vector at +0x28,
DWORD [+0x20] = last written bin, double [+0x18] = last value. push(t, x): k = round(t / w) (roundsd mode 9 = floor-ish /
nearest per MXCSR; treat as round-half-even); if 0 <= k < n: store x at bin k; forward-fill bins last+1 .. k-1 with the
previous value; remember k and x; returns k > last.

## Slot 5 (snapshot, session windows; pre-open if BYTE [0x1b0])
P = mid of the best levels (valid side alone when the other is missing; NaN when neither; ask < 1e-10 treated as missing).
clk = trading clock. Ema@0x180.push(clk, P). Then B1@0xf8.push(clk, P) and B2@0x138.push(clk, rec+0x80)
(second series: a snapshot field, likely cumulative volume or amount; see Open).

## Slot 7 (outputs a, b)
k = round(clk / w) for B1 (bin width DWORD [0xfc] / n [0xf8]). If k is out of range or bins are empty, out = 0.
With P_k = B1[k] ([0x120] vector), V_k = B2[k] ([0x160] vector) and R = [0x190] (reference price, see slot 12):
Rows 57-76: q = [0x198] / R; a = (P_k - q) / q, b = (V_k - q) / q (each guarded: a NaN input keeps the raw value).
If R is NaN, out = (P_k, V_k) raw. If k is out of range, out = (0, 0).

## Slot 12 (end of day / state dump)
If [0x1b8] != 0 (a day-level value present), writes [0x190] into a shared map keyed by [0x1c8] (call 0xb6330) for the next
day's start: the reference R is yesterday's closing value carried across days via the checkpoint.

## Open
1. What rec+0x80 is (B2's input) and the exact roles of [0x190] / [0x198] (R = previous close? [0x198] = a scale).
2. Bin width / count values (cfg keys) per term stay on 97.

## Ctor sources of [0x190] / [0x198] (97 listing 2026-12-03, ctor ~0x115eed) -- partial
cfg keys: hl (0x17a397), dumpCp (0x17a39e), loadCp (0x17a3a5), and a "{}.{}.{}" name format (0x17b41c, used 4x to build
per-field key names). rec+0x80 (B2's input) is the day LOW (ZZXU: rec+0x78 high, rec+0x80 low).
The reference values are NOT carried in the .jz (no 'zzsa*' key in any 224 1130 .jz). They come from a per-stock day-info
singleton S (getter 0x71c70) keyed by the sid ([this+0x80]):
- [0x1e8] = S+0x1f0 (one global double);  [0x1e0] = 0xc73f0(S+0x110, sid) (a per-stock value);
- node = S's per-stock hash map (S+0x30 buckets, S+0x38 count) [sid]; [0x1c8] = node;
- three 0xc74b0(map, name_i) reads with the names at node+0x00 / +0x20 / +0x40 (three std::string):
  [0x190] = v0 (R);  [0x198] = v1;  v2 = third value;
- adjustment: if |1 - [0x1e0]| > 1e-8 (K 1760d0): [0x198] = [0x198] * [0x1e0]  (a split / dividend factor);
- [0x1a0] = v2 - [0x1e8]; then 0x13cd50.
Open: the singleton's field names (what S, v0..v2, [0x1e0] and S+0x1f0 are -- likely the CEDxr4d daily SOD per-stock
fields: previous close, adj factor, ...). Decoding 0x71c70's loader or matching values against the dsod cube would close it.

## Parked 2026-12-03 (one-page read did not close it)
- 0x71c70 = a function-local static singleton (object 0x1b7e10, guard 0x1b8198); 0xc73f0 = unordered_map<int sid,...>::at
  (throws out_of_range); 0xc74b0 = unordered_map<std::string, double>::at (std::hash<string>, seed 0xc70f6907).
- The three names are NOT literals or cfg values: cfg has only zzsa.hl / zzsa.blen / zzsa.loadCp (and zzsa2.*); they are
  built at run time with the "{}.{}.{}" format (4 uses in the ctor), most likely "<term>.<member>.<field>" checkpoint keys,
  i.e. S is the loadCp checkpoint store and [0x190] / [0x198] are yesterday's dumpCp values (slot 12 writes [0x190]).
- The 224 1130 checkpoint (.jz) holds no zzsa* key, so in production the lookup path that runs must be the "missing" one
  (find-guarded, or a different checkpoint file); confirm which before building. Plan: the empirical match against PM's
  captured zzsa.b (q = V_k / (1 + b)) together with the open-clock work.

## 1203 capture back-solve (2026-12-04) -- supersedes "P = mid" and "q constant"
Join every capture row to the latest snapshot by exchange time (zzsa_solve.ring), then:
- high / (1 + a) == low / (1 + b) on 100% of nonzero rows (median rel. gap 2.6e-10 = float32 capture), for zzsa and zzsa2.
  With mid or last in place of high: 0.02% / 1.7%. So a = H[k] / r - 1, b = L[k] / r - 1 with H = the day HIGH (rec+0x78)
  and L = the day LOW (rec+0x80) binned by trading clock, and r one number per row.
- r is NOT a per-day constant (drifts 1-2% over the day): it moves like an Ema of the last price. zzsa2's r equals zzab2's
  implied r = last / (1 + zzab2) on 72% of rows (< 1e-6; 87% < 1e-4); zzsa's r vs zzab's: 0.4% (different hl / seed).
- Engine: families/zzsa_pm.hpp (Ema of last with zzsa.hl, zzzl_bins of high / low with zzsa.blen; probe
  CRUCIBLE_ZZSA_SEED=ab seeds from zzab<sfx>.r.*). Graded on 1203: see SCOREBOARD.
