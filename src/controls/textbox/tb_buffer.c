#include "tb_internal.h"

#include "text/flux_utf.h"
#include <stdlib.h>
#include <string.h>

static uint32_t tb_gap_size(FluxTextBoxInputState const *tb) {
	return tb->gap_end > tb->gap_start ? tb->gap_end - tb->gap_start : 0;
}

static uint32_t tb_physical_pos(FluxTextBoxInputState const *tb, uint32_t pos) {
	return pos < tb->gap_start ? pos : pos + tb_gap_size(tb);
}

static uint8_t tb_buffer_byte_at(FluxTextBoxInputState const *tb, uint32_t pos) {
	return ( uint8_t ) tb->buffer [tb_physical_pos(tb, pos)];
}

static uint32_t tb_buffer_utf8_char_len_bounded(FluxTextBoxInputState const *tb, uint32_t pos, uint32_t *cp_out) {
	if (!tb || !tb->buffer || pos >= tb->buf_len) return 0;

	uint8_t      c0   = tb_buffer_byte_at(tb, pos);
	FluxUtf8Head head = flux_utf8_head(c0);
	if (head.len == 1) return flux_utf8_accept(cp_out, head.cp, head.len);
	if (pos + head.len > tb->buf_len) return flux_utf8_fallback(c0, cp_out);

	for (uint32_t i = 1; i < head.len; i++) {
		uint8_t cx = tb_buffer_byte_at(tb, pos + i);
		if (!flux_utf8_continuation(cx)) return flux_utf8_fallback(c0, cp_out);
		head.cp = (head.cp << 6) | (cx & 0x3f);
	}
	if (!flux_utf8_scalarvalid(head)) return flux_utf8_fallback(c0, cp_out);
	return flux_utf8_accept(cp_out, head.cp, head.len);
}

static uint32_t tb_buffer_utf8_scalar_prev(FluxTextBoxInputState const *tb, uint32_t pos) {
	if (!tb || !tb->buffer || pos == 0) return 0;
	if (pos > tb->buf_len) pos = tb->buf_len;

	uint32_t p = pos - 1;
	while (p > 0 && flux_utf8_continuation(tb_buffer_byte_at(tb, p))) p--;
	return p;
}

static void tb_move_gap_to(FluxTextBoxInputState *tb, uint32_t pos) {
	if (pos == tb->gap_start) return;
	if (pos < tb->gap_start) {
		uint32_t move_len = tb->gap_start - pos;
		memmove(tb->buffer + tb->gap_end - move_len, tb->buffer + pos, move_len);
		tb->gap_start -= move_len;
		tb->gap_end   -= move_len;
		return;
	}

	uint32_t move_len = pos - tb->gap_start;
	memmove(tb->buffer + tb->gap_start, tb->buffer + tb->gap_end, move_len);
	tb->gap_start += move_len;
	tb->gap_end   += move_len;
}

static void tb_mark_content_dirty(FluxTextBoxInputState *tb) {
	tb->flat_dirty   = true;
	tb->base.content = tb->flat_buffer ? tb->flat_buffer : "";
}

bool flux_tb_ensurecap(FluxTextBoxInputState *tb, uint32_t needed) {
	if (!tb) return false;
	if (needed <= tb->buf_cap) return true;

	uint32_t cap = tb->buf_cap ? tb->buf_cap : FLUX_TEXTBOX_INITIAL_CAP;
	while (cap < needed) {
		if (cap > UINT32_MAX / TB_BUFFER_GROWTH_FACTOR) {
			cap = needed;
			break;
		}
		cap = cap * TB_BUFFER_GROWTH_FACTOR;
	}

	char *nb = ( char * ) realloc(tb->buffer, cap);
	if (!nb) return false;

	uint32_t suffix = tb->buf_cap - tb->gap_end;
	if (suffix > 0) memmove(nb + cap - suffix, nb + tb->gap_end, suffix);
	tb->gap_end = cap - suffix;
	tb->buffer  = nb;
	tb->buf_cap = cap;
	return true;
}

char const *flux_tb_synccontent(FluxTextBoxInputState *tb) {
	if (!tb) return "";
	if (!tb->flat_dirty && tb->flat_buffer) return tb->flat_buffer;

	uint32_t needed = tb->buf_len + 1;
	if (needed > tb->flat_cap) {
		char *next = ( char * ) realloc(tb->flat_buffer, needed);
		if (!next) return tb->flat_buffer ? tb->flat_buffer : "";
		tb->flat_buffer = next;
		tb->flat_cap    = needed;
	}

	if (tb->gap_start > 0) memcpy(tb->flat_buffer, tb->buffer, tb->gap_start);
	uint32_t suffix = tb->buf_cap - tb->gap_end;
	if (suffix > 0) memcpy(tb->flat_buffer + tb->gap_start, tb->buffer + tb->gap_end, suffix);
	tb->flat_buffer [tb->buf_len] = '\0';
	tb->flat_dirty                = false;
	tb->base.content              = tb->flat_buffer;
	return tb->flat_buffer;
}

static uint32_t tb_buffer_utf8_prev(FluxTextBoxInputState const *tb, uint32_t pos) {
	if (!tb || !tb->buffer || pos == 0) return 0;
	return tb_buffer_utf8_scalar_prev(tb, pos);
}

static uint32_t tb_buffer_utf8_next(FluxTextBoxInputState const *tb, uint32_t pos) {
	if (!tb || !tb->buffer) return 0;
	if (pos >= tb->buf_len) return tb->buf_len;

	uint32_t clen = tb_buffer_utf8_char_len_bounded(tb, pos, NULL);
	return pos + (clen ? clen : 1);
}

static FluxTextClusterQuery tb_cluster_query(FluxTextBoxInputState *tb, FluxText *tr, FluxTextStyle *style) {
	char const *s              = flux_tb_synccontent(tb);
	*style                     = flux_tb_style(tb);
	FluxTextLayoutQuery layout = {tr, s, style, 0.0f};
	return (FluxTextClusterQuery) {layout, 0};
}

uint32_t flux_tb_graphemenext(FluxTextBoxInputState *tb, uint32_t pos) {
	if (!tb || !tb->buffer) return 0;
	if (pos >= tb->buf_len) return tb->buf_len;

	FluxText *tr = flux_app_text(tb->app);
	if (!tr) return tb_buffer_utf8_next(tb, pos);

	FluxTextStyle        style;
	FluxTextClusterQuery q = tb_cluster_query(tb, tr, &style);
	q.index                = flux_utf8_toutf16offset(q.layout.text, tb->buf_len, pos);
	return flux_utf16_toutf8offset(q.layout.text, tb->buf_len, flux_text_next(&q));
}

uint32_t flux_tb_graphemeprev(FluxTextBoxInputState *tb, uint32_t pos) {
	if (!tb || !tb->buffer || pos == 0) return 0;

	FluxText *tr = flux_app_text(tb->app);
	if (!tr) return tb_buffer_utf8_prev(tb, pos);

	FluxTextStyle        style;
	FluxTextClusterQuery q = tb_cluster_query(tb, tr, &style);
	q.index                = flux_utf8_toutf16offset(q.layout.text, tb->buf_len, pos);
	return flux_utf16_toutf8offset(q.layout.text, tb->buf_len, flux_text_prev(&q));
}

static void tb_set_length(FluxTextBoxInputState *tb, uint32_t len) {
	if (tb->buf_len == 0) tb->base.typed_from_empty = true;
	if (len == 0) tb->base.typed_from_empty = false;
	tb->buf_len = len;
}

void flux_tb_deleterange(FluxTextBoxInputState *tb, uint32_t from, uint32_t to) {
	if (!tb) return;
	if (from >= to || to > tb->buf_len) return;

	tb_move_gap_to(tb, from);
	tb->gap_end += (to - from);
	tb_set_length(tb, tb->gap_start + (tb->buf_cap - tb->gap_end));
	tb_mark_content_dirty(tb);
}

void flux_tb_insert(FluxTextBoxInputState *tb, uint32_t pos, char const *s, uint32_t slen) {
	if (!tb || !s || pos > tb->buf_len) return;
	if (slen == 0) return;
	if (slen > UINT32_MAX - tb->buf_len - 1) return;
	if (!flux_tb_ensurecap(tb, tb->buf_len + slen + 1)) return;

	tb_move_gap_to(tb, pos);
	memcpy(tb->buffer + tb->gap_start, s, slen);
	tb->gap_start += slen;
	tb_set_length(tb, tb->gap_start + (tb->buf_cap - tb->gap_end));
	tb_mark_content_dirty(tb);
}

bool flux_tb_replacetext(FluxTextBoxInputState *tb, char const *text) {
	if (!tb) return false;
	if (!text) text = "";

	uint32_t len = ( uint32_t ) strlen(text);
	if (!flux_tb_ensurecap(tb, len + 1)) return false;

	memcpy(tb->buffer, text, ( size_t ) len);
	tb->gap_start    = len;
	tb->gap_end      = tb->buf_cap;
	tb->buffer [len] = '\0';
	tb_set_length(tb, len);
	tb->base.cursor_position = len;
	tb->base.selection_start = len;
	tb->base.selection_end   = len;
	tb_mark_content_dirty(tb);
	( void ) flux_tb_synccontent(tb);
	return true;
}

void flux_tb_deletesel(FluxTextBoxInputState *tb) {
	uint32_t s = tb->base.selection_start < tb->base.selection_end ? tb->base.selection_start : tb->base.selection_end;
	uint32_t e = tb->base.selection_start > tb->base.selection_end ? tb->base.selection_start : tb->base.selection_end;
	if (s == e) return;
	flux_tb_deleterange(tb, s, e);
	tb->base.cursor_position = s;
	tb->base.selection_start = s;
	tb->base.selection_end   = s;
}

bool flux_tb_hassel(FluxTextBoxInputState const *tb) { return tb->base.selection_start != tb->base.selection_end; }
