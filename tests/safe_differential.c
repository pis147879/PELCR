/* Differential test of the fused letters (PELCR_SAFE, h/fused.h, agents/safe-fresh.md): random token words
   with chains L_RUN and runs of w, some runs fused (with random boundaries, not only the maximal runs),
   product_core on the fused words against product_core on the same words without fusion.  Outcome, family
   count and the residuals written out must be the same, with the three flag settings of product_core
   (speculative blocks, plain words, words with external letters: there every fused letter is dissolved).
   Built and run by make test-safe; it includes symbolic.c to reach its static functions.

       build/safe_differential [pairs [max_letters [seed]]]   */

#include "../symbolic.c"

static unsigned long long seed = 20270101ULL;
static unsigned pick(unsigned m) {
	seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
	return (unsigned)((seed >> 33) % m);
}

static letter
W(long i, long e) {
	return MakeGen(L_W, i, e, 0);
}

/* a random word in token form: w letters of few names and lifts, some p and q, some chains */
static int
random_tokens(letter *t, int maxr) {
	int n = 0, r = (int)pick((unsigned)maxr + 1), i;
	for (i = 0; i < r && n < MAXLETTERS - 4; i++) {
		unsigned gap = pick(8), j = pick(14);
		if (gap > 4)
			t[n++] = MakeBang(gap - 4);
		if (j == 0)
			t[n++] = MakePQ(L_P, 0);
		else if (j == 1)
			t[n++] = MakePQ(L_Q, 0);
		else if (j == 2)
			t[n++] = run_tok(W(1 + pick(3), 2 + pick(2)), 3 + pick(3)); /* a chain of 3 to 5 copies */
		else
			t[n++] = W(1 + pick(4), pick(4));
	}
	if (!pick(4))
		t[n++] = MakeBang(1 + pick(4));
	return n;
}

/* some runs of plain w letters of a word (letter form) fused, with random boundaries */
static int
random_fuse(const letter *l, int n, letter *out) {
	int i = 0, j = 0, k, r;
	while (i < n) {
		k = i;
		while (k < n && LETTER_KIND(l[k]) == L_W && !(k + 1 < n && LETTER_KIND(l[k + 1]) == L_RUN))
			k++;
		if (k - i >= 2 && pick(4)) {
			r = 2 + (int)pick((unsigned)(k - i - 1)); /* 2 .. k - i letters */
			if (pick(3) == 0 && i + 1 + r <= k) {
				out[j++] = l[i++]; /* a run that does not start at the beginning */
			}
			if (i + r <= k) {
				letter x[MAXTOK];
				memcpy(x, l + i, (size_t)r * sizeof(letter));
				if (FuseWord(x, r) == 1) {
					out[j++] = x[0];
					i += r;
					continue;
				}
			}
		}
		out[j++] = l[i++];
	}
	return j;
}

int
main(int argc, char **argv) {
	long pairs = (argc > 1) ? atol(argv[1]) : 200000, p, good = 0, withfused = 0, shared = 0, longer = 0;
	int maxr = (argc > 2) ? atoi(argv[2]) : 20, fls[3] = {PF_SPEC | PF_PLAIN, PF_PLAIN, 0}, f;
	static int kr[1];

	if (argc > 3)
		seed = strtoull(argv[3], NULL, 10);
	k_refs = kr;
	rank = 0;
	setenv("PELCR_SAFE", "1", 1);
	for (p = 0; p < pairs; p++) {
		letter a[MAXTOK], b[MAXTOK], la[MAXTOK], lb[MAXTOK], fa[MAXTOK], fb[MAXTOK];
		letter ta[MAXTOK], tb[MAXTOK], xa[MAXTOK], xb[MAXTOK];
		int na = random_tokens(a, maxr), nb = random_tokens(b, maxr), nla, nlb, nfa, nfb, nta, ntb, nxa, nxb;
		wexp ea, eb;
		int lengthened = 0;
		if (!pick(6) && na > 0 && na < MAXLETTERS - 12) { /* b is a with more w letters: its last run lengthened */
			int e = 1 + (int)pick(4), i;
			memcpy(b, a, (size_t)na * sizeof(letter));
			nb = na;
			for (i = 0; i < e; i++) {
				if (pick(2))
					b[nb++] = MakeBang(1 + pick(2));
				b[nb++] = W(1 + pick(4), pick(4));
			}
			nb += random_tokens(b + nb, 3);
			lengthened = 1;
			longer++;
		} else if (!pick(4) && na > 0) { /* b begins with a copy of a prefix of a: equal runs at equal indices */
			int c = 1 + (int)pick((unsigned)na);
			if (nb + c < MAXLETTERS) {
				memmove(b + c, b, (size_t)nb * sizeof(letter));
				memcpy(b, a, (size_t)c * sizeof(letter));
				nb += c;
				shared++;
			}
		}
		nla = from_tokens(a, na, la, MAXTOK, &ea); /* letters, chains compressed */
		nlb = from_tokens(b, nb, lb, MAXTOK, &eb);
		nfa = lengthened ? FuseWord(memcpy(fa, la, sizeof(letter) * (size_t)nla), nla) : random_fuse(la, nla, fa);
		nfb = (pick(5) == 0) ? random_fuse(lb, nlb, fb) : (memcpy(fb, lb, sizeof(letter) * (size_t)nlb), nlb);
		if (lengthened || pick(2)) /* the maximal runs (the same boundaries as a on the shared prefix) */
			nfb = FuseWord(memcpy(fb, lb, sizeof(letter) * (size_t)nlb), nlb);
		withfused += (nfa < nla) || (nfb < nlb);
		nta = to_tokens(la, nla, ea, ta);
		ntb = to_tokens(lb, nlb, eb, tb);
		nxa = to_tokens(fa, nfa, ea, xa);
		nxb = to_tokens(fb, nfb, eb, xb);
		for (f = 0; f < 3; f++) {
			tokbuf r1, s1, q1, u1;
			int ref, test, fam_ref, fam_test;
			tb_init(&r1);
			tb_init(&s1);
			tb_init(&q1);
			tb_init(&u1);
			local_family_reductions = 0;
			ref = product_core(fls[f], ta, nta, tb, ntb, &r1, &s1);
			fam_ref = local_family_reductions;
			local_family_reductions = 0;
			test = product_core(fls[f], xa, nxa, xb, nxb, &q1, &u1);
			fam_test = local_family_reductions;
			if ((ref != 0) != (test != 0) || fam_ref != fam_test
			    || (ref && (!fz_same_result(&r1, &q1) || !fz_same_result(&s1, &u1)))) {
				char s[4][8 * MAXTOK];
				WordToString(la, nla, ea, s[0], sizeof(s[0]));
				WordToString(lb, nlb, eb, s[1], sizeof(s[1]));
				fprintf(stderr, "pair %ld, flags %d: %d against %d, families %d against %d\n  a = %s\n  b = %s\n", p,
				        fls[f], ref, test, fam_ref, fam_test, s[0], s[1]);
				return 1;
			}
			if (f == 0)
				good += (ref != 0);
		}
	}
	printf("%ld pairs (%ld with fused letters, %ld with a shared prefix, %ld with a lengthened run), three flag "
	       "settings: %ld successful, 0 differences\nfused letters: %ld crossed in one step, %ld copies annihilated, "
	       "%ld prefixes annihilated, %ld dissolved\n",
	       pairs, withfused, shared, longer, good, fz_blocks, fz_anns, fz_prefixes, fz_opened);
	return 0;
}
