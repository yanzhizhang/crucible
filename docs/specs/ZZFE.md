# ZZFE (cte::TermZZFE): engine spec decoded from the runtime

Sources: relay transcripts of 2026-11-30 (slot 5 0xdad90 121 rows, slot 7 0xdbb60 79 rows, compact + raw tail).
Status: **spec**. Terms zzfe, zzfe2 (one output each; window lengths differ).

## Slot 5 (snapshot; session windows)
P = mid of the best levels (valid side alone if the other is missing; K-guarded). If [0x138] (previous P) is set:
r = P / [0x138] - 1 (snapshot return); if r is finite and |r| < DBL_MAX: push r into a ring of length N = DWORD [0x100]
(buffer [0x108], cursor [0x120], fill [0x124]) keeping running Σr = [0x128] and Σr² = [0x130] (old value subtracted).
[0x138] = P.

## Slot 7 (one output)
Zero before the open. n = fill; if n == 0: out = NaN-path (see below).
mean = Σr / n; var = (Σr² - n · mean²) / (n - 1) (requires n > 1, else NaN); sd = sqrt(var) (libm sqrt for negatives).
out = -(mean / sd) (sign flipped with the 17aa30 sign mask); if mean / sd is NaN or |·| > DBL_MAX: out = -0.0 (K 17aa30).
Reading: negative t-statistic (Sharpe) of the last N snapshot mid returns — a short-horizon reversal signal.

## Open
1. cfg key behind N for zzfe / zzfe2.

## Update 2026-12-04
Exact .99 on 1202-1204 but pearson ~.02: ~10 rows at 09:30:06-09:30:08 where PM gives +-2/sqrt(3) (its window holds
(x, x, 0): a ZERO return from a repeated snapshot) while the engine's three near-equal returns give |out| in the thousands.
Likely the engine skips the repeated first snapshot that PM pushes as r = 0. Open: verify and push the zero return.
