"""Read-back of the normal form from the observation of a PELCR dump (or from EX(tau(t))).

Obs (at quiescence) = EX(tau(t)) is a set of weighted straight paths between boundary ports;
each weight is a pair (c0 d0*, c1 d1*) in the reduced square Lambda*_nd.  The decoder reads it as
a token machine (Geometry of Interaction): a *question* is a pair Q = (Q0, Q1) of positive words
sent from a boundary port y; a path (x <- y, c d*) answers Q when d* Q = a b* != 0, consuming b
(lambdas and choice branches crossed by the path beyond Q) and answering the positive word c a at x.

  position (y, Q, depth delta):
    S  = paths from y with d* Q = a b*, b1 in p_delta^*, b0 in {choice letters at index delta}^*
    m  = min |b1| over S           -> m lambdas (registered as binder prefix (y, Q, delta, names))
    a path with b = 1              -> head; answer A = c a at boundary x:
         A = Q_B p^{l-1} q phi p_delta^k   (variable bound by the l-th lambda of the innermost
                                            prefix (x, Q_B) with Q_B* A positive),
         A = phi p_delta^k               (free variable, x = its boundary var node),
         phi = word of fan letters (occurrence code), k = number of arguments;
         argument j: question (A0, A1[p_delta^k := p_delta^{j-1} q_delta]) from x, depth delta+1
    otherwise                      -> choice: S splits by the first choice letter of b0.

Positive words are handled through their action on a generic stack (z_0, z_1, ...): a word maps
the stack to a list of trees (letter x of lift e wraps e tokens), which removes the dependence on
the canonical order of letters (Lemma classical-sfc) when the spine p_delta^k is replaced.

Placement of lambdas with respect to choices.  The first pass pulls the lambdas common to all paths
out of the choices.  For every occurrence it also records the choice letters crossed between the start
of the prefix and its binder (comp. 0 of the answer); the second pass (place) pushes a lambda into
both branches of the following choice when its occurrences cross that choice before reaching it.
The only information missing from the observation concerns vacuous lambdas (no occurrence, no path):
[\\x.A + \\y.B] and \\x.[A + B] have the same paths when x is not free in A and y not in B.  The
decoder keeps such lambdas as high as possible, and the result is compared with nf(t) up to this
equation (function vacout).
"""
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import _paths  # noqa: E402,F401
import collections
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ndalg as A
import pelcr as M
import sg
from terms import parse_named, named_to_db, nf, show


# ------------------------------------------------------------------ weights as objects
def ex_weights(G, codes, maxlen=400, maxwork=300000):
    """EX(G) as a Counter over (x, y, weight) with weight in Lambda*_nd (not rendered)."""
    ex = collections.Counter()
    work = 0
    for b in M.boundary(G):
        port = 'T' if G.typ(b) == 'root' else 'v'
        stack = [(b, port, A.ONE, 0)]
        while stack:
            v, q, w, L = stack.pop()
            work += 1
            if work > maxwork:
                raise RuntimeError('too many path prefixes')
            u, r = G.link[(v, q)]
            we = M.in_weight(G, codes, u, r) if G.is_out((v, q)) else A.star(M.in_weight(G, codes, v, q))
            w2 = A.mul(we, w)
            if w2 is A.ZERO:
                continue
            if L > maxlen:
                raise RuntimeError('path too long')
            t = G.typ(u)
            if t in ('root', 'var'):
                ex[(u, b, w2)] += 1
            elif t in ('ax', 'cut'):
                stack.append((u, '-' if r == '+' else '+', w2, L + 1))
            elif r == M.PRINC[t]:
                for k in G.aux_ports(u):
                    stack.append((u, k, w2, L + 1))
            else:
                stack.append((u, M.PRINC[t], w2, L + 1))
    return ex


def obs_weights(dump, B):
    """Obs of a dump (Definition pelcr-observation) as a Counter over (x, y, weight)."""
    obs = collections.Counter()
    idx = M.source_index(dump)
    for u in {e[3] for e in dump}:
        for eps in ('+', '-'):
            k1, _ = M.chain(dump, u, eps, idx)
            k2, _ = M.chain(dump, u, '-' if eps == '+' else '+', idx)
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
                obs[(x, y, w)] += 1
    return obs


# ------------------------------------------------------------------ positive words <-> generic stacks
def is_choice(x):
    return isinstance(x, tuple) and x[1][0] == 'c'


def is_fan(x):
    return isinstance(x, tuple) and x[1][0] == 'f'


def stack_of(word):
    """action of a positive word on the generic stack z_0, z_1, ... (z_i = int i)"""
    N = 2 * (len(word) + max([m for (_, m) in word] + [0]) + 2) + sum(A.lift(x) for (x, _) in word)
    L = list(range(N))
    for (x, m) in reversed(word):
        e = A.lift(x)
        L = L[:m] + [(x, tuple(L[m:m + e]))] + L[m + e:]
    return L, N


def word_of(stack):
    """inverse of stack_of: canonical positive word acting as the given stack"""
    L, N = list(stack[0]), stack[1]
    word = []
    while True:
        for m, t in enumerate(L):
            if not isinstance(t, int):
                break
        else:
            assert L == list(range(len(L))) and len(L) == N, ('not a word action', L, N)
            return A.canon(word)
        x, args = L[m]
        word.append((x, m))
        L = L[:m] + list(args) + L[m + 1:]


def chain_above(stack, var, letter='p'):
    """maximal k such that letter^k(var) is a subtree of the stack; returns (k, path to it)"""
    best = [None]

    def walk(t, path):
        k, s = 0, t
        while not isinstance(s, int) and s[0] == letter and len(s[1]) == 1:
            k, s = k + 1, s[1][0]
        if s == var and (best[0] is None or k > best[0][0]):
            best[0] = (k, path)
        if not isinstance(t, int):
            for i, a in enumerate(t[1]):
                walk(a, path + (i,))

    for i, t in enumerate(stack[0]):
        walk(t, (i,))
    return best[0]


def replace_at(stack, path, new):
    L, N = stack

    def rep(t, p):
        if not p:
            return new
        x, args = t
        args = list(args)
        args[p[0]] = rep(args[p[0]], p[1:])
        return (x, tuple(args))
    L = list(L)
    L[path[0]] = rep(L[path[0]], path[1:])
    return L, N


# ------------------------------------------------------------------ helpers on Lambda*_nd
def pos(w0, w1):
    return ((tuple(w0), ()), (tuple(w1), ()))


def ldiv(Qp, Ap):
    """Q* A for positive pairs; returns the positive quotient (r0, r1) or None"""
    r = A.mul(A.star(pos(*Qp)), pos(*Ap))
    if r is A.ZERO or r[0][1] or r[1][1]:
        return None
    return (r[0][0], r[1][0])


def rmul(Qp, w0=(), w1=()):
    r = A.mul(pos(*Qp), pos(w0, w1))
    return (r[0][0], r[1][0])


# ------------------------------------------------------------------ decoder
class ReadbackError(Exception):
    pass


class Decoder:
    def __init__(self, paths, G, partial=False):
        """paths: Counter over (x, y, weight); G: tau(t) (only the boundary labels are used).
        partial=True: the paths come from an interrupted run (a sub-multiset of EX); questions that no
        observed path answers give BOT, and a choice with one observed branch gets BOT on the other."""
        self.by_start = collections.defaultdict(list)
        for (x, y, w), k in paths.items():
            self.by_start[y].append((x, w, k))
        self.G = G
        self.partial = partial
        self.fresh = 0
        self.anomalies = collections.Counter()
        self.kappa = collections.defaultdict(set)   # binder name -> choice words crossed before it
        self.calls = 0

    def label(self, x):
        n = self.G.nodes[x]
        return 'r' if n['type'] == 'root' else n['name']

    def candidates(self, y, Q, delta):
        S = []
        for (x, w, k) in self.by_start[y]:
            (c0, d0), (c1, d1) = w
            r = A.mul(A.star(pos(d0, d1)), pos(*Q))
            if r is A.ZERO:
                continue
            (a0, b0), (a1, b1) = r
            if any(l != ('p', delta) for l in b1):
                continue
            if any(not (is_choice(x_) and m == delta) for (x_, m) in b0):
                continue
            S.append((x, (c0, c1), (a0, a1), (b0, b1), k))
        return S

    def decode(self, y, Q, delta, env):
        self.calls += 1
        if self.calls > 200000:
            raise ReadbackError('budget exceeded')
        S = self.candidates(y, Q, delta)
        if not S:
            if self.partial:
                return BOT
            raise ReadbackError('no path answers the question %s at %s' % (Q, self.label(y)))
        m = min(len(s[3][1]) for s in S)
        if m > 0:
            names = ['v%d' % (self.fresh + i) for i in range(m)]
            self.fresh += m
            body = self.decode(y, rmul(Q, (), (('p', delta),) * m), delta,
                               env + [(y, Q, delta, names)])
            return ('lams', names, body)
        heads = [s for s in S if s[3] == ((), ())]
        if heads:
            if len(heads) > 1 or heads[0][4] > 1:
                self.anomalies['several head paths'] += 1
            x, c, a, b, _ = heads[0]
            Ans = rmul(c, *a)
            return self.head(x, Ans, delta, env)
        groups = collections.defaultdict(list)
        for s in S:
            groups[s[3][0][0][0]].append(s)
        if len(groups) != 2:
            self.anomalies['choice with %d branches' % len(groups)] += 1
        letters = [(g, delta) for g in sorted(groups, key=lambda g: g[1][1])]
        branches = [self.decode(y, rmul(Q, (l,), ()), delta, env) for l in letters]
        if len(branches) == 1 and self.partial:
            # one branch observed: codes of a choice family are c_2i (left) and c_2i+1 (right)
            (g, d), = letters
            n = g[1][1]
            other = (('w', ('c', n + 1 if n % 2 == 0 else n - 1)), d)
            if n % 2 == 0:
                return ('cho', branches[0], BOT, (letters[0], other))
            return ('cho', BOT, branches[0], (other, letters[0]))
        if len(branches) != 2:
            raise ReadbackError('choice with %d branches' % len(branches))
        return ('cho', branches[0], branches[1], tuple(letters))

    def head(self, x, Ans, delta, env):
        name, rest = None, None
        for (yb, QB, dB, names) in reversed(env):
            if yb != x:
                continue
            r = ldiv(QB, Ans)
            if r is None:
                continue
            for l in range(1, len(names) + 1):
                r2 = ldiv(((), (('p', dB),) * (l - 1) + (('q', dB),)), r)
                if r2 is not None:
                    name, rest = names[l - 1], r2
                    # choice letters crossed between the start of the prefix and the l-th lambda
                    kap = []
                    for (x_, m) in r[0]:
                        if not (is_choice(x_) and m == dB):
                            break
                        kap.append((x_, m))
                    self.kappa[name].add(tuple(kap))
                    break
            if name is not None:
                break
        if name is None:
            if self.G.nodes[x]['type'] != 'var':
                raise ReadbackError('answer %s at the root matches no binder' % (Ans,))
            name, rest = self.label(x), Ans
        if any(not (is_fan(l) or l == 'p') for (l, _) in rest[1]):
            self.anomalies['occurrence code with p/q letters'] += 1
        st = stack_of(Ans[1])
        found = chain_above(st, delta)
        if found is None:
            raise ReadbackError('spine level %d not found in %s' % (delta, Ans[1]))
        k, path = found
        t = ('var', name)
        for j in range(1, k + 1):
            new = delta
            new = ('q', (new,))
            for _ in range(j - 1):
                new = ('p', (new,))
            Qj = (Ans[0], word_of(replace_at(st, path, new)))
            t = ('app', t, self.decode(x, Qj, delta + 1, env))
        return t


BOT = ('bot',)        # part of the normal form not yet observed


def rename(t, ren):
    k = t[0]
    if k == 'bot':
        return t
    if k == 'var':
        return ('var', ren.get(t[1], t[1]))
    if k == 'app':
        return ('app', rename(t[1], ren), rename(t[2], ren))
    if k == 'cho':
        return ('cho', rename(t[1], ren), rename(t[2], ren), t[3])
    return ('lams', t[1], rename(t[2], ren))


def place(t, kappa, fresh):
    """second pass: a lambda of a prefix stays above the following choice when its occurrences
    cross no choice letter before reaching it; otherwise it is pushed into both branches (one copy
    per branch, renamed).  Vacuous lambdas (no occurrence) stay as high as possible."""
    k = t[0]
    if k in ('var', 'bot'):
        return t
    if k == 'app':
        return ('app', place(t[1], kappa, fresh), place(t[2], kappa, fresh))
    if k == 'cho':
        return ('cho', place(t[1], kappa, fresh), place(t[2], kappa, fresh), t[3])
    names, body = t[1], t[2]
    ntop = len(names)
    for l, v in enumerate(names):
        if any(kp for kp in kappa.get(v, ())):
            ntop = l
            break
    top, down = names[:ntop], names[ntop:]
    if not down:
        return ('lams', top, place(body, kappa, fresh))
    if body[0] != 'cho':
        raise ReadbackError('binder %s is reached through a choice that does not follow it' % down[0])
    for v in down:
        if any(kp[0] not in body[3] for kp in kappa.get(v, ()) if kp):
            raise ReadbackError('binder %s: choice letter of another node' % v)
    br = []
    for i in (0, 1):
        ren = {}
        for v in down:
            fresh[0] += 1
            ren[v] = '%s_%d' % (v, fresh[0])
            kappa[ren[v]] = {kp[1:] for kp in kappa.get(v, ()) if kp and kp[0] == body[3][i]}
        Bi = rename(body[1 + i], ren)
        new = [ren[v] for v in down]
        Bi = ('lams', new + Bi[1], Bi[2]) if Bi[0] == 'lams' else ('lams', new, Bi)
        br.append(place(Bi, kappa, fresh))
    c = ('cho', br[0], br[1], body[3])
    return ('lams', top, c) if top else c


def to_named(t):
    k = t[0]
    if k in ('var', 'bot'):
        return t
    if k == 'app':
        return ('app', to_named(t[1]), to_named(t[2]))
    if k == 'cho':
        return ('cho', to_named(t[1]), to_named(t[2]))
    b = to_named(t[2])
    for x in reversed(t[1]):
        b = ('lam', x, b)
    return b


def simplify_bot(t):
    """approximants: \\x.BOT = BOT and [BOT + BOT] = BOT"""
    k = t[0]
    if k in ('var', 'bot'):
        return t
    if k == 'lam':
        b = simplify_bot(t[2])
        return BOT if b == BOT else ('lam', t[1], b)
    a, b = simplify_bot(t[1]), simplify_bot(t[2])
    if k == 'cho' and a == BOT and b == BOT:
        return BOT
    return (k, a, b)


def canon_names(t, free):
    """rename the binders v0, v1, ... in order of appearance, avoiding the free variables"""
    ctr = [0]

    def fresh():
        while True:
            n = 'v%d' % ctr[0]
            ctr[0] += 1
            if n not in free:
                return n

    def go(t, env):
        k = t[0]
        if k == 'bot':
            return t
        if k == 'var':
            return ('var', env.get(t[1], t[1]))
        if k == 'lam':
            n = fresh()
            e = dict(env)
            e[t[1]] = n
            return ('lam', n, go(t[2], e))
        return (k, go(t[1], env), go(t[2], env))
    return go(t, {})


def readback(paths, G, exact=True, partial=False):
    """normal form from the observed paths.  exact=False: lambdas pulled out of choices (first pass);
    exact=True: lambdas placed with respect to choices as recorded by the occurrences (only vacuous
    lambdas, which no path mentions, are put as high as possible).  partial=True: the paths of an
    interrupted run; the result is an approximant, with BOT where nothing has been observed yet."""
    D = Decoder(paths, G, partial)
    t = D.decode(G.root, ((), ()), 0, [])
    if exact:
        t = place(t, D.kappa, [0])
    t = to_named(t)
    if partial:
        t = simplify_bot(t)
    free = {n['name'] for n in G.nodes.values() if n['type'] == 'var'}
    return canon_names(t, free), D.anomalies


# ------------------------------------------------------------------ input syntax of the paper
def parse_paper(s):
    """\\x.t (or λx.t), (t)u, [t + u]; as in the paper, (t)u takes as argument the whole term that follows,
    so (f)(f)x is (f)((f)x) (terms.parse_named would read ((f)f)x)."""
    toks, i = [], 0
    while i < len(s):
        c = s[i]
        if c.isspace():
            i += 1
        elif c in '\\λ.()[]+':
            toks.append('\\' if c == 'λ' else c)
            i += 1
        elif c.isalnum() or c in "_'":
            j = i
            while j < len(s) and (s[j].isalnum() or s[j] in "_'"):
                j += 1
            toks.append(('id', s[i:j]))
            i = j
        else:
            raise SyntaxError('unexpected character %r' % c)
    pos = [0]

    def peek():
        return toks[pos[0]] if pos[0] < len(toks) else None

    def eat(x):
        if peek() != x:
            raise SyntaxError('expected %s, got %s' % (x, peek()))
        pos[0] += 1

    def starts(tk):
        return tk in ('\\', '(', '[') or isinstance(tk, tuple)

    def term():
        tk = peek()
        if tk == '\\':
            pos[0] += 1
            x = peek()
            if not isinstance(x, tuple):
                raise SyntaxError('expected a variable after \\')
            pos[0] += 1
            eat('.')
            return ('lam', x[1], term())
        if tk == '(':
            pos[0] += 1
            f = term()
            eat(')')
            return ('app', f, term()) if starts(peek()) else f
        if tk == '[':
            pos[0] += 1
            l = term()
            eat('+')
            r = term()
            eat(']')
            return ('cho', l, r)
        if isinstance(tk, tuple):
            pos[0] += 1
            return ('var', tk[1])
        raise SyntaxError('unexpected token %s' % (tk,))
    t = term()
    if pos[0] != len(toks):
        raise SyntaxError('unexpected token %s' % (toks[pos[0]],))
    return t


def term_string(t):
    k = t[0]
    if k == 'bot':
        return '_|_'
    if k == 'var':
        return t[1]
    if k == 'lam':
        return '\\' + t[1] + '.' + term_string(t[2])
    if k == 'app':
        return '(' + term_string(t[1]) + ')' + term_string(t[2])
    return '[' + term_string(t[1]) + ' + ' + term_string(t[2]) + ']'


# ------------------------------------------------------------------ comparison modulo lambda/choice commutation
def has_free(t, i):
    k = t[0]
    if k == 'b':
        return t[1] == i
    if k == 'f':
        return False
    if k == 'L':
        return has_free(t[1], i + 1)
    return has_free(t[1], i) or has_free(t[2], i)


def vacout(t):
    """[\\x.A + \\y.B] -> \\x.[A + B] when x is not free in A and y not in B (vacuous binders)"""
    k = t[0]
    if k in ('b', 'f'):
        return t
    if k == 'L':
        return ('L', vacout(t[1]))
    a, b = vacout(t[1]), vacout(t[2])
    if k == 'cho' and a[0] == 'L' and b[0] == 'L' and not has_free(a[1], 0) and not has_free(b[1], 0):
        return ('L', vacout(('cho', a[1], b[1])))
    return (k, a, b)


def lamout(t):
    k = t[0]
    if k in ('b', 'f'):
        return t
    if k == 'L':
        return ('L', lamout(t[1]))
    a, b = lamout(t[1]), lamout(t[2])
    if k == 'cho' and a[0] == 'L' and b[0] == 'L':
        return ('L', lamout(('cho', a[1], b[1])))
    return (k, a, b)


def check(t, mode='ex', order='fifo'):
    """returns (nf, decoded, equal-mod-lamout, anomalies)"""
    G = sg.translate(t)
    codes = M.Codes(G)
    if mode == 'ex':
        paths = ex_weights(G, codes)
    else:
        edges = M.compile_pol(G, codes)
        dump, rest, steps = M.run_sequential(edges, max(G.nodes) + 1, order=order)
        assert not rest
        paths = obs_weights(dump, set(M.boundary(G)))
    n = nf(named_to_db(t))
    r, an = readback(paths, G)
    rd = named_to_db(r)
    return n, rd, (n is not None and vacout(n) == vacout(rd)), an


def run_and_read_back(t, maxsteps=100000, maxseconds=60):
    """translate, run the sequential machine with a step and time limit, read back.
    Returns (completed, steps, pending, number of observed paths, term or approximant, Obs = EX or None)."""
    G = sg.translate(t)
    codes = M.Codes(G)
    edges = M.compile_pol(G, codes)
    dump, rest, steps = M.run_sequential(edges, max(G.nodes) + 1, maxsteps=maxsteps, maxseconds=maxseconds)
    paths = obs_weights(dump, set(M.boundary(G)))
    completed = not rest
    r, an = readback(paths, G, partial=not completed)
    same = None
    if completed:
        try:
            same = ex_weights(G, codes) == paths
        except RuntimeError:
            same = None
    return completed, steps, len(rest), sum(paths.values()), r, same


if __name__ == '__main__':
    # python3 pelcr_readback.py [--timeout=SECONDS] [--steps=N] '<term in the syntax of the paper>' ...
    maxseconds, maxsteps, terms = 60.0, 100000, []
    for a in sys.argv[1:]:
        if a.startswith('--timeout='):
            maxseconds = float(a.split('=', 1)[1])
        elif a.startswith('--steps='):
            maxsteps = int(a.split('=', 1)[1])
        else:
            terms.append(a)
    for s in terms:
        t = parse_paper(s)
        completed, steps, pending, nobs, r, same = run_and_read_back(t, maxsteps, maxseconds)
        print(term_string(t))
        if completed:
            print('   run completed: %d steps, %d observed paths, Obs = EX: %s' % (steps, nobs, same))
            print('   normal form from the dump: %s' % term_string(r))
        else:
            print('   run INTERRUPTED (limit of %g s or %d steps): %d steps, %d pending actions, %d observed paths'
                  % (maxseconds, maxsteps, steps, pending, nobs))
            print('   approximant from the dump (_|_ = not yet observed): %s' % term_string(r))
