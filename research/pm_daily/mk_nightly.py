# build ff43/nightly.sh from loc/nightly_new.sh: step 5 alpha replay on pmhost (phday.sh), layer1 dump run off
import re, sys
src = open('/work/gt79x/ff43/loc/nightly_new.sh').read().split('\n')
out, n_alpha, n_dump = [], 0, 0
for ln in src:
    if 'bash $D0/dc_day.sh $D $P lake' in ln:
        ind = ln[:len(ln) - len(ln.lstrip())]
        out.append(ind + '# all PM runs on pmhost (12-17): stage from 224 / the lake as dc_day.sh did, then run_day.sh under pmhost (no policyserver)')
        out.append(ind + '( flock /work/locks/pm_${D}n.lock bash $F/phday.sh stage $D $P n && env PMHOST=/work/pmhost/build_fdca9e6/pmhost PMHOST_ARGS="--cpu-base 26" TAG=n bash $F/phday.sh run $D - n ) > $D0/ph_${D}n.log 2>&1; R=/work/pmrun/ph/${D}n')
        n_alpha += 1
    elif re.match(r'\s*if \[ ! -s \$JZ \]; then R=\$D0/\$\{D\}\$T', ln):
        out.append('st layer1 "dump run off: PM runs on pmhost only, which has no end-of-day dump yet (12-17)"')
        out.append(ln.replace('if [ ! -s $JZ ]; then', 'if false; then', 1))
        n_dump += 1
    else:
        out.append(ln)
if (n_alpha, n_dump) != (1, 1):
    sys.exit(f'patch points found: alpha {n_alpha} dump {n_dump}, want 1 / 1')
open('/work/gt79x/ff43/nightly.sh', 'w').write('\n'.join(out))
print('ok')
