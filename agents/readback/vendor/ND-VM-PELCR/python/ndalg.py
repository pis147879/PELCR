"""Girard's dynamic algebra Lambda^* and the reduced square Lambda^*_nd (main.tex, Section 4.2).

Letters x_m = !^m(x) with x a generator: 'p', 'q' (lift 1) or ('w', j) with lift LIFT[('w', j)].
An element of Lambda^* is ZERO (None) or a pair (c, d) of positive words, meaning c d^*
(every non-zero element has this form, Lemma classical-sfc).  Positive words are tuples of
letters (x, m) kept in canonical order: indices non-decreasing, using
    y_n x_m = x_m y_{n+e(x)-1}   (n > m),
which is !(u)x = x !^{e(x)}(u) between positive letters.  Products are normalised with the
oriented rules of Equation (classical-sfc-boundary):
    x_m^* y_n -> 1 (m=n, x=y) | 0 (m=n, x!=y) | y_n x^*_{m+e(y)-1} (m>n) | y_{n+e(x)-1} x^*_m (m<n).
Lambda^*_nd = Lambda^* (x) Lambda^*: ZERO or a pair (u0, u1) of non-zero elements, with
P=(1,p), Q=(1,q), W_j=(w_j,w_j), C_h=(w_h,1), w_h of lift 1.
"""
LIFT = {}
ZERO = None
ONE1 = ((), ())               # unit of Lambda^*


def lift(x):
    if x in ('p', 'q'):
        return 1
    return LIFT[x]


def canon(word):
    w = list(word)
    for _ in range(100000):
        for i in range(len(w) - 1):
            if w[i][1] > w[i + 1][1]:
                (y, n), (x, m) = w[i], w[i + 1]
                w[i:i + 2] = [(x, m), (y, n + lift(x) - 1)]
                break
        else:
            return tuple(w)
    raise RuntimeError('canon: no termination')


def normalize(signed):
    """signed: list of (x, m, s), s = +1 or -1 (starred).  Returns ZERO or (c, d)."""
    w = list(signed)
    for _ in range(1000000):
        for i in range(len(w) - 1):
            if w[i][2] < 0 and w[i + 1][2] > 0:
                break
        else:
            pos = [(x, m) for (x, m, s) in w if s > 0]
            neg = [(x, m) for (x, m, s) in w if s < 0]
            return (canon(pos), canon(list(reversed(neg))))
        (x, m, _), (y, n, _) = w[i], w[i + 1]
        if m == n:
            if x == y:
                w[i:i + 2] = []
            else:
                return ZERO
        elif m > n:
            w[i:i + 2] = [(y, n, 1), (x, m + lift(y) - 1, -1)]
        else:
            w[i:i + 2] = [(y, n + lift(x) - 1, 1), (x, m, -1)]
    raise RuntimeError('normalize: no termination')


def signed(u):
    c, d = u
    return [(x, m, 1) for (x, m) in c] + [(x, m, -1) for (x, m) in reversed(d)]


def mul1(u, v):
    if u is ZERO or v is ZERO:
        return ZERO
    return normalize(signed(u) + signed(v))


def star1(u):
    return ZERO if u is ZERO else (u[1], u[0])


def bang1(u, k=1):
    if u is ZERO:
        return ZERO
    c, d = u
    return (tuple((x, m + k) for (x, m) in c), tuple((x, m + k) for (x, m) in d))


def gen1(x, m=0):
    return (((x, m),), ())


def show1(u):
    if u is ZERO:
        return '0'
    def word(ws):
        return ''.join(('%s' % x if isinstance(x, str) else 'w%s' % (x[1],)) + ('_%d' % m if m else '') for (x, m) in ws)
    c, d = u
    s = word(c)
    if d:
        s += '(' + word(d) + ')*'
    return s or '1'


# ------------------------------------------------------------------ reduced square
ONE = (ONE1, ONE1)


def mul(a, b):
    if a is ZERO or b is ZERO:
        return ZERO
    u0, u1 = mul1(a[0], b[0]), mul1(a[1], b[1])
    if u0 is ZERO or u1 is ZERO:
        return ZERO
    return (u0, u1)


def star(a):
    return ZERO if a is ZERO else (star1(a[0]), star1(a[1]))


def bang(a, k=1):
    return ZERO if a is ZERO else (bang1(a[0], k), bang1(a[1], k))


def positive(a):
    return a is not ZERO and a[0][1] == () and a[1][1] == ()


def P():
    return (ONE1, gen1('p'))


def Q():
    return (ONE1, gen1('q'))


def W(j, l):
    LIFT[('w', j)] = l
    return (gen1(('w', j)), gen1(('w', j)))


def C(h):
    LIFT[('w', h)] = 1
    return (gen1(('w', h)), ONE1)


def stable(a, b):
    """For positive a, b: ZERO if b^*a = 0, else (a', b') positive with b^*a = a' b'^*."""
    prod = mul(star(b), a)
    if prod is ZERO:
        return ZERO
    a1 = ((prod[0][0], ()), (prod[1][0], ()))
    b1 = ((prod[0][1], ()), (prod[1][1], ()))
    return a1, b1


def show(a):
    if a is ZERO:
        return '0'
    return '<%s | %s>' % (show1(a[0]), show1(a[1]))


# ------------------------------------------------------------------ partial-injection model (for tests)
# A state is a tuple of tokens; x (lift e) consumes the first e tokens and produces (x, args);
# !^k(u) acts after the first k tokens.  Positive words are total; x^* is partial.
def act_letter(x, m, s, state):
    if len(state) < m:
        return None
    head, tail = state[:m], state[m:]
    e = lift(x)
    if s > 0:
        if len(tail) < e:
            return None
        return head + ((x, tail[:e]),) + tail[e:]
    if not tail or not isinstance(tail[0], tuple) or len(tail[0]) != 2 or tail[0][0] != x:
        return None
    return head + tuple(tail[0][1]) + tail[1:]


def act1(u, state):
    """apply the element u (a word read right to left, as a composite of maps)"""
    if u is ZERO:
        return None
    for (x, m, s) in reversed(signed(u)):
        state = act_letter(x, m, s, state)
        if state is None:
            return None
    return state


# ------------------------------------------------------------------ language-neutral rendering
def letter_name(x):
    if isinstance(x, str):
        return x
    kind, n = x[1]
    return '%s%d' % (kind, n)


def word_str(ws):
    if not ws:
        return '1'
    return '.'.join(letter_name(x) + ('_%d' % m if m else '') for (x, m) in ws)


def show_neutral(a):
    if a is ZERO:
        return '0'
    def one(u):
        c, d = u
        return word_str(c) + ('' if not d else ';' + word_str(d) + '*')
    return '<' + one(a[0]) + '|' + one(a[1]) + '>'
