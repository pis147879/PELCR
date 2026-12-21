#!/usr/bin/env python3
"""build_viewer.py [--svg] OUT.html TITLE RUN1.jsonl LABEL1 [RUN2.jsonl LABEL2]
   (OUT.json: the data alone, for viewer.html served beside a data.json)
   The dump is read line by line (also .gz); the page gets keyframes and the differences between steps
   and is drawn on a canvas (viewer.html), with a zoom that keeps the nodes and the strokes at the same
   size on the screen.  Layout a strati always; the free layout too when the dump is under 50 MB.
   --svg: the first version (one snapshot per step, SVG, template viewer-svg.html), only for small runs.

Step viewer of PELCR runs on one rank (dump of PELCR_STEPDUMP, visore patch): one step per message
taken from the queue.  The position of a node is fixed from its first appearance: a new node is placed
near its neighbours with the old nodes pinned, so the layout of the nodes that do not change stays the
same from one graph to the next.  Same ids before the two runs diverge give the same positions."""
import json, math, random, re, sys

TAG = {1: 'ADD', 3: 'EOT', 13: 'ADDREV', 14: 'EOTADD'}
LEFT, RIGHT = 1, 0

def opener(path):
    if path.endswith('.gz'):
        import gzip
        return gzip.open(path, 'rt')
    return open(path)

def load(path):
    return [json.loads(l) for l in opener(path)]

def stream(path):
    with opener(path) as f:
        for l in f:
            yield json.loads(l)

def ita(ev):
    s = ev
    rules = [
        (r'^n(\d+): XJ from n(\d+) and XI from n(\d+): product 0$', r'n\1: prodotto nullo fra XJ (da n\2) e XI (da n\3)'),
        (r'^n(\d+): one, XI from n(\d+) removed: n(\d+) gets an edge from n(\d+) weight (\S*)( \(both one\))?$',
         lambda m: f"n{m[1]}: ottimizzazione dell'uno, tolto XI (da n{m[2]}): n{m[3]} riceve un arco da n{m[4]} di peso {m[5]}" + (' (entrambi i residui uno)' if m[6] else '')),
        (r'^n(\d+): one, XJ from n(\d+) removed: n(\d+) gets an edge from n(\d+) weight (\S*)( \(both one\))?$',
         lambda m: f"n{m[1]}: ottimizzazione dell'uno, tolto XJ (da n{m[2]}): n{m[3]} riceve un arco da n{m[4]} di peso {m[5]}" + (' (entrambi i residui uno)' if m[6] else '')),
        (r'^n(\d+): fire, new (hot|cold) node n(\d+): (LEFT|RIGHT) edge to n(\d+) \(source of XJ, weight (\S*)\), (LEFT|RIGHT) edge to n(\d+) \(source of XI, weight (\S*)\)( \[mirrored\])?$',
         lambda m: f"n{m[1]}: fire, nuovo nodo {'caldo' if m[2]=='hot' else 'freddo'} n{m[3]}: esce a {'sinistra' if m[4]=='LEFT' else 'destra'} l'arco verso n{m[5]} (sorgente di XJ, peso {m[6]}), a {'sinistra' if m[7]=='LEFT' else 'destra'} quello verso n{m[8]} (sorgente di XI, peso {m[9]})" + (' [rovesciato]' if m[10] else '')),
        (r'^EOT closes the (LEFT|RIGHT) side of n(\d+)$', lambda m: f"EOT: chiuso il lato {'sinistro' if m[1]=='LEFT' else 'destro'} di n{m[2]}"),
        (r'^remove n(\d+)$', r'n\1 rimosso (entrambi i lati chiusi)'),
        (r'^n(\d+): the ADDREV (\S*) held here changes the arriving edge from n(\d+): (\S*)$', r"n\1: l'ADDREV \2 tenuto qui cambia il peso dell'arco che arriva da n\3 (\4)"),
        (r'^n(\d+): unary edge from n(\d+) \((LEFT|RIGHT) side\): stays with weight 1, \((\S*), ADDREV\) sent to n(\d+)$',
         lambda m: f"n{m[1]}: arco unario da n{m[2]} (lato {'sinistro' if m[3]=='LEFT' else 'destro'}): resta con peso 1, ({m[4]}, ADDREV) inviato a n{m[5]}"),
        (r'^n(\d+): \((\S*), ADDREV\) from n(\d+) arrives on the (LEFT|RIGHT) side$',
         lambda m: f"n{m[1]}: arriva ({m[2]}, ADDREV) da n{m[3]} sul lato {'sinistro' if m[4]=='LEFT' else 'destro'}"),
        (r'^n(\d+): the edge from n(\d+) is unary: weight 1, \((\S*), ADDREV\) forwarded to n(\d+)$', r"n\1: l'arco da n\2 è unario: peso 1, (\3, ADDREV) inoltrato a n\4"),
    ]
    for pat, rep in rules:
        if re.match(pat, s):
            return re.sub(pat, rep, s)
    return s

def present(st):
    ids = set(n[0] for n in st['n'])
    for e in st['e']:
        ids.add(e[0]); ids.add(e[2])
    for q in st['q']:
        ids.add(q[1]); ids.add(q[4])
    ids.discard(0); ids.discard(-1)
    return ids

def links(st):
    L = []
    for e in st['e']:
        L.append((e[2], e[0]))
    for q in st['q']:
        if q[0] != 3:
            L.append((q[1], q[4]))
    return [(a, b) for a, b in L if a > 0 and b > 0 and a != b]

# a node is drawn as a box with a port on each side: about 52 x 20 units.  Two nodes present at the
# same step must not overlap: GX x GY is the free room around a node.
GX, GY = 66.0, 30.0

def free(p, placed):
    return all(abs(p[0] - q[0]) >= GX or abs(p[1] - q[1]) >= GY for q in placed)

def nearest_free(p, placed):
    """the first point without overlaps on a spiral around p (deterministic)"""
    if free(p, placed):
        return p
    for ring in range(1, 80):
        r = 9.0 * ring
        n = 8 + 4 * ring
        for k in range(n):
            a = 2 * math.pi * k / n
            q = (p[0] + r * math.cos(a), p[1] + r * math.sin(a) * 0.6)
            if free(q, placed):
                return q
    return p

def layout(run, K=70.0):
    """incremental layout: the position of a node is fixed when it first appears.  The new nodes of a
    step start near their neighbours, move under the forces (repulsion in a metric that is wider than
    tall, like the nodes; attraction toward the neighbours) with the old nodes pinned, and are then put
    on the nearest point where they overlap no node present at that step."""
    pos = {}
    for st in run:
        ids = present(st)
        new = [i for i in sorted(ids) if i not in pos]
        if not new:
            continue
        L = links(st)
        nb = {}
        for a, b in L:
            nb.setdefault(a, set()).add(b); nb.setdefault(b, set()).add(a)
        old = [i for i in ids if i in pos]
        if old:
            cx = sum(pos[i][0] for i in old) / len(old); cy = sum(pos[i][1] for i in old) / len(old)
        else:
            cx = cy = 0.0
        P = {}
        for i in new:
            rnd = random.Random(i * 7919 + 17)
            known = [pos[j] for j in nb.get(i, ()) if j in pos]
            if known:
                x = sum(p[0] for p in known) / len(known); y = sum(p[1] for p in known) / len(known)
            else:
                x, y = cx, cy
            a = rnd.random() * 2 * math.pi
            P[i] = [x + K * 0.8 * math.cos(a), y + K * 0.8 * math.sin(a)]
        live = old + new
        for it in range(240):
            t = K * 0.25 * (1 - it / 240) + 0.5
            for i in new:
                fx = fy = 0.0
                xi, yi = P[i]
                for j in live:
                    if j == i:
                        continue
                    xj, yj = (P[j] if j in P else pos[j])
                    dx, dy = (xi - xj) / 1.8, yi - yj
                    d2 = dx * dx + dy * dy + 0.01
                    if d2 < (4 * K) ** 2:
                        f = K * K / d2
                        fx += dx * 1.8 * f; fy += dy * f
                for j in nb.get(i, ()):
                    xj, yj = (P[j] if j in P else pos.get(j, (xi, yi)))
                    dx, dy = xj - xi, yj - yi
                    d = math.sqrt(dx * dx + dy * dy) + 1e-6
                    f = d / K
                    fx += dx * f; fy += dy * f
                n = math.sqrt(fx * fx + fy * fy) + 1e-9
                P[i][0] += fx / n * min(n, t); P[i][1] += fy / n * min(n, t)
        placed = [pos[i] for i in old]
        for i in new:
            q = nearest_free((P[i][0], P[i][1]), placed)
            pos[i] = (round(q[0], 1), round(q[1], 1))
            placed.append(pos[i])
    return pos

# layout a strati ("combustione che sale"): gli archi vanno dall'alto (sorgente, assioma) al basso
# (bersaglio, cut).  Il livello di un nodo è fissato quando compare: 0 per un nodo senza archi uscenti,
# altrimenti 1 + il massimo livello dei nodi verso cui escono i suoi archi (nel grafo o in coda).  Un nodo
# nuovo di un fire esce verso le sorgenti di XJ e di XI, quindi sta sopra di loro: la nuova generazione
# (le sorgenti dei residui in coda) sale.  I nodi freddi stanno a sinistra di x = -GAP, i caldi a destra
# di +GAP.  Dentro una riga un nodo va al baricentro dei suoi vicini già piazzati, sul punto libero più
# vicino fra i nodi presenti nello stesso passo; poi non si muove più.
DY, GAP = 80.0, 40.0

def coldness(st, cold):
    for n in st['n']:
        cold[n[0]] = n[1]
    for q in st['q']:
        cold.setdefault(q[1], 1 if q[3] == 0 else 0)      # sto dei messaggi: IN = 1 caldo, OUT = 0 freddo
        cold.setdefault(q[4], 1 if q[6] == 0 else 0)

def layered(run):
    pos, lev, cold = {}, {}, {}
    for st in run:
        coldness(st, cold)
        ids = present(st)
        new = sorted(i for i in ids if i not in pos)
        if not new:
            continue
        outs, nbs = {}, {}
        for a, b in links(st):                 # a = sorgente, b = bersaglio
            outs.setdefault(a, set()).add(b)
            nbs.setdefault(a, set()).add(b); nbs.setdefault(b, set()).add(a)
        state = {}
        def L(i):
            if i in lev:
                return lev[i]
            if state.get(i) == 1:              # ciclo fra nodi nuovi: lo si rompe qui
                return 0
            state[i] = 1
            ts = [t for t in outs.get(i, ()) if t != i]
            v = 1 + max(L(t) for t in ts) if ts else 0
            state[i] = 2
            lev[i] = v
            return v
        for i in new:
            L(i)
        band = lambda i: -1 if cold.get(i) else 1
        # posizione provvisoria: baricentro dei vicini già piazzati; gli altri in fila per id nella loro riga
        X = {}
        rowcount = {}
        for i in new:
            known = [pos[j][0] for j in nbs.get(i, ()) if j in pos]
            if known:
                X[i] = sum(known) / len(known)
            else:
                c = rowcount.get((lev[i], band(i)), 0); rowcount[(lev[i], band(i))] = c + 1
                X[i] = band(i) * (GAP + GX / 2 + c * GX)
        if len(new) > 3:                       # grafo iniziale: qualche passata di baricentri
            for _ in range(8):
                for i in new:
                    v = [pos[j][0] if j in pos else X[j] for j in nbs.get(i, ()) if j in pos or j in X]
                    if v:
                        X[i] = 0.5 * X[i] + 0.5 * sum(v) / len(v)
        occupied = {}
        for j in ids:
            if j in pos:
                occupied.setdefault(lev[j], []).append(pos[j][0])
        for i in sorted(new, key=lambda i: (lev[i], X[i], i)):
            row = occupied.setdefault(lev[i], [])
            b = band(i)
            x0 = min(X[i], -GAP - GX / 2) if b < 0 else max(X[i], GAP + GX / 2)
            x = x0
            for k in range(0, 4000):
                cand = x0 + (k + 1) // 2 * 6.0 * (1 if k % 2 else -1)
                if (b < 0 and cand > -GAP - GX / 2) or (b > 0 and cand < GAP + GX / 2):
                    continue
                if all(abs(cand - o) >= GX for o in row):
                    x = cand
                    break
            pos[i] = (round(x, 1), -lev[i] * DY)
            row.append(x)
    return pos, lev, cold

def pack(run, label):
    E, Ei, Q, Qi = [], {}, [], {}
    def ei(t):
        if t not in Ei:
            Ei[t] = len(E); E.append(t)
        return Ei[t]
    def qi(t):
        if t not in Qi:
            Qi[t] = len(Q); Q.append(t)
        return Qi[t]
    steps = []
    for st in run:
        cnt = {}
        es = []
        for e in st['e']:
            k = tuple(e); cnt[k] = cnt.get(k, 0) + 1
            es.append(ei(k + (cnt[k],)))
        cnt = {}
        qs = []
        for q in st['q']:
            k = tuple(q); cnt[k] = cnt.get(k, 0) + 1
            qs.append(qi(k + (cnt[k],)))
        steps.append({'c': st['c'], 'm': (qi(tuple(st['m']) + (0,)) if st['m'] else -1),
                      'n': st['n'], 'e': es, 'q': qs, 'ev': [ita(x) for x in st['ev']]})
    return {'label': label, 'E': [list(x) for x in E], 'Q': [list(x) for x in Q], 'steps': steps}

# ---- formato a differenze: fotogrammi chiave e differenze fra un passo e il successivo -------------------------------
KF = 256          # un fotogramma chiave (stato completo) ogni KF passi

def pack_grande(path, label):
    W, Wi = [], {}
    def wi(w):
        if w not in Wi:
            Wi[w] = len(W); W.append(w)
        return Wi[w]
    E, Ei, Q, Qi = [], {}, [], {}
    def ei(t):
        if t not in Ei:
            Ei[t] = len(E); E.append([t[0], t[1], t[2], t[3], wi(t[4]), t[5], t[6]])
        return Ei[t]
    def qi(t):
        if t not in Qi:
            Qi[t] = len(Q); Q.append([t[0], t[1], t[2], t[3], t[4], t[5], t[6], wi(t[7]), t[8]])
        return Qi[t]
    C, M, EV, D, K, P = [], [], [], [], [], []
    F = []
    pe, pq, pn = set(), set(), {}
    for s, st in enumerate(stream(path)):
        cnt = {}; es = set()
        for e in st['e']:
            t = tuple(e); cnt[t] = cnt.get(t, 0) + 1
            es.add(ei(t + (cnt[t],)))
        cnt = {}; qs = set()
        for q in st['q']:
            t = tuple(q); cnt[t] = cnt.get(t, 0) + 1
            qs.add(qi(t + (cnt[t],)))
        ns = {n[0]: n for n in st['n']}
        C.extend(st['c'])
        P.append(st.get('p', 0))          # the root (0 until the first message reaches it)
        if st.get('f'):
            F = st['f']                   # the free variables: [id, name]
        M.append(qi(tuple(st['m']) + (0,)) if st['m'] else -1)
        EV.append([ita(x) for x in st['ev']])
        D.append([sorted(es - pe), sorted(pe - es), sorted(qs - pq), sorted(pq - qs),
                  [n for i, n in ns.items() if pn.get(i) != n], sorted(i for i in pn if i not in ns)])
        if s % KF == 0:
            K.append({'s': s, 'e': sorted(es), 'q': sorted(qs), 'n': list(ns.values())})
        pe, pq, pn = es, qs, ns
    return {'label': label, 'W': W, 'E': E, 'Q': Q, 'C': C, 'M': M, 'EV': EV, 'D': D, 'K': K, 'KF': KF,
            'P': P if any(P) else None, 'F': F}

def first_difference(pa, pb):
    for i, (a, b) in enumerate(zip(stream(pa), stream(pb))):
        if (a['e'], a['q'], a['ev'], a['n']) != (b['e'], b['q'], b['ev'], b['n']):
            return i
    return None

def readback_sources():
    """the Python of the read-back (agents/readback with its vendored decoder), for the button of the page
    that reads back the graph of a step in the browser (Pyodide); {} if not found"""
    import os
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    rb = os.path.join(root, 'agents', 'readback')
    files = {}
    if not os.path.isfile(os.path.join(rb, 'pelcr_c_readback.py')):
        return files
    files['agents/readback/pelcr_c_readback.py'] = open(os.path.join(rb, 'pelcr_c_readback.py')).read()
    for d, _, names in os.walk(os.path.join(rb, 'vendor')):
        for n in sorted(names):
            if n.endswith('.py'):
                full = os.path.join(d, n)
                files[os.path.relpath(full, root)] = open(full).read()
    return files

def main_grande(out, title, args):
    import os
    data = {'title': title, 'runs': [], 'first': None, 'py': readback_sources()}
    paths = [args[k] for k in range(0, len(args), 2)]
    if len(paths) == 2:
        data['first'] = first_difference(*paths)
    for k in range(0, len(args), 2):
        p = pack_grande(args[k], args[k + 1])
        posL, lev, cold = layered(stream(args[k]))
        p['posL'] = {str(i): v for i, v in posL.items()}
        if os.path.getsize(args[k]) < 50e6:
            p['pos'] = {str(i): v for i, v in layout(load(args[k])).items()}
        p['lev'] = {str(i): v for i, v in lev.items()}
        p['DY'] = DY
        data['runs'].append(p)
    js = json.dumps(data, separators=(',', ':'))
    if out.endswith('.json'):
        open(out, 'w').write(js)
        return
    tpl = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'viewer.html')).read()
    open(out, 'w').write(tpl.replace('/*DATA*/null', js))

def main():
    import os
    argv = sys.argv[1:]
    svg = '--svg' in argv
    argv = [a for a in argv if a not in ('--svg', '--grande')]
    out, title, args = argv[0], argv[1], argv[2:]
    if not svg:
        main_grande(out, title, args)
        return
    runs = []
    for k in range(0, len(args), 2):
        r = load(args[k])
        runs.append((r, args[k + 1]))
    data = {'title': title, 'runs': []}
    first = None
    if len(runs) == 2:
        a, b = runs[0][0], runs[1][0]
        for i in range(min(len(a), len(b))):
            if (a[i]['e'], a[i]['q'], a[i]['ev'], a[i]['n']) != (b[i]['e'], b[i]['q'], b[i]['ev'], b[i]['n']):
                first = i; break
    data['first'] = first
    for r, lab in runs:
        p = pack(r, lab)
        pos = layout(r)
        p['pos'] = {str(k): v for k, v in pos.items()}
        posL, lev, cold = layered(r)
        p['posL'] = {str(k): v for k, v in posL.items()}
        p['lev'] = {str(k): v for k, v in lev.items()}
        p['DY'] = DY
        data['runs'].append(p)
    if out.endswith('.json'):
        # the data alone: viewer.html, unchanged, reads data.json beside it (a page published from files)
        open(out, 'w').write(json.dumps(data, separators=(',', ':')))
        return
    tpl = open(__file__.replace('build_viewer.py', 'viewer-svg.html')).read()
    open(out, 'w').write(tpl.replace('/*DATA*/null', json.dumps(data, separators=(',', ':'))))

if __name__ == '__main__':
    main()
