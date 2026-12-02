# ZZSO (cte::TermZZSO): engine spec decoded from the runtime (partial)

Sources: relay transcripts of 2026-11-30 (slot 2 0x12270 169 rows, slot 7 0x11050 92 rows, compact listing).
Status: **partial**. One term zzso (one output); ptdata = hstats ZZDS (daily).

## Ctor / start-of-day inputs
[0x198] = a ZZDS daily field (price scale, likely yesterday's close c), DWORD [0x10c] = a cfg int N.

## Slot 2 (per order record; session windows)
1. Gate: [0x198] > 0 and finite.
2. 0x1337e0(book) (best levels of the book [0xf8]) -> mid m; band = m +- N * [0x198] * K (K = 17bd40 ... constants: the band is
   N "ticks" scaled by the reference price; stored at [0x1a0] / [0x1a8]).
3. clk = trading clock; a sorted time grid [0x150..0x158] with cursor DWORD [0x148] advanced to the bin containing clk.
4. Order side BYTE rec+0x41 (1 / 0xff), order price rec+0x30, and a type code DWORD [0x108]-indexed table of 0x18-byte
   entries (codes 0x32 / 0x5a / 0x5f = 50 / 90 / 95: likely limit / cancel / market order types) select which field
   (entry +0x18 / +0x20 / +0x28) is the price; orders priced inside the band push 1.0 (K 17a9c8) into Ema@0x118
   (shared Ema, half-life = cfg hl), others push 0.
## Slot 7 (one output)
out = the Ema@0x118 mean decayed to now (as ZZAV): [0x130] scaled by the elapsed-time decay, divided by its weight
[0x120]; 0 before the open / when stale (ratio >= 20 half-lives).
Reading: EMA of the share of new orders arriving near the mid (within N reference-price-scaled ticks).

## Open
1. The order-type codes 50 / 90 / 95 and the entry fields (verify against the feed's order record layout).
2. Exact band formula (constants at 17bd..., 699e0) and the ZZDS field behind [0x198].

ZZDS field behind [0x198] (97 ctor 0x116f8a..0x117005, 2026-12-02): 'vr' (2-char key ending at 17aff2; value via 0x1362c0). Order-type codes still open.

## Slot 2 exact (97 listing 2026-12-03, 0x112270, 168 instr) -- supersedes items 2-4 above
cfg keys: zzso.lsq -> DWORD [0x108] (quantile column), zzso.lvlId -> DWORD [0x10c] (band N), zzso.hl (Ema@0x118).
Ctor strings are only 'vr' (ZZDS -> [0x198]) and "wrong univ name: {}": the time grid [0x150..0x158] and the two per-side
tables [0x168..0x170] (SELL) / [0x180..0x188] (BUY) come from the static universe-keyed default (as ZZWJ / ZZHO).
1. Session tod windows on t = rec+0x18; require 0 < vr ([0x198]) and vr not NaN.
2. m = 0x1337e0(book [0xf8]+0x48) (mid). delta = N * vr / 10.0 (K 17bd40 = 10.0; K 17aa40 = 1.0).
   up = m * (1 + delta), lo = m * (1 - delta); stored [0x1a0] = up, [0x1a8] = lo.
3. clk = 0x132aa0(rec+0x20) (trading clock of rec+0x20). Cursor DWORD [0x148] on the sorted grid [0x150]: advance while
   clk > grid[cursor+1] (never moves back); stored.
4. Either table empty -> return. Side BYTE rec+0x41: 1 -> BUY table [0x180], 0xff -> SELL table [0x168], other -> return.
   Entry = table + 0x38 * cursor (56-byte entries). Reference q by lsq: 50 -> +0x18, 90 -> +0x20, 95 -> +0x28, any other
   value -> +0x30 (per-time-bin order-size quantiles per side).
5. Require q > 0 and the order qty rec+0x38 > q (strict), else return (nothing pushed).
6. BUY: if N >= 0 require price rec+0x30 >= lo; push +1.0.  SELL: if N >= 0 require price <= up; push -1.0 (K 17a9c8).
   N < 0 skips the band test. Push = Ema@0x118.push(clk, x) (0x1329d0).
So zzso = EMA (hl) of +-1 events of LARGE orders (qty above the side's time-of-day quantile) priced no further than
N*vr/10 (relative) on the passive side of the mid -- signed large-order arrival intensity. Earlier "push 0 for others" was wrong:
non-qualifying orders push nothing.
Open: the universe-default table contents (grid + 56-byte quantile entries, both sides) -- needs the static table read.

## Where the grid / quantile tables come from (97 ctor read 2026-12-03) -- correction
NOT a static universe table. The ctor (0x116b4f..0x116cf0) builds a key string with fmt "{}" (0x161de0 / 0xc6eb0 / 0x15b400),
then calls 0x7f400 on a function-local static cache (std::unordered_map, guard 0x49a1e0, object 0x49a180, empty at start,
atexit destructor). 0x7f400 (173 instr, no strings; helpers 0x7afc0 / 0x7ecd0 / 0x160f10) is get-or-load and returns three
vectors that are moved into [0x150] (grid), [0x168] (SELL 56-byte entries), [0x180] (BUY). So the tables are loaded once per
key per process and shared by every instance with the same key. The "wrong univ name" / "models" / "{}.{}.{}" strings belong
to neighbouring functions (0xc4a70..0xc6eb0 range = several functions; 0xc4a70 itself is a sampler zero-fill helper).
Open: the key (what "{}" formats) and the loader inside 0x7afc0 / 0x7ecd0 -- most likely an hstats ptdata variable set
(the term's ptdata is ZZDS, which also supplies 'vr'): look for per-time-bin order-size quantile arrays (cols 50/90/95/+1
per side) in the ZZDS files. ZZOE uses the same layout (grid + [0x168] / [0x180]).

## Table source found (97 prod mirror, 2026-12-03) -- parquet samplerR, not netCDF
<mirror>/hstats/HS300/ZZAC/<D-1>/samplerR.parquet (file of 20261130 used for the 1202 run): 14400 rows = 300 sids x 48
time bins (rec_epoch), columns sid, as.q5 as.q10 as.q20 as.q50 as.q70 as.q80 as.q90 as.q95 as.q98, the same bs.*, rec_epoch.
<mirror>/hstats/HS300/ZZCR/<D-1>/samplerR.parquet: 300 rows (per sid, no time axis): as/ps/ab/pb . q50/q90/q95/q98.
No hstats .nc (sod or intraday) has any as.* / bs.* column.
Mapping (inferred, verify): grid [0x150] = ZZAC's 48 rec_epoch bins (as trading clock); SELL [0x168] = as.*, BUY [0x180]
= bs.* (as = ask / sell orders, bs = bid / buy orders); entry +0x18 / +0x20 / +0x28 / +0x30 = q50 / q90 / q95 / q98
(lsq 50 / 90 / 95 / other). The 56-byte entry holds 7 doubles, so 3 more columns precede q50 (likely t and two of
q5..q80) -- read 0x7afc0 / 0x7ecd0 if the grade disagrees. ZZOE uses the same tables.
ENTRY LAYOUT CONFIRMED (loader 0x7fbb0.. string refs, 2026-12-03): the ZZAC loader references exactly as.q5, as.q10, as.q20, as.q50,
as.q90, as.q95, as.q98 (and the same bs.*): 7 doubles = the 56-byte entry, +0x00 q5, +0x08 q10, +0x10 q20, +0x18 q50, +0x20 q90,
+0x28 q95, +0x30 q98 -- q70 / q80 are not loaded. lsq 50 / 90 / 95 / other -> q50 / q90 / q95 / q98 is therefore right.
MID HELPER 0x1337e0 READ (97, 2026-12-03, facts): ask = best level of map [impl+0xf8], bid = best level of map [impl+0x100]; on each
side levels whose price == K 176490 (1e-6, exact) are skipped (walk to the next level). Both sides present: ask < bid (jb) -> NaN
(K 17aa20); bid <= 0.0 (K 17aa38) -> NaN; else mid = 0.5 * (ask + bid) (K 176480). Only the ask side present: returns the ask price
(when > 0); only the bid side: returns the bid price (when > 0); neither: NaN / 0 path (0x1339f0 loads NaN). ZZSO's gate then needs
m > 0 and finite through vr (band = m * (1 +- N vr / 10)): a NaN mid makes both band tests false.
GRID TIME (97, 2026-12-03, facts): the slot-2 grid cursor does NOT use clk. 0x112292 movsd xmm1,[rsi+0x18] (rec+0x18, local epoch)
-> 0x112303 movsd [rsp],xmm1 -> the cursor loop compares [rsp] with grid[cursor+1] (0x1123b5 / 0x1123d7). clk = 0x132aa0(rec+0x20) is
only the Ema push time. The grid itself is GENERATED by the ZZAC loader (0x7f780..0x7f935): it concatenates a date string with the
literals " 09:35:00" (bin width DWORD == 0x12c = 300 s) or " 09:31:00" (== 0x3c = 60 s) and " 15:00:00", each + ".000000", parses them
with 0x16ddd0 (timegm - 8 h -> epoch) and steps by the bin width (cvtsi2sd DWORD [..+0x38], addsd) -- epoch grid on that date.
0x132aa0(t) itself: fmod(t, 86400) on an EPOCH t, lunch-free offsets in UTC tod (5400 = 09:30 China, 12600, 18000) -> 0..14400.
UNREAD: the date string's source (as for TABLES.md), the lunch handling of the generated grid (whether 11:30-13:00 steps are
skipped), and how the per-bin quantile rows (rec_epoch, dated D-1) map onto the grid rows (by index or by time of day).
GRID LOOP (0x7f960..0x7fab2, facts): t runs from the start epoch [rsp] in steps of the bin width (addsd [..+0x38] at 0x7fab2) while
t < end ([rsp+0x130] = the 15:00:00 epoch; comisd / jae at 0x7fabb..0x7facd -> 15:00:00 itself is EXCLUSIVE). For each t: tod =
(t + 28800) split into h / m / s by integer division (magic constants), snprintf(buf, 16, "%02ld:%02ld:%02ld") (K 174a5e), and
map[label] = step index (0x7fa44 call 0x7f180 = operator[] on a string-keyed map; 0x7fa49 mov [rax],ebx; ebx += 1). No 11:30-13:00
skip is visible in this loop (no lunch constant): every bin-width step from start to end gets a label -> index entry.
UNREAD: where this label map is used next (most likely the samplerR rows are placed by matching their rec_epoch's HH:MM:SS label,
i.e. rows matched BY TOD, and lunch labels simply have no row) -- the 0x7fab2.. tail and the row-placement loop after it.
CURSOR (slot 2, read earlier): DWORD [0x148] starts at 0 (ctor zero), advances while rec+0x18 > grid[cur+1] (strict, never back).
ROW PLACEMENT (0x7fd36..0x800fc, facts): for each samplerR row: rec_epoch -> (int) -> +28800 -> h/m/s -> snprintf "%02ld:%02ld:%02ld";
look the label up in the grid's label -> index map (hash find 0x7fe91..0x7fed1); label NOT found -> row skipped. Found: per-sid entry
vector (created on first sight: n_grid entries of 56 bytes, memset 0; 0x7ff23..0x7ffa5), slot = vec + 56 * index (0x80013..0x8002f),
and the 7 columns q5 .. q98 written at +0x00 .. +0x30 (0x8004f..0x800fc). So rows are matched BY TIME OF DAY; the date of rec_epoch
is ignored; grid entries with no matching row stay 0, which fails ZZSO / ZZOE's "q > 0" test (no push in those bins).
With bin width 300 from 09:35:00 to 15:00:00 (exclusive): grid labels 09:35, 09:40, ..., 14:55 (65 entries incl. lunch); the 48 rows
fill 09:35-11:30 and 13:05-14:55 by label (row labels come from the file's rec_epoch).
