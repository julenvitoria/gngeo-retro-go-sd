#!/usr/bin/env python3
"""
hot68k.py -- chooses the 68000 handlers that go to ITCM, from what games run.

    make host
    NEO_OPHIST=GAME1.txt ./gngeo_host GAME1.gno        (and play, or NEO_REPLAY=1)
    make
    src/cpu68k/hot68k.py --elf build/core/gngeo_core.elf *.txt > src/cpu68k/hot68k.txt
    make clean all

Each GAME.txt: "opcode count" per line (hex opcode, decimal count).

A handler's worth is its share of the instructions (the mean over the games)
per byte; the best ones are taken until they fill --bytes. The rest run from
RAM, through the instruction cache. Sizes come from the built core, whatever
list it was built with.
"""
import argparse
import collections
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def sizes(elf, nm):
    syms = set()
    for line in subprocess.run([nm, elf], capture_output=True, text=True, check=True).stdout.splitlines():
        p = line.split()
        if len(p) == 3 and p[1] in 'tT' and not p[2].startswith('$'):
            syms.add((int(p[0], 16) & ~1, p[2]))
    addrs = sorted({a for a, _ in syms})
    end = dict(zip(addrs, addrs[1:] + [addrs[-1]]))
    return {n: end[a] - a for a, n in syms}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--elf', required=True)
    ap.add_argument('--bytes', type=int, default=8400)
    ap.add_argument('--nm', default=os.path.join(os.environ.get('GCC_PATH', ''), 'arm-none-eabi-nm'))
    ap.add_argument('counts', nargs='+')
    a = ap.parse_args()
    import gen68k
    with open(os.path.join(HERE, 'generate.sh')) as f:      # the same handlers as the build's
        text = f.read()
    gen68k.set_options(text[text.index('OPTIONS="') + 9:].split('"')[0].split())
    g = gen68k.Gen()
    for fam in gen68k.FAMILIES:
        fam(g)
    with tempfile.TemporaryDirectory(dir=HERE) as d:
        gen68k.gen_fallbacks(g, os.path.join(HERE, '..', 'gngeo', 'm68k'), d)
    by_idx = {h.idx: h for h in g.handlers}
    size = sizes(a.elf, a.nm)
    heat = []
    for path in a.counts:
        with open(path) as f:
            ops = {int(o, 16): int(n) for o, n in (line.split() for line in f)}
        c, total = collections.Counter(), sum(ops.values())
        for o, n in ops.items():
            c[by_idx[g.table[o]].name] += n / total
        heat.append(c)
    worth = {n: sum(c[n] for c in heat) / len(heat) for c in heat for n in c}
    chosen, used = set(), 0
    for n in sorted(worth, key=lambda n: (-worth[n] / size[n], n)):
        if used + size[n] > a.bytes:
            break
        chosen.add(n)
        used += size[n]
    share = [100 * sum(c[n] for n in chosen) for c in heat]
    print('# The 68000 handlers that go to ITCM: made by hot68k.py, do not edit.')
    print('# %d handlers, %d bytes: %.1f%% of the instructions of %d games (from %.1f%% to %.1f%%).' % (
        len(chosen), used, sum(share) / len(share), len(share), min(share), max(share)))
    print('\n'.join(sorted(h.musashi or h.name for h in g.handlers if h.name in chosen)))


if __name__ == '__main__':
    main()
