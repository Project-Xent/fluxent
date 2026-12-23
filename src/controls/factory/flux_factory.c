#include "controls/factory/flux_factory.h"
#include <fluxent/flux_host.h>
#include <xtk/xtk_catalog.h>
#include "store/flux_node_rec.h"
#include "bridge/flux_internal.h"
#include "controls/flux_field.h"
#include "controls/behavior/flux_hyperlink_action.h"
#include "controls/draw/flux_control_draw.h"
#include "runtime/flux_str.h"
#include "controls/factory/flux_init_basic.h"
#include "controls/factory/flux_init_container.h"
#include "controls/factory/flux_init_media.h"
#include "controls/factory/flux_init_value.h"
#include "render/flux_fluent.h"
#include "render/flux_engine.h"
#include <xent/xent_text.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void flux_button_datadestroy(void *component_data) {
	FluxButtonState *bd = ( FluxButtonState * ) component_data;
	if (!bd) return;
	flux_str_free(bd->label);
	flux_str_free(bd->icon_name);
	free(bd);
}

static void text_data_destroy(void *component_data) {
	FluxTextState *td = ( FluxTextState * ) component_data;
	if (!td) return;
	flux_str_free(td->content);
	flux_str_free(td->font_family);
	free(td);
}

static void checkbox_data_destroy(void *component_data) {
	FluxCheckboxState *cd = ( FluxCheckboxState * ) component_data;
	if (!cd) return;
	flux_str_free(cd->label);
	flux_str_free(cd->group_name);
	flux_str_free(cd->on_content);
	flux_str_free(cd->off_content);
	free(cd);
}

static void hyperlink_data_destroy(void *component_data) {
	FluxHyperlinkState *hd = ( FluxHyperlinkState * ) component_data;
	if (!hd) return;
	flux_str_free(hd->label);
	flux_str_free(hd->url);
	flux_str_free(hd->icon_name);
	free(hd);
}

static void image_data_destroy(void *component_data) {
	FluxImageState *im = ( FluxImageState * ) component_data;
	if (!im) return;
	flux_str_free(im->source);
	free(im);
}

static void info_badge_data_destroy(void *component_data) {
	FluxInfoBadgeState *bd = ( FluxInfoBadgeState * ) component_data;
	if (!bd) return;
	flux_str_free(bd->icon_name);
	free(bd);
}

void flux_leaf_defaultmetrics(FluxLeafMetrics const *m) {
	if (m->label && m->label [0]) {
		xent_settext(m->ctx, m->node, m->label);
		xent_setlinebreak(m->ctx, m->node, XENT_LINEBREAK_NOWRAP);
		xent_setfontsize(m->ctx, m->node, 14.0f);
		xent_setp(m->ctx, m->node, m->padding);
	}
	else if (!isnan(m->fallback.w) || !isnan(m->fallback.h)) xent_setsize(m->ctx, m->node, m->fallback);
	if (m->min_size.w > 0.0f || m->min_size.h > 0.0f) xent_setminsize(m->ctx, m->node, m->min_size);
}

XentNodeId flux_factory_createnode(XentCtx *ctx, FluxStore *store, XentNodeId parent, FluxControlType type) {
	XentNodeId node = xent_node_create(ctx);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	flux_node_settype(store, node, type);

	if (parent != XENT_NODE_INVALID) xent_node_append(ctx, parent, node);

	FluxNodeRec *nd = flux_store_ensure(store, node);
	if (!nd) {
		xent_node_destroy(ctx, node);
		return XENT_NODE_INVALID;
	}
	nd->component_type = type;

	return node;
}

XentNodeId flux_factory_failnode(XentCtx *ctx, FluxStore *store, XentNodeId node) {
	flux_store_del(store, node);
	xent_node_destroy(ctx, node);
	return XENT_NODE_INVALID;
}

XentNodeId flux_button_init(FluxButtonDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_BUTTON);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec     *nd = flux_store_find(info->store, node);
	FluxButtonState *bd = nd ? ( FluxButtonState * ) calloc(1, sizeof(FluxButtonState)) : NULL;
	if (!nd || !bd) {
		free(bd);
		return flux_factory_failnode(info->ctx, info->store, node);
	}
	bd->label                  = flux_str_dup(info->label);
	bd->font_size              = 14.0f;
	bd->style                  = FLUX_BUTTON_STANDARD;
	bd->on_click               = info->on_click;
	bd->on_click_ctx           = info->userdata;

	nd->component_data         = bd;
	nd->destroy_component_data = flux_button_datadestroy;
	nd->behavior.on_click      = info->on_click;
	nd->behavior.on_click_ctx  = info->userdata;

	xent_sem_setrole(info->ctx, node, XENT_SEM_ROLE_BUTTON);
	if (info->label) xent_sem_setlabel(info->ctx, node, info->label);
	xent_setfocusable(info->ctx, node, true);

	flux_leaf_defaultmetrics(&(FluxLeafMetrics) {
	  info->ctx, node, info->label, {11.0f, 5.0f, 11.0f, 6.0f},
         {0.0f, 32.0f},
         {NAN, 32.0f}
    });

	return node;
}

XentNodeId flux_dropdown_init(FluxDropDownButtonDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_DROPDOWN_BUTTON);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec     *nd = flux_store_find(info->store, node);
	FluxButtonState *bd = nd ? ( FluxButtonState * ) calloc(1, sizeof(FluxButtonState)) : NULL;
	if (!nd || !bd) {
		free(bd);
		return flux_factory_failnode(info->ctx, info->store, node);
	}
	bd->label                  = flux_str_dup(info->label);
	bd->icon_name              = flux_str_dup(info->icon_name);
	bd->font_size              = 14.0f;
	bd->style                  = FLUX_BUTTON_STANDARD;

	nd->component_data         = bd;
	nd->destroy_component_data = flux_button_datadestroy;

	xent_sem_setrole(info->ctx, node, XENT_SEM_ROLE_BUTTON);
	if (info->label) xent_sem_setlabel(info->ctx, node, info->label);
	xent_setfocusable(info->ctx, node, true);

	flux_leaf_defaultmetrics(&(FluxLeafMetrics) {
	  info->ctx, node, info->label, {11.0f, 5.0f, 31.0f, 6.0f},
         {0.0f, 32.0f},
         {32.0f, 32.0f}
    });

	return node;
}

XentNodeId flux_text_init(FluxTextDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_TEXT);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	xent_settext(info->ctx, node, info->content ? info->content : "");
	if (info->font_size > 0.0f) xent_setfontsize(info->ctx, node, info->font_size);
	xent_setlinebreak(info->ctx, node, XENT_LINEBREAK_WORDWRAP);

	FluxNodeRec   *nd = flux_store_find(info->store, node);
	FluxTextState *td = nd ? ( FluxTextState * ) calloc(1, sizeof(FluxTextState)) : NULL;
	if (!nd || !td) {
		free(td);
		return flux_factory_failnode(info->ctx, info->store, node);
	}
	td->content                = flux_str_dup(info->content);
	td->font_size              = info->font_size > 0.0f ? info->font_size : 0.0f;
	td->font_weight            = 0;
	td->alignment              = FLUX_TEXT_LEFT;
	td->vertical_alignment     = FLUX_TEXT_TOP;
	td->wrap                   = true;
	td->ctx                    = info->ctx;
	td->store                  = info->store;
	td->node                   = node;
	td->text                   = info->text;

	nd->component_data         = td;
	nd->destroy_component_data = text_data_destroy;

	xent_sem_setrole(info->ctx, node, XENT_SEM_ROLE_TEXT);
	if (info->content) xent_sem_setlabel(info->ctx, node, info->content);

	return node;
}

static FluxCheckState check_toggle_next(FluxCheckboxState const *cd) {
	if (cd->state == FLUX_CHECK_UNCHECKED) return FLUX_CHECK_CHECKED;
	if (cd->state == FLUX_CHECK_CHECKED && cd->is_three_state) return FLUX_CHECK_INDETERMINATE;
	return FLUX_CHECK_UNCHECKED;
}

static void checkbox_click_trampoline(void *ctx) {
	FluxCheckboxState *cd = ( FluxCheckboxState * ) ctx;
	if (!cd) return;
	flux_checkbox_setstate(cd, check_toggle_next(cd));
	if (cd->on_change) cd->on_change(cd->on_change_ctx, cd->state);
}

static bool radio_same_group(FluxCheckboxState const *a, FluxCheckboxState const *b) {
	bool a_named = a->group_name && a->group_name [0];
	bool b_named = b->group_name && b->group_name [0];
	if (a_named != b_named) return false;
	return !a_named || strcmp(a->group_name, b->group_name) == 0;
}

static FluxCheckboxState const *radio_state(FluxStore *store, XentNodeId id) {
	FluxNodeRec const *nd = flux_store_find(store, id);
	return nd && nd->component_type == FLUX_CONTROL_RADIO ? ( FluxCheckboxState const * ) nd->component_data : NULL;
}

bool flux_radio_samegroup(FluxStore *store, XentNodeId a, XentNodeId b) {
	FluxCheckboxState const *left  = radio_state(store, a);
	FluxCheckboxState const *right = radio_state(store, b);
	return left && right && radio_same_group(left, right);
}

bool flux_radio_uiaselected(FluxStore *store, XentNodeId node) {
	FluxCheckboxState const *cd = radio_state(store, node);
	return cd && cd->state == FLUX_CHECK_CHECKED;
}

bool flux_radio_grouped(FluxStore *store, XentNodeId id) {
	FluxCheckboxState const *cd = radio_state(store, id);
	return cd && cd->group_name && cd->group_name [0];
}

static bool radio_rival(FluxCheckboxState const *chosen, XentNodeId id) {
	if (id == chosen->node) return false;
	FluxCheckboxState const *other = radio_state(chosen->store, id);
	return other && other->state != FLUX_CHECK_UNCHECKED && radio_same_group(chosen, other);
}

static size_t radio_collect(FluxCheckboxState const *chosen, XentNodeId root, bool deep, XentNodeId *out) {
	size_t n = 0;
	for (XentNodeId c = xent_node_first(chosen->ctx, root); c != XENT_NODE_INVALID; c = xent_node_next(chosen->ctx, c))
	{
		if (radio_rival(chosen, c)) {
			if (out) out [n] = c;
			n++;
		}
		if (deep) n += radio_collect(chosen, c, true, out ? out + n : NULL);
	}
	return n;
}

static size_t radio_rivals(FluxCheckboxState const *chosen, XentNodeId **out) {
	XentNodeId root = xent_node_parent(chosen->ctx, chosen->node);
	bool       deep = chosen->group_name && chosen->group_name [0];
	*out            = NULL;
	if (root != XENT_NODE_INVALID && flux_node_type(chosen->store, root) == FLUX_CONTROL_RADIO_BUTTONS) return 0;
	if (!deep && root == XENT_NODE_INVALID) return 0;
	if (deep) root = chosen->node;
	while (deep && xent_node_parent(chosen->ctx, root) != XENT_NODE_INVALID) root = xent_node_parent(chosen->ctx, root);
	size_t count = radio_collect(chosen, root, deep, NULL);
	*out         = count ? ( XentNodeId * ) malloc(count * sizeof(XentNodeId)) : NULL;
	return *out ? radio_collect(chosen, root, deep, *out) : 0;
}

static void radio_uncheck(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_RADIO || !nd->component_data) return;
	FluxCheckboxState *cd = ( FluxCheckboxState * ) nd->component_data;
	if (cd->state == FLUX_CHECK_UNCHECKED) return;
	flux_checkbox_setstate(cd, FLUX_CHECK_UNCHECKED);
	if (cd->on_change) cd->on_change(cd->on_change_ctx, cd->state);
	flux_input_routeevent(
	  flux_store_host(store), id, XTK_EVENT_CHANGE_BOOL,
	  (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_BOOL, .u.b = false}, XTK_EVENT_CAUSE_USER
	);
}

static void radio_click_trampoline(void *ctx) {
	FluxCheckboxState *cd = ( FluxCheckboxState * ) ctx;
	if (!cd || cd->state == FLUX_CHECK_CHECKED) return;
	FluxStore  *store = cd->store;
	XentNodeId  node  = cd->node;
	XentNodeId *rivals;
	size_t      count = radio_rivals(cd, &rivals);
	flux_checkbox_setstate(cd, FLUX_CHECK_CHECKED);
	for (size_t i = 0; i < count; i++) radio_uncheck(store, rivals [i]);
	free(rivals);
	if (flux_node_type(store, node) != FLUX_CONTROL_RADIO) return;
	cd = ( FluxCheckboxState * ) flux_store_find(store, node)->component_data;
	flux_checkbox_setstate(cd, FLUX_CHECK_CHECKED);
	if (cd->on_change) cd->on_change(cd->on_change_ctx, cd->state);
}

char const *flux_switch_text(FluxCheckboxState const *cd, bool on) {
	bool        set = on ? cd->on_set : cd->off_set;
	char const *val = on ? cd->on_content : cd->off_content;
	if (!set) return on ? "On" : "Off";
	return (val && val [0]) ? val : NULL;
}

void flux_switch_uianame(FluxStore *store, XentNodeId node, char *out, size_t size) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || !nd->component_data) return;
	FluxCheckboxState const *cd     = ( FluxCheckboxState const * ) nd->component_data;
	bool                     on     = cd->state == FLUX_CHECK_CHECKED;
	char const              *text   = (on ? cd->on_set : cd->off_set) ? flux_switch_text(cd, on) : NULL;
	char const              *header = flux_field_header(store, node);
	bool                     both   = header && header [0] && text;
	snprintf(out, size, "%s%s%s", header ? header : "", both ? " " : "", text ? text : "");
}

static float switch_measure_width(XentCtx *ctx, char const *text) {
	if (!text || !text [0]) return 0.0f;
	XentTextMeasureReq req
	  = {.text = text, .font_size = 14.0f, .font_weight = 400u, .width_mode = XENT_MEASURE_UNDEFINED};
	XentTextMetrics m = {0};
	return xent_text_measure(ctx, &req, &m) ? m.width : 0.0f;
}

void flux_switch_updatemetrics(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->component_type != FLUX_CONTROL_SWITCH || !nd->component_data) return;
	FluxCheckboxState const *cd     = ( FluxCheckboxState const * ) nd->component_data;
	XentCtx                 *ctx    = flux_store_ctx(store);
	char const              *on     = flux_switch_text(cd, true);
	char const              *off    = flux_switch_text(cd, false);
	float                    height = cd->trailing ? 36.0f : 32.0f;
	if (!on && !off) {
		xent_settext(ctx, node, NULL);
		xent_setp(ctx, node, (XentInsets) {0});
		xent_setsize(ctx, node, (XentSize) {FLUX_TOGGLE_WIDTH, height});
		xent_setminsize(ctx, node, (XentSize) {FLUX_TOGGLE_WIDTH, height});
		return;
	}
	char const *wider = switch_measure_width(ctx, on) >= switch_measure_width(ctx, off) ? (on ? on : off) : off;
	xent_settext(ctx, node, wider);
	xent_setlinebreak(ctx, node, XENT_LINEBREAK_NOWRAP);
	xent_setfontsize(ctx, node, 14.0f);
	float room = FLUX_TOGGLE_WIDTH + 12.0f;
	xent_setp(ctx, node, (XentInsets) {cd->trailing ? 0.0f : room, 5.0f, cd->trailing ? room : 0.0f, 5.0f});
	xent_setsize(ctx, node, (XentSize) {NAN, height});
	xent_setminsize(ctx, node, (XentSize) {FLUX_TOGGLE_WIDTH, height});
}

void flux_toggle_applymetrics(XentCtx *ctx, XentNodeId node, FluxControlType type, char const *label) {
	if (type == FLUX_CONTROL_CHECKBOX) {
		xent_settext(ctx, node, label && label [0] ? label : NULL);
		xent_setlinebreak(ctx, node, XENT_LINEBREAK_WORDWRAP);
		xent_setfontsize(ctx, node, 14.0f);
		xent_setp(ctx, node, (XentInsets) {28.0f, 5.0f, 0.0f, 0.0f});
		xent_setminsize(ctx, node, (XentSize) {120.0f, 32.0f});
		xent_setself(ctx, node, XENT_FLEX_ALIGN_START);
		return;
	}
	bool radio = type == FLUX_CONTROL_RADIO;
	flux_leaf_defaultmetrics(&(FluxLeafMetrics) {
	  ctx, node, radio ? label : NULL, radio ? (XentInsets) {28.0f, 6.0f, 0.0f, 6.0f}
                : (XentInsets) {0},
                {0.0f, 32.0f},
	  radio ? (XentSize) {20.0f, 32.0f}
                : (XentSize) {40.0f, 32.0f}
    });
}

static void toggle_default_metrics(FluxToggleDesc const *info, XentNodeId node, FluxControlType type) {
	flux_toggle_applymetrics(info->ctx, node, type, info->label);
}

static float constexpr SWITCH_TAP_MOUSE = 4.0f;
static float constexpr SWITCH_TAP_TOUCH = 10.0f;

static void switch_pointer_down(void *ctx, float x, float y, int click_count) {
	( void ) click_count;
	FluxCheckboxState *cd = ( FluxCheckboxState * ) ctx;
	cd->dragging          = true;
	cd->dragged           = false;
	cd->drag_origin       = (FluxPoint) {x, y};
	cd->drag_knob         = cd->state == FLUX_CHECK_CHECKED ? FLUX_TOGGLE_TRAVEL : 0.0f;
}

static void switch_pointer_move(void *ctx, float x, float y) {
	FluxCheckboxState *cd = ( FluxCheckboxState * ) ctx;
	if (!cd->dragging) return;
	FluxNodeRec const *nd    = flux_store_find(cd->store, cd->node);
	bool               touch = nd && nd->state.pointer_type == FLUX_POINTER_TOUCH;
	float              slop  = touch ? SWITCH_TAP_TOUCH : SWITCH_TAP_MOUSE;
	float              dx    = x - cd->drag_origin.x;
	if (fabsf(dx) > slop || fabsf(y - cd->drag_origin.y) > slop) cd->dragged = true;
	cd->drag_knob = (cd->state == FLUX_CHECK_CHECKED ? FLUX_TOGGLE_TRAVEL : 0.0f) + dx;
}

static bool switch_release(void *ctx) {
	FluxCheckboxState *cd = ( FluxCheckboxState * ) ctx;
	if (!cd->dragging) return false;
	cd->dragging = false;
	if (!cd->dragged) return false;
	float half    = FLUX_TOGGLE_TRAVEL * 0.5f;
	bool  toggled = cd->state == FLUX_CHECK_CHECKED ? cd->drag_knob <= half : cd->drag_knob >= half;
	if (!toggled) return true;
	XtkHost *host = flux_store_host(cd->store);
	if (host) flux_input_routeactivation(host, cd->store, cd->node, XTK_EVENT_CAUSE_USER);
	else checkbox_click_trampoline(cd);
	return true;
}

static void switch_cancel(void *ctx) { (( FluxCheckboxState * ) ctx)->dragging = false; }

static void switch_bind_drag(FluxNodeRec *nd, FluxCheckboxState *cd) {
	nd->behavior.on_pointer_down     = switch_pointer_down;
	nd->behavior.on_pointer_down_ctx = cd;
	nd->behavior.on_pointer_move     = switch_pointer_move;
	nd->behavior.on_pointer_move_ctx = cd;
	nd->behavior.on_release          = switch_release;
	nd->behavior.on_release_ctx      = cd;
	nd->behavior.on_cancel           = switch_cancel;
	nd->behavior.on_cancel_ctx       = cd;
}

static XentNodeId create_toggle_node(FluxToggleDesc const *info, FluxControlType type) {
	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, type);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	xent_sem_setchecked(info->ctx, node, info->checked ? 1 : 0);
	toggle_default_metrics(info, node, type);

	FluxNodeRec       *nd = flux_store_find(info->store, node);
	FluxCheckboxState *cd = nd ? ( FluxCheckboxState * ) calloc(1, sizeof(FluxCheckboxState)) : NULL;
	if (!nd || !cd) {
		free(cd);
		return flux_factory_failnode(info->ctx, info->store, node);
	}
	cd->label                  = flux_str_dup(info->label);
	cd->ctx                    = info->ctx;
	cd->store                  = info->store;
	cd->node                   = node;
	cd->state                  = info->checked ? FLUX_CHECK_CHECKED : FLUX_CHECK_UNCHECKED;
	cd->is_radio               = type == FLUX_CONTROL_RADIO;
	cd->on_change              = info->on_change;
	cd->on_change_ctx          = info->userdata;

	nd->component_data         = cd;
	nd->destroy_component_data = checkbox_data_destroy;
	nd->behavior.on_click      = cd->is_radio ? radio_click_trampoline : checkbox_click_trampoline;
	nd->behavior.on_click_ctx  = cd;
	if (type == FLUX_CONTROL_SWITCH) {
		switch_bind_drag(nd, cd);
		flux_switch_updatemetrics(info->store, node);
	}

	if (info->label) xent_sem_setlabel(info->ctx, node, info->label);
	xent_setfocusable(info->ctx, node, true);

	return node;
}

XentNodeId flux_checkbox_init(FluxToggleDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;
	return create_toggle_node(info, FLUX_CONTROL_CHECKBOX);
}

XentNodeId flux_radio_init(FluxToggleDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;
	return create_toggle_node(info, FLUX_CONTROL_RADIO);
}

XentNodeId flux_switch_init(FluxToggleDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;
	return create_toggle_node(info, FLUX_CONTROL_SWITCH);
}

void flux_progress_sync(XentCtx *ctx, XentNodeId node, FluxNodeRec *nd) {
	FluxProgressCtrl *data = nd->component_data;
	if (!data) return;
	FluxThemeColors const *theme          = data->theme ? flux_theme_colors(data->theme) : flux_theme_defaults();
	float                  default_border = theme->contrast.active ? 1.0f : 0.0f;
	float                  border         = data->border_width > 0.0f ? data->border_width : default_border;
	nd->visuals.border_width              = border;
	float height                          = 3.0f + data->padding.top + data->padding.bottom + 2.0f * border;
	if (data->layout_height == height) return;
	data->layout_height = height;
	xent_setminsize(ctx, node, (XentSize) {0.0f, height});
}

XentNodeId flux_progress_init(FluxProgressDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_PROGRESS);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	xent_sem_setvalue(info->ctx, node, info->value, info->min_value, info->max_value);

	FluxNodeRec      *nd = flux_store_find(info->store, node);
	FluxProgressCtrl *pd = nd ? ( FluxProgressCtrl * ) calloc(1, sizeof(FluxProgressCtrl)) : NULL;
	if (!nd || !pd) {
		free(pd);
		return flux_factory_failnode(info->ctx, info->store, node);
	}
	pd->value                  = info->value;
	pd->min_value              = info->min_value;
	pd->max_value              = info->max_value;
	pd->indeterminate          = false;
	pd->theme                  = info->theme;

	nd->component_data         = pd;
	nd->destroy_component_data = free;

	xent_setsize(info->ctx, node, (XentSize) {NAN, 3.0f});
	flux_progress_sync(info->ctx, node, nd);
	return node;
}

XentNodeId flux_progressring_init(FluxProgressDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_PROGRESS_RING);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	xent_sem_setvalue(info->ctx, node, info->value, info->min_value, info->max_value);

	FluxNodeRec           *nd = flux_store_find(info->store, node);
	FluxProgressRingState *pd = nd ? ( FluxProgressRingState * ) calloc(1, sizeof(FluxProgressRingState)) : NULL;
	if (!nd || !pd) {
		free(pd);
		return flux_factory_failnode(info->ctx, info->store, node);
	}
	pd->value                  = info->value;
	pd->min_value              = info->min_value;
	pd->max_value              = info->max_value;
	pd->indeterminate          = (info->max_value <= 0.0f);

	nd->component_data         = pd;
	nd->destroy_component_data = free;

	xent_setsize(info->ctx, node, (XentSize) {32.0f, 32.0f});
	return node;
}

static void hyperlink_on_click(void *ctx) {
	FluxHyperlinkState *hd = ( FluxHyperlinkState * ) ctx;
	if (hd) flux_hyperlink_openurl(hd->url);
	if (hd && hd->on_click) hd->on_click(hd->on_click_ctx);
}

XentNodeId flux_link_init(FluxHyperlinkDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_HYPERLINK);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec        *nd = flux_store_find(info->store, node);
	FluxHyperlinkState *hd = nd ? ( FluxHyperlinkState * ) calloc(1, sizeof(FluxHyperlinkState)) : NULL;
	if (!nd || !hd) {
		free(hd);
		return flux_factory_failnode(info->ctx, info->store, node);
	}
	hd->label                  = flux_str_dup(info->label);
	hd->url                    = flux_str_dup(info->url);
	hd->font_size              = 14.0f;
	hd->on_click               = info->on_click;
	hd->on_click_ctx           = info->userdata;

	nd->component_data         = hd;
	nd->destroy_component_data = hyperlink_data_destroy;
	nd->behavior.on_click      = hyperlink_on_click;
	nd->behavior.on_click_ctx  = hd;

	xent_sem_setrole(info->ctx, node, XENT_SEM_ROLE_BUTTON);
	if (info->label) xent_sem_setlabel(info->ctx, node, info->label);
	xent_setfocusable(info->ctx, node, true);
	xent_setself(info->ctx, node, XENT_FLEX_ALIGN_START);

	flux_leaf_defaultmetrics(&(FluxLeafMetrics) {
	  info->ctx, node, info->label, {11.0f, 5.0f, 11.0f, 6.0f},
         {0.0f, 32.0f},
         {NAN, 32.0f}
    });

	return node;
}

XentNodeId flux_image_init(FluxImageDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_IMAGE);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec    *nd = flux_store_find(info->store, node);
	FluxImageState *im = nd ? ( FluxImageState * ) calloc(1, sizeof(FluxImageState)) : NULL;
	if (!nd || !im) {
		free(im);
		return flux_factory_failnode(info->ctx, info->store, node);
	}
	im->source                 = flux_str_dup(info->source);
	im->stretch                = info->stretch;

	nd->component_data         = im;
	nd->destroy_component_data = image_data_destroy;
	flux_image_bind(info->ctx, node, im);

	xent_sem_setrole(info->ctx, node, XENT_SEM_ROLE_IMAGE);
	return node;
}

void flux_prop_imagesource(FluxStore *store, XentNodeId id, char const *source) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_IMAGE) return;
	FluxImageState *im = ( FluxImageState * ) nd->component_data;
	flux_str_replace(&im->source, source);
	flux_image_bind(flux_store_ctx(store), id, im);
}

void flux_prop_imagenine(FluxStore *store, XentNodeId id, XtkPropertyId prop, float value) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_IMAGE) return;
	XentInsets *n = &(( FluxImageState * ) nd->component_data)->nine;
	switch (prop) {
	case XTK_PROP_NINE_GRID_LEFT  : n->left = value; break;
	case XTK_PROP_NINE_GRID_TOP   : n->top = value; break;
	case XTK_PROP_NINE_GRID_RIGHT : n->right = value; break;
	default                       : n->bottom = value; break;
	}
}

void flux_prop_imagestretch(FluxStore *store, XentNodeId id, FluxImageStretch stretch) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_IMAGE) return;
	FluxImageState *im = ( FluxImageState * ) nd->component_data;
	im->stretch        = stretch;
	flux_image_bind(flux_store_ctx(store), id, im);
}

XentNodeId flux_scroll_init(FluxContainerDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_SCROLL);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec     *nd = flux_store_find(info->store, node);
	FluxScrollState *sd = nd ? ( FluxScrollState * ) calloc(1, sizeof(FluxScrollState)) : NULL;
	if (!nd || !sd) {
		free(sd);
		return flux_factory_failnode(info->ctx, info->store, node);
	}
	sd->h_vis                  = FLUX_SCROLL_AUTO;
	sd->v_vis                  = FLUX_SCROLL_AUTO;

	nd->component_data         = sd;
	nd->destroy_component_data = flux_scroll_datadestroy;

	xent_setproto(info->ctx, node, XENT_PROTOCOL_FLEX);
	xent_setflexdir(info->ctx, node, XENT_FLEX_COLUMN);
	xent_setscroller(info->ctx, node, true);
	return node;
}

static XentSize info_badge_default_size(FluxInfoBadgeMode mode, int32_t value) {
	if (mode == FLUX_BADGE_DOT) return (XentSize) {8.0f, 8.0f};
	if (mode == FLUX_BADGE_ICON || value < 10) return (XentSize) {16.0f, 16.0f};
	return value < 100 ? (XentSize) {24.0f, 16.0f} : (XentSize) {30.0f, 16.0f};
}

XentNodeId flux_badge_init(FluxInfoBadgeDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_INFO_BADGE);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec        *nd = flux_store_find(info->store, node);
	FluxInfoBadgeState *bd = nd ? ( FluxInfoBadgeState * ) calloc(1, sizeof(FluxInfoBadgeState)) : NULL;
	if (!nd || !bd) {
		free(bd);
		return flux_factory_failnode(info->ctx, info->store, node);
	}
	bd->mode                   = info->mode;
	bd->value                  = info->value;

	nd->component_data         = bd;
	nd->destroy_component_data = info_badge_data_destroy;

	xent_setsize(info->ctx, node, info_badge_default_size(info->mode, info->value));
	return node;
}

void flux_badge_configure(FluxStore *store, XentNodeId id, FluxInfoBadgeMode mode, int32_t value, char const *icon) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_INFO_BADGE) return;
	FluxInfoBadgeState *bd = ( FluxInfoBadgeState * ) nd->component_data;
	bd->mode               = mode;
	bd->value              = value;
	flux_str_replace(&bd->icon_name, icon);
	xent_setsize(flux_store_ctx(store), id, info_badge_default_size(mode, value));
}
