#include "tb_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct NbTok {
	char   kind;
	char   op;
	double v;
} NbTok;

typedef struct NbList {
	NbTok *at;
	int    n;
} NbList;

static bool   nb_number_char(char c) { return c && !strchr("-+/*()^ \t\r\n\f\v", c); }

static size_t nb_number(char const *s, NbParseFn parse, double *out) {
	size_t len = s [0] == '-' ? 1u : 0u;
	size_t at  = len;
	while (nb_number_char(s [len])) len++;
	if (len == at) return 0u;
	char *copy = ( char * ) malloc(len + 1u);
	if (!copy) return 0u;
	memcpy(copy, s, len);
	copy [len] = '\0';
	bool ok    = parse(copy, out);
	free(copy);
	return ok ? len : 0u;
}

static bool nb_tokens(char const *s, NbParseFn parse, NbList *out) {
	bool expect = true;
	for (; *s; s++) {
		if (*s == ' ') continue;
		if (expect && *s == '(') out->at [out->n++] = (NbTok) {'p', '(', 0.0};
		else if (expect) {
			double v   = 0.0;
			size_t len = nb_number(s, parse, &v);
			if (!len) return false;
			out->at [out->n++]  = (NbTok) {'n', 0, v};
			s                  += len - 1u;
			expect              = false;
		}
		else if (strchr("+-*/^", *s)) {
			out->at [out->n++] = (NbTok) {'o', *s, 0.0};
			expect             = true;
		}
		else if (*s == ')') out->at [out->n++] = (NbTok) {'p', ')', 0.0};
		else return false;
	}
	return out->n > 0;
}

static int  nb_precedence(char c) { return c == '^' ? 2 : (c == '*' || c == '/') ? 1 : 0; }

static void nb_push_op(NbList *ops, NbList *post, NbTok tok) {
	while (ops->n > 0) {
		NbTok top = ops->at [ops->n - 1];
		if (top.kind == 'p' || nb_precedence(top.op) < nb_precedence(tok.op)) break;
		post->at [post->n++] = top;
		ops->n--;
	}
	ops->at [ops->n++] = tok;
}

static bool nb_close_paren(NbList *ops, NbList *post) {
	while (ops->n > 0 && ops->at [ops->n - 1].op != '(') post->at [post->n++] = ops->at [--ops->n];
	if (ops->n == 0) return false;
	ops->n--;
	return true;
}

static bool nb_postfix(NbList const *in, NbList *ops, NbList *post) {
	for (int i = 0; i < in->n; i++) {
		NbTok tok = in->at [i];
		if (tok.kind == 'n') post->at [post->n++] = tok;
		else if (tok.kind == 'o') nb_push_op(ops, post, tok);
		else if (tok.op == '(') ops->at [ops->n++] = tok;
		else if (!nb_close_paren(ops, post)) return false;
	}
	while (ops->n > 0) {
		NbTok top = ops->at [--ops->n];
		if (top.kind == 'p') return false;
		post->at [post->n++] = top;
	}
	return post->n > 0;
}

static bool nb_apply(char op, double a, double b, double *out) {
	switch (op) {
	case '-' : *out = b - a; return true;
	case '+' : *out = a + b; return true;
	case '*' : *out = a * b; return true;
	case '/' : *out = a == 0.0 ? NAN : b / a; return true;
	case '^' : *out = pow(b, a); return true;
	default  : return false;
	}
}

static bool nb_evaluate(NbList const *post, double *stack, double *out) {
	int n = 0;
	for (int i = 0; i < post->n; i++) {
		NbTok tok = post->at [i];
		if (tok.kind == 'n') {
			stack [n++] = tok.v;
			continue;
		}
		if (n < 2 || !nb_apply(tok.op, stack [n - 1], stack [n - 2], &stack [n - 2])) return false;
		if (tok.op == '/' && isnan(stack [n - 2])) {
			*out = NAN;
			return true;
		}
		n--;
	}
	if (n != 1) return false;
	*out = stack [0];
	return true;
}

bool flux_nb_compute(char const *text, NbParseFn parse, double *out) {
	size_t  cap = strlen(text) + 1u;
	NbTok  *buf = ( NbTok * ) malloc(sizeof(NbTok) * cap * 3u);
	double *st  = ( double * ) malloc(sizeof(double) * cap);
	NbList  in = {buf, 0}, ops = {buf + cap, 0}, post = {buf + cap * 2u, 0};
	bool ok = buf && st && nb_tokens(text, parse, &in) && nb_postfix(&in, &ops, &post) && nb_evaluate(&post, st, out);
	free(buf);
	free(st);
	return ok;
}
