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

bool          flux_tb_ensurecap(FluxTextBoxInputState *tb, uint32_t needed);
char const   *flux_tb_synccontent(FluxTextBoxInputState *tb);
uint32_t      flux_tb_graphemenext(FluxTextBoxInputState *tb, uint32_t pos);
uint32_t      flux_tb_graphemeprev(FluxTextBoxInputState *tb, uint32_t pos);
void          flux_tb_deleterange(FluxTextBoxInputState *tb, uint32_t from, uint32_t to);
void          flux_tb_insert(FluxTextBoxInputState *tb, uint32_t pos, char const *s, uint32_t slen);
bool          flux_tb_replacetext(FluxTextBoxInputState *tb, char const *text);
void          flux_tb_deletesel(FluxTextBoxInputState *tb);
bool          flux_tb_hassel(FluxTextBoxInputState const *tb);
uint32_t      flux_tb_wordstart(FluxTextBoxInputState *tb, uint32_t pos);
uint32_t      flux_tb_wordend(FluxTextBoxInputState *tb, uint32_t pos);

void          flux_tb_pushundo(FluxTextBoxInputState *tb);
void          flux_tb_commitundo(FluxTextBoxInputState *tb);
void          flux_tb_undo(FluxTextBoxInputState *tb);
void          flux_tb_redo(FluxTextBoxInputState *tb);
void          flux_tb_freeundo(FluxTextBoxInputState *tb);

void          flux_tb_copy(FluxTextBoxInputState *tb);
void          flux_tb_paste(FluxTextBoxInputState *tb);

FluxTextStyle flux_tb_style(FluxTextBoxInputState const *tb);
float         flux_tb_visibleheight(FluxTextBoxInputState const *tb, XentRect const *rect);
float         flux_tb_layoutwidth(FluxTextBoxInputState const *tb, float visible_w);
float         flux_tb_textmaxw(FluxTextBoxInputState *tb, FluxControlType ct);
bool          flux_textbox_extmeasure(void *userdata, XentExtMeasureReq const *request, XentSize *out_size);
void          flux_textbox_syncheight(FluxTextBoxInputState *tb);
void          flux_tb_updatescroll(FluxTextBoxInputState *tb);
void          flux_tb_clampscroll(FluxTextBoxInputState *tb);
void          flux_tb_scrolltoend(FluxTextBoxInputState *tb);
void          flux_tb_updateime(FluxTextBoxInputState *tb);
void          flux_tb_syncimeenabled(FluxTextBoxInputState *tb);
void          flux_tb_notifychange(FluxTextBoxInputState *tb);
void          flux_tb_notifysel(FluxTextBoxInputState *tb);

typedef bool  (*NbParseFn)(char const *s, double *out);
bool          flux_nb_compute(char const *text, NbParseFn parse, double *out);
PbGlyph       flux_pb_glyph(uint32_t cp);
void          flux_nb_popupsync(FluxTextBoxInputState *tb);
float         flux_nb_trailingw(FluxNBExt const *nb);
void          flux_nb_popupfree(FluxTextBoxInputState *tb);
bool          flux_tb_masked(FluxTextBoxInputState *tb);
wchar_t       flux_tb_casechar(FluxTextBoxInputState const *tb, wchar_t ch);
bool          flux_tb_fits(FluxTextBoxInputState *tb, char const *s, uint32_t len);
uint32_t      flux_pb_buildmask(char const *src, uint32_t src_len, char *dst, uint32_t dst_cap, PbGlyph g);
uint32_t      flux_pb_tooriginal(char const *original, uint32_t original_len, uint32_t mask_byte_offset, PbGlyph g);
uint32_t      flux_pb_tomask(char const *original, uint32_t original_len, uint32_t original_byte_offset, PbGlyph g);

bool          flux_nb_is(FluxTextBoxInputState *tb);
bool          flux_nb_spinenabled(FluxNBExt const *nb, bool up);
void          flux_nb_finishspin(FluxTextBoxInputState *tb);
void          flux_nb_synctext(FluxTextBoxInputState *tb);
void          flux_nb_validate(FluxTextBoxInputState *tb);
void          flux_nb_step(FluxTextBoxInputState *tb, double change);
void          flux_nb_project(FluxTextBoxInputState *tb, double new_value);
void          flux_nb_coerce(FluxTextBoxInputState *tb);
void          flux_nb_syncsem(FluxTextBoxInputState *tb);

bool          flux_tb_onkey(void *ctx, FluxKey key, bool down);
void          flux_tb_onchar(void *ctx, wchar_t ch);
void          flux_tb_onpointermove(void *ctx, float local_x, float local_y);
void          flux_tb_onpointerdown(void *ctx, float local_x, float local_y, int click_count);
void          flux_tb_onpointerfinish(void *ctx);
void          flux_tb_onime(void *ctx, wchar_t const *text, uint32_t len, uint32_t cursor);
void          flux_tb_oncontextmenu(void *ctx, float x, float y);
void          flux_tb_onfocus(void *ctx);
void          flux_tb_onblur(void *ctx);

#endif
