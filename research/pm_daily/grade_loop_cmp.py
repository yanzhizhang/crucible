# grade-loop summary: per-day totals of tag T, columns whose exact share moved > 1e-3 vs the previous tag that graded the same day,
# state grade per term
import sys, os, glob, pandas as pd
G, T = sys.argv[1], sys.argv[2]
tags = sorted((d for d in os.listdir(G) if os.path.isdir(f'{G}/{d}')), key=lambda d: os.path.getmtime(f'{G}/{d}'))
for D in sorted(x for x in os.listdir(f'{G}/{T}') if x.isdigit()):
    f = f'{G}/{T}/{D}/grade/grade_{D}.tsv'
    if not os.path.exists(f): print(f'{D}: no grade'); continue
    g = pd.read_csv(f, sep='\t').set_index('name'); p = g.pearson
    print(f'{D} {T}: cols {len(g)} | exact>=.999 {(g.exact_share >= .999).sum()} >=.9 {(g.exact_share >= .9).sum()} mean {g.exact_share.mean():.4f} | '
          f'pearson >=.999 {(p >= .999).sum()} .99 {((p >= .99) & (p < .999)).sum()} .9 {((p >= .9) & (p < .99)).sum()} <.9 {(p < .9).sum()} nan {p.isna().sum()}')
    prev = [t for t in tags if t != T and os.path.exists(f'{G}/{t}/{D}/grade/grade_{D}.tsv') and tags.index(t) < tags.index(T)]
    if prev:
        q = pd.read_csv(f'{G}/{prev[-1]}/{D}/grade/grade_{D}.tsv', sep='\t').set_index('name')
        d = (g.exact_share - q.exact_share.reindex(g.index)).dropna(); mv = d[d.abs() > 1e-3].sort_values()
        print(f'   vs {prev[-1]}: {len(mv)} columns moved > 1e-3' + ''.join(f'\n     {n:14s} {q.exact_share[n]:.4f} -> {g.exact_share[n]:.4f}  pearson {q.pearson[n]:.4f} -> {g.pearson[n]:.4f}' for n in mv.index))
    s = f'{G}/{T}/{D}/state.log'
    if os.path.exists(s):
        lines = open(s).read().split('per term')[-1].strip().splitlines()[1:]
        print('   state per term (worst first): ' + ' | '.join(' '.join(l.split()[i] for i in (0, -3)) for l in lines if 'nothing' not in l and 'done' not in l))
