# ZZSA (cte::TermZZSA)

Engine: research/engine/cpp/families/zzsa_pm.hpp (bins: zzzl_bins in zzzl.hpp). Terms zzsa, zzsa2; outputs a, b.
cfg keys: <term>.hl, <term>.blen, <term>.loadCp. No ptdata.

## Source
Slot 5 0x111f50, sampler member 0x133d50, slot 7 0x111870, slot 12 0x1121c0, ctor near 0x115eed.
Ctor strings: hl (0x17a397), dumpCp (0x17a39e), loadCp (0x17a3a5), "{}.{}.{}" (0x17b41c, used 4x to build per-field
key names).

## Rule (as the engine implements it; fitted to PM's output)
r = Ema (half-life hl) of the snapshot's last price.
H = the snapshot's day high (rec+0x78), L = the day low (rec+0x80), each binned by trading clock (bin width blen).
a = (H[k] - r) / r, b = (L[k] - r) / r, k = floor(clk / blen).
r <= 0, no weight, or clk <= 0 -> a = b = 0.

## Sampler member 0x133d50 (time-binned series)
Object B: DWORD [+0] = bin width w (seconds of trading clock), DWORD [+4] = number of bins n, double vector at +0x28,
DWORD [+0x20] = last written bin, double [+0x18] = last value. push(t, x): k = floor(t / w) (roundsd mode 9);
if 0 <= k < n: store x at bin k; forward-fill bins last+1 .. k-1 with the previous value; remember k and x;
returns k > last.

## Slot 5 (snapshot, session windows; pre-open if BYTE [0x1b0])
clk = trading clock. Ema@0x180.push(clk, ...), then B1@0xf8.push(clk, ...) and B2@0x138.push(clk, rec+0x80) (the day
low). In the engine: Ema <- last price (only when > 0), B1 <- day high, B2 <- day low (each only when > 0).

## Slot 7 (outputs a, b)
k for B1 (bin width DWORD [0xfc] / n [0xf8]). k out of range or empty bins -> out = (0, 0).
H_k = B1[k] ([0x120] vector), L_k = B2[k] ([0x160] vector). a = (H_k - q) / q, b = (L_k - q) / q with the divisor
q = r in the engine (a NaN input keeps the raw value).

## Slot 12 (end of day / state dump)
If [0x1b8] != 0, writes [0x190] into a shared map keyed by [0x1c8] (call 0xb6330).
Engine: dumps / loads (when loadCp) the Ema as <term>.r.sum / .wgt / .t.

## Ctor: [0x190] / [0x198]
From a per-stock day-info singleton S (getter 0x71c70 = function-local static, object 0x1b7e10, guard 0x1b8198), keyed
by the sid ([this+0x80]):
- [0x1e8] = S+0x1f0 (one global double); [0x1e0] = 0xc73f0(S+0x110, sid) (0xc73f0 = unordered_map<int sid, ...>::at,
  throws out_of_range);
- node = S's per-stock hash map (S+0x30 buckets, S+0x38 count) [sid]; [0x1c8] = node;
- three 0xc74b0(map, name_i) reads (0xc74b0 = unordered_map<std::string, double>::at, std::hash<string>, seed
  0xc70f6907) with the names at node+0x00 / +0x20 / +0x40: [0x190] = v0, [0x198] = v1, v2 = third value;
- if |1 - [0x1e0]| > 1e-8 (K 1760d0): [0x198] = [0x198] * [0x1e0] (a split / dividend factor);
- [0x1a0] = v2 - [0x1e8]; then 0x13cd50.
The three names are not literals or cfg values; they are built with "{}.{}.{}", most likely "<term>.<member>.<field>"
checkpoint keys (S = the loadCp checkpoint store). The production checkpoint (.jz) holds no zzsa* key.

## Open
1. How the listing's members map to r: the slot 7 divisor and the roles of [0x190] / [0x198]. The engine's r (Ema of
   the last price) and its inputs (high, low, last) come from PM's output, not from the listing.
2. Which lookup path runs in production when the checkpoint has no zzsa* key (find-guarded, or a different file);
   what loadCp seeds.
3. The singleton's field names (S, v0..v2, [0x1e0], S+0x1f0).
4. The r <= 0 / NaN branch of slot 7 (the engine writes 0).
