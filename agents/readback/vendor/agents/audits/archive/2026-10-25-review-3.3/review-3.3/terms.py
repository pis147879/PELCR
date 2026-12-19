"""Reference term calculus Lambda_oplus (beta + one-sided distribution) in de Bruijn form,
and a small parser for named terms.  Named syntax:  \\x.t   (t)u  or  t u  (left assoc),  [t + u]
"""
import re, random


def shift(t, d, c=0):
    k = t[0]
    if k == 'b':
        return ('b', t[1] + d) if t[1] >= c else t
    if k == 'f':
        return t
    if k == 'L':
        return ('L', shift(t[1], d, c + 1))
    return (k, shift(t[1], d, c), shift(t[2], d, c))


def subst(t, j, s):
    k = t[0]
    if k == 'b':
        return s if t[1] == j else t
    if k == 'f':
        return t
    if k == 'L':
        return ('L', subst(t[1], j + 1, shift(s, 1)))
    return (k, subst(t[1], j, s), subst(t[2], j, s))


def beta(body, arg):
    return shift(subst(body, 0, shift(arg, 1)), -1)


def step(t):
    """one leftmost-outermost step, or None"""
    k = t[0]
    if k == 'app':
        h = t[1]
        if h[0] == 'L':
            return beta(h[1], t[2])
        if h[0] == 'cho':
            return ('cho', ('app', h[1], t[2]), ('app', h[2], t[2]))
        s = step(h)
        if s is not None:
            return ('app', s, t[2])
        s = step(t[2])
        if s is not None:
            return ('app', h, s)
        return None
    if k == 'L':
        s = step(t[1])
        return None if s is None else ('L', s)
    if k == 'cho':
        s = step(t[1])
        if s is not None:
            return ('cho', s, t[2])
        s = step(t[2])
        return None if s is None else ('cho', t[1], s)
    return None


def size(t):
    k = t[0]
    if k in ('b', 'f'):
        return 1
    if k == 'L':
        return 1 + size(t[1])
    return 1 + size(t[1]) + size(t[2])


def nf(t, maxsteps=2000, maxsize=5000):
    for _ in range(maxsteps):
        s = step(t)
        if s is None:
            return t
        t = s
        if size(t) > maxsize:
            return None
    return None


# ---------------------------------------------------------------- parsing named terms
TOK = re.compile(r'\s*(\\|\.|\(|\)|\[|\]|\+|[A-Za-z_][A-Za-z_0-9\']*)')


def tokenize(s):
    pos, out = 0, []
    s = s.strip()
    while pos < len(s):
        m = TOK.match(s, pos)
        if not m:
            raise SyntaxError(s[pos:])
        out.append(m.group(1))
        pos = m.end()
    return out


def parse_named(s):
    toks = tokenize(s)
    pos = [0]

    def peek():
        return toks[pos[0]] if pos[0] < len(toks) else None

    def eat(x=None):
        tk = toks[pos[0]]
        if x is not None and tk != x:
            raise SyntaxError('expected %s got %s' % (x, tk))
        pos[0] += 1
        return tk

    def atom():
        tk = peek()
        if tk == '\\':
            eat()
            x = eat()
            eat('.')
            return ('lam', x, app())
        if tk == '(':
            eat()
            t = app()
            eat(')')
            return t
        if tk == '[':
            eat()
            l = app()
            eat('+')
            r = app()
            eat(']')
            return ('cho', l, r)
        return ('var', eat())

    def app():
        t = atom()
        while peek() not in (None, ')', ']', '+', '.'):
            t = ('app', t, atom())
        return t
    t = app()
    assert pos[0] == len(toks), toks[pos[0]:]
    return t


def named_to_db(t, env=()):
    k = t[0]
    if k == 'var':
        x = t[1]
        if x in env:
            return ('b', env.index(x))
        return ('f', x)
    if k == 'lam':
        return ('L', named_to_db(t[2], (t[1],) + env))
    return (k, named_to_db(t[1], env), named_to_db(t[2], env))


def show(t, env=(), ctr=None):
    if ctr is None:
        ctr = [0]
    k = t[0]
    if k == 'b':
        return env[t[1]] if t[1] < len(env) else '?%d' % t[1]
    if k == 'f':
        return str(t[1])
    if k == 'L':
        x = 'v%d' % ctr[0]
        ctr[0] += 1
        return '\\%s.%s' % (x, show(t[1], (x,) + env, ctr))
    if k == 'app':
        return '(%s)%s' % (show(t[1], env, ctr), show(t[2], env, ctr))
    return '[%s + %s]' % (show(t[1], env, ctr), show(t[2], env, ctr))


def random_term(rnd, depth, bound=(), free=('z',), pchoice=0.15):
    """random named term"""
    r = rnd.random()
    if depth <= 0 or r < 0.25:
        pool = list(bound) + list(free)
        return ('var', rnd.choice(pool))
    r = rnd.random()
    if r < 0.35:
        x = 'x%d' % rnd.randrange(1000000)
        return ('lam', x, random_term(rnd, depth - 1, bound + (x,), free, pchoice))
    if r < 0.35 + pchoice:
        return ('cho', random_term(rnd, depth - 1, bound, free, pchoice),
                random_term(rnd, depth - 1, bound, free, pchoice))
    return ('app', random_term(rnd, depth - 1, bound, free, pchoice),
            random_term(rnd, depth - 1, bound, free, pchoice))
