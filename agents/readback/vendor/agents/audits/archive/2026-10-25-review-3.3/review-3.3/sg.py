"""Choice sharing graphs of main.tex (claude-split @780ebe5), sections 3.1-3.3:
translation tau, decorated local reduction, addressed read-back V_G.

Ports.  Out-ports: lam 'm', app 'f', fan 'p', cho 'm', ax '-','+'.
        In-ports : lam 'b','p'; app 'm','a'; fan i (int); cho 0,1; cut '-','+'; root 'T'; var 'v'.
An edge joins an out-port to an in-port.
"""
import itertools, random

OUT = {('lam', 'm'), ('app', 'f'), ('fan', 'p'), ('cho', 'm'), ('ax', '-'), ('ax', '+')}
PRINCIPAL = {'lam': 'm', 'app': 'f', 'fan': 'p', 'cho': 'm'}
FULL_ADDRESS = False   # frames use family addresses (paper, commit 93f1004)


class Graph:
    def __init__(self):
        self.nodes = {}      # id -> dict(type=..., ...)
        self.link = {}       # (id, port) -> (id, port)
        self.ctr = itertools.count()
        self.fam = itertools.count()
        self.ev = itertools.count()

    # ------------------------------------------------------------ basics
    def new(self, typ, **kw):
        i = next(self.ctr)
        d = dict(type=typ)
        d.update(kw)
        self.nodes[i] = d
        return i

    def typ(self, v):
        return self.nodes[v]['type']

    def is_out(self, port):
        v, p = port
        t = self.typ(v)
        if t == 'fan':
            return p == 'p'
        if t == 'cho':
            return p == 'm'
        return (t, p) in OUT

    def edge(self, a, b):
        assert a not in self.link and b not in self.link, (a, b)
        assert self.is_out(a) != self.is_out(b), ('orientation', a, b, self.nodes[a[0]], self.nodes[b[0]])
        self.link[a] = b
        self.link[b] = a

    def unlink(self, a):
        b = self.link.pop(a)
        del self.link[b]
        return b

    def connect(self, a, b):
        """orientation-correct connection <a,b>"""
        oa, ob = self.is_out(a), self.is_out(b)
        if oa != ob:
            self.edge(a, b)
        elif oa:  # two out-ports: cut
            c = self.new('cut')
            self.edge(a, (c, '-'))
            self.edge(b, (c, '+'))
        else:     # two in-ports: axiom
            x = self.new('ax')
            self.edge((x, '-'), a)
            self.edge((x, '+'), b)

    def aux_ports(self, v):
        n = self.nodes[v]
        t = n['type']
        if t == 'lam':
            return ['b', 'p']
        if t == 'app':
            return ['m', 'a']
        if t == 'cho':
            return [0, 1]
        if t == 'fan':
            return list(range(len(n['lifts'])))
        raise ValueError(t)

    def depth(self, v):
        return self.nodes[v]['depth']

    def addr(self, v):
        """Address recorded in read-back frames.  Since commit 93f1004 the paper uses the
        family address fam_G(v) = (A_v, o_G(v)), without the depth; set FULL_ADDRESS = True
        to use the oracle address (A_v, d_G(v), o_G(v)) of the earlier version."""
        n = self.nodes[v]
        if n['type'] == 'fan':
            a = ('F', n['family'], n['depth'], tuple(n['lifts']))
        else:
            assert n['type'] == 'cho' and n['mode'] == 'router'
            a = ('R', n['event'], n['depth'], (1, 1))
        return a if FULL_ADDRESS else (a[0], a[1], a[3])

    def lift(self, v, i):
        n = self.nodes[v]
        if n['type'] == 'fan':
            return n['lifts'][i]
        return 1


# ---------------------------------------------------------------- terms
# terms: ('var', x) | ('lam', x, t) | ('app', t, u) | ('cho', t, u)

def occ(t, x):
    """ordered occurrence positions of free x in t (positions = strings over b f a 0 1)"""
    k = t[0]
    if k == 'var':
        return [''] if t[1] == x else []
    if k == 'lam':
        return [] if t[1] == x else ['b' + q for q in occ(t[2], x)]
    if k == 'app':
        return ['f' + q for q in occ(t[1], x)] + ['a' + q for q in occ(t[2], x)]
    return ['0' + q for q in occ(t[1], x)] + ['1' + q for q in occ(t[2], x)]


def fv(t):
    k = t[0]
    if k == 'var':
        return {t[1]}
    if k == 'lam':
        return fv(t[2]) - {t[1]}
    return fv(t[1]) | fv(t[2])


def translate(t):
    """tau(t): returns graph with root node; free variables get boundary var nodes"""
    # Simpler: two-pass construction with explicit occurrence slots.
    G2 = Graph()
    root = G2.new('root')
    G2.root = root

    def build(t, depth, attach_to):
        """build tau(t) and connect its root connection to port attach_to.
        returns dict var -> list of ports (in order) that must be connected to
        the auxiliary ports of the variable's fan (each is the port the occurrence
        is attached to)."""
        k = t[0]
        if k == 'var':
            return {t[1]: [attach_to]}
        if k == 'lam':
            x = t[1]
            lam = G2.new('lam', depth=depth)
            G2.connect((lam, 'm'), attach_to)
            occs = build(t[2], depth, (lam, 'b'))
            os_ = occs.pop(x, [])
            positions = occ(t[2], x)
            assert len(positions) == len(os_)
            lifts = [q.count('a') for q in positions]
            f = G2.new('fan', depth=depth, family=next(G2.fam), lifts=lifts)
            G2.nodes[f]['classes'] = [('br', f, i) for i in range(len(lifts))]
            G2.edge((f, 'p'), (lam, 'p'))
            for i, target in enumerate(os_):
                G2.connect((f, i), target)
            return occs
        if k == 'app':
            a = G2.new('app', depth=depth)
            G2.connect((a, 'm'), attach_to)
            o1 = build(t[1], depth, (a, 'f'))
            o2 = build(t[2], depth + 1, (a, 'a'))
            return {x: o1.get(x, []) + o2.get(x, []) for x in set(o1) | set(o2)}
        if k == 'cho':
            c = G2.new('cho', depth=depth, mode='constructor', family=next(G2.fam))
            G2.nodes[c]['classes'] = [('cb', c, 0), ('cb', c, 1)]
            G2.connect((c, 'm'), attach_to)
            o1 = build(t[1], depth, (c, 0))
            o2 = build(t[2], depth, (c, 1))
            return {x: o1.get(x, []) + o2.get(x, []) for x in set(o1) | set(o2)}
        raise ValueError(k)

    occs = build(t, 0, (root, 'T'))
    for x, ports in sorted(occs.items()):
        positions = occ(t, x)
        lifts = [q.count('a') for q in positions]
        f = G2.new('fan', depth=0, family=next(G2.fam), lifts=lifts)
        G2.nodes[f]['classes'] = [('br', f, i) for i in range(len(lifts))]
        vn = G2.new('var', name=x)
        G2.edge((f, 'p'), (vn, 'v'))
        for i, target in enumerate(ports):
            G2.connect((f, i), target)
    return G2


# ---------------------------------------------------------------- reduction
def active_pairs(G):
    """yield (kind, data) for every cut / axiom-cut configuration"""
    res = []
    for v, n in list(G.nodes.items()):
        if n['type'] != 'cut':
            continue
        a = G.link[(v, '-')]
        b = G.link[(v, '+')]
        # axiom-cut
        for (port, other) in ((a, b), (b, a)):
            if G.typ(port[0]) == 'ax':
                res.append(('axcut', (v, port[0])))
                break
        else:
            u, w = a[0], b[0]
            tu, tw = G.typ(u), G.typ(w)
            if tu in PRINCIPAL and tw in PRINCIPAL and a[1] == PRINCIPAL[tu] and b[1] == PRINCIPAL[tw]:
                res.append(('pair', (v, u, w)))
    return res


def is_sharing(G, v):
    n = G.nodes[v]
    return n['type'] == 'fan' or (n['type'] == 'cho' and n['mode'] == 'router')


def classify(G, cut, u, w):
    """return (rule, carrier, crossed) or ('stuck', reason)"""
    nu, nw = G.nodes[u], G.nodes[w]
    tu, tw = nu['type'], nw['type']
    du, dw = nu['depth'], nw['depth']
    if {tu, tw} == {'app', 'lam'}:
        return ('beta',) if du == dw else ('stuck', 'app-lam different depth %d %d' % (du, dw))
    su, sw = is_sharing(G, u), is_sharing(G, w)
    if su and sw:
        if tu == tw == 'fan' and nu['family'] == nw['family'] and du == dw:
            if len(nu['lifts']) == len(nw['lifts']) and nu['classes'] == nw['classes']:
                return ('annihilate',)
            return ('stuck', 'same family fans with different branch classes')
        if tu == tw == 'cho' and nu['event'] == nw['event'] and du == dw:
            return ('annihilate',)
        if du < dw:
            return ('commute', u, w)
        if dw < du:
            return ('commute', w, u)
        return ('stuck', 'sharing nodes at equal depth, not matching: %s %s' % (tu, tw))
    if su or sw:
        c, r = (u, w) if su else (w, u)
        if G.depth(c) < G.depth(r):
            return ('commute', c, r)
        return ('stuck', 'sharing %s depth %d vs proper %s depth %d' % (G.typ(c), G.depth(c), G.typ(r), G.depth(r)))
    # both proper
    if {tu, tw} == {'cho', 'app'}:
        c, r = (u, w) if tu == 'cho' else (w, u)
        if G.depth(c) == G.depth(r):
            return ('dist', c, r)
        return ('stuck', 'constructor vs app at different depths')
    return ('stuck', 'proper pair %s-%s' % (tu, tw))


def ctx(G, v, p):
    return G.link[(v, p)]


def fire(G, kind, data):
    if kind == 'axcut':
        cut, ax = data
        # the cut port attached to the axiom, the axiom port attached to the cut
        for cp in ('-', '+'):
            if G.link[(cut, cp)][0] == ax:
                break
        axp = G.link[(cut, cp)][1]
        other_cut = '+' if cp == '-' else '-'
        other_ax = '+' if axp == '-' else '-'
        b = G.link[(cut, other_cut)]
        a = G.link[(ax, other_ax)]
        if a == (cut, other_cut):  # loop
            raise RuntimeError('ax-cut loop')
        for p in ('-', '+'):
            if (cut, p) in G.link:
                G.unlink((cut, p))
            if (ax, p) in G.link:
                G.unlink((ax, p))
        del G.nodes[cut]
        del G.nodes[ax]
        G.connect(a, b)
        return 'axcut'
    cut, u, w = data
    cl = classify(G, cut, u, w)
    if cl[0] == 'stuck':
        raise RuntimeError('fire stuck')
    # remove cut
    G.unlink((cut, '-'))
    G.unlink((cut, '+'))
    del G.nodes[cut]
    if cl[0] in ('beta', 'annihilate'):
        if cl[0] == 'beta':
            a, l = (u, w) if G.typ(u) == 'app' else (w, u)
            pairs = [((a, 'm'), (l, 'b')), ((a, 'a'), (l, 'p'))]
        else:
            pairs = [((u, i), (w, i)) for i in G.aux_ports(u)]
        exposed = []
        for (p1, p2) in pairs:
            exposed.append((G.unlink(p1), G.unlink(p2)))
        del G.nodes[u]
        del G.nodes[w]
        for x, y in exposed:
            G.connect(x, y)
        return cl[0]
    # commutation / distribution
    _, c, r = cl
    nc, nr = dict(G.nodes[c]), dict(G.nodes[r])
    cports = G.aux_ports(c)
    rports = G.aux_ports(r)
    xs = [G.unlink((c, p)) for p in cports]
    ys = [G.unlink((r, p)) for p in rports]
    del G.nodes[c]
    del G.nodes[r]
    rcopies = []
    for i, cp in enumerate(cports):
        d = dict(nr)
        d['depth'] = nr['depth'] + G.lift_of(nc, cp) - 1
        rcopies.append(G.new(d.pop('type'), **d))
    ccopies = []
    for j, rp in enumerate(rports):
        d = dict(nc)
        if cl[0] == 'dist' and j == 1:
            d['mode'] = 'router'
            d['event'] = ('ev', next(G.ev))
        ccopies.append(G.new(d.pop('type'), **d))
    for i, cp in enumerate(cports):
        G.connect(xs[i], (rcopies[i], PRINCIPAL[nr['type']]))
    for i, cp in enumerate(cports):
        for j, rp in enumerate(rports):
            G.connect((rcopies[i], rp), (ccopies[j], cp))
    for j, rp in enumerate(rports):
        G.connect((ccopies[j], PRINCIPAL[nc['type']]), ys[j])
    return cl[0]


def _lift_of(self, n, cp):
    if n['type'] == 'fan':
        return n['lifts'][cp]
    return 1


Graph.lift_of = _lift_of


# ---------------------------------------------------------------- read-back
class RBError(Exception):
    pass


def store_in(K, d, L, frame_head):
    M = max(K.keys(), default=-1)
    new = {n: K[n] for n in K if n < d}
    new[d] = frame_head + (tuple(K.get(d + k) for k in range(L)),)
    for n in range(d + 1, M - L + 2):
        if K.get(n + L - 1) is not None:
            new[n] = K[n + L - 1]
    return {n: c for n, c in new.items() if c is not None}


def store_out(K, d, L, comps):
    M = max(K.keys(), default=-1)
    new = {n: K[n] for n in K if n < d}
    for k in range(L):
        if comps[k] is not None:
            new[d + k] = comps[k]
    for n in range(d + L, M + L):
        src = n - L + 1
        if src > d and K.get(src) is not None:
            new[n] = K[src]
    return new


def readback(G, maxsteps=200000):
    """returns (tokens, effects-count). Raises RBError on failure."""
    r = G.root
    eps, (v, p) = 1, G.link[(r, 'T')]
    K = {}
    out = []
    for step in range(maxsteps):
        t = G.typ(v)
        n = G.nodes[v]
        if t == 'root':
            if eps == 0 and p == 'T':
                if K:
                    raise RBError('root with non-empty store %r' % (K,))
                return out
            raise RBError('bad root state')
        if t == 'lam':
            d = n['depth']
            name = ('N', v, tuple(K.get(i) for i in range(d)))
            if (eps, p) == (1, 'm'):
                out.append(('lam', name)); q, e2 = 'b', 1
            elif (eps, p) == (0, 'b'):
                q, e2 = 'm', 0
            elif (eps, p) == (0, 'p'):
                out.append(('var', name)); q, e2 = 'p', 1
            else:
                raise RBError('lam clause missing %r' % ((eps, p),))
        elif t == 'app':
            if (eps, p) == (0, 'm'):
                out.append('('); q, e2 = 'f', 0
            elif (eps, p) == (1, 'f'):
                out.append(')'); q, e2 = 'a', 1
            elif (eps, p) == (0, 'a'):
                q, e2 = 'm', 1
            else:
                raise RBError('app clause missing %r' % ((eps, p),))
        elif t == 'var':
            if (eps, p) != (0, 'v'):
                raise RBError('var clause')
            out.append(('var', n['name'])); q, e2 = 'v', 1
        elif t == 'ax':
            if eps != 1:
                raise RBError('ax clause')
            q, e2 = ('-' if p == '+' else '+'), 0
        elif t == 'cut':
            if eps != 0:
                raise RBError('cut clause')
            q, e2 = ('-' if p == '+' else '+'), 1
        elif t == 'fan' or (t == 'cho' and n['mode'] == 'router'):
            X = 'F' if t == 'fan' else 'R'
            d = n['depth']
            a = G.addr(v)
            if eps == 0 and p not in ('p', 'm'):
                L = G.lift(v, p)
                K = store_in(K, d, L, (X, a, p))
                q, e2 = ('p' if t == 'fan' else 'm'), 0
            elif eps == 1 and p in ('p', 'm'):
                top = K.get(d)
                if top is None or top[0] != X or top[1] != a:
                    raise RBError('invalid pop at %s depth %d: top %r, addr %r' % (t, d, top, a))
                i = top[2]
                L = G.lift(v, i)
                K = store_out(K, d, L, top[3])
                q, e2 = i, 1
            else:
                raise RBError('fan/router clause missing')
        elif t == 'cho':  # constructor
            if (eps, p) == (1, 'm'):
                out.append('['); q, e2 = 0, 1
            elif (eps, p) == (0, 0):
                out.append('+'); q, e2 = 1, 1
            elif (eps, p) == (0, 1):
                out.append(']'); q, e2 = 'm', 0
            else:
                raise RBError('constructor clause missing')
        else:
            raise RBError('unknown node %s' % t)
        v, p = G.link[(v, q)]
        eps = e2
    raise RBError('read-back did not terminate')


def parse(tokens):
    pos = [0]

    def term():
        if pos[0] >= len(tokens):
            raise RBError('parse: eof')
        tk = tokens[pos[0]]
        pos[0] += 1
        if isinstance(tk, tuple) and tk[0] == 'var':
            return ('var', tk[1])
        if isinstance(tk, tuple) and tk[0] == 'lam':
            return ('lam', tk[1], term())
        if tk == '(':
            f = term()
            if tokens[pos[0]] != ')':
                raise RBError('parse: )')
            pos[0] += 1
            a = term()
            return ('app', f, a)
        if tk == '[':
            l = term()
            if tokens[pos[0]] != '+':
                raise RBError('parse: +')
            pos[0] += 1
            r = term()
            if tokens[pos[0]] != ']':
                raise RBError('parse: ]')
            pos[0] += 1
            return ('cho', l, r)
        raise RBError('parse: unexpected %r' % (tk,))
    t = term()
    if pos[0] != len(tokens):
        raise RBError('parse: trailing')
    return t


def check_clean(t):
    """bound names pairwise distinct, distinct from free names; every binder-name
    occurrence bound; free names are strings (in V)."""
    binders = []
    problems = []

    def walk(t, env):
        k = t[0]
        if k == 'var':
            x = t[1]
            if isinstance(x, tuple):
                if x not in env:
                    problems.append('unbound binder name')
            return
        if k == 'lam':
            binders.append(t[1])
            walk(t[2], env | {t[1]})
            return
        walk(t[1], env); walk(t[2], env)
    walk(t, frozenset())
    if len(set(binders)) != len(binders):
        problems.append('binder names not pairwise distinct')
    return problems


def debruijn(t, env=()):
    k = t[0]
    if k == 'var':
        x = t[1]
        for i, y in enumerate(env):
            if y == x:
                return ('b', i)
        return ('f', x)
    if k == 'lam':
        return ('L', debruijn(t[2], (t[1],) + env))
    return (k, debruijn(t[1], env), debruijn(t[2], env))


def RB(G):
    toks = readback(G)
    t = parse(toks)
    pr = check_clean(t)
    if pr:
        raise RBError('; '.join(pr))
    return debruijn(t)


# ---------------------------------------------------------------- one transition (for analysis scripts)
_PROPER = {('lam', 1, 'm'): ('b', 1), ('lam', 0, 'b'): ('m', 0), ('lam', 0, 'p'): ('p', 1),
           ('app', 0, 'm'): ('f', 0), ('app', 1, 'f'): ('a', 1), ('app', 0, 'a'): ('m', 1),
           ('var', 0, 'v'): ('v', 1), ('ax', 1, '+'): ('-', 0), ('ax', 1, '-'): ('+', 0),
           ('cut', 0, '+'): ('-', 1), ('cut', 0, '-'): ('+', 1)}
_CONSTR = {(1, 'm'): (0, 1), (0, 0): (1, 1), (0, 1): ('m', 0)}


def step_state(G, eps, v, p, K):
    """One read-back transition without effects.  Stores may contain opaque constants
    (any value that is not a frame tuple); a pop that reads one raises RBError."""
    t = G.typ(v)
    n = G.nodes[v]
    if t in ('lam', 'app', 'var', 'ax', 'cut'):
        q, e2 = _PROPER[(t, eps, p)]
    elif t == 'fan' or (t == 'cho' and n['mode'] == 'router'):
        X = 'F' if t == 'fan' else 'R'
        d = n['depth']
        a = G.addr(v)
        if eps == 0 and p not in ('p', 'm'):
            K = store_in(K, d, G.lift(v, p), (X, a, p))
            q, e2 = ('p' if t == 'fan' else 'm'), 0
        else:
            top = K.get(d)
            if not (isinstance(top, tuple) and len(top) == 4 and top[0] == X and top[1] == a):
                raise RBError('invalid pop at %s depth %d' % (t, d))
            i = top[2]
            K = store_out(K, d, G.lift(v, i), top[3])
            q, e2 = i, 1
    elif t == 'cho':
        q, e2 = _CONSTR[(eps, p)]
    else:
        raise RBError('no clause at %s' % t)
    v2, p2 = G.link[(v, q)]
    return e2, v2, p2, K


def is_visit(G, eps, v, p):
    t = G.typ(v)
    return (t, eps, p) in (('lam', 1, 'm'), ('app', 0, 'm')) or \
        (t == 'cho' and G.nodes[v]['mode'] == 'constructor' and (eps, p) == (1, 'm'))


def binder_name(G, v, K):
    return (v, tuple(K.get(i) for i in range(G.depth(v))))
