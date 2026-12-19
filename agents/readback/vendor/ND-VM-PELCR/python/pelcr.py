"""Reference implementation (Python) of the execution formula and of the PELCR machine of main.tex
(Sections 4.3-4.6 and 5) for choice sharing graphs:
  - weights of edges (Definition weights) with the codes of Definition auxiliary-port-code;
  - EX(G): straight maximal paths between boundary ports, counted by weight;
  - Pol(tau(t)): forward half-paths from axioms to cuts / boundary (Definition polarised-virtual-net-compilation);
  - half-combustion (DVR step, residuals), sequential / synchronous / asynchronous machines;
  - observation of a dump by chains (Definition pelcr-observation).
Graphs come from agents/review-3.3/sg.py (translation tau and decorated local reduction).
"""
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import _paths  # noqa: E402,F401
import sys, os, collections, itertools, random, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ndalg as A
import sg

PRINC = {'lam': 'm', 'app': 'f', 'fan': 'p', 'cho': 'm'}


# ------------------------------------------------------------------ codes and weights
class Codes:
    """Injective maps from branch classes to generator indices (Definition address-generator-map):
    ordinary fan branches -> w_j with the lift of the branch, choice branches -> c_h (lift 1).
    Codes are assigned deterministically from tau(t) (fans and choices by node id, branches in
    order), so that implementations building the same graph get the same generators."""
    def __init__(self, G=None):
        self.idx = {}
        if G is not None:
            for v in sorted(G.nodes):
                n = G.nodes[v]
                if n['type'] == 'fan':
                    for i, cl in enumerate(n['classes']):
                        self.code(cl, n['lifts'][i])
                elif n['type'] == 'cho':
                    for cl in n['classes']:
                        self.code(cl, 1)

    def code(self, cls, lift_):
        if cls not in self.idx:
            kind = 'f' if cls[0] == 'br' else 'c'
            self.idx[cls] = (kind, sum(1 for v in self.idx.values() if v[0] == kind))
        j = self.idx[cls]
        if j[0] == 'f':
            return A.W(j, lift_)
        return A.C(j)


def in_weight(G, codes, v, port):
    """W(e^{+1}) for the edge whose target (in-port) is (v, port)."""
    n = G.nodes[v]
    t = n['type']
    if t in ('lam', 'app'):
        g = A.P() if port in ('b', 'm') else A.Q()
        return A.bang(g, n['depth'])
    if t == 'fan':
        g = codes.code(n['classes'][port], n['lifts'][port])
        return A.bang(g, n['depth'])
    if t == 'cho':
        g = codes.code(n['classes'][port], 1)
        return A.bang(g, n['depth'])
    return A.ONE                      # root, cut, var: weight 1


def is_out(G, v, port):
    return G.is_out((v, port))


def aux_ports(G, v):
    return G.aux_ports(v)


# ------------------------------------------------------------------ execution formula
def boundary(G):
    return [v for v, n in G.nodes.items() if n['type'] in ('root', 'var')]


def execution_formula(G, codes, maxlen=400, maxpaths=200000):
    """EX(G) as a Counter over (x, y, weight-string); also returns the number of truncated paths."""
    ex = collections.Counter()
    truncated = 0
    starts = []
    for b in boundary(G):
        port = 'T' if G.typ(b) == 'root' else 'v'
        starts.append((b, port))
    count = 0
    for (b, port) in starts:
        # leave b through its (in-)port: backward traversal of the edge
        stack = [(b, port, A.ONE, 0)]
        while stack:
            v, q, w, L = stack.pop()
            # traverse edge from (v, q) to its partner
            u, r = G.link[(v, q)]
            if is_out(G, v, q):
                we = in_weight(G, codes, u, r)            # forward
            else:
                we = A.star(in_weight(G, codes, v, q))    # backward
            w2 = A.mul(we, w)
            if w2 is A.ZERO:
                continue
            if L > maxlen:
                truncated += 1
                continue
            t = G.typ(u)
            if t in ('root', 'var'):
                ex[(u, b, A.show_neutral(w2))] += 1
                count += 1
                if count > maxpaths:
                    return ex, truncated + 1
                continue
            if t in ('ax', 'cut'):
                stack.append((u, '-' if r == '+' else '+', w2, L + 1))
                continue
            if r == PRINC[t]:
                for k in aux_ports(G, u):
                    stack.append((u, k, w2, L + 1))
            else:
                stack.append((u, PRINC[t], w2, L + 1))
    return ex, truncated


# ------------------------------------------------------------------ polarised compilation
def compile_pol(G, codes):
    """Edges of Pol(G) as tuples (eps_t, eps_s, v_t, v_s, weight)."""
    edges = []
    for a, n in G.nodes.items():
        if n['type'] != 'ax':
            continue
        for s in ('+', '-'):
            w = A.ONE
            v, q = a, s
            for _ in range(10000):
                u, r = G.link[(v, q)]
                w = A.mul(in_weight(G, codes, u, r), w)
                t = G.typ(u)
                if t in ('cut', 'root', 'var'):
                    et = r if t == 'cut' else '+'
                    edges.append((et, s, u, a, w))
                    break
                assert r != PRINC.get(t), 'forward move reached a principal port'
                v, q = u, PRINC[t]
            else:
                raise RuntimeError('half-path does not end')
    return edges


# ------------------------------------------------------------------ half-combustion
class Machine:
    def __init__(self, edges, fresh_start):
        self.fresh = itertools.count(fresh_start)

    def context(self, alpha, dump):
        et, es, vt, vs, a = alpha
        opp = '-' if et == '+' else '+'
        return [b for b in dump if b[2] == vt and b[0] == opp]

    def residuals(self, alpha, dump):
        et, es, vt, vs, a = alpha
        out = []
        for beta in self.context(alpha, dump):
            ei, _, _, vi, b = beta[1], beta[0], beta[2], beta[3], beta[4]
            sf = A.stable(a, b)
            if sf is A.ZERO:
                continue
            a1, b1 = sf
            v1 = next(self.fresh)
            eps = '+'
            out.append((ei, eps, vi, v1, a1))
            out.append((es, '-', vs, v1, b1))
        return out


def run_sequential(edges, fresh_start, maxsteps=100000, order='fifo', rnd=None, maxseconds=None):
    """stops when the stream is empty (completed run), after maxsteps actions or after maxseconds seconds;
    the pending actions are returned, so an interrupted run of a divergent term can still be observed"""
    m = Machine(edges, fresh_start)
    stream = collections.deque(edges)
    dump = []
    steps = 0
    deadline = None if maxseconds is None else time.monotonic() + maxseconds
    while stream and steps < maxsteps and (deadline is None or time.monotonic() < deadline):
        if order == 'random':
            i = rnd.randrange(len(stream))
            stream.rotate(-i)
            alpha = stream.popleft()
            stream.rotate(i)
        elif order == 'lifo':
            alpha = stream.pop()
        else:
            alpha = stream.popleft()
        res = m.residuals(alpha, dump)
        dump.append(alpha)
        stream.extend(res)
        steps += 1
    return dump, list(stream), steps


def run_synchronous(edges, fresh_start, host, units=2, maxsteps=100000):
    """Each unit has a stream; in a round every unit executes at most one action against the pre-round
    dump; residuals are routed by the host of their target."""
    m = Machine(edges, fresh_start)
    streams = [collections.deque() for _ in range(units)]
    for e in edges:
        streams[host(e[2])].append(e)
    dump = []
    rounds = 0
    while any(streams) and rounds < maxsteps:
        current = [s.popleft() if s else None for s in streams]
        pre = list(dump)
        produced = []
        for alpha in current:
            if alpha is not None:
                produced += m.residuals(alpha, pre)
        # actions of the same round with the same target would interact: well allocation forbids it
        dump += [a for a in current if a is not None]
        for r in produced:
            streams[host(r[2])].append(r)
        rounds += 1
    return dump, [a for s in streams for a in s], rounds


def run_asynchronous(edges, fresh_start, host, schedule, units=2, maxsteps=100000):
    m = Machine(edges, fresh_start)
    streams = [collections.deque() for _ in range(units)]
    for e in edges:
        streams[host(e[2])].append(e)
    dump = []
    k = 0
    while any(streams) and k < maxsteps:
        u = schedule(k)
        if not streams[u]:
            u = next(i for i in range(units) if streams[i])
        alpha = streams[u].popleft()
        res = m.residuals(alpha, dump)
        dump.append(alpha)
        for r in res:
            streams[host(r[2])].append(r)
        k += 1
    return dump, [a for s in streams for a in s], k


# ------------------------------------------------------------------ observation by chains
def source_index(dump):
    by_source = collections.defaultdict(list)
    for e in dump:
        by_source[(e[3], e[1])].append(e)
    return by_source


def chain(dump, u, eps, by_source=None):
    out = []
    if by_source is None:
        by_source = source_index(dump)
    cur = (u, eps)
    seen = set()
    while True:
        es = by_source.get(cur, [])
        if not es:
            return out, True
        if len(es) > 1:
            return out, False            # violates Lemma chains (at most one edge per side)
        e = es[0]
        if id(e) in seen:
            return out, False            # cycle
        seen.add(id(e))
        out.append(e)
        cur = (e[2], '-' if e[0] == '+' else '+')


def observe(dump, B):
    obs = collections.Counter()
    problems = 0
    sources = {e[3] for e in dump}
    idx = source_index(dump)
    for u in sources:
        for eps in ('+', '-'):
            k1, ok1 = chain(dump, u, eps, idx)
            k2, ok2 = chain(dump, u, '-' if eps == '+' else '+', idx)
            if not (ok1 and ok2):
                problems += 1
            if not k1 or not k2:
                continue
            x, y = k1[-1][2], k2[-1][2]
            if x not in B or y not in B:
                continue
            w1 = A.ONE
            for e in k1:
                w1 = A.mul(e[4], w1)
            w2 = A.ONE
            for e in k2:
                w2 = A.mul(e[4], w2)
            w = A.mul(w1, A.star(w2))
            if w is not A.ZERO:
                obs[(x, y, A.show_neutral(w))] += 1
    return obs, problems


# ------------------------------------------------------------------ canonical report (for cross-checks)
def bname(G, v):
    n = G.nodes[v]
    return 'r' if n['type'] == 'root' else 'v:' + n['name']


def report(t, order='fifo'):
    """Canonical lines (POL edges, EX and Obs of a completed sequential run), for cross-checks."""
    G = sg.translate(t)
    codes = Codes(G)
    edges = compile_pol(G, codes)
    lines = ['POL %s %s %d %d %s' % (et, es, vt, vs, A.show_neutral(w))
             for (et, es, vt, vs, w) in sorted(edges, key=lambda e: (e[2], e[3], e[0], e[1]))]
    ex, tr = execution_formula(G, codes)
    dump, rest, steps = run_sequential(edges, max(G.nodes) + 1, order=order)
    obs, prob = observe(dump, set(boundary(G)))
    def table(tag, counter):
        rows = collections.Counter()
        for (x, y, w), k in counter.items():
            rows[(bname(G, x), bname(G, y), w)] += k
        return ['%s %s %s %s %d' % (tag, x, y, w, k) for (x, y, w), k in sorted(rows.items())]
    return lines + table('EX', ex) + table('OBS', obs) + ['STEPS %d' % steps]


if __name__ == '__main__':
    from terms import parse_named
    for line in report(parse_named(sys.argv[1])):
        print(line)
