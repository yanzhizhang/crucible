# ZZJA (cte::TermZZJA): output (state partial)

Sources: relay 2026-11-30 (slot 7 0xf0e10, 75 rows); slot 5 (69 rows) not paged. Status: **partial** (output decoded).
Slot 7: zero before the open (unless BYTE [0x144]). k = round(clk / 6) + 15 (60-second bins, K 17af80 = 60.0 -- see Corrections);
k must be <= 256. v = H[k] from the vector [0x110] (a per-6-s-bin reference profile, e.g. yesterday's cumulative volume
curve; NaN / 0 -> output skipped). out = ssqrt([0x128] / v * [0x130]) -- signed square root (negative -> -sqrt|x|, NaN
-> libm sqrt path) of today's running value [0x128] relative to the profile at the bin 90 s ahead, times a scale [0x130].
Slot 5 (snapshot): inside the session (5-s guard bands; pre-open if BYTE [0x144], post if [0x145]) it only stores
[0x128] = rec+0x30 (a cumulative snapshot field: day-to-date volume or turnover). So out = ssqrt(cum_now / H[k+15] *
[0x130]): today's cumulative volume vs a 6-second-bin reference curve H, 90 s ahead.
Open: H (vector [0x110], from the ctor / ptdata: yesterday's or an average day's cumulative curve) and scale [0x130].

## Corrections 2026-12-02 (97 listings, slot 7 0xf0e10)
K 17af80 = 60.0 (not 6): k = floor(clk / 60) + 15 (roundsd imm 9 = floor), k <= 256 -> H is a per-MINUTE curve indexed
from 09:15 (15 = minutes 09:15 -> 09:30), not 6-second bins and not "90 s ahead". Clock: u = fmod(t, 86400) (UTC
seconds), lunch-free with 5400 / 12600 / 18000. out = ssqrt([0x128] / H[k] * [0x130]); H[k] == 0 / NaN -> skipped.
cfg keys: type, prevDays (int) -> H is built in the ctor from the previous prevDays days' minute curves.
Open: the ctor's construction of H (which file / field, how the prevDays curves are combined) and [0x130].

## Ctor read (97 listing 2026-12-03, ctor ~0xef088..0xef430) -- H source still open
cfg entry is only {name: zzja, type: ZZJA, prevDays}. Ctor reads: 'name'; 'prevDays' -> DWORD [0x140]; 'forH' -> BYTE [0x150]
(bool, default when absent -- zzja has none; forH is a zzfb / zzzl key); then formats "{}" with the name and registers it
through 0x1354c0 / 0x1464b0 (the per-term binding used by the base SOD slot), zero-fills [0x108..0x128], 0xc4a70 sampler
init, and stores a process-wide singleton double (0xc73f0, guard 0x1b8198) into [0x148].
ZZJA has exactly 13 vtable slots (vtables 0x78 apart), own code only in slots 5 / 7, so H [0x110] is filled by the shared
base SOD slot via that name binding -- not from the .jz (the 20261201 .jz has no zzja keys) and not from a cfg field.
Candidate: H = per-minute cumulative volume profile averaged over prevDays previous days (ZZMS 'q' has the matching
241-bin I axis 09:30..15:00). Empirical test: H[k+15] = [0x128] * scale / zzja^2 per row from the capture; compare with
cumsum of ZZMS.q over the last prevDays day folders.

## Back-solve result (97, 2026-12-03; capture 1202, 20 SSE sids, 94420 rows, cum = datayes ua3202 totalVolume asof)
y = cum / zzja^2 vs candidates (ZZMS q / n, intraday 1130, sod 1130 / 1201, cum / raw, sum / mean / normalised, index
shift 0..40): NO candidate is constant -- best med(max|r/med - 1|) = 0.36 (raw q, shift 0); all cumulative variants 0.61.
So either H is not a ZZMS profile, or [0x128] is not totalVolume, or the out formula differs. Needs the base-SOD binding read.
INPUTS: snapshot rec+0x30 (runtime) + H (source OPEN, filled by the base SOD slot via the 'zzja' name binding) + [0x130].
H BINDING (ctor 0xef33a..0xef403, facts): 0x1354c0 looks the "{}"-formatted name up in a registry (found -> throw duplicate);
0x1464b0 registers a sampler object rbp under that name; 0xc4a70(this, rbp) sizes / zero-fills the term's vector [0x108..] from the
sampler's size fields ([rbp+0x28..0x30]); [0x148] = a process-wide double (0xc73f0, guard 0x1b8008). So H is a framework-filled sampler
registered under the term name "zzja" (same mechanism as the hstats sampler outputs), filled outside this library's term code --
its data source (which hstats / prevDays aggregation) is NOT in libCtePolicyBTE's ZZJA code. Back-solve against ZZMS failed (above);
next candidates for the data: an hstats/<name> folder written by PM's own sampler dump (check the prod mirror for a ZZJA folder).

## Update 2026-12-04: SOLVED (1203 exact .99995)
zzja = ssqrt(C / H[k] * S): C = the snapshot cum AMOUNT (rec+0x30), k = floor(clk / 60) + 15, H[k] = mean over p1..p{prevDays}
of 1min_src dollarVolumeTotal[k], S = mean of CEDxr4d daily EOD 'tot' over the same days (commit 629dd1d; solvers
research/engine/zzja_solve.py, zzja_match.py). The registry / sampler binding above is how PM fills H; the data is the CED
minute and daily files.
