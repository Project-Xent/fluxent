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

	if (nd->component_type == FLUX_CONTROL_SWITCH) return;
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

void flux_prop_textcontent(FluxStore *store, XentNodeId id, char const *content) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_TEXT)) return;
	flux_str_replace(&(( FluxTextState * ) nd->component_data)->content, content);
	XentCtx *ctx = flux_store_ctx(store);
	xent_settext(ctx, id, content ? content : "");
	xent_sem_setlabel(ctx, id, content ? content : "");
}

void flux_prop_textfontsize(FluxStore *store, XentNodeId id, float size) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_TEXT)) return;
	(( FluxTextState * ) nd->component_data)->font_size = size > 0.0f ? size : 0.0f;
	xent_setfontsize(flux_store_ctx(store), id, size > 0.0f ? size : NAN);
}

void flux_prop_textweight(FluxStore *store, XentNodeId id, FluxFontWeight weight) {
	FluxNodeRec *nd = component_node(store, id);
	if (!nd || !FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_TEXT)) return;
	(( FluxTextState * ) nd->component_data)->font_weight = weight;
	xent_setfontweight(flux_store_ctx(store), id, ( uint16_t ) (weight > 0 ? weight : 0));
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
	xent_setfontfamily(flux_store_ctx(store), id, val);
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
	tb_replace_text(tb, content);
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

void flux_prop_textboxmultiline(FluxStore *store, XentNodeId id, bool multiline) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_TEXT_INPUT);
	if (!tb || tb->base.multiline == multiline) return;
	tb->base.multiline       = multiline;
	tb->base.scroll_offset_x = 0.0f;
	tb->base.scroll_offset_y = 0.0f;
	flux_textbox_syncheight(tb);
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
	if (tb) tb_replace_text(tb, content);
}

void flux_prop_passwordplaceholder(FluxStore *store, XentNodeId id, char const *placeholder) {
	FluxTextBoxInputState *tb = text_input_data(store, id, FLUX_CONTROL_PASSWORD_BOX);
	if (tb) flux_str_replace(&tb->base.placeholder, placeholder);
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
	if (tb) nb_project_value(tb, value);
}

void flux_prop_numberboxrange(FluxStore *store, XentNodeId id, double min_val, double max_val) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (!tb) return;
	tb->nb->minimum = min_val;
	tb->nb->maximum = max_val;
	nb_coerce_value(tb);
	nb_update_text_to_value(tb);
	nb_sync_semantics(tb);
}

void flux_prop_numberboxstep(FluxStore *store, XentNodeId id, double step) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (!tb) return;
	tb->nb->small_change = step;
	tb->nb->large_change = step * 10.0;
}

void flux_prop_numberboxchanges(FluxStore *store, XentNodeId id, double small_step, double large_step) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (!tb) return;
	tb->nb->small_change = small_step;
	tb->nb->large_change = large_step;
}

void flux_prop_numberboxspinenabled(FluxStore *store, XentNodeId id, bool enabled) {
	FluxTextBoxInputState *tb = numberbox_data(store, id);
	if (!tb) return;
	tb->nb->spin_placement = enabled ? FLUX_NB_SPIN_INLINE : FLUX_NB_SPIN_HIDDEN;
	xent_sem_setexpanded(tb->ctx, tb->node, enabled);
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
FLUX_PROP_2(
  repeat, FluxRepeatButtonState, timing, repeat_delay_ms, repeat_interval_ms, uint32_t, uint32_t,
  FLUX_EXPECT_TYPE(nd, FLUX_CONTROL_REPEAT_BUTTON)
)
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
