#include "tb_internal.h"
#include "bridge/flux_internal.h"

#include "fluxent/flux_data.h"
#include <stdlib.h>
#include <string.h>

static bool tb_copy_selection_range(FluxTextBoxInputState *tb, uint32_t *start, uint32_t *len) {
	if (!flux_tb_hassel(tb)) return false;
	uint32_t s = tb->base.selection_start < tb->base.selection_end ? tb->base.selection_start : tb->base.selection_end;
	uint32_t e = tb->base.selection_start > tb->base.selection_end ? tb->base.selection_start : tb->base.selection_end;
	*start     = s;
	*len       = e - s;
	return *len > 0;
}

void flux_tb_copy(FluxTextBoxInputState *tb) {
	uint32_t start = 0;
	uint32_t len   = 0;
	if (!tb_copy_selection_range(tb, &start, &len)) return;
	char const *content = flux_tb_synccontent(tb);
	( void ) flux_clipboard_settext(content + start, len);
}

static uint32_t tb_strip_newlines(char *text) {
	uint32_t out = 0;
	for (char const *p = text; *p; p++)
		if (*p != '\n' && *p != '\r') text [out++] = *p;
	text [out] = '\0';
	return out;
}

static uint32_t tb_u16(char const *s, uint32_t len) { return flux_utf8_toutf16offset(s, len, len); }

static uint32_t tb_room(FluxTextBoxInputState *tb) {
	char const *c    = flux_tb_synccontent(tb);
	uint32_t    used = tb_u16(c, tb->buf_len);
	uint32_t    s    = 0;
	uint32_t    n    = 0;
	if (tb_copy_selection_range(tb, &s, &n))
		used -= flux_utf8_toutf16offset(c, tb->buf_len, s + n) - flux_utf8_toutf16offset(c, tb->buf_len, s);
	return used >= tb->base.max_length ? 0u : tb->base.max_length - used;
}

bool flux_tb_fits(FluxTextBoxInputState *tb, char const *s, uint32_t len) {
	return tb->base.max_length == 0 || tb_u16(s, len) <= tb_room(tb);
}

static uint32_t tb_paste_limit(FluxTextBoxInputState *tb, char const *text, uint32_t len) {
	if (flux_tb_fits(tb, text, len)) return len;
	return flux_utf16_toutf8offset(text, len, tb_room(tb));
}

wchar_t flux_tb_casechar(FluxTextBoxInputState const *tb, wchar_t ch) {
	if (tb->base.casing == FLUX_CASING_NORMAL || (ch >= 0xd800 && ch <= 0xdfff)) return ch;
	wchar_t buf [1] = {ch};
	if (tb->base.casing == FLUX_CASING_UPPER) CharUpperBuffW(buf, 1);
	else CharLowerBuffW(buf, 1);
	return buf [0];
}

static char *tb_case_text(FluxTextBoxInputState const *tb, char const *text) {
	if (tb->base.casing == FLUX_CASING_NORMAL) return NULL;
	int      n  = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
	wchar_t *w  = n > 0 ? ( wchar_t * ) malloc(( size_t ) n * sizeof(wchar_t)) : NULL;
	char    *u8 = NULL;
	if (w && MultiByteToWideChar(CP_UTF8, 0, text, -1, w, n) == n) {
		if (tb->base.casing == FLUX_CASING_UPPER) CharUpperBuffW(w, ( DWORD ) n);
		else CharLowerBuffW(w, ( DWORD ) n);
		int m = WideCharToMultiByte(CP_UTF8, 0, w, n, NULL, 0, NULL, NULL);
		u8    = m > 0 ? ( char * ) malloc(( size_t ) m) : NULL;
		if (u8 && WideCharToMultiByte(CP_UTF8, 0, w, n, u8, m, NULL, NULL) != m) {
			free(u8);
			u8 = NULL;
		}
	}
	free(w);
	return u8;
}

static void tb_paste_text(FluxTextBoxInputState *tb, char *text) {
	uint32_t len = tb->base.accepts_return ? ( uint32_t ) strlen(text) : tb_strip_newlines(text);
	len          = tb_paste_limit(tb, text, len);
	flux_tb_pushundo(tb);
	tb->last_op_was_typing = false;
	if (flux_tb_hassel(tb)) flux_tb_deletesel(tb);
	if (len == 0) return;
	flux_tb_insert(tb, tb->base.cursor_position, text, len);
	tb->base.cursor_position += len;
	tb->base.selection_start  = tb->base.cursor_position;
	tb->base.selection_end    = tb->base.cursor_position;
}

static FluxTextBoxInputState *tb_route_paste(FluxTextBoxInputState *tb, char const *text) {
	FluxStore *store = tb->store;
	XentNodeId node  = tb->node;
	if (flux_node_type(store, node) != FLUX_CONTROL_TEXT_INPUT) return tb;
	uint32_t flags = flux_input_routeevent(
	  flux_store_host(store), node, XTK_EVENT_PASTE,
	  (XtkEventPayload) {
		.kind = XTK_EVENT_PAYLOAD_STRING, .u.string = {text, ( uint32_t ) strlen(text)}
    },
	  XTK_EVENT_CAUSE_USER
	);
	FluxNodeRec *nd = flux_store_find(store, node);
	return nd && (flags & XTK_EVENT_PREVENT_DEFAULT) == 0u ? ( FluxTextBoxInputState * ) nd->component_data : NULL;
}

void flux_tb_paste(FluxTextBoxInputState *tb) {
	if (tb->base.readonly) return;
	char *text = flux_clipboard_text();
	if (!text) return;
	tb = tb_route_paste(tb, text);
	if (!tb) {
		free(text);
		return;
	}
	char *cased = tb_case_text(tb, text);
	tb_paste_text(tb, cased ? cased : text);
	free(cased);
	free(text);
	flux_tb_updatescroll(tb);
	flux_tb_updateime(tb);
	flux_tb_notifychange(tb);
}
