#ifndef FLUX_TB_INTERNAL_H
#define FLUX_TB_INTERNAL_H

#include "controls/factory/flux_init_textbox.h"
#include "controls/behavior/flux_repeat_timer.h"
#include "controls/state/flux_scroll_state.h"
#include "store/flux_node_rec.h"
#include "text/flux_utf.h"
#include "fluxent/flux_text.h"
#include "fluxent/flux_window.h"
#include <windows.h>

#define FLUX_TEXTBOX_INITIAL_CAP 128
#define TB_BUFFER_GROWTH_FACTOR  2u
#define TB_UNDO_MAX              50
#define TB_TYPING_MERGE_MS       1000

typedef struct TbEditHistory {
	char    *deleted;
	char    *inserted;
	uint32_t pos;
	uint32_t deleted_len;
	uint32_t inserted_len;
	uint32_t before_sel_start;
	uint32_t before_sel_end;
	uint32_t after_sel_start;
	uint32_t after_sel_end;
} TbEditHistory;

typedef struct TbPendingEdit {
	char    *text;
	uint32_t len;
	uint32_t sel_start;
	uint32_t sel_end;
	bool     active;
} TbPendingEdit;

typedef struct FluxNBExt {
	double            value;
	double            minimum;
	double            maximum;
	double            small_change;
	double            large_change;
	bool              is_wrap_enabled;
	bool              accepts_expression;
	uint8_t           spin_placement;
	uint8_t           validation;
	FluxRepeatTimer   spin_timer;
	int               spin_direction;
	bool              value_updating;
	bool              text_updating;
	void              (*on_value_change)(void *ctx, double value);
	void             *on_value_change_ctx;
	struct FluxPopup *popup;
	XentNodeId        pop_root;
	XentNodeId        pop_up;
	XentNodeId        pop_down;
} FluxNBExt;

struct FluxApp;

typedef struct PbGlyph {
	char     b [4];
	uint32_t n;
} PbGlyph;

typedef struct FluxTextBoxInputState {
	FluxTextBoxState base;
	char            *buffer;
	char            *flat_buffer;
	uint32_t         buf_cap;
	uint32_t         flat_cap;
	uint32_t         buf_len;
	uint32_t         gap_start;
	uint32_t         gap_end;
	bool             flat_dirty;
	XentCtx         *ctx;
	XentNodeId       node;
	FluxStore       *store;
	struct FluxApp  *app;

	TbEditHistory    undo_stack [TB_UNDO_MAX];
	int              undo_top;
	int              undo_start;
	TbEditHistory    redo_stack [TB_UNDO_MAX];
	int              redo_top;
	int              redo_start;
	TbPendingEdit    pending_edit;
	bool             applying_history;

	ULONGLONG        last_typing_time;
	bool             last_op_was_typing;

	wchar_t         *ime_buf;
	uint32_t         ime_buf_cap;

	bool             dragging;
	uint32_t         drag_anchor;

	float            caret_column_x;
	bool             caret_column_held;

	wchar_t          high_surrogate;
	bool             password_show_plain;
	bool             peeking;
	float            laid_w;
	FluxScrollState  pan;
	uint32_t         sel_seen_start;
	uint32_t         sel_seen_end;
	bool             sel_seen_init;
	FluxNBExt       *nb;
} FluxTextBoxInputState;

bool          tb_ensure_cap(FluxTextBoxInputState *tb, uint32_t needed);
char const   *tb_sync_content(FluxTextBoxInputState *tb);
uint32_t      tb_buffer_utf8_prev(FluxTextBoxInputState const *tb, uint32_t pos);
uint32_t      tb_buffer_utf8_next(FluxTextBoxInputState const *tb, uint32_t pos);
uint32_t      tb_grapheme_next(FluxTextBoxInputState *tb, uint32_t pos);
uint32_t      tb_grapheme_prev(FluxTextBoxInputState *tb, uint32_t pos);
void          tb_delete_range(FluxTextBoxInputState *tb, uint32_t from, uint32_t to);
void          tb_insert_utf8(FluxTextBoxInputState *tb, uint32_t pos, char const *s, uint32_t slen);
bool          tb_replace_text(FluxTextBoxInputState *tb, char const *text);
void          tb_delete_selection(FluxTextBoxInputState *tb);
bool          tb_has_selection(FluxTextBoxInputState const *tb);
uint32_t      tb_buffer_word_start(FluxTextBoxInputState *tb, uint32_t pos);
uint32_t      tb_buffer_word_end(FluxTextBoxInputState *tb, uint32_t pos);

void          tb_push_undo(FluxTextBoxInputState *tb);
void          tb_commit_pending_undo(FluxTextBoxInputState *tb);
void          tb_undo(FluxTextBoxInputState *tb);
void          tb_redo(FluxTextBoxInputState *tb);
void          tb_free_undo_redo(FluxTextBoxInputState *tb);
void          tb_destroy(void *component_data);

void          tb_perform_copy(FluxTextBoxInputState *tb);
void          tb_perform_paste(FluxTextBoxInputState *tb);

FluxTextStyle tb_make_style(FluxTextBoxInputState const *tb);
float         tb_visible_text_height(FluxTextBoxInputState const *tb, XentRect const *rect);
float         tb_layout_width(FluxTextBoxInputState const *tb, float visible_w);
float         tb_text_max_w(FluxTextBoxInputState *tb, FluxControlType ct);
bool          flux_textbox_extmeasure(void *userdata, XentExtMeasureReq const *request, XentSize *out_size);
void          flux_textbox_syncheight(FluxTextBoxInputState *tb);
void          tb_update_scroll(FluxTextBoxInputState *tb);
void          tb_clamp_scroll(FluxTextBoxInputState *tb);
void          tb_scroll_to_end(FluxTextBoxInputState *tb);
void          tb_update_ime_position(FluxTextBoxInputState *tb);
void          tb_sync_ime_enabled(FluxTextBoxInputState *tb);
void          tb_notify_change(FluxTextBoxInputState *tb);
void          tb_notify_selection(FluxTextBoxInputState *tb);

typedef bool  (*NbParseFn)(char const *s, double *out);
bool          nb_expr_compute(char const *text, NbParseFn parse, double *out);
PbGlyph       pb_glyph(uint32_t cp);
void          nb_popup_sync(FluxTextBoxInputState *tb);
float         nb_trailing_w(FluxNBExt const *nb);
void          nb_popup_free(FluxTextBoxInputState *tb);
bool          tb_password_masked(FluxTextBoxInputState *tb);
wchar_t       tb_case_char(FluxTextBoxInputState const *tb, wchar_t ch);
char         *tb_case_text(FluxTextBoxInputState const *tb, char const *text);
bool          tb_fits(FluxTextBoxInputState *tb, char const *s, uint32_t len);
uint32_t      pb_build_mask(char const *src, uint32_t src_len, char *dst, uint32_t dst_cap, PbGlyph g);
uint32_t pb_mask_offset_to_original(char const *original, uint32_t original_len, uint32_t mask_byte_offset, PbGlyph g);
uint32_t
pb_original_offset_to_mask(char const *original, uint32_t original_len, uint32_t original_byte_offset, PbGlyph g);

bool nb_is_number_box(FluxTextBoxInputState *tb);
bool nb_spin_enabled(FluxNBExt const *nb, bool up);
void nb_finish_spin(FluxTextBoxInputState *tb);
void nb_update_text_to_value(FluxTextBoxInputState *tb);
void nb_validate_input(FluxTextBoxInputState *tb);
void nb_step_value(FluxTextBoxInputState *tb, double change);
void nb_project_value(FluxTextBoxInputState *tb, double new_value);
void nb_coerce_value(FluxTextBoxInputState *tb);
void nb_sync_semantics(FluxTextBoxInputState *tb);

bool tb_on_key(void *ctx, FluxKey key, bool down);
void tb_on_char(void *ctx, wchar_t ch);
void tb_on_pointer_move(void *ctx, float local_x, float local_y);
void tb_on_pointer_down(void *ctx, float local_x, float local_y, int click_count);
void tb_on_pointer_finish(void *ctx);
void tb_on_ime_composition(void *ctx, wchar_t const *text, uint32_t len, uint32_t cursor);
void tb_on_context_menu(void *ctx, float x, float y);
void tb_on_focus(void *ctx);
void tb_on_blur(void *ctx);

#endif
