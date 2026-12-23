#include <stdbool.h>
#include <math.h>
#include "host/flux_prop_apply.h"
#include "store/flux_node_rec.h"
#include "controls/behavior/flux_text_select.h"
#include "controls/textbox/tb_internal.h"
#include "controls/factory/flux_factory.h"
#include "render/flux_fluent.h"
#include "render/flux_icon.h"
#include "runtime/flux_str.h"

#include <xent/xent.h>

#define FLUX_EXPECT_TYPE(nd, type) ((nd)->component_type == (type))
#define FLUX_EXPECT_TOGGLE(nd)                        \
	((nd)->component_type == FLUX_CONTROL_CHECKBOX    \
	  || (nd)->component_type == FLUX_CONTROL_RADIO   \
	  || (nd)->component_type == FLUX_CONTROL_SWITCH)
#define FLUX_EXPECT_BUTTON_FAMILY(nd)                              \
	((nd)->component_type == FLUX_CONTROL_BUTTON                   \
	  || (nd)->component_type == FLUX_CONTROL_DROPDOWN_BUTTON      \
	  || (nd)->component_type == FLUX_CONTROL_SPLIT_BUTTON         \
	  || (nd)->component_type == FLUX_CONTROL_TOGGLE_SPLIT_BUTTON)

static FluxNodeRec *component_node(FluxStore *store, XentNodeId id) {
	if (!store) return NULL;
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || !nd->component_data) return NULL;
	return nd;
}

#define FLUX_PROP(ctrl, DataType, fname, field, ValueType, expect)                   \
	void flux_prop_##ctrl##fname(FluxStore *store, XentNodeId id, ValueType value) { \
		FluxNodeRec *nd = component_node(store, id);                                 \
		if (!nd || !(expect)) return;                                                \
		DataType *d = ( DataType * ) nd->component_data;                             \
		d->field    = value;                                                         \
	}

#define FLUX_PROP_STR(ctrl, DataType, fname, field, expect)                            \
	void flux_prop_##ctrl##fname(FluxStore *store, XentNodeId id, char const *value) { \
		FluxNodeRec *nd = component_node(store, id);                                   \
		if (!nd || !(expect)) return;                                                  \
		DataType *d = ( DataType * ) nd->component_data;                               \
		flux_str_replace(&d->field, value);                                            \
	}

static void label_sync(FluxStore *store, XentNodeId id, char const *value) {
	XentCtx *ctx = flux_store_ctx(store);
	xent_settext(ctx, id, value ? value : "");
	xent_sem_setlabel(ctx, id, value ? value : "");
}

#define FLUX_PROP_ENABLED(ctrl, expect)                                             \
	void flux_prop_##ctrl##enabled(FluxStore *store, XentNodeId id, bool enabled) { \
		FluxNodeRec *nd = component_node(store, id);                                \
		if (!nd || !(expect)) return;                                               \
		xent_sem_setenabled(flux_store_ctx(store), id, enabled);                    \
	}

#define FLUX_PROP_2(ctrl, DataType, func, f1, f2, T1, T2, expect)                \
	void flux_prop_##ctrl##func(FluxStore *store, XentNodeId id, T1 v1, T2 v2) { \
		FluxNodeRec *nd = component_node(store, id);                             \
		if (!nd || !(expect)) return;                                            \
		DataType *d = ( DataType * ) nd->component_data;                         \
		d->f1       = v1;                                                        \
		d->f2       = v2;                                                        \
	}

static void button_reserve_icon_pad(
  FluxStore *store, XentNodeId id, FluxNodeRec const *nd, char const *label, float font_size, char const *icon_name
) {
	XentCtx *ctx      = flux_store_ctx(store);
	bool     dropdown = nd->component_type == FLUX_CONTROL_DROPDOWN_BUTTON;
	bool     split
	  = nd->component_type == FLUX_CONTROL_SPLIT_BUTTON || nd->component_type == FLUX_CONTROL_TOGGLE_SPLIT_BUTTON;
	bool  labeled = label && label [0];
	bool  iconed  = icon_name && icon_name [0];
	float fs      = font_size > 0.0f ? font_size : 14.0f;
	float reserve = (iconed && labeled) ? fs * FLUX_BTN_ICON_SIZE_MUL + FLUX_BTN_CONTENT_GAP : 0.0f;
	float pad_r   = dropdown ? 31.0f : split ? 47.0f : 11.0f;
	xent_setp(ctx, id, (XentInsets) {11.0f + reserve, 5.0f, pad_r, 6.0f});
	if (iconed && !labeled && !dropdown && !split) xent_setsize(ctx, id, (XentSize) {40.0f, 32.0f});
}

void flux_prop_buttonlabel(FluxStore *store, XentNodeId id, char const *label) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_BUTTON_FAMILY(nd)) return;
	FluxButtonState *bd = ( FluxButtonState * ) nd->component_data;
	flux_str_replace(&bd->label, label);
	label_sync(store, id, label);

	XentCtx *ctx = flux_store_ctx(store);
	xent_setlinebreak(ctx, id, XENT_LINEBREAK_NOWRAP);
	xent_setfontsize(ctx, id, bd->font_size > 0.0f ? bd->font_size : 14.0f);
	xent_setsize(ctx, id, (XentSize) {NAN, NAN});
	xent_setminsize(ctx, id, (XentSize) {NAN, 32.0f});
	button_reserve_icon_pad(store, id, nd, bd->label, bd->font_size, bd->icon_name);
}

FLUX_PROP(button, FluxButtonState, style, style, FluxButtonStyle, FLUX_EXPECT_BUTTON_FAMILY(nd))
FLUX_PROP_ENABLED(button, FLUX_EXPECT_BUTTON_FAMILY(nd))

void flux_prop_buttonicon(FluxStore *store, XentNodeId id, char const *icon_name) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_BUTTON_FAMILY(nd)) return;
	FluxButtonState *bd = ( FluxButtonState * ) nd->component_data;
	flux_str_replace(&bd->icon_name, icon_name);
	button_reserve_icon_pad(store, id, nd, bd->label, bd->font_size, icon_name);
}

void flux_prop_checkboxlabel(FluxStore *store, XentNodeId id, char const *label) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TOGGLE(nd)) return;
	flux_str_replace(&(( FluxCheckboxState * ) nd->component_data)->label, label);
	label_sync(store, id, label);

	if (nd->component_type == FLUX_CONTROL_SWITCH) {
		flux_switch_updatemetrics(store, id);
		return;
	}
	XentCtx *ctx = flux_store_ctx(store);
	xent_setsize(ctx, id, (XentSize) {NAN, NAN});
	flux_toggle_applymetrics(ctx, id, nd->component_type, label);
}

void flux_prop_checkboxstate(FluxStore *store, XentNodeId id, FluxCheckState state) {
	FluxNodeRec *nd = component_node(store, id);
	if (nd && FLUX_EXPECT_TOGGLE(nd)) flux_checkbox_setstate(( FluxCheckboxState * ) nd->component_data, state);
}
FLUX_PROP_ENABLED(checkbox, FLUX_EXPECT_TOGGLE(nd))

FLUX_PROP(slider, FluxSliderState, step, step_frequency, float, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_SLIDER))
FLUX_PROP(slider, FluxSliderState, tickfrequency, tick_frequency, float, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_SLIDER))
FLUX_PROP(slider, FluxSliderState, smallchange, small_change, float, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_SLIDER))
FLUX_PROP(slider, FluxSliderState, largechange, large_change, float, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_SLIDER))
FLUX_PROP(slider, FluxSliderState, snapsto, snaps_to, FluxSliderSnapsTo, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_SLIDER))
FLUX_PROP(
  slider, FluxSliderState, tickplacement, tick_placement, FluxTickPlacement, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_SLIDER)
)
FLUX_PROP_2(
  slider, FluxSliderState, range, min_value, max_value, float, float, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_SLIDER)
)
FLUX_PROP_ENABLED(slider, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_SLIDER))

void flux_prop_slidervalue(FluxStore *store, XentNodeId id, float value) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_SLIDER)) return;
	FluxSliderState *sd = ( FluxSliderState * ) nd->component_data;
	sd->current_value   = value;
	if (!nd->state.pressed) sd->intermediate_value = value;
}

static void text_sync_runs(XentCtx *ctx, XentNodeId id, FluxTextState const *td) {
	if (td->slant == XENT_FONT_SLANT_NORMAL || !td->content || !td->content [0]) {
		xent_settextruns(ctx, id, NULL, 0u);
		return;
	}
	XentTextRun run = {
	  .offset      = 0u,
	  .length      = ( uint32_t ) strlen(td->content),
	  .font_family = td->font_family,
	  .font_size   = td->font_size > 0.0f ? td->font_size : 14.0f,
	  .font_weight = td->font_weight > 0 ? ( uint16_t ) td->font_weight : 400u,
	  .slant       = td->slant,
	};
	xent_settextruns(ctx, id, &run, 1u);
}

void flux_prop_textcontent(FluxStore *store, XentNodeId id, char const *content) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_TEXT)) return;
	FluxTextState *td = ( FluxTextState * ) nd->component_data;
	flux_str_replace(&td->content, content);
	XentCtx *ctx = flux_store_ctx(store);
	xent_settext(ctx, id, content ? content : "");
	text_sync_runs(ctx, id, td);
	xent_sem_setlabel(ctx, id, content ? content : "");
}

void flux_prop_textfontsize(FluxStore *store, XentNodeId id, float size) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_TEXT)) return;
	FluxTextState *td = ( FluxTextState * ) nd->component_data;
	td->font_size     = size > 0.0f ? size : 0.0f;
	XentCtx *ctx      = flux_store_ctx(store);
	xent_setfontsize(ctx, id, size > 0.0f ? size : NAN);
	if (td->slant != XENT_FONT_SLANT_NORMAL) text_sync_runs(ctx, id, td);
}

void flux_prop_textweight(FluxStore *store, XentNodeId id, FluxFontWeight weight) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_TEXT)) return;
	FluxTextState *td = ( FluxTextState * ) nd->component_data;
	td->font_weight   = weight;
	XentCtx *ctx      = flux_store_ctx(store);
	xent_setfontweight(ctx, id, ( uint16_t ) (weight > 0 ? weight : 0));
	if (td->slant != XENT_FONT_SLANT_NORMAL) text_sync_runs(ctx, id, td);
}

FLUX_PROP(text, FluxTextState, color, text_color, FluxColor, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_TEXT))
FLUX_PROP(text, FluxTextState, alignment, alignment, FluxTextAlign, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_TEXT))

static FluxTextState *text_data(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = component_node(store, id);
	return nd && FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_TEXT) ? ( FluxTextState * ) nd->component_data : NULL;
}

void flux_prop_textmaxlines(FluxStore *store, XentNodeId id, uint32_t max_lines) {
	FluxTextState *td = text_data(store, id);
	if (!td) return;
	td->max_lines = ( uint8_t ) (max_lines > 255u ? 255u : max_lines);
	xent_setmaxlines(flux_store_ctx(store), id, td->max_lines);
}

void flux_prop_texttrim(FluxStore *store, XentNodeId id, XentTextTrim trim) {
	FluxTextState *td = text_data(store, id);
	if (!td) return;
	td->trim = trim;
	xent_settexttrim(flux_store_ctx(store), id, trim);
}

void flux_prop_textwrap(FluxStore *store, XentNodeId id, bool wrap) {
	FluxTextState *td = text_data(store, id);
	if (!td) return;
	td->wrap = wrap;
	xent_setlinebreak(flux_store_ctx(store), id, wrap ? XENT_LINEBREAK_WORDWRAP : XENT_LINEBREAK_NOWRAP);
}

void flux_prop_textselectable(FluxStore *store, XentNodeId id, bool selectable) {
	FluxTextState *td = text_data(store, id);
	if (!td) return;
	td->selectable = selectable;
	if (!selectable) td->selection_start = td->selection_end = 0u;
	flux_text_selectwire(component_node(store, id), td, selectable);
	xent_setfocusable(flux_store_ctx(store), id, selectable);
}

void flux_prop_textfontfamily(FluxStore *store, XentNodeId id, char const *family) {
	FluxTextState *td = text_data(store, id);
	if (!td) return;
	char const *val = (family && family [0]) ? family : NULL;
	flux_str_replace(&td->font_family, val);
	XentCtx *ctx = flux_store_ctx(store);
	xent_setfontfamily(ctx, id, val);
	if (td->slant != XENT_FONT_SLANT_NORMAL) text_sync_runs(ctx, id, td);
}

static XentFontSlant map_font_style(uint32_t font_style) {
	if (font_style == 1u) return XENT_FONT_SLANT_OBLIQUE;
	if (font_style == 2u) return XENT_FONT_SLANT_ITALIC;
	return XENT_FONT_SLANT_NORMAL;
}

void flux_prop_textfontstyle(FluxStore *store, XentNodeId id, uint32_t font_style) {
	FluxTextState *td = text_data(store, id);
	if (!td) return;
	XentFontSlant slant = map_font_style(font_style);
	if (td->slant == slant) return;
	td->slant = slant;
	text_sync_runs(flux_store_ctx(store), id, td);
}

void flux_prop_textdecorations(FluxStore *store, XentNodeId id, int32_t decorations) {
	FluxTextState *td = text_data(store, id);
	if (td) td->decorations = ( uint8_t ) (( uint32_t ) decorations & 3u);
}

static FluxFontIconState *fonticon_data(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = component_node(store, id);
	return nd && FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_FONT_ICON) ? ( FluxFontIconState * ) nd->component_data : NULL;
}

static void fonticon_sync(FluxStore *store, XentNodeId id, FluxFontIconState const *d) {
	XentCtx    *ctx = flux_store_ctx(store);
	char        utf8 [8];
	char const *resolved = flux_fonticon_resolveglyph(d->glyph, d->font_family, utf8, sizeof(utf8));
	char const *fam      = (d->font_family && d->font_family [0]) ? d->font_family : flux_icon_fontfamily();
	float       fs       = d->font_size > 0.0f ? d->font_size : 20.0f;
	xent_setfontfamily(ctx, id, fam);
	xent_setfontsize(ctx, id, fs);
	xent_setfontweight(ctx, id, ( uint16_t ) (d->font_weight > 0 ? d->font_weight : 0));
	xent_setlinebreak(ctx, id, XENT_LINEBREAK_NOWRAP);
	xent_settext(ctx, id, resolved);
}

void flux_prop_fonticonglyph(FluxStore *store, XentNodeId id, char const *glyph) {
	FluxFontIconState *fd = fonticon_data(store, id);
	if (!fd) return;
	flux_str_replace(&fd->glyph, glyph);
	fonticon_sync(store, id, fd);
}

void flux_prop_fonticonfontfamily(FluxStore *store, XentNodeId id, char const *family) {
	FluxFontIconState *fd = fonticon_data(store, id);
	if (!fd) return;
	char const *val = (family && family [0]) ? family : NULL;
	flux_str_replace(&fd->font_family, val);
	fonticon_sync(store, id, fd);
}

void flux_prop_fonticonfontsize(FluxStore *store, XentNodeId id, float size) {
	FluxFontIconState *fd = fonticon_data(store, id);
	if (!fd) return;
	fd->font_size = size > 0.0f ? size : 20.0f;
	fonticon_sync(store, id, fd);
}

void flux_prop_fonticonweight(FluxStore *store, XentNodeId id, FluxFontWeight weight) {
	FluxFontIconState *fd = fonticon_data(store, id);
	if (!fd) return;
	fd->font_weight = weight;
	fonticon_sync(store, id, fd);
}

void flux_prop_fonticoncolor(FluxStore *store, XentNodeId id, FluxColor color) {
	FluxFontIconState *fd = fonticon_data(store, id);
	if (fd) fd->color = color;
}

void flux_prop_fonticonmirrorrtl(FluxStore *store, XentNodeId id, bool mirrored) {
	FluxFontIconState *fd = fonticon_data(store, id);
	if (fd) fd->mirrored_when_rtl = mirrored;
}

static FluxTextBoxInputState *text_input_data(FluxStore *store, XentNodeId id, FluxControlType type) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || nd->component_type != type) return NULL;
	return ( FluxTextBoxInputState * ) nd->component_data;
}

static void prop_text_input_enabled(FluxStore *store, XentNodeId id, FluxControlType type, bool enabled) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || nd->component_type != type) return;
	xent_sem_setenabled(flux_store_ctx(store), id, enabled);
	(( FluxTextBoxState * ) nd->component_data)->enabled = enabled;
}

void flux_prop_textboxcontent(FluxStore *store, XentNodeId id, char const *content) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_TEXT_INPUT);
	if (!tb) return;
	flux_tb_replacetext(tb, content);
	flux_textbox_syncheight(tb);
}

void flux_prop_textboxplaceholder(FluxStore *store, XentNodeId id, char const *placeholder) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_TEXT_INPUT);
	if (!tb) return;
	flux_str_replace(&tb->base.placeholder, placeholder);
	flux_textbox_syncheight(tb);
}

void flux_prop_textboxenabled(FluxStore *store, XentNodeId id, bool enabled) {
	prop_text_input_enabled(store, id, FLUX_CONTROL_TEXT_INPUT, enabled);
}

static void textbox_relayout(FluxTextBoxInputState *tb) {
	bool multiline = tb->base.accepts_return || tb->base.wrap;
	if (tb->base.multiline == multiline) return;
	tb->base.multiline       = multiline;
	tb->base.scroll_offset_x = 0.0f;
	tb->base.scroll_offset_y = 0.0f;
	flux_textbox_syncheight(tb);
}

void flux_prop_textboxmultiline(FluxStore *store, XentNodeId id, bool multiline) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_TEXT_INPUT);
	if (!tb) return;
	tb->base.accepts_return = multiline;
	tb->base.wrap           = multiline;
	textbox_relayout(tb);
}

void flux_prop_textboxwrap(FluxStore *store, XentNodeId id, bool wrap) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_TEXT_INPUT);
	if (!tb) return;
	tb->base.wrap = wrap;
	textbox_relayout(tb);
}

void flux_prop_textboxalign(FluxStore *store, XentNodeId id, uint32_t align) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_TEXT_INPUT);
	if (!tb) tb = text_input_data(store, id, FLUX_CONTROL_NUMBER_BOX);
	if (tb && align <= FLUX_TEXT_JUSTIFY) tb->base.text_align = ( uint8_t ) align;
}

void flux_prop_textboxcasing(FluxStore *store, XentNodeId id, uint32_t casing) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_TEXT_INPUT);
	if (tb && casing <= FLUX_CASING_UPPER) tb->base.casing = ( uint8_t ) casing;
}

static void tb_apply_sel_bytes(FluxTextBoxInputState *tb, uint32_t byte_s, uint32_t byte_e) {
	tb->caret_column_held    = false;
	tb->base.selection_start = byte_s;
	tb->base.selection_end   = byte_e;
	tb->base.cursor_position = byte_e;
	tb->sel_seen_start       = byte_s;
	tb->sel_seen_end         = byte_e;
	tb->sel_seen_init        = true;
	flux_tb_updatescroll(tb);
	flux_tb_updateime(tb);
}

void flux_prop_textboxselstart(FluxStore *store, XentNodeId id, int32_t start) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_TEXT_INPUT);
	if (!tb) return;
	char const *c = flux_tb_synccontent(tb);
	uint32_t    cur_s
	  = tb->base.selection_start < tb->base.selection_end ? tb->base.selection_start : tb->base.selection_end;
	uint32_t cur_e
	  = tb->base.selection_start > tb->base.selection_end ? tb->base.selection_start : tb->base.selection_end;
	if (cur_s > tb->buf_len) cur_s = tb->buf_len;
	if (cur_e > tb->buf_len) cur_e = tb->buf_len;
	uint32_t cur_len = flux_utf8_toutf16offset(c, tb->buf_len, cur_e) - flux_utf8_toutf16offset(c, tb->buf_len, cur_s);
	uint32_t u16_s   = start > 0 ? ( uint32_t ) start : 0u;
	uint32_t u16_e   = cur_len <= UINT32_MAX - u16_s ? u16_s + cur_len : UINT32_MAX;
	tb_apply_sel_bytes(
	  tb, flux_utf16_toutf8offset(c, tb->buf_len, u16_s), flux_utf16_toutf8offset(c, tb->buf_len, u16_e)
	);
}

void flux_prop_textboxsellength(FluxStore *store, XentNodeId id, int32_t length) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_TEXT_INPUT);
	if (!tb) return;
	char const *c = flux_tb_synccontent(tb);
	uint32_t    cur_s
	  = tb->base.selection_start < tb->base.selection_end ? tb->base.selection_start : tb->base.selection_end;
	if (cur_s > tb->buf_len) cur_s = tb->buf_len;
	uint32_t u16_s   = flux_utf8_toutf16offset(c, tb->buf_len, cur_s);
	uint32_t u16_len = length > 0 ? ( uint32_t ) length : 0u;
	uint32_t u16_e   = u16_len <= UINT32_MAX - u16_s ? u16_s + u16_len : UINT32_MAX;
	tb_apply_sel_bytes(tb, cur_s, flux_utf16_toutf8offset(c, tb->buf_len, u16_e));
}

void flux_prop_textmaxlength(FluxStore *store, XentNodeId id, int32_t max_length) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || (nd->component_type != FLUX_CONTROL_TEXT_INPUT && nd->component_type != FLUX_CONTROL_PASSWORD_BOX))
		return;
	(( FluxTextBoxState * ) nd->component_data)->max_length = max_length > 0 ? ( uint32_t ) max_length : 0u;
}

void flux_prop_textboxreadonly(FluxStore *store, XentNodeId id, bool readonly) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_TEXT_INPUT);
	if (tb) tb->base.readonly = readonly;
}

FLUX_PROP(progress, FluxProgressCtrl, indeterminate, indeterminate, bool, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_PROGRESS))

void flux_prop_progressvalue(FluxStore *store, XentNodeId id, float value) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_PROGRESS)) return;
	FluxProgressCtrl *data = ( FluxProgressCtrl * ) nd->component_data;
	data->value            = value;
	xent_sem_setvalue(flux_store_ctx(store), id, value, data->min_value, data->max_value);
}

void flux_prop_progressrange(FluxStore *store, XentNodeId id, float min_val, float max_val) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_PROGRESS)) return;
	FluxProgressCtrl *data = ( FluxProgressCtrl * ) nd->component_data;
	data->min_value        = min_val;
	data->max_value        = max_val;
	xent_sem_setvalue(flux_store_ctx(store), id, data->value, min_val, max_val);
}

void flux_prop_scrolloffset(FluxStore *store, XentNodeId id, float x, float y) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_SCROLL)) return;
	FluxScrollState *d       = ( FluxScrollState * ) nd->component_data;
	bool             changed = d->scroll_x != x || d->scroll_y != y;
	d->scroll_x              = x;
	d->scroll_y              = y;
	if (changed) flux_scroll_offsetchanged(d);
}

static FluxNodeRec *node_for_visual_setter(FluxStore *store, XentNodeId id) {
	if (!store) return NULL;
	FluxNodeRec *nd = flux_store_find(store, id);
	return nd;
}

void flux_prop_nodebackground(FluxStore *store, XentNodeId id, FluxColor color) {
	FluxNodeRec *nd = node_for_visual_setter(store, id);
	if (!nd) return;
	nd->visuals.background = color;
}

void flux_prop_nodeborder(FluxStore *store, XentNodeId id, FluxColor color, float width) {
	FluxNodeRec *nd = node_for_visual_setter(store, id);
	if (!nd) return;
	nd->visuals.border_color = color;
	nd->visuals.border_width = width;
}

void flux_prop_radius(FluxStore *store, XentNodeId id, float radius) {
	FluxNodeRec *nd = node_for_visual_setter(store, id);
	if (!nd) return;
	nd->visuals.corner_radius = radius;
}

void flux_prop_nodetooltip(FluxStore *store, XentNodeId id, char const *text) {
	FluxNodeRec *nd = node_for_visual_setter(store, id);
	if (!nd) return;
	flux_str_replace(&nd->tooltip_text, text);
}

void flux_prop_nodedrop(FluxStore *store, XentNodeId id, uint32_t operation) {
	FluxNodeRec *nd = flux_store_ensure(store, id);
	if (nd && operation <= XTK_DROP_LINK) nd->drop_operation = ( uint8_t ) operation;
}

void flux_prop_nodedragtext(FluxStore *store, XentNodeId id, char const *text) {
	FluxNodeRec *nd = flux_store_ensure(store, id);
	if (nd) flux_str_replace(&nd->drag_text, text && *text ? text : NULL);
}

void flux_prop_nodedragfiles(FluxStore *store, XentNodeId id, char const *paths) {
	FluxNodeRec *nd = flux_store_ensure(store, id);
	if (nd) flux_str_replace(&nd->drag_files, paths && *paths ? paths : NULL);
}

void flux_prop_passwordcontent(FluxStore *store, XentNodeId id, char const *content) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_PASSWORD_BOX);
	if (tb) flux_tb_replacetext(tb, content);
}

void flux_prop_passwordplaceholder(FluxStore *store, XentNodeId id, char const *placeholder) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_PASSWORD_BOX);
	if (tb) flux_str_replace(&tb->base.placeholder, placeholder);
}

void flux_prop_passwordchar(FluxStore *store, XentNodeId id, char const *ch) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_PASSWORD_BOX);
	if (!tb) return;
	uint32_t cp = 0u;
	if (ch && ch [0]) flux_utf8_decode(ch, ( uint32_t ) strlen(ch), 0u, &cp);
	tb->base.mask_char = cp ? cp : 0x25cfu;
	flux_tb_updatescroll(tb);
}

void flux_prop_passwordreveal(FluxStore *store, XentNodeId id, uint32_t mode) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_PASSWORD_BOX);
	if (!tb || mode > FLUX_REVEAL_VISIBLE) return;
	tb->base.reveal = ( uint8_t ) mode;
	if (mode != FLUX_REVEAL_PEEK) {
		tb->password_show_plain = false;
		xent_sem_setchecked(tb->ctx, tb->node, 0);
	}
	flux_tb_updatescroll(tb);
}

void flux_prop_passwordenabled(FluxStore *store, XentNodeId id, bool enabled) {
	prop_text_input_enabled(store, id, FLUX_CONTROL_PASSWORD_BOX, enabled);
}

static FluxTextBoxInputState *numberbox_data(FluxStore *store, XentNodeId id) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_NUMBER_BOX);
	if (!tb || !tb->nb) return NULL;
	return tb;
}

void flux_prop_numberboxvalue(FluxStore *store, XentNodeId id, double value) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (tb) flux_nb_project(tb, value);
}

void flux_prop_numberboxrange(FluxStore *store, XentNodeId id, double min_val, double max_val) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (!tb) return;
	tb->nb->minimum = min_val;
	tb->nb->maximum = max_val;
	flux_nb_coerce(tb);
	flux_nb_synctext(tb);
	flux_nb_syncsem(tb);
}

void flux_prop_numberboxstep(FluxStore *store, XentNodeId id, double step) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (!tb) return;
	tb->nb->small_change = step;
}

void flux_prop_numberboxlarge(FluxStore *store, XentNodeId id, double step) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (tb) tb->nb->large_change = step;
}

void flux_prop_numberboxvalidation(FluxStore *store, XentNodeId id, uint32_t mode) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (!tb || mode > FLUX_NB_VALIDATE_DISABLED) return;
	tb->nb->validation = ( uint8_t ) mode;
	flux_nb_coerce(tb);
	flux_nb_popupsync(tb);
}

void flux_prop_numberboxwrap(FluxStore *store, XentNodeId id, bool wrap) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (!tb) return;
	tb->nb->is_wrap_enabled = wrap;
	flux_nb_popupsync(tb);
}

void flux_prop_numberboxexpression(FluxStore *store, XentNodeId id, bool accepts) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (tb) tb->nb->accepts_expression = accepts;
}

void flux_prop_numberboxplaceholder(FluxStore *store, XentNodeId id, char const *placeholder) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (tb) flux_str_replace(&tb->base.placeholder, placeholder);
}

void flux_prop_numberboxspin(FluxStore *store, XentNodeId id, uint32_t placement) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (!tb || placement > FLUX_NB_SPIN_INLINE) return;
	tb->nb->spin_placement = ( uint8_t ) placement;
	flux_nb_syncsem(tb);
	flux_nb_popupsync(tb);
	flux_tb_updatescroll(tb);
}

void flux_prop_numberboxchanges(FluxStore *store, XentNodeId id, double small_step, double large_step) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (!tb) return;
	tb->nb->small_change = small_step;
	tb->nb->large_change = large_step;
}

void flux_prop_numberboxspinenabled(FluxStore *store, XentNodeId id, bool enabled) {
	flux_prop_numberboxspin(store, id, enabled ? FLUX_NB_SPIN_INLINE : FLUX_NB_SPIN_HIDDEN);
}

void flux_prop_numberboxenabled(FluxStore *store, XentNodeId id, bool enabled) {
	prop_text_input_enabled(store, id, FLUX_CONTROL_NUMBER_BOX, enabled);
}

void flux_prop_hyperlinklabel(FluxStore *store, XentNodeId id, char const *label) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_HYPERLINK)) return;
	FluxHyperlinkState *link = ( FluxHyperlinkState * ) nd->component_data;
	flux_str_replace(&link->label, label);
	label_sync(store, id, label);
	XentCtx *ctx = flux_store_ctx(store);
	xent_setlinebreak(ctx, id, XENT_LINEBREAK_NOWRAP);
	xent_setfontsize(ctx, id, link->font_size > 0.0f ? link->font_size : 14.0f);
	xent_setp(ctx, id, (XentInsets) {11.0f, 5.0f, 11.0f, 6.0f});
	xent_setsize(ctx, id, (XentSize) {NAN, NAN});
	xent_setminsize(ctx, id, (XentSize) {NAN, 32.0f});
}

FLUX_PROP_STR(hyperlink, FluxHyperlinkState, url, url, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_HYPERLINK))
FLUX_PROP_ENABLED(hyperlink, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_HYPERLINK))

void flux_prop_repeatlabel(FluxStore *store, XentNodeId id, char const *label) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_REPEAT_BUTTON)) return;
	FluxRepeatButtonState *bd = ( FluxRepeatButtonState * ) nd->component_data;
	flux_str_replace(&bd->label, label);
	label_sync(store, id, label);

	XentCtx *ctx = flux_store_ctx(store);
	xent_setlinebreak(ctx, id, XENT_LINEBREAK_NOWRAP);
	xent_setfontsize(ctx, id, bd->font_size > 0.0f ? bd->font_size : 14.0f);
	xent_setsize(ctx, id, (XentSize) {NAN, NAN});
	xent_setminsize(ctx, id, (XentSize) {NAN, 32.0f});
	button_reserve_icon_pad(store, id, nd, bd->label, bd->font_size, bd->icon_name);
}

FLUX_PROP(
  repeat, FluxRepeatButtonState, style, style, FluxButtonStyle, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_REPEAT_BUTTON)
)

void flux_prop_repeatdelay(FluxStore *store, XentNodeId id, int32_t delay_ms) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_REPEAT_BUTTON) || delay_ms < 0) return;
	(( FluxRepeatButtonState * ) nd->component_data)->repeat_delay_ms = ( uint32_t ) delay_ms;
}

void flux_prop_repeatinterval(FluxStore *store, XentNodeId id, int32_t interval_ms) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_REPEAT_BUTTON) || interval_ms <= 0) return;
	(( FluxRepeatButtonState * ) nd->component_data)->repeat_interval_ms = ( uint32_t ) interval_ms;
}

FLUX_PROP_ENABLED(repeat, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_REPEAT_BUTTON))

void flux_prop_repeaticon(FluxStore *store, XentNodeId id, char const *icon_name) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_REPEAT_BUTTON)) return;
	FluxRepeatButtonState *bd = ( FluxRepeatButtonState * ) nd->component_data;
	flux_str_replace(&bd->icon_name, icon_name);
	button_reserve_icon_pad(store, id, nd, bd->label, bd->font_size, icon_name);
}

FLUX_PROP(
  progressring, FluxProgressRingState, indeterminate, indeterminate, bool,
  FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_PROGRESS_RING)
)

void flux_prop_progressringvalue(FluxStore *store, XentNodeId id, float value) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_PROGRESS_RING)) return;
	FluxProgressRingState *data = ( FluxProgressRingState * ) nd->component_data;
	data->value                 = value;
	xent_sem_setvalue(flux_store_ctx(store), id, value, data->min_value, data->max_value);
}

void flux_prop_progressringrange(FluxStore *store, XentNodeId id, float min_val, float max_val) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_PROGRESS_RING)) return;
	FluxProgressRingState *data = ( FluxProgressRingState * ) nd->component_data;
	data->min_value             = min_val;
	data->max_value             = max_val;
	xent_sem_setvalue(flux_store_ctx(store), id, data->value, min_val, max_val);
}

FLUX_PROP(badge, FluxInfoBadgeState, mode, mode, FluxInfoBadgeMode, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_INFO_BADGE))
FLUX_PROP(badge, FluxInfoBadgeState, value, value, int32_t, FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_INFO_BADGE))
