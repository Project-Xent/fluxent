#include "controls/shape/flux_shape_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct PathParser {
	char const    *p;
	FluxParsedPath out;
	float          cx;
	float          cy;
	float          fx;
	float          fy;
	float          rx;
	float          ry;
	char           prev_ctrl;
	bool           started;
} PathParser;

static void skip_ws(PathParser *pp) {
	while (*pp->p && (isspace(( unsigned char ) *pp->p) || *pp->p == ',')) pp->p++;
}

static void skip_spaces(PathParser *pp) {
	while (*pp->p && isspace(( unsigned char ) *pp->p)) pp->p++;
}

static bool has_number_start(char const *p) {
	return *p == '+' || *p == '-' || *p == '.' || isdigit(( unsigned char ) *p);
}

static bool read_float(PathParser *pp, float *out) {
	skip_ws(pp);
	if (!has_number_start(pp->p)) return false;
	char *end = NULL;
	float v   = strtof(pp->p, &end);
	if (end == pp->p || !isfinite(v)) return false;
	pp->p = end;
	*out  = v;
	return true;
}

static bool read_flag(PathParser *pp, float *out) {
	skip_ws(pp);
	if (*pp->p != '0' && *pp->p != '1') return false;
	*out = *pp->p == '1' ? 1.0f : 0.0f;
	pp->p++;
	return true;
}

static bool push_cmd(PathParser *pp, uint8_t verb, float const *f, int nf) {
	if (pp->out.ncmd == pp->out.cap) {
		uint32_t next = pp->out.cap ? pp->out.cap * 2u : 16u;
		if (next < pp->out.cap || next > UINT32_MAX / ( uint32_t ) sizeof(FluxPathCmd)) return false;
		FluxPathCmd *buf = ( FluxPathCmd * ) realloc(pp->out.cmds, sizeof(*buf) * ( size_t ) next);
		if (!buf) return false;
		pp->out.cmds = buf;
		pp->out.cap  = next;
	}
	FluxPathCmd cmd = {.verb = verb};
	if (nf > 0) memcpy(cmd.f, f, sizeof(float) * ( size_t ) nf);
	pp->out.cmds [pp->out.ncmd++] = cmd;
	return true;
}

static void reflect_ctrl(PathParser const *pp, char expect, float *x, float *y) {
	if (pp->prev_ctrl == expect) {
		*x = 2.0f * pp->cx - pp->rx;
		*y = 2.0f * pp->cy - pp->ry;
		return;
	}
	*x = pp->cx;
	*y = pp->cy;
}

static bool parse_move(PathParser *pp, char *cmd, bool rel) {
	float x = 0.0f, y = 0.0f;
	if (!read_float(pp, &x) || !read_float(pp, &y)) return false;
	if (rel && pp->started) {
		x += pp->cx;
		y += pp->cy;
	}
	pp->cx = pp->fx = x;
	pp->cy = pp->fy = y;
	pp->started     = true;
	pp->prev_ctrl   = 0;
	*cmd            = rel ? 'l' : 'L';
	float pts [2]   = {x, y};
	return push_cmd(pp, XENT_PATH_MOVE, pts, 2);
}

static bool read_floats(PathParser *pp, float *f, int start, int end) {
	for (int i = start; i < end; i++)
		if (!read_float(pp, &f [i])) return false;
	return true;
}

static bool parse_line(PathParser *pp, char cmd, bool rel) {
	float a = 0.0f, b = 0.0f;
	if (!read_float(pp, &a)) return false;
	char lc = ( char ) tolower(( unsigned char ) cmd);
	if (lc == 'h') pp->cx = rel ? pp->cx + a : a;
	else if (lc == 'v') pp->cy = rel ? pp->cy + a : a;
	if (lc != 'h' && lc != 'v') {
		if (!read_float(pp, &b)) return false;
		pp->cx = rel ? pp->cx + a : a;
		pp->cy = rel ? pp->cy + b : b;
	}
	pp->prev_ctrl = 0;
	float pts [2] = {pp->cx, pp->cy};
	return push_cmd(pp, XENT_PATH_LINE, pts, 2);
}

static void offset_pairs(PathParser const *pp, float *f, int n) {
	for (int i = 0; i < n; i += 2) {
		f [i]     += pp->cx;
		f [i + 1] += pp->cy;
	}
}

static bool parse_cubic(PathParser *pp, char cmd, bool rel) {
	float f [6] = {0};
	if (tolower(( unsigned char ) cmd) == 'c') {
		if (!read_floats(pp, f, 0, 6)) return false;
	}
	else {
		reflect_ctrl(pp, 'C', &f [0], &f [1]);
		if (rel) {
			f [0] -= pp->cx;
			f [1] -= pp->cy;
		}
		if (!read_floats(pp, f, 2, 6)) return false;
	}
	if (rel) offset_pairs(pp, f, 6);
	pp->rx        = f [2];
	pp->ry        = f [3];
	pp->cx        = f [4];
	pp->cy        = f [5];
	pp->prev_ctrl = 'C';
	return push_cmd(pp, XENT_PATH_CUBIC, f, 6);
}

static bool parse_quad(PathParser *pp, char cmd, bool rel) {
	float f [4] = {0};
	if (tolower(( unsigned char ) cmd) == 'q') {
		if (!read_floats(pp, f, 0, 4)) return false;
	}
	else {
		reflect_ctrl(pp, 'Q', &f [0], &f [1]);
		if (rel) {
			f [0] -= pp->cx;
			f [1] -= pp->cy;
		}
		if (!read_floats(pp, f, 2, 4)) return false;
	}
	if (rel) offset_pairs(pp, f, 4);
	pp->rx        = f [0];
	pp->ry        = f [1];
	pp->cx        = f [2];
	pp->cy        = f [3];
	pp->prev_ctrl = 'Q';
	return push_cmd(pp, XENT_PATH_QUAD, f, 4);
}

static bool parse_arc(PathParser *pp, bool rel) {
	float f [7] = {0};
	if (!read_float(pp, &f [0]) || !read_float(pp, &f [1]) || !read_float(pp, &f [2])) return false;
	if (!read_flag(pp, &f [3]) || !read_flag(pp, &f [4])) return false;
	if (!read_float(pp, &f [5]) || !read_float(pp, &f [6])) return false;
	if (rel) {
		f [5] += pp->cx;
		f [6] += pp->cy;
	}
	pp->cx        = f [5];
	pp->cy        = f [6];
	pp->prev_ctrl = 0;
	return push_cmd(pp, XENT_PATH_ARC, f, 7);
}

static bool parse_segment(PathParser *pp, char *cmd) {
	char c   = *cmd;
	bool rel = islower(( unsigned char ) c) != 0;
	char lc  = ( char ) tolower(( unsigned char ) c);
	if (lc == 'm') return parse_move(pp, cmd, rel);
	if (lc == 'l' || lc == 'h' || lc == 'v') return parse_line(pp, c, rel);
	if (lc == 'c' || lc == 's') return parse_cubic(pp, c, rel);
	if (lc == 'q' || lc == 't') return parse_quad(pp, c, rel);
	return lc == 'a' && parse_arc(pp, rel);
}

static void parse_fill_prefix(PathParser *pp) {
	skip_spaces(pp);
	if (pp->p [0] != 'F' && pp->p [0] != 'f') return;
	if (pp->p [1] != '0' && pp->p [1] != '1') return;
	pp->out.has_fill_rule  = true;
	pp->out.fill_rule      = pp->p [1] == '1' ? XENT_FILL_NONZERO : XENT_FILL_EVENODD;
	pp->p                 += 2;
}

static bool parse_close(PathParser *pp) {
	pp->p++;
	pp->cx        = pp->fx;
	pp->cy        = pp->fy;
	pp->prev_ctrl = 0;
	return push_cmd(pp, XENT_PATH_CLOSE, NULL, 0);
}

static bool parse_next_token(PathParser *pp, char *cmd) {
	if (!isalpha(( unsigned char ) *pp->p)) return *cmd != 0 && parse_segment(pp, cmd);
	*cmd = *pp->p;
	if (*cmd == 'Z' || *cmd == 'z') {
		*cmd = 0;
		return parse_close(pp);
	}
	pp->p++;
	return parse_segment(pp, cmd);
}

bool flux_path_parse(FluxParsedPath *out, char const *s) {
	memset(out, 0, sizeof(*out));
	if (!s || !s [0]) return true;
	PathParser pp  = {.p = s};
	char       cmd = 0;
	parse_fill_prefix(&pp);
	while (1) {
		skip_ws(&pp);
		if (!*pp.p) break;
		if (!parse_next_token(&pp, &cmd)) goto fail;
	}
	*out = pp.out;
	return true;
fail:
	free(pp.out.cmds);
	return false;
}

void flux_path_free(FluxParsedPath *p) {
	if (!p) return;
	free(p->cmds);
	memset(p, 0, sizeof(*p));
}
