#include "tb_internal.h"
#include "tb_metrics.h"
#include "controls/factory/flux_init_textbox.h"
#include "store/flux_node_rec.h"
#include "render/flux_fluent.h"
#include <stdlib.h>
#include <string.h>

#define TB_CM_CUT           1
#define TB_CM_COPY          2
#define TB_CM_PASTE         3
#define TB_CM_SELALL        4
#define TB_MASK_STACK_BYTES 2048

static bool tb_encode_utf8(wchar_t *high, wchar_t ch, char out [4], int *outlen) {
	if (ch >= 0xd800 && ch <= 0xdbff) {
		*high = ch;
		return false;
	}
	if (ch >= 0xdc00 && ch <= 0xdfff) {
		if (*high == 0) return false;
		uint32_t cp = 0x10000u + ((( uint32_t ) (*high - 0xd800u)) << 10) + ( uint32_t ) (ch - 0xdc00u);
		*high       = 0;
		out [0]     = ( char ) (0xf0 | (cp >> 18));
		out [1]     = ( char ) (0x80 | ((cp >> 12) & 0x3f));
		out [2]     = ( char ) (0x80 | ((cp >> 6) & 0x3f));
		out [3]     = ( char ) (0x80 | (cp & 0x3f));
		*outlen     = 4;
		return true;
	}
	*high = 0;
	if (ch < 0x80) {
		out [0] = ( char ) ch;
		*outlen = 1;
	}
	else if (ch < 0x800) {
		out [0] = ( char ) (0xc0 | (ch >> 6));
		out [1] = ( char ) (0x80 | (ch & 0x3f));
		*outlen = 2;
	}
	else {
		out [0] = ( char ) (0xe0 | (ch >> 12));
		out [1] = ( char ) (0x80 | ((ch >> 6) & 0x3f));
		out [2] = ( char ) (0x80 | (ch & 0x3f));
		*outlen = 3;
	}
	return true;
}

static bool tb_show_trailing_button(
  FluxTextBoxInputState const *tb, FluxControlType ct, FluxNodeRec const *nd, bool allow_readonly
) {
	if (ct == FLUX_CONTROL_TEXT_INPUT && tb->base.multiline) return false;
	if (tb->buf_len == 0 || !nd || !nd->state.focused) return false;
	return allow_readonly || !tb->base.readonly;
}

static bool password_peek_blocked(void) {
	static HKEY const roots [2] = {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER};
	static int        blocked   = -1;
	if (blocked >= 0) return blocked != 0;
	blocked = 0;
	for (int r = 0; r < 2; r++) {
		HKEY key = NULL;
		if (RegOpenKeyExW(roots [r], L"SOFTWARE\\Policies\\Microsoft\\Windows\\CredUI", 0, KEY_READ, &key)
		    != ERROR_SUCCESS)
			continue;
		DWORD value = 0, size = sizeof(value);
		if (RegGetValueW(key, NULL, L"DisablePasswordReveal", RRF_RT_REG_DWORD, NULL, &value, &size) == ERROR_SUCCESS)
			blocked = value != 0;
		RegCloseKey(key);
		break;
	}
	return blocked != 0;
}

bool flux_password_canpeek(XentCtx *ctx, FluxStore *store, XentNodeId node) {
	FluxNodeRec const *nd = flux_store_find(store, node);
	if (!nd || nd->component_type != FLUX_CONTROL_PASSWORD_BOX || !nd->component_data || !nd->state.focused)
		return false;
	FluxTextBoxState const *tb   = ( FluxTextBoxState const * ) nd->component_data;
	XentRect                rect = {0};
	xent_layout_rect(ctx, node, &rect);
	float font = tb->font_size > 0.0f ? tb->font_size : FLUX_FONT_SIZE_DEFAULT;
	return tb->reveal == FLUX_REVEAL_PEEK
	    && tb->enabled
	    && tb->typed_from_empty
	    && rect.w > font * 5.0f
	    && !password_peek_blocked();
}

static float tb_reserved_trailing_w(FluxTextBoxInputState const *tb, FluxControlType ct, FluxNodeRec const *nd) {
	if (tb->base.combo_editor) return FLUX_COMBO_EDITOR_RESERVE;
	bool show_clear  = tb_show_trailing_button(tb, ct, nd, false);
	bool show_reveal = flux_password_canpeek(tb->ctx, tb->store, tb->node);

	if (ct == FLUX_CONTROL_NUMBER_BOX)
		return nb_trailing_w(tb->nb) + (show_clear ? FLUX_NUMBER_BOX_DELETE_BTN_W : 0.0f);
	if (show_reveal) return FLUX_PASSWORD_REVEAL_BTN_W;
	if (ct != FLUX_CONTROL_TEXT_INPUT) return 0.0f;
	return tb->base.query_reserve + (show_clear ? tb_clear_button_width(tb->base.suggest_editor) : 0.0f);
}

float tb_text_max_w(FluxTextBoxInputState *tb, FluxControlType ct) {
	XentRect rect = {0};
	xent_layout_rect(tb->ctx, tb->node, &rect);

	FluxNodeRec *nd       = flux_store_find(tb->store, tb->node);
	float        reserved = tb_reserved_trailing_w(tb, ct, nd);
	return rect.w - reserved - FLUX_TEXTBOX_PAD_L - FLUX_TEXTBOX_PAD_R;
}

static void tb_set_cursor(FluxTextBoxInputState *tb, uint32_t pos, bool extend_selection) {
	tb->caret_column_held    = false;
	tb->base.cursor_position = pos;
	if (extend_selection) {
		tb->base.selection_end = pos;
		return;
	}
	tb->base.selection_start = pos;
	tb->base.selection_end   = pos;
}

static void tb_move_horizontal(FluxTextBoxInputState *tb, bool forward, bool ctrl, bool shift) {
	uint32_t pos = tb->base.cursor_position;
	if (forward)
		pos = pos < tb->buf_len ? (ctrl ? tb_buffer_word_end(tb, pos) : tb_grapheme_next(tb, pos)) : tb->buf_len;
	else pos = pos > 0 ? (ctrl ? tb_buffer_word_start(tb, pos) : tb_grapheme_prev(tb, pos)) : 0;
	tb_set_cursor(tb, pos, shift);
	tb_update_scroll(tb);
}

static void tb_move_to_edge(FluxTextBoxInputState *tb, bool end, bool shift) {
	tb_set_cursor(tb, end ? tb->buf_len : 0, shift);
	tb_update_scroll(tb);
}

static bool tb_caret_geometry(FluxTextBoxInputState *tb, FluxRect *out) {
	FluxText *tr = tb->app ? flux_app_text(tb->app) : NULL;
	if (!tr) return false;

	XentRect rect = {0};
	xent_layout_rect(tb->ctx, tb->node, &rect);
	float visible_w = tb_text_max_w(tb, flux_node_type(tb->store, tb->node));
	if (visible_w <= 0.0f) return false;

	FluxTextStyle      ts      = tb_make_style(tb);
	char const        *content = tb_sync_content(tb);
	uint32_t           u16     = flux_utf8_toutf16offset(content, tb->buf_len, tb->base.cursor_position);
	FluxTextCaretQuery query   = {
	  {tr, content, &ts, tb_layout_width(tb, visible_w)},
      ( int ) u16
    };
	*out = flux_text_caret(&query);
	return true;
}

static uint32_t tb_offset_at_point(FluxTextBoxInputState *tb, float text_x, float text_y) {
	FluxText *tr = tb->app ? flux_app_text(tb->app) : NULL;
	if (!tr) return tb->base.cursor_position;

	float visible_w = tb_text_max_w(tb, flux_node_type(tb->store, tb->node));
	if (visible_w <= 0.0f) return tb->base.cursor_position;

	FluxTextStyle        ts      = tb_make_style(tb);
	char const          *content = tb_sync_content(tb);
	FluxTextHitTestQuery query   = {
	  {tr, content, &ts, tb_layout_width(tb, visible_w)},
      text_x, text_y
    };
	return flux_utf16_toutf8offset(content, tb->buf_len, ( uint32_t ) flux_text_hittest(&query));
}

static float tb_vertical_column(FluxTextBoxInputState *tb, FluxRect const *caret) {
	if (tb->caret_column_held) return tb->caret_column_x;
	tb->caret_column_x    = caret->x;
	tb->caret_column_held = true;
	return caret->x;
}

static void tb_move_vertical(FluxTextBoxInputState *tb, bool down, float page, bool shift) {
	FluxRect caret = {0};
	if (!tb_caret_geometry(tb, &caret)) return;

	float line_h = caret.h > 0.0f ? caret.h : (tb->base.font_size > 0.0f ? tb->base.font_size : 14.0f) * 1.2f;
	float step   = page > 0.0f ? page : (down ? line_h : 1.0f);
	float column = tb_vertical_column(tb, &caret);
	float target = down ? caret.y + step : caret.y - step;

	tb_set_cursor(tb, tb_offset_at_point(tb, column, target), shift);
	tb_update_scroll(tb);
	tb->caret_column_held = true;
}

static void tb_move_line_edge(FluxTextBoxInputState *tb, bool end, bool shift) {
	FluxRect caret = {0};
	if (!tb_caret_geometry(tb, &caret)) return;

	float x = end ? 1.0e6f : 0.0f;
	tb_set_cursor(tb, tb_offset_at_point(tb, x, caret.y), shift);
	tb_update_scroll(tb);
}

static float tb_page_step(FluxTextBoxInputState *tb) {
	XentRect rect = {0};
	xent_layout_rect(tb->ctx, tb->node, &rect);
	float page = tb_visible_text_height(tb, &rect);
	return page > 0.0f ? page : 0.0f;
}

static bool tb_move_page(FluxTextBoxInputState *tb, bool down, bool shift) {
	uint32_t from = tb->base.cursor_position;
	tb_move_vertical(tb, down, tb_page_step(tb), shift);
	return tb->base.cursor_position != from;
}

static void tb_delete_selection_or_cursor(FluxTextBoxInputState *tb, bool backward) {
	if (tb_has_selection(tb)) {
		tb_delete_selection(tb);
		return;
	}
	if (backward && tb->base.cursor_position > 0) {
		uint32_t prev = tb_grapheme_prev(tb, tb->base.cursor_position);
		tb_delete_range(tb, prev, tb->base.cursor_position);
		tb_set_cursor(tb, prev, false);
		return;
	}
	if (!backward && tb->base.cursor_position < tb->buf_len) {
		uint32_t next = tb_grapheme_next(tb, tb->base.cursor_position);
		tb_delete_range(tb, tb->base.cursor_position, next);
	}
}

static void tb_delete_key(FluxTextBoxInputState *tb, bool backward) {
	if (tb->base.readonly) return;
	tb_push_undo(tb);
	tb->last_op_was_typing = false;
	tb_delete_selection_or_cursor(tb, backward);
	tb_update_scroll(tb);
	tb_update_ime_position(tb);
	tb_notify_change(tb);
}

static bool tb_handle_number_key(FluxTextBoxInputState *tb, FluxKey key) {
	if (!nb_is_number_box(tb)) return false;
	switch (key) {
	case FLUX_KEY_UP        : nb_step_value(tb, tb->nb->small_change); return true;
	case FLUX_KEY_DOWN      : nb_step_value(tb, -tb->nb->small_change); return true;
	case FLUX_KEY_PAGE_UP   : nb_step_value(tb, tb->nb->large_change); return true;
	case FLUX_KEY_PAGE_DOWN : nb_step_value(tb, -tb->nb->large_change); return true;
	default                 : return false;
	}
}

static bool tb_handle_number_keyup(FluxTextBoxInputState *tb, FluxKey key) {
	if (!nb_is_number_box(tb) || (key != FLUX_KEY_ENTER && key != FLUX_KEY_ESCAPE)) return false;
	if (key == FLUX_KEY_ENTER) nb_validate_input(tb);
	else nb_update_text_to_value(tb);
	return true;
}

static void tb_cut_selection(FluxTextBoxInputState *tb) {
	if (!tb_has_selection(tb) || tb->base.readonly) return;
	tb_perform_copy(tb);
	tb_push_undo(tb);
	tb->last_op_was_typing = false;
	tb_delete_selection(tb);
	tb_update_scroll(tb);
	tb_update_ime_position(tb);
	tb_notify_change(tb);
}

static void tb_prepare_typing_undo(FluxTextBoxInputState *tb, wchar_t ch) {
	ULONGLONG now_ms   = GetTickCount64();
	bool      is_space = (ch == ' ' || ch == '\t');
	if (tb->last_op_was_typing && !is_space && (now_ms - tb->last_typing_time < TB_TYPING_MERGE_MS)) {
		tb->last_typing_time = now_ms;
		return;
	}
	tb_push_undo(tb);
	tb->last_typing_time   = now_ms;
	tb->last_op_was_typing = true;
}

static char const *tb_password_mask_text(FluxTextBoxInputState *tb, char stack [TB_MASK_STACK_BYTES], char **heap) {
	*heap = NULL;
	if (tb->buf_len > (UINT32_MAX - 1u) / 4u) return "";
	PbGlyph g     = pb_glyph(tb->base.mask_char);
	size_t  bytes = ( size_t ) tb->buf_len * g.n + 1u;
	char   *dst   = bytes <= TB_MASK_STACK_BYTES ? stack : ( char * ) malloc(bytes);
	if (!dst) return "";

	char const *content = tb_sync_content(tb);
	pb_build_mask(content, tb->buf_len, dst, ( uint32_t ) bytes, g);
	if (dst != stack) *heap = dst;
	return dst;
}

static uint32_t
tb_hit_test_byte_pos(FluxTextBoxInputState *tb, FluxText *tr, FluxControlType ct, float local_x, float local_y) {
	float         max_w    = tb_text_max_w(tb, ct);
	float         text_x   = local_x - FLUX_TEXTBOX_PAD_L + tb->base.scroll_offset_x;
	float         text_y   = local_y - FLUX_TEXTBOX_PAD_T + tb->base.scroll_offset_y;
	FluxTextStyle ts       = tb_make_style(tb);
	char const   *content  = tb_sync_content(tb);

	bool          use_mask = tb_password_masked(tb);
	char          mask_buf [TB_MASK_STACK_BYTES];
	char         *mask_heap = NULL;
	char const   *hit_text  = content;
	if (use_mask) hit_text = tb_password_mask_text(tb, mask_buf, &mask_heap);

	float                layout_w = tb_layout_width(tb, max_w);
	FluxTextHitTestQuery query    = {
	  {tr, hit_text, &ts, layout_w},
      ts.rtl ? layout_w - text_x : text_x, tb->base.multiline ? text_y : 0.0f
    };
	int u16_pos = flux_text_hittest(&query);
	if (!use_mask) return flux_utf16_toutf8offset(content, tb->buf_len, ( uint32_t ) u16_pos);

	uint32_t mask_len  = ( uint32_t ) strlen(hit_text);
	uint32_t mask_byte = flux_utf16_toutf8offset(hit_text, mask_len, ( uint32_t ) u16_pos);
	uint32_t original  = pb_mask_offset_to_original(content, tb->buf_len, mask_byte, pb_glyph(tb->base.mask_char));
	free(mask_heap);
	return original;
}

static void tb_apply_pointer_position(FluxTextBoxInputState *tb, uint32_t byte_pos) {
	if (tb->dragging) {
		tb->base.selection_start = tb->drag_anchor;
		tb->base.selection_end   = byte_pos;
		tb->base.cursor_position = byte_pos;
		return;
	}
	tb_set_cursor(tb, byte_pos, false);
}

static void tb_clear_text(FluxTextBoxInputState *tb) {
	tb_push_undo(tb);
	tb->last_op_was_typing = false;
	tb_replace_text(tb, "");
	tb_clamp_scroll(tb);
	tb_notify_change(tb);
}

static bool tb_handle_delete_button(FluxTextBoxInputState *tb, FluxControlType ct, float local_x) {
	if (ct != FLUX_CONTROL_TEXT_INPUT && ct != FLUX_CONTROL_NUMBER_BOX) return false;
	if (ct == FLUX_CONTROL_TEXT_INPUT && tb->base.multiline) return false;

	float del_w
	  = ct == FLUX_CONTROL_NUMBER_BOX ? FLUX_NUMBER_BOX_DELETE_BTN_W : tb_clear_button_width(tb->base.suggest_editor);
	float del_right_offset  = ct == FLUX_CONTROL_NUMBER_BOX ? nb_trailing_w(tb->nb) : 0.0f;
	del_right_offset       += tb->base.query_reserve;
	FluxNodeRec *nd         = flux_store_find(tb->store, tb->node);
	bool         show_del   = tb->buffer && tb->buf_len > 0 && nd && nd->state.focused && !tb->base.readonly;
	if (!show_del) return false;

	XentRect rect = {0};
	xent_layout_rect(tb->ctx, tb->node, &rect);
	if (!tb_clear_button_hit(local_x, rect.w, del_w, del_right_offset)) return false;

	tb_clear_text(tb);
	return true;
}

static void password_show(FluxTextBoxInputState *tb, bool plain) {
	if ((xent_sem_checked(tb->ctx, tb->node) != 0) == plain) return;
	xent_sem_setchecked(tb->ctx, tb->node, plain ? 1 : 0);
	tb_scroll_to_end(tb);
	tb_update_ime_position(tb);
}

static bool tb_handle_password_reveal(FluxTextBoxInputState *tb, FluxControlType ct, float local_x) {
	if (ct != FLUX_CONTROL_PASSWORD_BOX || !flux_password_canpeek(tb->ctx, tb->store, tb->node)) return false;

	XentRect rect = {0};
	xent_layout_rect(tb->ctx, tb->node, &rect);
	if (local_x < rect.w - FLUX_PASSWORD_REVEAL_BTN_W) return false;

	tb->peeking = true;
	password_show(tb, true);
	return true;
}

static bool password_move_peek(FluxTextBoxInputState *tb, float x, float y) {
	if (!tb->peeking) return false;
	XentRect rect = {0};
	xent_layout_rect(tb->ctx, tb->node, &rect);
	password_show(tb, x >= rect.w - FLUX_PASSWORD_REVEAL_BTN_W && x < rect.w && y >= 0.0f && y < rect.h);
	return true;
}

static bool password_key(FluxTextBoxInputState *tb, FluxKey key, bool down) {
	if (key != FLUX_KEY_F8 || flux_node_type(tb->store, tb->node) != FLUX_CONTROL_PASSWORD_BOX) return false;
	if (tb->base.reveal != FLUX_REVEAL_PEEK) return false;
	bool show = down && flux_key_held(FLUX_KEY_ALT);
	if (show && !flux_password_canpeek(tb->ctx, tb->store, tb->node)) return false;
	password_show(tb, show);
	return show;
}

void nb_finish_spin(FluxTextBoxInputState *tb) {
	if (!tb->nb) return;
	flux_repeat_timerstop(&tb->nb->spin_timer);
	tb->nb->spin_direction = 0;
}

static int nb_pointer_spin(FluxTextBoxInputState *tb, float x, float y) {
	if (!tb->nb || tb->nb->spin_placement != FLUX_NB_SPIN_INLINE) return 0;
	XentRect rect = {0};
	xent_layout_rect(tb->ctx, tb->node, &rect);
	return nb_inline_spin_at(x, y, rect.w, rect.h);
}

static void nb_repeat_spin(void *ctx) {
	FluxTextBoxInputState *tb        = ctx;
	int                    direction = tb->nb->spin_direction;
	if (!tb->base.enabled
	    || tb->nb->spin_placement != FLUX_NB_SPIN_INLINE
	    || !direction
	    || !nb_spin_enabled(tb->nb, direction > 0))
	{
		flux_repeat_timerstop(&tb->nb->spin_timer);
		return;
	}
	nb_step_value(tb, direction * tb->nb->small_change);
}

static void nb_arm_spin(FluxTextBoxInputState *tb) {
	flux_repeat_timerstart(&tb->nb->spin_timer, 500, 33, nb_repeat_spin, tb);
}

static bool nb_press_spin(FluxTextBoxInputState *tb, float x, float y) {
	int direction = nb_pointer_spin(tb, x, y);
	if (!direction) return false;
	if (!nb_spin_enabled(tb->nb, direction > 0)) return true;
	tb->dragging           = false;
	tb->nb->spin_direction = direction;
	nb_arm_spin(tb);
	nb_repeat_spin(tb);
	return true;
}

static bool nb_move_spin(FluxTextBoxInputState *tb, float x, float y) {
	if (!tb->nb || !tb->nb->spin_direction) return false;
	int  direction = nb_pointer_spin(tb, x, y);
	bool inside    = direction == tb->nb->spin_direction && nb_spin_enabled(tb->nb, direction > 0);
	if (!inside) flux_repeat_timerstop(&tb->nb->spin_timer);
	else if (!flux_repeat_timerrunning(&tb->nb->spin_timer)) nb_arm_spin(tb);
	return true;
}

static void tb_apply_click_selection(FluxTextBoxInputState *tb, uint32_t byte_pos, int click_count) {
	if (click_count >= 3) {
		tb->base.selection_start = 0;
		tb->base.selection_end   = tb->buf_len;
		tb->base.cursor_position = tb->buf_len;
		tb->dragging             = false;
		return;
	}
	if (click_count == 2) {
		uint32_t ws              = tb_buffer_word_start(tb, byte_pos);
		uint32_t we              = tb_buffer_word_end(tb, byte_pos);
		tb->base.selection_start = ws;
		tb->base.selection_end   = we;
		tb->base.cursor_position = we;
		tb->dragging             = false;
		return;
	}

	bool shift = flux_key_held(FLUX_KEY_SHIFT);
	tb_set_cursor(tb, byte_pos, shift);
	tb->dragging    = true;
	tb->drag_anchor = tb->base.selection_start;
}

static void tb_handle_home_end(FluxTextBoxInputState *tb, bool end, bool shift, bool ctrl) {
	if (ctrl || !tb->base.multiline) tb_move_to_edge(tb, end, shift);
	else tb_move_line_edge(tb, end, shift);
}

static bool tb_owns_vertical_keys(FluxTextBoxInputState *tb) { return tb->base.multiline && !nb_is_number_box(tb); }

static bool tb_handle_vertical_key(FluxTextBoxInputState *tb, FluxKey key, bool shift) {
	if (!tb_owns_vertical_keys(tb)) return false;

	switch (key) {
	case FLUX_KEY_UP        : tb_move_vertical(tb, false, 0.0f, shift); return true;
	case FLUX_KEY_DOWN      : tb_move_vertical(tb, true, 0.0f, shift); return true;
	case FLUX_KEY_PAGE_UP   : return tb_move_page(tb, false, shift);
	case FLUX_KEY_PAGE_DOWN : return tb_move_page(tb, true, shift);
	default                 : return false;
	}
}

static bool tb_handle_navigation_key(FluxTextBoxInputState *tb, FluxKey key, bool shift, bool ctrl) {
	if (tb_handle_vertical_key(tb, key, shift)) return true;

	switch (key) {
	case FLUX_KEY_LEFT  : tb_move_horizontal(tb, false, ctrl, shift); return true;
	case FLUX_KEY_RIGHT : tb_move_horizontal(tb, true, ctrl, shift); return true;
	case FLUX_KEY_HOME  : tb_handle_home_end(tb, false, shift, ctrl); return true;
	case FLUX_KEY_END   : tb_handle_home_end(tb, true, shift, ctrl); return true;
	default             : return false;
	}
}

static bool tb_handle_edit_key(FluxTextBoxInputState *tb, FluxKey key) {
	switch (key) {
	case FLUX_KEY_BACKSPACE : tb_delete_key(tb, true); return true;
	case FLUX_KEY_DELETE    : tb_delete_key(tb, false); return true;
	default                 : return false;
	}
}

static bool tb_is_submit_key(FluxKey key) {
	static FluxKey const keys []
	  = {FLUX_KEY_UP, FLUX_KEY_DOWN, FLUX_KEY_PAGE_UP, FLUX_KEY_PAGE_DOWN, FLUX_KEY_ENTER, FLUX_KEY_ESCAPE};
	for (size_t i = 0; i < sizeof(keys) / sizeof(keys [0]); i++)
		if (keys [i] == key) return true;
	return false;
}

static void tb_submit_if_needed(FluxTextBoxInputState *tb, FluxKey key) {
	if (key == FLUX_KEY_ENTER && tb->base.on_submit) tb->base.on_submit(tb->base.on_submit_ctx);
}

static bool tb_insert_newline(FluxTextBoxInputState *tb) {
	if (!tb->base.accepts_return || tb->base.readonly) return false;
	if (!tb_fits(tb, "\n", 1u)) return true;

	tb_push_undo(tb);
	tb->last_op_was_typing = false;
	if (tb_has_selection(tb)) tb_delete_selection(tb);

	uint32_t at = tb->base.cursor_position;
	tb_insert_utf8(tb, at, "\n", 1u);
	tb_set_cursor(tb, at + 1u, false);
	tb_update_scroll(tb);
	tb_update_ime_position(tb);
	tb_notify_change(tb);
	return true;
}

static bool tb_handle_submit_key(FluxTextBoxInputState *tb, FluxKey key) {
	if (!tb_is_submit_key(key)) return false;
	if (tb_handle_number_key(tb, key)) return true;
	if (nb_is_number_box(tb)) return false;
	if (key == FLUX_KEY_PAGE_UP || key == FLUX_KEY_PAGE_DOWN) return false;
	if (key == FLUX_KEY_ENTER && tb_insert_newline(tb)) return true;
	tb_submit_if_needed(tb, key);
	return true;
}

static bool tb_handle_clipboard_shortcut(FluxTextBoxInputState *tb, FluxKey key, bool ctrl) {
	if (!ctrl) return false;

	switch (key) {
	case FLUX_KEY_A :
		tb->base.selection_start = 0;
		tb->base.selection_end   = tb->buf_len;
		tb->base.cursor_position = tb->buf_len;
		return true;
	case FLUX_KEY_C : tb_perform_copy(tb); return true;
	case FLUX_KEY_X : tb_cut_selection(tb); return true;
	case FLUX_KEY_V :
		if (!tb->base.readonly) tb_perform_paste(tb);
		return true;
	default : return false;
	}
}

static bool tb_handle_history_shortcut(FluxTextBoxInputState *tb, FluxKey key, bool ctrl) {
	if (!ctrl) return false;

	switch (key) {
	case FLUX_KEY_Z : tb_undo(tb); return true;
	case FLUX_KEY_Y : tb_redo(tb); return true;
	default         : return false;
	}
}

static bool tb_dispatch_key(FluxTextBoxInputState *tb, FluxKey key, bool shift, bool ctrl) {
	uint32_t old_cursor = tb->base.cursor_position;
	if (tb_handle_history_shortcut(tb, key, ctrl)) return true;
	if (tb_handle_navigation_key(tb, key, shift, ctrl)) {
		if (tb->base.cursor_position != old_cursor) tb_update_ime_position(tb);
		return true;
	}
	if (tb_handle_edit_key(tb, key)) return true;
	if (tb_handle_submit_key(tb, key)) return true;
	return tb_handle_clipboard_shortcut(tb, key, ctrl);
}

bool tb_on_key(void *ctx, FluxKey key, bool down) {
	FluxTextBoxInputState *tb = ( FluxTextBoxInputState * ) ctx;
	if (!tb->base.enabled) return false;
	if (password_key(tb, key, down)) return true;
	if (!down) return tb_handle_number_keyup(tb, key);

	bool handled = tb_dispatch_key(tb, key, flux_key_held(FLUX_KEY_SHIFT), flux_key_held(FLUX_KEY_CONTROL));
	if (handled) tb_notify_selection(tb);
	return handled;
}

void tb_on_char(void *ctx, wchar_t ch) {
	FluxTextBoxInputState *tb = ( FluxTextBoxInputState * ) ctx;
	if (!tb->base.enabled || tb->base.readonly) return;

	if (ch < 0x20 || ch == 0x7f) return;
	ch = tb_case_char(tb, ch);

	char u8 [4];
	int  u8len = 0;
	if (!tb_encode_utf8(&tb->high_surrogate, ch, u8, &u8len)) return;
	if (!tb_fits(tb, u8, ( uint32_t ) u8len)) return;

	tb_prepare_typing_undo(tb, ch);
	if (tb_has_selection(tb)) tb_delete_selection(tb);

	uint32_t old_cursor = tb->base.cursor_position;
	tb_insert_utf8(tb, old_cursor, u8, ( uint32_t ) u8len);
	tb_set_cursor(tb, old_cursor + ( uint32_t ) u8len, false);

	tb_update_scroll(tb);
	if (tb->base.cursor_position != old_cursor) tb_update_ime_position(tb);
	tb_notify_change(tb);
}

void tb_on_pointer_move(void *ctx, float local_x, float local_y) {
	FluxTextBoxInputState *tb = ( FluxTextBoxInputState * ) ctx;
	if (nb_move_spin(tb, local_x, local_y) || password_move_peek(tb, local_x, local_y)) return;
	FluxText *tr = tb->app ? flux_app_text(tb->app) : NULL;
	if (!tb->base.enabled || !tr) return;

	uint32_t        old_cursor = tb->base.cursor_position;
	FluxControlType ct         = flux_node_type(tb->store, tb->node);
	uint32_t        byte_pos   = tb_hit_test_byte_pos(tb, tr, ct, local_x, local_y);
	tb_apply_pointer_position(tb, byte_pos);
	if (tb->dragging && tb->base.cursor_position != old_cursor) {
		tb_update_scroll(tb);
		tb_update_ime_position(tb);
	}
	if (tb->dragging) tb_notify_selection(tb);
}

void tb_on_pointer_down(void *ctx, float local_x, float local_y, int click_count) {
	FluxTextBoxInputState *tb = ( FluxTextBoxInputState * ) ctx;
	if (!tb->base.enabled || nb_press_spin(tb, local_x, local_y)) return;
	FluxText *tr = tb->app ? flux_app_text(tb->app) : NULL;
	if (!tr) return;

	uint32_t        old_cursor = tb->base.cursor_position;
	FluxControlType ct         = flux_node_type(tb->store, tb->node);

	if (tb_handle_delete_button(tb, ct, local_x)) return;
	if (tb_handle_password_reveal(tb, ct, local_x)) return;

	uint32_t byte_pos = tb_hit_test_byte_pos(tb, tr, ct, local_x, local_y);
	tb_apply_click_selection(tb, byte_pos, click_count);

	if (tb->base.cursor_position != old_cursor) tb_update_ime_position(tb);
	tb_notify_selection(tb);
}

void tb_on_pointer_finish(void *ctx) {
	FluxTextBoxInputState *tb = ( FluxTextBoxInputState * ) ctx;
	if (!tb) return;
	nb_finish_spin(tb);
	tb->dragging = false;
	if (tb->peeking) {
		tb->peeking = false;
		xent_sem_setchecked(tb->ctx, tb->node, 0);
		tb_scroll_to_end(tb);
		tb_update_ime_position(tb);
	}
}

void tb_on_ime_composition(void *ctx, wchar_t const *text, uint32_t len, uint32_t cursor) {
	FluxTextBoxInputState *tb = ( FluxTextBoxInputState * ) ctx;

	if (!text || len == 0) {
		tb->base.composition_text   = NULL;
		tb->base.composition_length = 0;
		tb->base.composition_cursor = 0;
		if (tb->ime_buf) {
			free(tb->ime_buf);
			tb->ime_buf = NULL;
		}
		tb->ime_buf_cap = 0;
		tb_update_scroll(tb);
		tb_update_ime_position(tb);
		return;
	}

	if (cursor > len) cursor = len;

	bool selection_deleted = false;
	if (tb->base.composition_text == NULL && tb_has_selection(tb)) {
		tb_push_undo(tb);
		tb->last_op_was_typing = false;
		tb_delete_selection(tb);
		selection_deleted = true;
	}

	uint32_t needed = len + 1;
	if (needed > tb->ime_buf_cap) {
		free(tb->ime_buf);
		tb->ime_buf_cap = needed;
		tb->ime_buf     = ( wchar_t * ) malloc(needed * sizeof(wchar_t));
	}
	if (tb->ime_buf) {
		memcpy(tb->ime_buf, text, len * sizeof(wchar_t));
		tb->ime_buf [len] = 0;
	}
	tb->base.composition_text   = tb->ime_buf;
	tb->base.composition_length = len;
	tb->base.composition_cursor = cursor;

	tb_update_scroll(tb);
	tb_update_ime_position(tb);
	if (selection_deleted) tb_notify_change(tb);
}

static void tb_context_add_items(FluxTextBoxInputState *tb, HMENU menu) {
	bool has_sel   = tb_has_selection(tb);
	bool can_paste = IsClipboardFormatAvailable(CF_UNICODETEXT);

	if (!tb->base.readonly) AppendMenuW(menu, MF_STRING | (has_sel ? 0 : MF_GRAYED), TB_CM_CUT, L"Cut\tCtrl+X");
	AppendMenuW(menu, MF_STRING | (has_sel ? 0 : MF_GRAYED), TB_CM_COPY, L"Copy\tCtrl+C");
	if (!tb->base.readonly) AppendMenuW(menu, MF_STRING | (can_paste ? 0 : MF_GRAYED), TB_CM_PASTE, L"Paste\tCtrl+V");
	AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(menu, MF_STRING, TB_CM_SELALL, L"Select All\tCtrl+A");
}

static int tb_context_track(HWND hwnd, HMENU menu) {
	POINT pt;
	GetCursorPos(&pt);
	return ( int ) TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, NULL);
}

static void tb_select_all(FluxTextBoxInputState *tb) {
	tb->base.selection_start = 0;
	tb->base.selection_end   = tb->buf_len;
	tb->base.cursor_position = tb->buf_len;
}

static void tb_context_dispatch(FluxTextBoxInputState *tb, int cmd) {
	switch (cmd) {
	case TB_CM_CUT : tb_cut_selection(tb); return;
	case TB_CM_COPY :
		if (tb_has_selection(tb)) tb_perform_copy(tb);
		return;
	case TB_CM_PASTE :
		if (!tb->base.readonly) tb_perform_paste(tb);
		return;
	case TB_CM_SELALL :
		tb_select_all(tb);
		tb_notify_selection(tb);
		return;
	default : return;
	}
}

void tb_on_context_menu(void *ctx, float x, float y) {
	FluxTextBoxInputState *tb = ( FluxTextBoxInputState * ) ctx;
	if (!tb->base.enabled) return;
	FluxWindow *window = tb->app ? flux_app_window(tb->app) : NULL;
	if (!window) return;
	( void ) x;
	( void ) y;

	HMENU menu = CreatePopupMenu();
	if (!menu) return;

	tb_context_add_items(tb, menu);
	int cmd = tb_context_track(flux_window_hwnd(window), menu);
	DestroyMenu(menu);
	tb_context_dispatch(tb, cmd);
}

void tb_on_focus(void *ctx) {
	FluxTextBoxInputState *tb = ( FluxTextBoxInputState * ) ctx;
	FluxNodeRec           *nd = flux_store_find(tb->store, tb->node);
	if (nd) {
		nd->state.focused        = 1;
		nd->state.suppress_focus = 0;
	}
	tb->base.typed_from_empty = false;
	tb_sync_ime_enabled(tb);
	tb_update_ime_position(tb);

	if (!nb_is_number_box(tb)) return;
	nb_popup_sync(tb);
	tb_select_all(tb);
}

void tb_on_blur(void *ctx) {
	FluxTextBoxInputState *tb = ( FluxTextBoxInputState * ) ctx;
	nb_finish_spin(tb);
	FluxNodeRec *nd = flux_store_find(tb->store, tb->node);
	if (nd) nd->state.focused = 0;
	tb->base.selection_start = tb->base.cursor_position;
	tb->base.selection_end   = tb->base.cursor_position;
	tb_notify_selection(tb);
	tb->base.composition_text   = NULL;
	tb->base.composition_length = 0;
	tb->base.composition_cursor = 0;
	tb->dragging                = false;

	tb->peeking                 = false;

	if (flux_node_type(tb->store, tb->node) == FLUX_CONTROL_PASSWORD_BOX) xent_sem_setchecked(tb->ctx, tb->node, 0);

	if (!nb_is_number_box(tb)) return;
	nb_validate_input(tb);
	nb_popup_sync(tb);
}
