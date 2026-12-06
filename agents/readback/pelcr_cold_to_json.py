"""The final graph of a run with PELCR_COLD_SINK=<dir> as a read-back dump.

  python3 pelcr_cold_to_json.py <dir or .cold files> -o <dump.json> [--term K]

Each rank writes the edges toward its cold nodes in <dir>/<term>-np<N>-rank<r>-t<K>.cold (coldsink.c):

  E <target> <target side> <source> <source side> <weight>
  P <root>                 (the process of the root)
  F <node> <name>          (the free variables)

where a node is <creator>:<key>.  The dump has the format of read_back.c (pelcr-dump-1), so that
pelcr_c_readback.py reads it as the dump of a run on one process.
"""
import glob
import json
import os
import re
import sys


def cold_files(paths, term=None):
    files = []
    for p in paths:
        if os.path.isdir(p):
            files += glob.glob(os.path.join(p, '*.cold'))
        else:
            files.append(p)
    if term is not None:
        files = [f for f in files if re.search(r'-t%d\.cold$' % term, f)]
    return sorted(files)


def convert(files):
    principal, free, edges, nodes = '', [], [], set()
    for f in files:
        with open(f) as fh:
            for line in fh:
                if line.startswith('E '):
                    _, t, ts, s, ss, w = line.rstrip('\n').split(' ', 5)
                    edges.append({'target': t, 'target_side': int(ts), 'source': s, 'source_side': int(ss),
                                  'weight': w})
                    nodes.add(t)
                    nodes.add(s)
                elif line.startswith('P '):
                    principal = line.split()[1]
                elif line.startswith('F '):
                    _, v, name = line.rstrip('\n').split(' ', 2)
                    free.append({'id': v, 'name': name})
    return {'format': 'pelcr-dump-1', 'principal': principal, 'free': free,
            'nodes': [{'id': v, 'part': 'cold'} for v in sorted(nodes)], 'edges': edges}


def main(argv):
    out, term, paths = None, None, []
    it = iter(argv)
    for a in it:
        if a == '-o':
            out = next(it)
        elif a == '--term':
            term = int(next(it))
        else:
            paths.append(a)
    files = cold_files(paths, term)
    if not files or out is None:
        print(__doc__)
        return 2
    d = convert(files)
    with open(out, 'w') as fh:
        json.dump(d, fh)
    print('%s: %d nodes, %d edges from %d files' % (out, len(d['nodes']), len(d['edges']), len(files)))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
