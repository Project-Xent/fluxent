#include "a11y/flux_uia_app.h"
#include <float.h>
#include "controls/behavior/flux_list_internal.h"
#include "controls/behavior/flux_nav_internal.h"
#include "flux_host_internal.h"
#include "store/flux_node_rec.h"

#include "controls/flux_module.h"
#include "controls/flux_module_props.h"
#include "controls/factory/flux_init_basic.h"
#include "controls/factory/flux_init_container.h"
#include "controls/factory/flux_init_items.h"
#include "controls/factory/flux_init_media.h"
#include "controls/factory/flux_init_nav.h"
#include "controls/factory/flux_init_popup.h"
#include "controls/factory/flux_init_value.h"
#include "controls/factory/flux_init_picker.h"
#include "controls/behavior/flux_host_menu.h"
#include "controls/behavior/flux_slider.h"
#include "controls/behavior/flux_calendar.h"
#include "controls/behavior/flux_color_picker.h"
#include "controls/behavior/flux_tree_internal.h"
#include "controls/behavior/flux_colheader.h"
#include "controls/behavior/flux_cmdbar.h"
#include "host/flux_host_content.h"
#include "host/flux_prop_apply.h"
#include "controls/textbox/tb_internal.h"
#include "controls/flux_field.h"
#include "motion/flux_motion_internal.h"
#include "render/flux_resource_intern.h"
#include "runtime/flux_str.h"
#include <controls/state/flux_list_view_state.h>
#include <controls/state/flux_pager_state.h>
#include <controls/state/flux_person_picture_state.h>
#include <controls/state/flux_radio_buttons_state.h>
#include <controls/state/flux_slider_state.h>
#include <controls/state/flux_title_bar_state.h>
#include <fluxent/flux_control_type.h>
#include <xtk/xtk_navmodel.h>
#include <xtk/xtk_treemodel.h>

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define HANDLER(name) static bool name(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v)

#define SETTER(name, fn, value)    \
	HANDLER(name) {                \
		( void ) control;          \
		fn(R->store, node, value); \
		return true;               \
	}

#define CONFIG(name, apply)      \
	HANDLER(name) {              \
		( void ) v;              \
		apply(R, control, node); \
		return true;             \
	}

#define ON(id, kind, fn) {XTK_PROP_##id, XTK_VALUE_##kind, fn}
#define END              {XTK_PROP_ID_INVALID, 0, NULL}

static float stored_f32_or(FluxHostState const *R, XtkCtrl control, XtkPropertyId id, float fallback) {
	PropEntry const *entry = flux_host_propfindc(R, control, id);
	return entry && entry->value.kind == XTK_VALUE_F32 ? entry->value.u.f32 : fallback;
}

static float stored_f32(FluxHostState const *R, XtkCtrl control, XtkPropertyId id) {
	return stored_f32_or(R, control, id, 0.0f);
}

static double stored_f64(FluxHostState const *R, XtkCtrl control, XtkPropertyId id, double fallback) {
	PropEntry const *entry = flux_host_propfindc(R, control, id);
	return entry && entry->value.kind == XTK_VALUE_F64 ? entry->value.u.f64 : fallback;
}

static uint32_t stored_enum(FluxHostState const *R, XtkCtrl control, XtkPropertyId id) {
	PropEntry const *entry = flux_host_propfindc(R, control, id);
	return entry && entry->value.kind == XTK_VALUE_ENUM ? entry->value.u.u32 : 0u;
}

static bool stored_bool(FluxHostState const *R, XtkCtrl control, XtkPropertyId id) {
	PropEntry const *entry = flux_host_propfindc(R, control, id);
	return entry && entry->value.kind == XTK_VALUE_BOOL && entry->value.u.b;
}

static int32_t stored_i32(FluxHostState const *R, XtkCtrl control, XtkPropertyId id) {
	PropEntry const *entry = flux_host_propfindc(R, control, id);
	return entry && entry->value.kind == XTK_VALUE_I32 ? entry->value.u.i32 : 0;
}

static char const *stored_string(FluxHostState const *R, XtkCtrl control, XtkPropertyId id) {
	PropEntry const *entry = flux_host_propfindc(R, control, id);
	return entry && entry->value.kind == XTK_VALUE_STRING ? entry->value.u.string.data : NULL;
}

static int stored_selected(FluxHostState const *R, XtkCtrl control) {
	PropEntry const *selected = flux_host_propfindc(R, control, XTK_PROP_SELECTED_INDEX);
	return selected && selected->value.kind == XTK_VALUE_I32 ? selected->value.u.i32 : -1;
}

static char const *str_or_empty(XtkValue const *v) { return v->u.string.data ? v->u.string.data : ""; }

static void       *component(FluxHostState *R, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(R->store, node);
	return nd ? nd->component_data : NULL;
}

HANDLER(prop_none) {
	( void ) R;
	( void ) control;
	( void ) node;
	( void ) v;
	return true;
}

HANDLER(prop_width) {
	( void ) control;
	return xent_setw(R->ctx, node, v->u.f32);
}

HANDLER(prop_height) {
	( void ) control;
	FluxNodeRec *nd = flux_store_find(R->store, node);
	if (nd && nd->component_type == FLUX_CONTROL_TEXT_INPUT && nd->component_data) {
		FluxTextBoxInputState *tb = ( FluxTextBoxInputState * ) nd->component_data;
		tb->base.explicit_height  = !isnan(v->u.f32);
		if (!tb->base.explicit_height) {
			flux_textbox_syncheight(tb);
			return true;
		}
	}
	return xent_seth(R->ctx, node, v->u.f32);
}

HANDLER(prop_grow) {
	( void ) control;
	if (!xent_setgrow(R->ctx, node, v->u.f32)) return false;
	return xent_setbasis(R->ctx, node, v->u.f32 > 0.0f ? 0.0f : NAN);
}

HANDLER(prop_shrink) {
	( void ) control;
	return xent_setshrink(R->ctx, node, v->u.f32);
}

HANDLER(prop_align_self) {
	( void ) control;
	return xent_setself(R->ctx, node, ( XentFlexAlign ) v->u.u32);
}

HANDLER(prop_flow) {
	( void ) control;
	XentDirection dir = ( XentDirection ) v->u.u32;
	if (node == R->root && R->env.overlay != XENT_NODE_INVALID && !xent_setdir(R->ctx, R->env.overlay, dir))
		return false;
	return xent_setdir(R->ctx, node, dir);
}

static_assert(( int ) FLUX_KEY_GRAVE == ( int ) XTK_KEY_CODE_GRAVE, "FluxKey matches XtkKeyCode");

static XentNodeId focus_primary_target(FluxHostState *R, XentNodeId node, XtkCtrlId type) {
	XentNodeId sub = XENT_NODE_INVALID;
	if (type == XTK_CTRL_SUGGEST) sub = flux_suggest_focustextbox(R->store, node);
	else if (type == XTK_CTRL_EXPANDER || type == XTK_CTRL_SETTINGSEXPANDER)
		sub = flux_expander_focusheader(R->store, node);
	return sub != XENT_NODE_INVALID ? sub : node;
}

static void apply_tab_stop_node(FluxHostState *R, XentNodeId target, bool stop, bool def_stop) {
	FluxNodeRec *nd = flux_store_ensure(R->store, target);
	if (!nd) return;
	if (!nd->native_focusable_recorded) {
		nd->native_focusable_recorded = true;
		nd->native_focusable          = xent_focusable(R->ctx, target);
	}
	if (stop == def_stop) {
		nd->tab_stop = 0;
		xent_setfocusable(R->ctx, target, nd->native_focusable);
		return;
	}
	nd->tab_stop = stop ? 1 : -1;
	if (stop) xent_setfocusable(R->ctx, target, true);
	else if (!nd->native_focusable) xent_setfocusable(R->ctx, target, false);
}

static void apply_tab_index_node(FluxHostState *R, XentNodeId target, int32_t index) {
	FluxNodeRec *nd = flux_store_ensure(R->store, target);
	if (!nd) return;
	nd->has_tab_index = index != INT32_MAX;
	xent_settabindex(R->ctx, target, nd->has_tab_index ? index : 0);
}

HANDLER(prop_tab_stop) {
	( void ) control;
	XtkCtrlId  type     = flux_host_typesget(R, node);
	bool       def_stop = xtk_catalog_tabstop(type);
	XentNodeId target   = focus_primary_target(R, node, type);
	apply_tab_stop_node(R, target, v->u.b, def_stop);
	if (type == XTK_CTRL_COMBO) {
		XentNodeId ed = flux_combo_focuseditor(R->store, node);
		if (ed != XENT_NODE_INVALID) apply_tab_stop_node(R, ed, v->u.b, def_stop);
	}
	return true;
}

HANDLER(prop_tab_index) {
	( void ) control;
	XtkCtrlId  type   = flux_host_typesget(R, node);
	XentNodeId target = focus_primary_target(R, node, type);
	apply_tab_index_node(R, target, v->u.i32);
	if (type == XTK_CTRL_COMBO) {
		XentNodeId ed = flux_combo_focuseditor(R->store, node);
		if (ed != XENT_NODE_INVALID) apply_tab_index_node(R, ed, v->u.i32);
	}
	return true;
}

HANDLER(prop_tab_nav) {
	( void ) control;
	FluxNodeRec *nd = flux_store_ensure(R->store, node);
	if (!nd) return false;
	nd->tab_nav = ( uint8_t ) v->u.u32;
	return true;
}

HANDLER(prop_lang) {
	( void ) control;
	char const *lang = v->u.string.data && v->u.string.len ? v->u.string.data : NULL;
	if (node == R->root && R->env.overlay != XENT_NODE_INVALID && !xent_setlang(R->ctx, R->env.overlay, lang))
		return false;
	return xent_setlang(R->ctx, node, lang);
}

HANDLER(prop_margin) {
	( void ) v;
	XentInsets insets = {
	  stored_f32(R, control, XTK_PROP_MARGIN_LEFT), stored_f32(R, control, XTK_PROP_MARGIN_TOP),
	  stored_f32(R, control, XTK_PROP_MARGIN_RIGHT), stored_f32(R, control, XTK_PROP_MARGIN_BOTTOM)};
	return flux_field_setmargin(R->store, R->ctx, node, insets);
}

HANDLER(prop_padding) {
	( void ) v;
	XentInsets insets = {
	  stored_f32(R, control, XTK_PROP_PADDING_LEFT), stored_f32(R, control, XTK_PROP_PADDING_TOP),
	  stored_f32(R, control, XTK_PROP_PADDING_RIGHT), stored_f32(R, control, XTK_PROP_PADDING_BOTTOM)};
	return xent_setp(R->ctx, node, insets);
}

HANDLER(prop_orientation) {
	( void ) control;
	if (!xent_setproto(R->ctx, node, XENT_PROTOCOL_FLEX)) return false;
	return xent_setflexdir(R->ctx, node, v->u.u32 == XTK_STACK_ROW ? XENT_FLEX_ROW : XENT_FLEX_COLUMN);
}

HANDLER(prop_align_items) {
	( void ) control;
	return xent_setitems(R->ctx, node, ( XentFlexAlign ) v->u.u32);
}

HANDLER(prop_justify) {
	( void ) control;
	return xent_setjustify(R->ctx, node, ( XentFlexJustify ) v->u.u32);
}

HANDLER(prop_gap) {
	( void ) control;
	return xent_setgap(R->ctx, node, v->u.f32);
}

HANDLER(prop_fill) {
	bool card   = flux_host_typesget(R, node) == XTK_CTRL_CARD;
	bool row    = stored_enum(R, control, XTK_PROP_ORIENTATION) == XTK_STACK_ROW;
	bool wrap_w = card ? false : !v->u.b;
	bool wrap_h = card ? !v->u.b : row || !v->u.b;
	return xent_setfit(R->ctx, node, wrap_w, wrap_h);
}

HANDLER(prop_fit_width) { return xent_setfit(R->ctx, node, v->u.b, stored_bool(R, control, XTK_PROP_FIT_HEIGHT)); }

HANDLER(prop_fit_height) { return xent_setfit(R->ctx, node, stored_bool(R, control, XTK_PROP_FIT_WIDTH), v->u.b); }

HANDLER(prop_wrap) {
	( void ) control;
	return xent_setflexwrap(R->ctx, node, ( XentFlexWrap ) v->u.u32);
}

SETTER(prop_tooltip, flux_prop_nodetooltip, str_or_empty(v))

typedef struct MotionImplicitWire {
	uint32_t mask;
	float    opacity_dur;
	float    transform_dur;
	float    brush_dur;
} MotionImplicitWire;

typedef struct ConnectedCfgWire {
	uint32_t kind;
	uint32_t shadow;
	float    dip_x;
	float    dip_y;
	float    duration;
} ConnectedCfgWire;

HANDLER(prop_style_bg) {
	( void ) control;
	FluxNodeRec *nd = flux_store_ensure(R->store, node);
	if (!nd) return false;
	nd->visuals.background = v->u.color;
	flux_motion_syncimplicit(R->store, node, nd, false);
	return true;
}

HANDLER(prop_style_border) {
	( void ) control;
	FluxNodeRec *nd = flux_store_ensure(R->store, node);
	if (!nd) return false;
	nd->visuals.border_color = v->u.color;
	flux_motion_syncimplicit(R->store, node, nd, false);
	return true;
}

HANDLER(prop_style_radius) {
	( void ) control;
	FluxNodeRec *nd = flux_store_ensure(R->store, node);
	if (!nd) return false;
	nd->visuals.corner_radius = v->u.f32;
	flux_motion_syncimplicit(R->store, node, nd, false);
	return true;
}

HANDLER(prop_style_border_w) {
	( void ) control;
	FluxNodeRec *nd = flux_store_ensure(R->store, node);
	if (!nd) return false;
	nd->visuals.border_width = v->u.f32;
	return true;
}

HANDLER(prop_style_opacity) {
	( void ) control;
	flux_motion_setopacity(R->store, node, v->u.f32);
	return true;
}

HANDLER(prop_style_tx) {
	FluxNodeRec *nd = flux_store_find(R->store, node);
	float        ty = (nd && nd->motion) ? nd->motion->target_ty : stored_f32(R, control, XTK_PROP_STYLE_TY);
	flux_motion_settranslation(R->store, node, v->u.f32, ty);
	return true;
}

HANDLER(prop_style_ty) {
	FluxNodeRec *nd = flux_store_find(R->store, node);
	float        tx = (nd && nd->motion) ? nd->motion->target_tx : stored_f32(R, control, XTK_PROP_STYLE_TX);
	flux_motion_settranslation(R->store, node, tx, v->u.f32);
	return true;
}

HANDLER(prop_style_sx) {
	( void ) control;
	FluxNodeRec *nd = flux_store_find(R->store, node);
	float        sy = (nd && nd->motion) ? nd->motion->target_sy : 1.0f;
	flux_motion_setscale(R->store, node, v->u.f32, sy);
	return true;
}

HANDLER(prop_style_sy) {
	( void ) control;
	FluxNodeRec *nd = flux_store_find(R->store, node);
	float        sx = (nd && nd->motion) ? nd->motion->target_sx : 1.0f;
	flux_motion_setscale(R->store, node, sx, v->u.f32);
	return true;
}

HANDLER(prop_style_rotation) {
	( void ) control;
	flux_motion_setrotation(R->store, node, v->u.f32);
	return true;
}

HANDLER(prop_motion_implicit) {
	( void ) control;
	if (!v->u.bytes.len) {
		flux_motion_setimplicit(R->store, node, NULL);
		return true;
	}
	if (!v->u.bytes.data || v->u.bytes.len != sizeof(MotionImplicitWire)) return false;
	MotionImplicitWire wire;
	memcpy(&wire, v->u.bytes.data, sizeof(wire));
	FluxImplicitCfg cfg = {
	  .enabled_mask       = wire.mask,
	  .opacity_duration   = wire.opacity_dur,
	  .transform_duration = wire.transform_dur,
	  .brush_duration     = wire.brush_dur,
	};
	flux_motion_setimplicit(R->store, node, &cfg);
	return true;
}

HANDLER(prop_motion_enter_exit) {
	( void ) control;
	flux_motion_setthemetransition(R->store, node, ( FluxThemeTransitionKind ) v->u.u32);
	return true;
}

HANDLER(prop_connected_key) {
	( void ) control;
	struct FluxMotionState *st = flux_motion_ensurestate(R->store, node);
	FluxConnectedCfg        cfg
	  = st ? st->connected_cfg : (FluxConnectedCfg) {.kind = FLUX_CONNECTED_GRAVITY, .is_shadow_enabled = true};
	flux_motion_setconnectedkey(R->store, node, v->u.string.data, &cfg);
	return true;
}

HANDLER(prop_connected_config) {
	( void ) control;
	ConnectedCfgWire cw = {.kind = FLUX_CONNECTED_GRAVITY, .shadow = 1u};
	if (v->u.bytes.len) {
		if (!v->u.bytes.data || v->u.bytes.len != sizeof(cw)) return false;
		memcpy(&cw, v->u.bytes.data, sizeof(cw));
	}
	struct FluxMotionState *st = flux_motion_ensurestate(R->store, node);
	if (!st) return false;
	st->connected_cfg = (FluxConnectedCfg) {
	  .kind              = ( FluxConnectedKind ) cw.kind,
	  .is_shadow_enabled = cw.shadow != 0u,
	  .dip_x             = cw.dip_x,
	  .dip_y             = cw.dip_y,
	  .duration          = cw.duration,
	};
	return true;
}

HANDLER(prop_connected_coord) {
	( void ) control;
	flux_motion_setconnectedcoord(R->store, node, v->u.string.data);
	return true;
}

HANDLER(frame_transition) {
	( void ) control;
	FluxFrameControlState *fd = ( FluxFrameControlState * ) component(R, node);
	if (!fd) return false;
	fd->transition = ( FluxNavTransitionKind ) v->u.u32;
	return true;
}

HANDLER(frame_back) {
	( void ) control;
	FluxFrameControlState *fd = ( FluxFrameControlState * ) component(R, node);
	if (!fd) return false;
	fd->is_back = v->u.b;
	return true;
}

HANDLER(frame_page_key) {
	( void ) control;
	FluxFrameControlState *fd = ( FluxFrameControlState * ) component(R, node);
	if (!fd) return false;
	fd->page_key = ( uint64_t ) ( uint32_t ) v->u.i32;
	return true;
}

FluxPropHandler const flux_props_frame [] = {
  ON(FRAME_TRANSITION, ENUM, frame_transition),
  ON(FRAME_BACK, BOOL, frame_back),
  ON(FRAME_PAGE_KEY, I32, frame_page_key),
  END,
};

#define A11Y_TEXT(name, slot)                                    \
	HANDLER(name) {                                              \
		( void ) control;                                        \
		flux_uia_settext(R->store, node, slot, str_or_empty(v)); \
		return true;                                             \
	}

#define A11Y_NUM(name, slot, field)                                    \
	HANDLER(name) {                                                    \
		( void ) control;                                              \
		flux_uia_setnum(R->store, node, slot, ( int32_t ) v->u.field); \
		return true;                                                   \
	}

A11Y_TEXT(a11y_name, FLUX_A11Y_NAME)
A11Y_TEXT(a11y_id, FLUX_A11Y_ID)
A11Y_TEXT(a11y_help, FLUX_A11Y_HELP)
A11Y_TEXT(a11y_description, FLUX_A11Y_DESCRIPTION)
A11Y_TEXT(a11y_item_status, FLUX_A11Y_ITEM_STATUS)
A11Y_TEXT(a11y_item_type, FLUX_A11Y_ITEM_TYPE)
A11Y_TEXT(a11y_control_type, FLUX_A11Y_CONTROL_TYPE)
A11Y_TEXT(a11y_accelerator, FLUX_A11Y_ACCELERATOR)
A11Y_TEXT(a11y_access_key, FLUX_A11Y_ACCESS_KEY)
A11Y_TEXT(a11y_landmark_name, FLUX_A11Y_LANDMARK_NAME)
A11Y_TEXT(a11y_labeled_by, FLUX_A11Y_LABELED_BY)
A11Y_TEXT(a11y_described_by, FLUX_A11Y_DESCRIBED_BY)
A11Y_TEXT(a11y_flows_to, FLUX_A11Y_FLOWS_TO)
A11Y_TEXT(a11y_flows_from, FLUX_A11Y_FLOWS_FROM)
A11Y_TEXT(a11y_controlled, FLUX_A11Y_CONTROLLED)
A11Y_NUM(a11y_landmark, FLUX_A11Y_LANDMARK, u32)
A11Y_NUM(a11y_live, FLUX_A11Y_LIVE, u32)
A11Y_NUM(a11y_heading, FLUX_A11Y_HEADING, u32)
A11Y_NUM(a11y_view, FLUX_A11Y_VIEW, u32)
A11Y_NUM(a11y_required, FLUX_A11Y_REQUIRED, b)
A11Y_NUM(a11y_data_valid, FLUX_A11Y_VALID, b)
A11Y_NUM(a11y_peripheral, FLUX_A11Y_PERIPHERAL, b)
A11Y_NUM(a11y_dialog, FLUX_A11Y_DIALOG, b)
A11Y_NUM(a11y_position, FLUX_A11Y_POSITION, i32)
A11Y_NUM(a11y_size, FLUX_A11Y_SIZE, i32)
A11Y_NUM(a11y_level, FLUX_A11Y_LEVEL, i32)
A11Y_NUM(a11y_culture, FLUX_A11Y_CULTURE, i32)
SETTER(prop_drop, flux_prop_nodedrop, v->u.u32)
SETTER(prop_dragtext, flux_prop_nodedragtext, str_or_empty(v))
SETTER(prop_dragfiles, flux_prop_nodedragfiles, str_or_empty(v))

SETTER(button_label, flux_prop_buttonlabel, str_or_empty(v))
SETTER(button_icon, flux_prop_buttonicon, str_or_empty(v))
SETTER(button_style, flux_prop_buttonstyle, ( FluxButtonStyle ) v->u.u32)
SETTER(button_enabled, flux_prop_buttonenabled, v->u.b)
SETTER(togglesplit_checked, flux_togglesplit_setchecked, v->u.b)

FluxPropHandler const flux_props_button [] = {
  ON(TEXT, STRING, button_label),
  ON(ICON, STRING, button_icon),
  ON(BUTTON_STYLE, ENUM, button_style),
  ON(ENABLED, BOOL, button_enabled),
  END,
};

FluxPropHandler const flux_props_togglesplit [] = {
  ON(TEXT, STRING, button_label),
  ON(ICON, STRING, button_icon),
  ON(ENABLED, BOOL, button_enabled),
  ON(CHECKED, BOOL, togglesplit_checked),
  END,
};


SETTER(repeat_label, flux_prop_repeatlabel, str_or_empty(v))
SETTER(repeat_icon, flux_prop_repeaticon, str_or_empty(v))
SETTER(repeat_style, flux_prop_repeatstyle, ( FluxButtonStyle ) v->u.u32)
SETTER(repeat_enabled, flux_prop_repeatenabled, v->u.b)
SETTER(repeat_delay, flux_prop_repeatdelay, v->u.i32)
SETTER(repeat_interval, flux_prop_repeatinterval, v->u.i32)

FluxPropHandler const flux_props_repeat [] = {
  ON(TEXT, STRING, repeat_label),
  ON(ICON, STRING, repeat_icon),
  ON(BUTTON_STYLE, ENUM, repeat_style),
  ON(ENABLED, BOOL, repeat_enabled),
  ON(REPEAT_DELAY, I32, repeat_delay),
  ON(REPEAT_INTERVAL, I32, repeat_interval),
  END,
};

SETTER(link_label, flux_prop_hyperlinklabel, str_or_empty(v))
SETTER(link_enabled, flux_prop_hyperlinkenabled, v->u.b)
SETTER(link_url, flux_prop_hyperlinkurl, str_or_empty(v))

FluxPropHandler const flux_props_link [] = {
  ON(TEXT, STRING, link_label),
  ON(ENABLED, BOOL, link_enabled),
  ON(URL, STRING, link_url),
  END,
};

static void check_state(FluxHostState *R, XentNodeId node, FluxCheckState state) {
	FluxCheckboxState *cd = component(R, node);
	if (cd) flux_checkbox_setstate(cd, state);
}

SETTER(check_label, flux_prop_checkboxlabel, str_or_empty(v))
SETTER(check_enabled, flux_prop_checkboxenabled, v->u.b)

HANDLER(check_checked) {
	( void ) control;
	check_state(R, node, v->u.b ? FLUX_CHECK_CHECKED : FLUX_CHECK_UNCHECKED);
	return true;
}

HANDLER(check_three_state) {
	( void ) control;
	FluxCheckboxState *cd = component(R, node);
	if (cd) cd->is_three_state = v->u.b;
	return true;
}

HANDLER(check_indeterminate) {
	( void ) control;
	FluxCheckboxState *cd = component(R, node);
	if (!cd) return true;
	if (v->u.b) check_state(R, node, FLUX_CHECK_INDETERMINATE);
	else if (cd->state == FLUX_CHECK_INDETERMINATE) check_state(R, node, FLUX_CHECK_UNCHECKED);
	return true;
}

FluxPropHandler const flux_props_checkbox [] = {
  ON(TEXT, STRING, check_label),
  ON(ENABLED, BOOL, check_enabled),
  ON(CHECKED, BOOL, check_checked),
  ON(IS_THREE_STATE, BOOL, check_three_state),
  ON(INDETERMINATE, BOOL, check_indeterminate),
  END,
};

HANDLER(radio_group_name) {
	( void ) control;
	FluxCheckboxState *cd = component(R, node);
	if (cd) flux_str_replace(&cd->group_name, str_or_empty(v));
	return true;
}

HANDLER(switch_on_content) {
	( void ) control;
	FluxCheckboxState *cd = component(R, node);
	if (!cd) return true;
	cd->on_set = strcmp(str_or_empty(v), "On") != 0;
	flux_str_replace(&cd->on_content, str_or_empty(v));
	flux_switch_updatemetrics(R->store, node);
	return true;
}

HANDLER(switch_off_content) {
	( void ) control;
	FluxCheckboxState *cd = component(R, node);
	if (!cd) return true;
	cd->off_set = strcmp(str_or_empty(v), "Off") != 0;
	flux_str_replace(&cd->off_content, str_or_empty(v));
	flux_switch_updatemetrics(R->store, node);
	return true;
}

FluxPropHandler const flux_props_radio [] = {
  ON(TEXT, STRING, check_label),
  ON(ENABLED, BOOL, check_enabled),
  ON(CHECKED, BOOL, check_checked),
  ON(GROUP_NAME, STRING, radio_group_name),
  END,
};

HANDLER(field_header);
HANDLER(field_desc);

FluxPropHandler const flux_props_switch [] = {
  ON(ENABLED, BOOL, check_enabled),
  ON(CHECKED, BOOL, check_checked),
  ON(HEADER, STRING, field_header),
  ON(ON_CONTENT, STRING, switch_on_content),
  ON(OFF_CONTENT, STRING, switch_off_content),
  END,
};

HANDLER(slider_orientation) {
	bool vertical = v->u.u32 != XTK_STACK_ROW;
	flux_slider_setvertical(R->store, node, vertical);
	if (!flux_host_propfindc(R, control, XTK_PROP_WIDTH)) xent_setw(R->ctx, node, vertical ? 32.0f : NAN);
	if (!flux_host_propfindc(R, control, XTK_PROP_HEIGHT)) xent_seth(R->ctx, node, vertical ? NAN : 32.0f);
	return true;
}

HANDLER(slider_minmax) {
	( void ) v;
	FluxSliderState *slider = component(R, node);
	if (!slider) return true;
	PropEntry const *min_entry = flux_host_propfindc(R, control, XTK_PROP_MIN_F32);
	PropEntry const *max_entry = flux_host_propfindc(R, control, XTK_PROP_MAX_F32);
	float min = min_entry && min_entry->value.kind == XTK_VALUE_F32 ? min_entry->value.u.f32 : slider->min_value;
	float max = max_entry && max_entry->value.kind == XTK_VALUE_F32 ? max_entry->value.u.f32 : slider->max_value;
	flux_prop_sliderrange(R->store, node, min, max);
	return true;
}

SETTER(slider_enabled, flux_prop_sliderenabled, v->u.b)
SETTER(slider_value, flux_prop_slidervalue, v->u.f32)
SETTER(slider_step, flux_prop_sliderstep, v->u.f32)
SETTER(slider_tick_frequency, flux_prop_slidertickfrequency, v->u.f32)
SETTER(slider_tick_placement, flux_prop_slidertickplacement, ( FluxTickPlacement ) v->u.u32)
SETTER(slider_snaps_to, flux_prop_slidersnapsto, ( FluxSliderSnapsTo ) v->u.u32)
SETTER(slider_small_change, flux_prop_slidersmallchange, v->u.f32)
SETTER(slider_large_change, flux_prop_sliderlargechange, v->u.f32)
SETTER(slider_is_range, flux_slider_setrange, v->u.b)
SETTER(slider_reversed, flux_slider_setreversed, v->u.b)
SETTER(slider_thumbtip, flux_slider_setthumbtip, v->u.b)
SETTER(slider_vtip, flux_slider_setvtip, ( uint8_t ) v->u.u32)

HANDLER(slider_range_start) {
	( void ) control;
	flux_slider_setthumb(R->store, node, 0, v->u.f32);
	return true;
}

HANDLER(slider_range_end) {
	( void ) control;
	flux_slider_setthumb(R->store, node, 1, v->u.f32);
	return true;
}

FluxPropHandler const flux_props_slider [] = {
  ON(ORIENTATION, ENUM, slider_orientation),
  ON(ENABLED, BOOL, slider_enabled),
  ON(VALUE_F32, F32, slider_value),
  ON(MIN_F32, F32, slider_minmax),
  ON(MAX_F32, F32, slider_minmax),
  ON(STEP_F32, F32, slider_step),
  ON(TICK_FREQUENCY, F32, slider_tick_frequency),
  ON(TICK_PLACEMENT, ENUM, slider_tick_placement),
  ON(SLIDER_SNAPS_TO, ENUM, slider_snaps_to),
  ON(SMALL_CHANGE, F32, slider_small_change),
  ON(LARGE_CHANGE, F32, slider_large_change),
  ON(IS_RANGE, BOOL, slider_is_range),
  ON(RANGE_START, F32, slider_range_start),
  ON(RANGE_END, F32, slider_range_end),
  ON(DIRECTION_REVERSED, BOOL, slider_reversed),
  ON(THUMB_TOOLTIP, BOOL, slider_thumbtip),
  ON(VERTICAL_TIP_PLACEMENT, ENUM, slider_vtip),
  ON(HEADER, STRING, field_header),
  END,
};

SETTER(textbox_content, flux_prop_textboxcontent, str_or_empty(v))
SETTER(textbox_enabled, flux_prop_textboxenabled, v->u.b)
SETTER(textbox_placeholder, flux_prop_textboxplaceholder, str_or_empty(v))
SETTER(textbox_readonly, flux_prop_textboxreadonly, v->u.b)
SETTER(textbox_multiline, flux_prop_textboxmultiline, v->u.b)
SETTER(textbox_wrap, flux_prop_textboxwrap, v->u.b)
SETTER(textbox_align, flux_prop_textboxalign, v->u.u32)
SETTER(textbox_casing, flux_prop_textboxcasing, v->u.u32)
SETTER(textbox_selstart, flux_prop_textboxselstart, v->u.i32)
SETTER(textbox_sellength, flux_prop_textboxsellength, v->u.i32)
SETTER(text_max_length, flux_prop_textmaxlength, v->u.i32)

HANDLER(field_header) {
	( void ) control;
	return flux_field_setheader(R->store, R->ctx, node, v->u.string.data);
}

HANDLER(field_desc) {
	( void ) control;
	return flux_field_setdesc(R->store, R->ctx, node, v->u.string.data);
}

FluxPropHandler const flux_props_textbox [] = {
  ON(TEXT, STRING, textbox_content),
  ON(ENABLED, BOOL, textbox_enabled),
  ON(PLACEHOLDER, STRING, textbox_placeholder),
  ON(READ_ONLY, BOOL, textbox_readonly),
  ON(MULTILINE, BOOL, textbox_multiline),
  ON(TEXT_WRAP, BOOL, textbox_wrap),
  ON(TEXT_ALIGN, ENUM, textbox_align),
  ON(CHARACTER_CASING, ENUM, textbox_casing),
  ON(SELECTION_START, I32, textbox_selstart),
  ON(SELECTION_LENGTH, I32, textbox_sellength),
  ON(MAX_LENGTH, I32, text_max_length),
  ON(HEADER, STRING, field_header),
  ON(DESCRIPTION, STRING, field_desc),
  END,
};

SETTER(password_content, flux_prop_passwordcontent, str_or_empty(v))
SETTER(password_enabled, flux_prop_passwordenabled, v->u.b)
SETTER(password_placeholder, flux_prop_passwordplaceholder, str_or_empty(v))
SETTER(password_char, flux_prop_passwordchar, str_or_empty(v))
SETTER(password_reveal, flux_prop_passwordreveal, v->u.u32)

FluxPropHandler const flux_props_password [] = {
  ON(TEXT, STRING, password_content),
  ON(ENABLED, BOOL, password_enabled),
  ON(PLACEHOLDER, STRING, password_placeholder),
  ON(MAX_LENGTH, I32, text_max_length),
  ON(PASSWORD_CHAR, STRING, password_char),
  ON(REVEAL_MODE, ENUM, password_reveal),
  ON(HEADER, STRING, field_header),
  ON(DESCRIPTION, STRING, field_desc),
  END,
};

SETTER(number_enabled, flux_prop_numberboxenabled, v->u.b)
SETTER(number_value, flux_prop_numberboxvalue, v->u.f64)
SETTER(number_step, flux_prop_numberboxstep, v->u.f64)
SETTER(number_spin, flux_prop_numberboxspin, v->u.u32)
SETTER(number_large, flux_prop_numberboxlarge, v->u.f64)
SETTER(number_validation, flux_prop_numberboxvalidation, v->u.u32)
SETTER(number_wrap, flux_prop_numberboxwrap, v->u.b)
SETTER(number_expression, flux_prop_numberboxexpression, v->u.b)
SETTER(number_placeholder, flux_prop_numberboxplaceholder, str_or_empty(v))

HANDLER(number_max) {
	double min = stored_f64(R, control, XTK_PROP_MIN_F64, -DBL_MAX);
	flux_prop_numberboxrange(R->store, node, fmin(min, v->u.f64), v->u.f64);
	return true;
}

HANDLER(number_min) {
	double max = stored_f64(R, control, XTK_PROP_MAX_F64, DBL_MAX);
	flux_prop_numberboxrange(R->store, node, v->u.f64, fmax(max, v->u.f64));
	return true;
}

FluxPropHandler const flux_props_number [] = {
  ON(ENABLED, BOOL, number_enabled),
  ON(VALUE_F64, F64, number_value),
  ON(MAX_F64, F64, number_max),
  ON(MIN_F64, F64, number_min),
  ON(STEP_F64, F64, number_step),
  ON(SPIN_PLACEMENT, ENUM, number_spin),
  ON(LARGE_STEP_F64, F64, number_large),
  ON(VALIDATION_MODE, ENUM, number_validation),
  ON(WRAP_ENABLED, BOOL, number_wrap),
  ON(ACCEPTS_EXPRESSION, BOOL, number_expression),
  ON(PLACEHOLDER, STRING, number_placeholder),
  ON(TEXT_ALIGN, ENUM, textbox_align),
  ON(HEADER, STRING, field_header),
  ON(DESCRIPTION, STRING, field_desc),
  END,
};

SETTER(text_content, flux_prop_textcontent, str_or_empty(v))
SETTER(text_font_size, flux_prop_textfontsize, v->u.f32)
SETTER(text_font_weight, flux_prop_textweight, ( FluxFontWeight ) v->u.u32)
SETTER(text_align, flux_prop_textalignment, ( FluxTextAlign ) v->u.u32)
SETTER(text_foreground, flux_prop_textcolor, v->u.color)
SETTER(text_max_lines, flux_prop_textmaxlines, v->u.i32 > 0 ? ( uint32_t ) v->u.i32 : 0u)
SETTER(text_wrap, flux_prop_textwrap, v->u.b)
SETTER(text_selectable, flux_prop_textselectable, v->u.b)
SETTER(text_font_family, flux_prop_textfontfamily, str_or_empty(v))
SETTER(text_font_style, flux_prop_textfontstyle, v->u.u32)
SETTER(text_decorations, flux_prop_textdecorations, v->u.i32)

HANDLER(text_trim) {
	( void ) control;
	if (v->u.u32 <= XENT_TEXT_TRIM_PATH_ELLIPSIS) flux_prop_texttrim(R->store, node, ( XentTextTrim ) v->u.u32);
	return true;
}

FluxPropHandler const flux_props_text [] = {
  ON(TEXT, STRING, text_content),
  ON(FONT_FAMILY, STRING, text_font_family),
  ON(FONT_SIZE, F32, text_font_size),
  ON(FONT_WEIGHT, ENUM, text_font_weight),
  ON(FONT_STYLE, ENUM, text_font_style),
  ON(TEXT_DECORATIONS, I32, text_decorations),
  ON(TEXT_ALIGN, ENUM, text_align),
  ON(FOREGROUND, COLOR, text_foreground),
  ON(MAX_LINES, I32, text_max_lines),
  ON(TEXT_TRIM, ENUM, text_trim),
  ON(TEXT_WRAP, BOOL, text_wrap),
  ON(SELECTABLE, BOOL, text_selectable),
  END,
};

SETTER(fonticon_glyph, flux_prop_fonticonglyph, str_or_empty(v))
SETTER(fonticon_font_family, flux_prop_fonticonfontfamily, str_or_empty(v))
SETTER(fonticon_font_size, flux_prop_fonticonfontsize, v->u.f32)
SETTER(fonticon_font_weight, flux_prop_fonticonweight, ( FluxFontWeight ) v->u.u32)
SETTER(fonticon_foreground, flux_prop_fonticoncolor, v->u.color)
SETTER(fonticon_mirror_rtl, flux_prop_fonticonmirrorrtl, v->u.b)

FluxPropHandler const flux_props_fonticon [] = {
  ON(ICON, STRING, fonticon_glyph),
  ON(FONT_FAMILY, STRING, fonticon_font_family),
  ON(FONT_SIZE, F32, fonticon_font_size),
  ON(FONT_WEIGHT, ENUM, fonticon_font_weight),
  ON(FOREGROUND, COLOR, fonticon_foreground),
  ON(MIRROR_RTL, BOOL, fonticon_mirror_rtl),
  END,
};

HANDLER(scroll_x) {
	( void ) control;
	flux_scroll_request(R->store, node, v->u.f32, NAN);
	return true;
}

HANDLER(scroll_y) {
	( void ) control;
	flux_scroll_request(R->store, node, NAN, v->u.f32);
	return true;
}

static FluxScrollState *scroll_state_for(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	return nd && nd->component_type == FLUX_CONTROL_SCROLL ? ( FluxScrollState * ) nd->component_data : NULL;
}

static FluxScrollBarVis scroll_map_vis(uint32_t v) {
	switch (( XtkScrollBarVis ) v) {
	case XTK_SCROLLBAR_VIS_VISIBLE  : return FLUX_SCROLL_ALWAYS;
	case XTK_SCROLLBAR_VIS_HIDDEN   :
	case XTK_SCROLLBAR_VIS_DISABLED : return FLUX_SCROLL_NEVER;
	default                         : return FLUX_SCROLL_AUTO;
	}
}

static void scroll_update_locks(FluxScrollState *sd) {
	sd->h_locked
	  = ( uint8_t ) (sd->h_mode_raw == XTK_SCROLL_MODE_DISABLED || sd->h_vis_raw == XTK_SCROLLBAR_VIS_DISABLED);
	sd->v_locked
	  = ( uint8_t ) (sd->v_mode_raw == XTK_SCROLL_MODE_DISABLED || sd->v_vis_raw == XTK_SCROLLBAR_VIS_DISABLED);
}

static float scroll_clamp_anchor(float f) {
	if (f < 0.0f) return 0.0f;
	if (f > 1.0f) return 1.0f;
	return f;
}

HANDLER(scroll_hbar_vis) {
	( void ) control;
	FluxScrollState *sd = scroll_state_for(R->store, node);
	if (!sd) return false;
	sd->h_vis_raw = ( uint8_t ) v->u.u32;
	sd->h_vis     = scroll_map_vis(v->u.u32);
	scroll_update_locks(sd);
	return true;
}

HANDLER(scroll_vbar_vis) {
	( void ) control;
	FluxScrollState *sd = scroll_state_for(R->store, node);
	if (!sd) return false;
	sd->v_vis_raw = ( uint8_t ) v->u.u32;
	sd->v_vis     = scroll_map_vis(v->u.u32);
	scroll_update_locks(sd);
	return true;
}

HANDLER(scroll_h_mode) {
	( void ) control;
	FluxScrollState *sd = scroll_state_for(R->store, node);
	if (!sd) return false;
	sd->h_mode_raw = ( uint8_t ) v->u.u32;
	scroll_update_locks(sd);
	return true;
}

HANDLER(scroll_v_mode) {
	( void ) control;
	FluxScrollState *sd = scroll_state_for(R->store, node);
	if (!sd) return false;
	sd->v_mode_raw = ( uint8_t ) v->u.u32;
	scroll_update_locks(sd);
	return true;
}

HANDLER(scroll_h_anchor) {
	( void ) control;
	FluxScrollState *sd = scroll_state_for(R->store, node);
	if (!sd) return false;
	sd->h_anchor = scroll_clamp_anchor(v->u.f32);
	return true;
}

HANDLER(scroll_v_anchor) {
	( void ) control;
	FluxScrollState *sd = scroll_state_for(R->store, node);
	if (!sd) return false;
	sd->v_anchor = scroll_clamp_anchor(v->u.f32);
	return true;
}

FluxPropHandler const flux_props_scroll [] = {
  ON(SCROLL_X, F32, scroll_x),
  ON(SCROLL_Y, F32, scroll_y),
  ON(H_SCROLLBAR_VIS, ENUM, scroll_hbar_vis),
  ON(V_SCROLLBAR_VIS, ENUM, scroll_vbar_vis),
  ON(H_SCROLL_MODE, ENUM, scroll_h_mode),
  ON(V_SCROLL_MODE, ENUM, scroll_v_mode),
  ON(H_ANCHOR_RATIO, F32, scroll_h_anchor),
  ON(V_ANCHOR_RATIO, F32, scroll_v_anchor),
  END,
};

SETTER(image_source, flux_prop_imagesource, flux_resource_path(( XentResourceId ) v->u.resource))
SETTER(image_stretch, flux_prop_imagestretch, ( FluxImageStretch ) v->u.u32)

#define NINE(name, prop)                                                \
	HANDLER(name) {                                                     \
		( void ) control;                                               \
		flux_prop_imagenine(R->store, node, XTK_PROP_##prop, v->u.f32); \
		return true;                                                    \
	}

NINE(image_nl, NINE_GRID_LEFT)
NINE(image_nt, NINE_GRID_TOP)
NINE(image_nr, NINE_GRID_RIGHT)
NINE(image_nb, NINE_GRID_BOTTOM)

FluxPropHandler const flux_props_image [] = {
  ON(IMAGE_SOURCE, RESOURCE, image_source),
  ON(IMAGE_STRETCH, ENUM, image_stretch),
  ON(NINE_GRID_LEFT, F32, image_nl),
  ON(NINE_GRID_TOP, F32, image_nt),
  ON(NINE_GRID_RIGHT, F32, image_nr),
  ON(NINE_GRID_BOTTOM, F32, image_nb),
  END,
};

HANDLER(progress_padding) {
	( void ) v;
	FluxNodeRec      *nd  = flux_store_find(R->store, node);
	FluxProgressCtrl *bar = nd ? ( FluxProgressCtrl * ) nd->component_data : NULL;
	if (!bar) return false;
	bar->padding = (XentInsets) {
	  fmaxf(0.0f, stored_f32(R, control, XTK_PROP_PADDING_LEFT)),
	  fmaxf(0.0f, stored_f32(R, control, XTK_PROP_PADDING_TOP)),
	  fmaxf(0.0f, stored_f32(R, control, XTK_PROP_PADDING_RIGHT)),
	  fmaxf(0.0f, stored_f32(R, control, XTK_PROP_PADDING_BOTTOM))};
	flux_progress_sync(R->ctx, node, nd);
	return false;
}

static void progress_range(FluxHostState *R, XtkCtrl control, XentNodeId node, float min, float max, bool ring) {
	PropEntry const *min_entry = flux_host_propfindc(R, control, XTK_PROP_MIN_F32);
	PropEntry const *max_entry = flux_host_propfindc(R, control, XTK_PROP_MAX_F32);
	if (min_entry && min_entry->value.kind == XTK_VALUE_F32) min = min_entry->value.u.f32;
	if (max_entry && max_entry->value.kind == XTK_VALUE_F32) max = max_entry->value.u.f32;
	if (ring) flux_prop_progressringrange(R->store, node, min, max);
	else flux_prop_progressrange(R->store, node, min, max);
}

HANDLER(progress_minmax) {
	( void ) v;
	FluxProgressCtrl *bar = component(R, node);
	progress_range(R, control, node, bar ? bar->min_value : 0.0f, bar ? bar->max_value : 100.0f, false);
	return true;
}

HANDLER(progress_state) {
	( void ) control;
	FluxProgressCtrl *bar = component(R, node);
	if (bar) bar->state = ( uint8_t ) v->u.u32;
	return true;
}

HANDLER(progress_border_width) {
	( void ) control;
	FluxNodeRec      *nd  = flux_store_find(R->store, node);
	FluxProgressCtrl *bar = nd ? nd->component_data : NULL;
	if (!bar) return true;
	bar->border_width = fmaxf(0.0f, v->u.f32);
	flux_progress_sync(R->ctx, node, nd);
	return true;
}

SETTER(progress_value, flux_prop_progressvalue, v->u.f32)
SETTER(progress_indeterminate, flux_prop_progressindeterminate, v->u.b)

FluxPropHandler const flux_props_progress [] = {
  ON(PADDING_LEFT, F32, progress_padding),
  ON(PADDING_TOP, F32, progress_padding),
  ON(PADDING_RIGHT, F32, progress_padding),
  ON(PADDING_BOTTOM, F32, progress_padding),
  ON(VALUE_F32, F32, progress_value),
  ON(MIN_F32, F32, progress_minmax),
  ON(MAX_F32, F32, progress_minmax),
  ON(INDETERMINATE, BOOL, progress_indeterminate),
  ON(PROGRESS_STATE, ENUM, progress_state),
  ON(PROGRESS_BORDER_WIDTH, F32, progress_border_width),
  END,
};

HANDLER(ring_minmax) {
	( void ) v;
	FluxProgressRingState *ring = component(R, node);
	progress_range(R, control, node, ring ? ring->min_value : 0.0f, ring ? ring->max_value : 100.0f, true);
	return true;
}

HANDLER(ring_active) {
	( void ) control;
	FluxProgressRingState *ring = component(R, node);
	if (ring) ring->inactive = !v->u.b;
	return true;
}

SETTER(ring_value, flux_prop_progressringvalue, v->u.f32)
SETTER(ring_indeterminate, flux_prop_progressringindeterminate, v->u.b)

FluxPropHandler const flux_props_progressring [] = {
  ON(VALUE_F32, F32, ring_value),
  ON(MIN_F32, F32, ring_minmax),
  ON(MAX_F32, F32, ring_minmax),
  ON(INDETERMINATE, BOOL, ring_indeterminate),
  ON(PROGRESS_ACTIVE, BOOL, ring_active),
  END,
};

HANDLER(list_count) {
	( void ) control;
	FluxListViewState *ld = component(R, node);
	flux_list_setextent(
	  R->store, node, v->u.i32, ld ? ld->item_height : 0.0f, ld ? ld->item_width : 0.0f, ld ? ld->columns : 0
	);
	return true;
}

HANDLER(list_height) {
	( void ) control;
	FluxListViewState *ld = component(R, node);
	if (ld) flux_list_setextent(R->store, node, ld->count, v->u.f32, ld->item_width, ld->columns);
	return true;
}

HANDLER(list_width) {
	( void ) control;
	FluxListViewState *ld = component(R, node);
	if (ld) flux_list_setextent(R->store, node, ld->count, ld->item_height, v->u.f32, ld->columns);
	return true;
}

HANDLER(list_columns) {
	( void ) control;
	FluxListViewState *ld = component(R, node);
	if (ld) flux_list_setextent(R->store, node, ld->count, ld->item_height, ld->item_width, v->u.i32);
	return true;
}

HANDLER(list_invoked) {
	( void ) control;
	FluxListViewState *ld = component(R, node);
	if (ld) ld->item_invoked_enabled = v->u.b;
	return true;
}

HANDLER(list_rectsel) {
	( void ) control;
	FluxListViewState *ld = component(R, node);
	if (ld) flux_list_bandenable(ld, v->u.b);
	return true;
}

HANDLER(list_groups) {
	( void ) control;
	return flux_list_groups(R->store, node, v->u.bytes.data, ( int ) (v->u.bytes.len / sizeof(int32_t)));
}

HANDLER(list_names) {
	( void ) control;
	return flux_list_names(R->store, node, v->u.bytes.data, v->u.bytes.len);
}

HANDLER(list_selranges) {
	( void ) control;
	return flux_list_setselranges(R->store, node, v->u.bytes.data, v->u.bytes.len);
}

SETTER(list_selected, flux_list_setselected, v->u.i32)
SETTER(list_first, flux_list_stagefirst, v->u.i32)
SETTER(list_mode, flux_list_setmode, ( XtkListSelMode ) v->u.u32)
SETTER(list_content_w, flux_list_setcontentw, v->u.f32)

SETTER(list_multicheck, flux_list_setmulticheck, v->u.b)
SETTER(list_followfocus, flux_list_setfollowfocus, v->u.b)
SETTER(list_cachelen, flux_list_setcachelen, v->u.f32)
SETTER(list_gap, flux_list_setgap, v->u.f32)

HANDLER(list_scroll_x) {
	( void ) control;
	flux_list_setscroll(R->store, node, v->u.f32, NAN);
	return true;
}

HANDLER(list_scroll_y) {
	( void ) control;
	flux_list_setscroll(R->store, node, NAN, v->u.f32);
	return true;
}

FluxPropHandler const flux_props_list [] = {
  ON(ITEM_COUNT, I32, list_count),
  ON(ITEM_HEIGHT, F32, list_height),
  ON(ITEM_WIDTH, F32, list_width),
  ON(SELECTED_INDEX, I32, list_selected),
  ON(SELECTED_RANGES, BYTES, list_selranges),
  ON(REALIZED_FIRST, I32, list_first),
  ON(COLUMN_COUNT, I32, list_columns),
  ON(SELECTION_MODE, ENUM, list_mode),
  ON(GROUPS, BYTES, list_groups),
  ON(ITEMS, BYTES, list_names),
  ON(RECTANGLE_SELECTION, BOOL, list_rectsel),
  ON(MULTI_CHECKBOX, BOOL, list_multicheck),
  ON(SELECTION_FOLLOWS_FOCUS, BOOL, list_followfocus),
  ON(CACHE_LENGTH, F32, list_cachelen),
  ON(CONTENT_WIDTH, F32, list_content_w),
  ON(SCROLL_X, F32, list_scroll_x),
  ON(SCROLL_Y, F32, list_scroll_y),
  END,
};

FluxPropHandler const flux_props_itemsview [] = {
  ON(ITEM_COUNT, I32, list_count),
  ON(ITEM_HEIGHT, F32, list_height),
  ON(ITEM_WIDTH, F32, list_width),
  ON(GAP, F32, list_gap),
  ON(SELECTED_INDEX, I32, list_selected),
  ON(SELECTED_RANGES, BYTES, list_selranges),
  ON(REALIZED_FIRST, I32, list_first),
  ON(COLUMN_COUNT, I32, list_columns),
  ON(SELECTION_MODE, ENUM, list_mode),
  ON(ITEM_INVOKED_ENABLED, BOOL, list_invoked),
  ON(MULTI_CHECKBOX, BOOL, list_multicheck),
  ON(SELECTION_FOLLOWS_FOCUS, BOOL, list_followfocus),
  ON(CACHE_LENGTH, F32, list_cachelen),
  ON(CONTENT_WIDTH, F32, list_content_w),
  ON(SCROLL_X, F32, list_scroll_x),
  ON(SCROLL_Y, F32, list_scroll_y),
  END,
};

HANDLER(listitem_selected) {
	( void ) control;
	fluxlistitem_set_state(R->store, node, v->u.b, false);
	return true;
}

FluxPropHandler const flux_props_listitem [] = {
  ON(SELECTED, BOOL, listitem_selected),
  END,
};

typedef struct FluxWireItems {
	char const **items;
	int          count;
} FluxWireItems;

static bool wire_items_open(XtkValue const *v, FluxWireItems *out) {
	uint8_t const *data  = v->u.bytes.data;
	uint32_t       bytes = v->u.bytes.len;
	int            count = 0;
	for (uint32_t at = 0u; at < bytes;) {
		uint8_t const *end = memchr(data + at, 0, bytes - at);
		if (!end || count == INT_MAX) return false;
		at = ( uint32_t ) (end - data) + 1u;
		count++;
	}
	char const **items = count ? ( char const ** ) malloc(sizeof(*items) * ( size_t ) count) : NULL;
	if (count && !items) return false;
	uint32_t at = 0u;
	for (int i = 0; i < count; i++) {
		items [i]  = ( char const * ) data + at;
		at        += ( uint32_t ) strlen(items [i]) + 1u;
	}
	*out = (FluxWireItems) {.items = items, .count = count};
	return true;
}

#define WIRE_ITEMS(name, apply)                      \
	HANDLER(name) {                                  \
		FluxWireItems wire = {0};                    \
		if (!wire_items_open(v, &wire)) return true; \
		apply(R, control, node, &wire);              \
		free(wire.items);                            \
		return true;                                 \
	}

static void combo_items(FluxHostState *R, XtkCtrl control, XentNodeId node, FluxWireItems const *wire) {
	flux_prop_comboitems(R->store, node, wire->items, wire->count);
	flux_prop_comboselected(R->store, node, stored_selected(R, control));
}

static void looping_items(FluxHostState *R, XtkCtrl control, XentNodeId node, FluxWireItems const *wire) {
	flux_looping_setitems(R->store, node, wire->items, wire->count);
	flux_looping_setselected(R->store, node, stored_selected(R, control));
}

static void suggest_items(FluxHostState *R, XtkCtrl control, XentNodeId node, FluxWireItems const *wire) {
	( void ) control;
	flux_suggest_setsuggestions(R->store, node, wire->items, wire->count);
}

static void breadcrumb_items(FluxHostState *R, XtkCtrl control, XentNodeId node, FluxWireItems const *wire) {
	( void ) control;
	flux_breadcrumb_setitems(R->store, node, wire->items, wire->count);
}

static void tabs_items(FluxHostState *R, XtkCtrl control, XentNodeId node, FluxWireItems const *wire) {
	( void ) control;
	if ((wire->count & 1) == 0) flux_tabs_setitems(R->store, node, wire->items, wire->count / 2);
}

static void selector_items(FluxHostState *R, XtkCtrl control, XentNodeId node, FluxWireItems const *wire) {
	if (wire->count % 3 != 0) return;
	int              count = wire->count / 3;
	XtkSelectorItem *items = count ? ( XtkSelectorItem * ) malloc(sizeof(*items) * ( size_t ) count) : NULL;
	if (count && !items) return;
	for (int i = 0; i < count; i++)
		items [i] = (XtkSelectorItem) {
		  .icon     = wire->items [i * 3],
		  .text     = wire->items [i * 3 + 1],
		  .disabled = wire->items [i * 3 + 2][0] == '1',
		};
	flux_selector_setitems(R->store, node, items, count, stored_selected(R, control));
	free(items);
}

static void segmented_items(FluxHostState *R, XtkCtrl control, XentNodeId node, FluxWireItems const *wire) {
	if (wire->count % 4 != 0) return;
	int               count = wire->count / 4;
	XtkSegmentedItem *items = count ? ( XtkSegmentedItem * ) malloc(sizeof(*items) * ( size_t ) count) : NULL;
	if (count && !items) return;
	for (int i = 0; i < count; i++)
		items [i] = (XtkSegmentedItem) {
		  .icon     = wire->items [i * 4],
		  .text     = wire->items [i * 4 + 1],
		  .tip      = wire->items [i * 4 + 2],
		  .disabled = wire->items [i * 4 + 3][0] == '1',
		};
	flux_segmented_setitems(R->store, node, items, count, stored_selected(R, control));
	free(items);
}

WIRE_ITEMS(combo_items_prop, combo_items)
WIRE_ITEMS(looping_items_prop, looping_items)
WIRE_ITEMS(suggest_items_prop, suggest_items)
WIRE_ITEMS(breadcrumb_items_prop, breadcrumb_items)
WIRE_ITEMS(tabs_items_prop, tabs_items)
WIRE_ITEMS(selector_items_prop, selector_items)
WIRE_ITEMS(segmented_items_prop, segmented_items)

SETTER(combo_text, flux_prop_combotext, str_or_empty(v))
SETTER(combo_placeholder, flux_prop_comboplaceholder, str_or_empty(v))
SETTER(combo_editable, flux_prop_comboeditable, v->u.b)
SETTER(combo_selected, flux_prop_comboselected, v->u.i32)
SETTER(combo_open, flux_prop_comboopen, v->u.b)
SETTER(combo_max_dropdown, flux_prop_combomaxdropdown, v->u.f32)
SETTER(combo_text_search, flux_prop_combotextsearch, v->u.b)

FluxPropHandler const flux_props_combo [] = {
  ON(TEXT, STRING, combo_text),
  ON(PLACEHOLDER, STRING, combo_placeholder),
  ON(IS_EDITABLE, BOOL, combo_editable),
  ON(ITEMS, BYTES, combo_items_prop),
  ON(SELECTED_INDEX, I32, combo_selected),
  ON(OPEN, BOOL, combo_open),
  ON(MAX_DROPDOWN_HEIGHT, F32, combo_max_dropdown),
  ON(TEXT_SEARCH, BOOL, combo_text_search),
  ON(HEADER, STRING, field_header),
  ON(DESCRIPTION, STRING, field_desc),
  END,
};

SETTER(looping_enabled, flux_looping_setenabled, v->u.b)
SETTER(looping_selected, flux_looping_setselected, v->u.i32)
SETTER(looping_loop, flux_looping_setloop, v->u.b)
SETTER(looping_height, flux_looping_setitemheight, v->u.f32)
SETTER(looping_width, flux_looping_setitemwidth, v->u.f32)

FluxPropHandler const flux_props_looping [] = {
  ON(ENABLED, BOOL, looping_enabled),
  ON(ITEMS, BYTES, looping_items_prop),
  ON(SELECTED_INDEX, I32, looping_selected),
  ON(SHOULD_LOOP, BOOL, looping_loop),
  ON(ITEM_HEIGHT, F32, looping_height),
  ON(ITEM_WIDTH, F32, looping_width),
  END,
};

SETTER(suggest_content, flux_suggest_setcontent, str_or_empty(v))
SETTER(suggest_icon, flux_suggest_setqueryicon, str_or_empty(v))
SETTER(suggest_enabled, flux_suggest_setenabled, v->u.b)
SETTER(suggest_placeholder, flux_suggest_setplaceholder, str_or_empty(v))
SETTER(suggest_open, flux_suggest_setopen, v->u.b)
SETTER(suggest_max_list, flux_suggest_setmaxlist, v->u.f32)
SETTER(suggest_update_text, flux_suggest_setupdatetext, v->u.b)

FluxPropHandler const flux_props_suggest [] = {
  ON(TEXT, STRING, suggest_content),
  ON(ICON, STRING, suggest_icon),
  ON(ENABLED, BOOL, suggest_enabled),
  ON(PLACEHOLDER, STRING, suggest_placeholder),
  ON(ITEMS, BYTES, suggest_items_prop),
  ON(OPEN, BOOL, suggest_open),
  ON(MAX_SUGGESTION_HEIGHT, F32, suggest_max_list),
  ON(UPDATE_TEXT_ON_SELECT, BOOL, suggest_update_text),
  ON(HEADER, STRING, field_header),
  ON(DESCRIPTION, STRING, field_desc),
  END,
};

SETTER(breadcrumb_disabled, flux_breadcrumb_setdisabled, !v->u.b)

FluxPropHandler const flux_props_breadcrumb [] = {
  ON(ENABLED, BOOL, breadcrumb_disabled),
  ON(ITEMS, BYTES, breadcrumb_items_prop),
  END,
};

SETTER(tabs_select, flux_tabs_select, v->u.i32)
SETTER(tabs_add_visible, flux_tabs_setaddvisible, v->u.b)
SETTER(tabs_width_mode, flux_tabs_setwidthmode, ( int ) v->u.u32)
SETTER(tabs_close_overlay, flux_tabs_setcloseoverlay, ( int ) v->u.u32)

HANDLER(tabs_closable) {
	( void ) control;
	flux_tabs_setclosable(R->store, node, v->u.bytes.data, v->u.bytes.len);
	return true;
}

SETTER(tabs_can_reorder, flux_tabs_setcanreorder, v->u.b)

FluxPropHandler const flux_props_tabs [] = {
  ON(ITEMS, BYTES, tabs_items_prop),
  ON(SELECTED_INDEX, I32, tabs_select),
  ON(ADD_VISIBLE, BOOL, tabs_add_visible),
  ON(TAB_WIDTH_MODE, ENUM, tabs_width_mode),
  ON(CLOSE_OVERLAY_MODE, ENUM, tabs_close_overlay),
  ON(TAB_NOT_CLOSABLE, BYTES, tabs_closable),
  ON(CAN_REORDER, BOOL, tabs_can_reorder),
  END,
};

SETTER(selector_selected, flux_selector_setselected, v->u.i32)

FluxPropHandler const flux_props_selector [] = {
  ON(ITEMS, BYTES, selector_items_prop),
  ON(SELECTED_INDEX, I32, selector_selected),
  END,
};

SETTER(segmented_selected, flux_segmented_setselected, v->u.i32)
SETTER(segmented_mode, flux_segmented_setselmode, ( XtkListSelMode ) v->u.u32)
SETTER(segmented_style, flux_segmented_setstyle, ( XtkSegmentedStyle ) v->u.u32)
SETTER(segmented_dir, flux_segmented_setvertical, v->u.u32 == XTK_STACK_COLUMN)
SETTER(segmented_enabled, flux_segmented_setenabled, v->u.b)

HANDLER(segmented_ranges) {
	( void ) control;
	return flux_segmented_setselranges(R->store, node, v->u.bytes.data, v->u.bytes.len);
}

FluxPropHandler const flux_props_segmented [] = {
  ON(ITEMS, BYTES, segmented_items_prop),
  ON(SELECTED_INDEX, I32, segmented_selected),
  ON(SELECTED_RANGES, BYTES, segmented_ranges),
  ON(SELECTION_MODE, ENUM, segmented_mode),
  ON(SEGMENTED_STYLE, ENUM, segmented_style),
  ON(ORIENTATION, ENUM, segmented_dir),
  ON(ENABLED, BOOL, segmented_enabled),
  END,
};

#define SETTINGS_TEXT(name, kind)                                     \
	HANDLER(name) {                                                   \
		( void ) control;                                             \
		flux_settings_setpart(R->store, node, kind, str_or_empty(v)); \
		return true;                                                  \
	}

SETTINGS_TEXT(settings_title, FLUX_SETTINGS_TITLE)
SETTINGS_TEXT(settings_desc, FLUX_SETTINGS_DESCRIPTION)
SETTINGS_TEXT(settings_icon, FLUX_SETTINGS_ICON)
SETTINGS_TEXT(settings_action, FLUX_SETTINGS_ACTION)
SETTER(settings_enabled, flux_settings_enable, v->u.b)
SETTER(settings_clickable, flux_settingscard_setclickable, v->u.b)
SETTER(settings_action_visible, flux_settingscard_setaction, v->u.b)
SETTER(settings_action_tip, flux_settingscard_settip, str_or_empty(v))
SETTER(settings_align, flux_settingscard_setalign, ( XtkSettingsAlign ) v->u.u32)

HANDLER(settings_wrap) {
	( void ) control;
	flux_settings_setwrap(R->store, node, v->u.f32, false);
	return true;
}

HANDLER(settings_wrap_no_icon) {
	( void ) control;
	flux_settings_setwrap(R->store, node, v->u.f32, true);
	return true;
}

FluxPropHandler const flux_props_settingscard [] = {
  ON(TEXT, STRING, settings_title),
  ON(DESCRIPTION, STRING, settings_desc),
  ON(ICON, STRING, settings_icon),
  ON(ENABLED, BOOL, settings_enabled),
  ON(CLICK_ENABLED, BOOL, settings_clickable),
  ON(ACTION_ICON, STRING, settings_action),
  ON(ACTION_TOOLTIP, STRING, settings_action_tip),
  ON(ACTION_VISIBLE, BOOL, settings_action_visible),
  ON(CONTENT_ALIGN, ENUM, settings_align),
  ON(WRAP_THRESHOLD, F32, settings_wrap),
  ON(WRAP_NO_ICON_THRESHOLD, F32, settings_wrap_no_icon),
  END,
};

HANDLER(tree_items) {
	XtkTreeModelView model;
	if (!xtk_treemodel_open(v->u.bytes.data, v->u.bytes.len, &model) || !flux_tree_setmodel(R->store, node, &model))
		return true;
	int flat = stored_selected(R, control);
	flux_tree_setselected(R->store, node, flat < 0 ? -1 : flux_tree_flatnode(R->store, node, flat), true);
	return true;
}

HANDLER(tree_height) {
	( void ) control;
	FluxTreeViewState *td = component(R, node);
	if (td) td->row_height = v->u.f32 > 0.0f ? v->u.f32 : FLUX_TREE_ROW_H;
	return true;
}

HANDLER(tree_selected) {
	( void ) control;
	int selected = v->u.i32 < 0 ? -1 : flux_tree_flatnode(R->store, node, v->u.i32);
	flux_tree_setselected(R->store, node, selected, true);
	return true;
}

SETTER(tree_mode, flux_tree_setmode, ( XtkTreeSelMode ) v->u.u32)
SETTER(tree_cells, flux_tree_setcells, v->u.i32)
SETTER(tree_first, flux_tree_setrealizedfirst, v->u.i32)
SETTER(tree_contentw, flux_tree_setcontentw, v->u.f32)

HANDLER(tree_expanded_glyph) {
	( void ) control;
	flux_tree_setglyph(R->store, node, str_or_empty(v), true);
	return true;
}

HANDLER(tree_collapsed_glyph) {
	( void ) control;
	flux_tree_setglyph(R->store, node, str_or_empty(v), false);
	return true;
}

HANDLER(tree_scroll_x) {
	( void ) control;
	flux_tree_setscroll(R->store, node, v->u.f32, NAN);
	return true;
}

HANDLER(tree_scroll_y) {
	( void ) control;
	flux_tree_setscroll(R->store, node, NAN, v->u.f32);
	return true;
}

FluxPropHandler const flux_props_tree [] = {
  ON(ITEMS, BYTES, tree_items),
  ON(ITEM_COUNT, I32, prop_none),
  ON(ITEM_HEIGHT, F32, tree_height),
  ON(SELECTED_INDEX, I32, tree_selected),
  ON(SELECTION_MODE, ENUM, tree_mode),
  ON(COLUMN_COUNT, I32, tree_cells),
  ON(REALIZED_FIRST, I32, tree_first),
  ON(CONTENT_WIDTH, F32, tree_contentw),
  ON(EXPANDED_GLYPH, STRING, tree_expanded_glyph),
  ON(COLLAPSED_GLYPH, STRING, tree_collapsed_glyph),
  ON(SCROLL_X, F32, tree_scroll_x),
  ON(SCROLL_Y, F32, tree_scroll_y),
  END,
};

HANDLER(treeitem_text) {
	( void ) control;
	xent_settext(R->ctx, node, str_or_empty(v));
	return true;
}

HANDLER(treeitem_expanded) {
	( void ) control;
	xent_sem_setexpanded(R->ctx, node, v->u.b);
	return true;
}

FluxPropHandler const flux_props_treeitem [] = {
  ON(TEXT, STRING, treeitem_text),
  ON(EXPANDED, BOOL, treeitem_expanded),
  END,
};

SETTER(radiogroup_enabled, flux_radiogroup_setenabled, v->u.b)
SETTER(radiogroup_selected, flux_radiogroup_setselected, v->u.i32)

HANDLER(radiogroup_columns) {
	( void ) control;
	FluxRadioButtonsState *g = component(R, node);
	if (g) g->columns = v->u.i32 > 0 ? v->u.i32 : 1;
	return true;
}

FluxPropHandler const flux_props_radiogroup [] = {
  ON(ENABLED, BOOL, radiogroup_enabled),
  ON(SELECTED_INDEX, I32, radiogroup_selected),
  ON(COLUMN_COUNT, I32, radiogroup_columns),
  END,
};

static void badge_config(FluxHostState *R, XtkCtrl control, XentNodeId node) {
	flux_badge_configure(
	  R->store, node, ( FluxInfoBadgeMode ) stored_enum(R, control, XTK_PROP_BADGE_MODE),
	  stored_i32(R, control, XTK_PROP_BADGE_VALUE), stored_string(R, control, XTK_PROP_ICON)
	);
}

CONFIG(badge_config_prop, badge_config)

FluxPropHandler const flux_props_badge [] = {
  ON(ICON, STRING, badge_config_prop),
  ON(BADGE_MODE, ENUM, badge_config_prop),
  ON(BADGE_VALUE, I32, badge_config_prop),
  END,
};

SETTER(expander_width, flux_prop_expanderwidth, v->u.f32)
SETTER(expander_header, flux_prop_expanderheader, str_or_empty(v))
SETTER(expander_content_height, flux_prop_expandercontentheight, v->u.f32)
SETTER(expander_direction, flux_prop_expanderdirection, v->u.u32)

HANDLER(expander_expanded) {
	( void ) control;
	flux_prop_expanderexpanded(R->store, node, R->ctx, v->u.b);
	return true;
}

FluxPropHandler const flux_props_expander [] = {
  ON(WIDTH, F32, expander_width),
  ON(TEXT, STRING, expander_header),
  ON(EXPANDED, BOOL, expander_expanded),
  ON(CONTENT_HEIGHT, F32, expander_content_height),
  ON(EXPAND_DIRECTION, ENUM, expander_direction),
  END,
};

FluxPropHandler const flux_props_settingsexpander [] = {
  ON(TEXT, STRING, settings_title),
  ON(DESCRIPTION, STRING, settings_desc),
  ON(ICON, STRING, settings_icon),
  ON(ENABLED, BOOL, settings_enabled),
  ON(EXPANDED, BOOL, expander_expanded),
  ON(WRAP_THRESHOLD, F32, settings_wrap),
  ON(WRAP_NO_ICON_THRESHOLD, F32, settings_wrap_no_icon),
  END,
};

SETTER(infobar_title, flux_prop_infobartitle, str_or_empty(v))
SETTER(infobar_message, flux_prop_infobarmessage, str_or_empty(v))
SETTER(infobar_severity, flux_prop_infobarseverity, ( FluxInfoBarSeverity ) v->u.u32)
SETTER(infobar_closable, flux_prop_infobarclosable, v->u.b)
SETTER(infobar_open, flux_prop_infobaropen, v->u.b)
SETTER(infobar_icon, flux_infobar_seticon, str_or_empty(v))
SETTER(infobar_icon_visible, flux_infobar_seticonvisible, v->u.b)
SETTER(infobar_action, flux_infobar_setaction, str_or_empty(v))

FluxPropHandler const flux_props_infobar [] = {
  ON(TEXT, STRING, infobar_title),
  ON(MESSAGE, STRING, infobar_message),
  ON(SEVERITY, ENUM, infobar_severity),
  ON(CLOSABLE, BOOL, infobar_closable),
  ON(OPEN, BOOL, infobar_open),
  ON(ICON, STRING, infobar_icon),
  ON(ICON_VISIBLE, BOOL, infobar_icon_visible),
  ON(ACTION_TEXT, STRING, infobar_action),
  END,
};

static void dialog_config(FluxHostState *R, XtkCtrl control, XentNodeId node) {
	float width   = stored_f32(R, control, XTK_PROP_WIDTH);
	float content = stored_f32(R, control, XTK_PROP_CONTENT_HEIGHT);
	flux_dialog_configure(
	  R->store, node, stored_string(R, control, XTK_PROP_TEXT), stored_string(R, control, XTK_PROP_PRIMARY_TEXT),
	  stored_string(R, control, XTK_PROP_SECONDARY_TEXT), stored_string(R, control, XTK_PROP_CLOSE_TEXT),
	  width > 0.0f ? width : 0.0f, content > 0.0f ? content : 0.0f
	);
}

CONFIG(dialog_config_prop, dialog_config)
SETTER(dialog_open, flux_dialog_synchost, v->u.b)
SETTER(dialog_default_button, flux_dialog_setdefaultbutton, ( XtkDialogButton ) v->u.u32)
SETTER(dialog_full_size, flux_dialog_setfullsize, v->u.b)
SETTER(dialog_closable, flux_dialog_setclosable, v->u.b)
SETTER(dialog_defer_close, flux_dialog_setdeferclose, v->u.b)

HANDLER(dialog_primary_enabled) {
	( void ) control;
	flux_dialog_setbuttonenabled(R->store, node, 0, v->u.b);
	return true;
}

HANDLER(dialog_secondary_enabled) {
	( void ) control;
	flux_dialog_setbuttonenabled(R->store, node, 1, v->u.b);
	return true;
}

FluxPropHandler const flux_props_dialog [] = {
  ON(WIDTH, F32, dialog_config_prop),
  ON(TEXT, STRING, dialog_config_prop),
  ON(CONTENT_HEIGHT, F32, dialog_config_prop),
  ON(PRIMARY_TEXT, STRING, dialog_config_prop),
  ON(SECONDARY_TEXT, STRING, dialog_config_prop),
  ON(CLOSE_TEXT, STRING, dialog_config_prop),
  ON(DIALOG_DEFAULT_BUTTON, ENUM, dialog_default_button),
  ON(PRIMARY_ENABLED, BOOL, dialog_primary_enabled),
  ON(SECONDARY_ENABLED, BOOL, dialog_secondary_enabled),
  ON(FULL_SIZE, BOOL, dialog_full_size),
  ON(CLOSABLE, BOOL, dialog_closable),
  ON(DEFER_CLOSE, BOOL, dialog_defer_close),
  ON(OPEN, BOOL, dialog_open),
  END,
};

static void teachtip_config(FluxHostState *R, XtkCtrl control, XentNodeId node) {
	flux_teachtip_configure(
	  R->store, node, stored_string(R, control, XTK_PROP_ICON), stored_string(R, control, XTK_PROP_ACTION_TEXT),
	  stored_bool(R, control, XTK_PROP_ACTION_ACCENT), stored_string(R, control, XTK_PROP_CLOSE_TEXT),
	  stored_bool(R, control, XTK_PROP_LIGHT_DISMISS), ( int ) stored_enum(R, control, XTK_PROP_TAIL_VISIBILITY),
	  stored_f32(R, control, XTK_PROP_PLACEMENT_MARGIN)
	);
}

CONFIG(teachtip_config_prop, teachtip_config)

HANDLER(teachtip_text) {
	flux_teachtip_settexts(R->store, node, str_or_empty(v), stored_string(R, control, XTK_PROP_SUBTITLE));
	return true;
}

HANDLER(teachtip_subtitle) {
	flux_teachtip_settexts(R->store, node, stored_string(R, control, XTK_PROP_TEXT), str_or_empty(v));
	return true;
}

HANDLER(teachtip_open) {
	( void ) control;
	if (v->u.b) flux_teachtip_show(R->store, node);
	else flux_teachtip_hide(R->store, node);
	return true;
}

HANDLER(teachtip_untargeted) {
	( void ) control;
	flux_teachtip_settarget(R->store, node, v->u.b ? XENT_NODE_INVALID : xent_node_parent(R->ctx, node));
	return true;
}

SETTER(teachtip_placement, flux_teachtip_setplacement, ( FluxTeachingTipPlacement ) v->u.u32)
SETTER(teachtip_target_id, flux_teachtip_settargetid, str_or_empty(v))
SETTER(teachtip_constrain, flux_teachtip_setconstrain, v->u.b)
SETTER(teachtip_hero_placement, flux_teachtip_setheroplacement, v->u.u32)

FluxPropHandler const flux_props_teachtip [] = {
  ON(TEXT, STRING, teachtip_text),
  ON(SUBTITLE, STRING, teachtip_subtitle),
  ON(ICON, STRING, teachtip_config_prop),
  ON(CLOSE_TEXT, STRING, teachtip_config_prop),
  ON(ACTION_TEXT, STRING, teachtip_config_prop),
  ON(TAIL_VISIBILITY, ENUM, teachtip_config_prop),
  ON(ACTION_ACCENT, BOOL, teachtip_config_prop),
  ON(LIGHT_DISMISS, BOOL, teachtip_config_prop),
  ON(PLACEMENT_MARGIN, F32, teachtip_config_prop),
  ON(OPEN, BOOL, teachtip_open),
  ON(PLACEMENT, ENUM, teachtip_placement),
  ON(UNTARGETED, BOOL, teachtip_untargeted),
  ON(TARGET_ID, STRING, teachtip_target_id),
  ON(CONSTRAIN_TO_ROOT, BOOL, teachtip_constrain),
  ON(HERO_PLACEMENT, ENUM, teachtip_hero_placement),
  END,
};

SETTER(menufly_text, flux_host_menuflysettext, str_or_empty(v))
SETTER(menufly_placement, flux_host_menuflysetplacement, v->u.u32)
SETTER(menufly_show_mode, flux_host_menuflysetshowmode, v->u.u32)
SETTER(menufly_overlay, flux_host_menuflysetoverlay, v->u.u32)
SETTER(menufly_open_anim, flux_host_menuflysetopenanim, v->u.b)
SETTER(menufly_open, flux_host_menuflysetopen, v->u.b)

FluxPropHandler const flux_props_menufly [] = {
  ON(TEXT, STRING, menufly_text),
  ON(PLACEMENT, ENUM, menufly_placement),
  ON(SHOW_MODE, ENUM, menufly_show_mode),
  ON(OVERLAY_MODE, ENUM, menufly_overlay),
  ON(OPEN_CLOSE_ANIM, BOOL, menufly_open_anim),
  ON(OPEN, BOOL, menufly_open),
  END,
};

SETTER(menuitem_text, flux_host_menuitemsettext, str_or_empty(v))
SETTER(menuitem_icon, flux_host_menuitemseticon, str_or_empty(v))
SETTER(menuitem_enabled, flux_host_menuitemsetenabled, v->u.b)
SETTER(menuitem_kind, flux_host_menuitemsetkind, v->u.u32)
SETTER(menuitem_checked, flux_host_menuitemsetchecked, v->u.b)
SETTER(menuitem_group, flux_host_menuitemsetgroup, str_or_empty(v))
SETTER(menuitem_accel, flux_host_menuitemsetaccel, str_or_empty(v))

FluxPropHandler const flux_props_menuitem [] = {
  ON(TEXT, STRING, menuitem_text),
  ON(ICON, STRING, menuitem_icon),
  ON(ENABLED, BOOL, menuitem_enabled),
  ON(MENU_ITEM_KIND, ENUM, menuitem_kind),
  ON(CHECKED, BOOL, menuitem_checked),
  ON(GROUP_NAME, STRING, menuitem_group),
  ON(ACCELERATOR_TEXT, STRING, menuitem_accel),
  END,
};

SETTER(flyout_open, flux_host_flyoutsetopen, v->u.b)
SETTER(flyout_enabled, flux_host_flyoutsetenabled, v->u.b)
SETTER(flyout_placement, flux_host_flyoutsetplacement, v->u.u32)
SETTER(flyout_show_mode, flux_host_flyoutsetshowmode, v->u.u32)
SETTER(flyout_overlay, flux_host_flyoutsetoverlay, v->u.u32)
SETTER(flyout_open_anim, flux_host_flyoutsetopenanim, v->u.b)
SETTER(flyout_target_id, flux_host_flyoutsettargetid, str_or_empty(v))

HANDLER(flyout_offset) {
	( void ) v;
	flux_host_flyoutsetoffset(
	  R->store, node, stored_f32(R, control, XTK_PROP_OFFSET_X), stored_f32(R, control, XTK_PROP_OFFSET_Y)
	);
	return true;
}

FluxPropHandler const flux_props_flyout [] = {
  ON(OPEN, BOOL, flyout_open),
  ON(ENABLED, BOOL, flyout_enabled),
  ON(PLACEMENT, ENUM, flyout_placement),
  ON(SHOW_MODE, ENUM, flyout_show_mode),
  ON(OVERLAY_MODE, ENUM, flyout_overlay),
  ON(OPEN_CLOSE_ANIM, BOOL, flyout_open_anim),
  ON(OFFSET_X, F32, flyout_offset),
  ON(OFFSET_Y, F32, flyout_offset),
  ON(TARGET_ID, STRING, flyout_target_id),
  END,
};

SETTER(tooltip_text, flux_host_tooltipsettext, str_or_empty(v))
SETTER(tooltip_enabled, flux_host_tooltipsetenabled, v->u.b)
SETTER(tooltip_placement, flux_host_tooltipsetplacement, v->u.u32)
SETTER(tooltip_target_id, flux_host_tooltipsettargetid, str_or_empty(v))

HANDLER(tooltip_offset) {
	( void ) v;
	flux_host_tooltipsetoffset(
	  R->store, node, stored_f32(R, control, XTK_PROP_OFFSET_X), stored_f32(R, control, XTK_PROP_OFFSET_Y)
	);
	return true;
}

FluxPropHandler const flux_props_tooltip [] = {
  ON(TEXT, STRING, tooltip_text),
  ON(ENABLED, BOOL, tooltip_enabled),
  ON(PLACEMENT, ENUM, tooltip_placement),
  ON(OFFSET_X, F32, tooltip_offset),
  ON(OFFSET_Y, F32, tooltip_offset),
  ON(TARGET_ID, STRING, tooltip_target_id),
  END,
};

static int nav_append(FluxHostState *R, XentNodeId node, XtkNavModelItemView const *item) {
	switch (item->kind) {
	case XTK_NAV_ITEM          : return flux_nav_additem(R->store, node, item->icon, item->label);
	case XTK_NAV_HEADER        : return flux_nav_addheader(R->store, node, item->label);
	case XTK_NAV_SEPARATOR     : return flux_nav_addseparator(R->store, node);
	case XTK_NAV_FOOTER        : return flux_nav_addfooter(R->store, node, item->icon, item->label);
	case XTK_NAV_CHILD         : return flux_nav_addchild(R->store, node, item->parent, item->icon, item->label);
	case XTK_NAV_FOOTER_HEADER : return flux_nav_addfooterheader(R->store, node, item->label);
	default                    : return -1;
	}
}

static bool nav_load(FluxHostState *R, XentNodeId node, XtkNavModelView const *model) {
	if (!flux_nav_resetitems(R->store, node, model->count)) return false;
	if (!flux_nav_setchrome(R->store, node, model->flags, model->app_title)) return false;
	for (uint32_t i = 0; i < model->count; i++) {
		XtkNavModelItemView item;
		int                 idx = xtk_navmodel_item(model, i, &item) ? nav_append(R, node, &item) : -1;
		if (idx < 0) return false;
		flux_nav_setitemmeta(
		  R->store, node, idx, (item.flags & XTK_NAV_ITEM_UNREALIZED) != 0u, (item.flags & XTK_NAV_ITEM_EXPANDED) != 0u,
		  (item.flags & XTK_NAV_ITEM_HAS_BADGE) != 0u, ( uint8_t ) item.badge_mode, item.badge_value, item.badge_icon
		);
	}
	flux_nav_finishload(R->store, node);
	return true;
}

HANDLER(nav_model) {
	XtkNavModelView model;
	if (xtk_navmodel_open(v->u.bytes.data, v->u.bytes.len, &model) && nav_load(R, node, &model))
		flux_nav_setselected(R->store, node, stored_selected(R, control));
	return true;
}

SETTER(nav_selected, flux_nav_setselected, v->u.i32)
SETTER(nav_display, flux_nav_setpanemode, ( int ) v->u.u32)
SETTER(nav_settings, flux_nav_setsettingsvisible, v->u.b)
SETTER(nav_always_show_header, flux_nav_setalwaysshowheader, v->u.b)
SETTER(nav_back_button, flux_nav_setbackbutton, v->u.u32)
SETTER(nav_back_enabled, flux_nav_setbackenabled, v->u.b)
SETTER(nav_show_toggle, flux_nav_setshowpanetoggle, v->u.b)
SETTER(nav_open_len, flux_nav_setopenpanelength, v->u.f32)
SETTER(nav_compact_len, flux_nav_setcompactpanelength, v->u.f32)
SETTER(nav_compact_thresh, flux_nav_setcompactthreshold, v->u.f32)
SETTER(nav_expanded_thresh, flux_nav_setexpandedthreshold, v->u.f32)
SETTER(nav_follow_focus, flux_nav_setfollowfocus, v->u.b)

HANDLER(nav_title) {
	( void ) control;
	flux_nav_setpanetitle(R->store, node, str_or_empty(v));
	return true;
}

HANDLER(navslot_slot) {
	( void ) control;
	FluxNodeRec *nd = flux_store_find(R->store, node);
	if (!nd) return false;
	nd->nav_slot = v->u.u32 <= XTK_SETTINGS_SLOT_ITEMS_FOOTER ? ( uint8_t ) v->u.u32 : XTK_NAV_SLOT_CONTENT;
	if (nd->component_type == FLUX_CONTROL_NAV_SLOT) {
		bool stretch = flux_nav_slotstretch(nd->nav_slot);
		xent_setfit(R->ctx, node, !stretch, true);
		xent_setself(R->ctx, node, stretch ? XENT_FLEX_ALIGN_STRETCH : XENT_FLEX_ALIGN_START);
	}
	flux_nav_slotchanged(R->store, node);
	flux_teachtip_slotchanged(R->store, node);
	flux_settings_slotchanged(R->store, node);
	return true;
}

HANDLER(nav_width) {
	if (isnan(v->u.f32)) return xent_setwpct(R->ctx, node, 1.0f);
	return prop_width(R, control, node, v);
}

HANDLER(nav_height) {
	if (isnan(v->u.f32)) return xent_sethpct(R->ctx, node, 1.0f);
	return prop_height(R, control, node, v);
}

FluxPropHandler const flux_props_nav [] = {
  ON(WIDTH, F32, nav_width),
  ON(HEIGHT, F32, nav_height),
  ON(SELECTED_INDEX, I32, nav_selected),
  ON(NAV_MODEL, BYTES, nav_model),
  ON(DISPLAY_MODE, ENUM, nav_display),
  ON(SETTINGS_VISIBLE, BOOL, nav_settings),
  ON(PANE_TITLE, STRING, nav_title),
  ON(ALWAYS_SHOW_HEADER, BOOL, nav_always_show_header),
  ON(NAV_BACK_BUTTON, ENUM, nav_back_button),
  ON(NAV_BACK_ENABLED, BOOL, nav_back_enabled),
  ON(SHOW_PANE_TOGGLE, BOOL, nav_show_toggle),
  ON(OPEN_PANE_LENGTH, F32, nav_open_len),
  ON(COMPACT_PANE_LENGTH, F32, nav_compact_len),
  ON(COMPACT_THRESHOLD, F32, nav_compact_thresh),
  ON(EXPANDED_THRESHOLD, F32, nav_expanded_thresh),
  ON(SELECTION_FOLLOWS_FOCUS, BOOL, nav_follow_focus),
  END,
};

FluxPropHandler const flux_props_navslot [] = {
  ON(NAV_SLOT, ENUM, navslot_slot),
  END,
};

SETTER(flip_vertical, flux_flip_setvertical, v->u.u32 == XTK_STACK_COLUMN)
SETTER(flip_select, flux_flip_select, v->u.i32)

FluxPropHandler const flux_props_flip [] = {
  ON(ORIENTATION, ENUM, flip_vertical),
  ON(SELECTED_INDEX, I32, flip_select),
  END,
};

SETTER(pips_vertical, flux_pips_setvertical, v->u.u32 == XTK_STACK_COLUMN)
SETTER(pips_count, flux_pips_setcount, v->u.i32)
SETTER(pips_selected, flux_pips_setselected, v->u.i32)
SETTER(pips_max_visible, flux_pips_setmaxvisible, v->u.i32)
SETTER(pips_nav_visibility, flux_pips_setnavvisibility, ( int ) v->u.u32)
SETTER(pips_prev_visibility, flux_pips_setprevvisibility, ( int ) v->u.u32)
SETTER(pips_next_visibility, flux_pips_setnextvisibility, ( int ) v->u.u32)
SETTER(pips_wrap, flux_pips_setwrap, ( int ) v->u.u32)

FluxPropHandler const flux_props_pips [] = {
  ON(ORIENTATION, ENUM, pips_vertical),
  ON(ITEM_COUNT, I32, pips_count),
  ON(SELECTED_INDEX, I32, pips_selected),
  ON(MAX_VISIBLE, I32, pips_max_visible),
  ON(NAV_VISIBILITY, ENUM, pips_nav_visibility),
  ON(PREV_VISIBILITY, ENUM, pips_prev_visibility),
  ON(NEXT_VISIBILITY, ENUM, pips_next_visibility),
  ON(WRAP_MODE, ENUM, pips_wrap),
  END,
};

static void rating_behavior(FluxHostState *R, XtkCtrl control, XentNodeId node) {
	flux_rating_setbehavior(
	  R->store, node, stored_f64(R, control, XTK_PROP_PLACEHOLDER_F64, -1.0),
	  stored_i32(R, control, XTK_PROP_INITIAL_VALUE), stored_bool(R, control, XTK_PROP_CLEAR_ENABLED)
	);
}

CONFIG(rating_behavior_prop, rating_behavior)
SETTER(rating_caption, flux_rating_setcaption, str_or_empty(v))
SETTER(rating_value, flux_rating_setvalue, v->u.f64)
SETTER(rating_max, flux_rating_setmax, ( int ) v->u.f64)
SETTER(rating_readonly, flux_rating_setreadonly, v->u.b)

#define RATING_ICON(name, icon)                                                                           \
	HANDLER(rating_##name##glyph) {                                                                       \
		( void ) control;                                                                                 \
		flux_rating_setglyph(R->store, node, str_or_empty(v), icon);                                      \
		return true;                                                                                      \
	}                                                                                                     \
	HANDLER(rating_##name##image) {                                                                       \
		( void ) control;                                                                                 \
		flux_rating_setimage(R->store, node, flux_resource_path(( XentResourceId ) v->u.resource), icon); \
		return true;                                                                                      \
	}

RATING_ICON(, FLUX_RATING_SET)
RATING_ICON(unset_, FLUX_RATING_UNSET)
RATING_ICON(placeholder_, FLUX_RATING_PLACEHOLDER)
RATING_ICON(hover_, FLUX_RATING_HOVER)
RATING_ICON(hover_placeholder_, FLUX_RATING_HOVER_PLACEHOLDER)
RATING_ICON(disabled_, FLUX_RATING_DISABLED)
#undef RATING_ICON

FluxPropHandler const flux_props_rating [] = {
  ON(TEXT, STRING, rating_caption),
  ON(VALUE_F64, F64, rating_value),
  ON(MAX_F64, F64, rating_max),
  ON(READ_ONLY, BOOL, rating_readonly),
  ON(CLEAR_ENABLED, BOOL, rating_behavior_prop),
  ON(PLACEHOLDER_F64, F64, rating_behavior_prop),
  ON(INITIAL_VALUE, I32, rating_behavior_prop),
  ON(RATING_GLYPH, STRING, rating_glyph),
  ON(RATING_UNSET_GLYPH, STRING, rating_unset_glyph),
  ON(RATING_IMAGE, RESOURCE, rating_image),
  ON(RATING_UNSET_IMAGE, RESOURCE, rating_unset_image),
  ON(RATING_PLACEHOLDER_GLYPH, STRING, rating_placeholder_glyph),
  ON(RATING_PLACEHOLDER_IMAGE, RESOURCE, rating_placeholder_image),
  ON(RATING_HOVER_GLYPH, STRING, rating_hover_glyph),
  ON(RATING_HOVER_IMAGE, RESOURCE, rating_hover_image),
  ON(RATING_HOVER_PLACEHOLDER_GLYPH, STRING, rating_hover_placeholder_glyph),
  ON(RATING_HOVER_PLACEHOLDER_IMAGE, RESOURCE, rating_hover_placeholder_image),
  ON(RATING_DISABLED_GLYPH, STRING, rating_disabled_glyph),
  ON(RATING_DISABLED_IMAGE, RESOURCE, rating_disabled_image),
  END,
};

SETTER(refresh_direction, flux_refresh_setdirection, ( FluxPullDirection ) v->u.u32)
SETTER(refresh_visualizer, flux_refresh_setvisualizersize, v->u.f32)
SETTER(refresh_threshold, flux_refresh_setthresholdratio, v->u.f32)
SETTER(refresh_refreshing, flux_refresh_setrefreshing, v->u.b)

FluxPropHandler const flux_props_refresh [] = {
  ON(PULL_DIRECTION, ENUM, refresh_direction),
  ON(VISUALIZER_SIZE, F32, refresh_visualizer),
  ON(THRESHOLD_RATIO, F32, refresh_threshold),
  ON(REFRESHING, BOOL, refresh_refreshing),
  END,
};

HANDLER(avatar_diameter) {
	( void ) control;
	FluxPersonPictureState *d = component(R, node);
	if (!d) return false;
	d->diameter = v->u.f32;
	xent_setsize(R->ctx, node, (XentSize) {d->diameter, d->diameter});
	return true;
}

static void avatar_badge(FluxHostState *R, XtkCtrl control, XentNodeId node) {
	flux_avatar_setbadge(
	  R->store, node, stored_string(R, control, XTK_PROP_BADGE_GLYPH), stored_i32(R, control, XTK_PROP_BADGE_VALUE)
	);
}

CONFIG(avatar_badge_prop, avatar_badge)
SETTER(avatar_name, flux_avatar_setname, str_or_empty(v))
SETTER(avatar_image, flux_avatar_setimage, flux_resource_path(( XentResourceId ) v->u.resource))
SETTER(avatar_badge_image, flux_avatar_setbadgeimage, flux_resource_path(( XentResourceId ) v->u.resource))
SETTER(avatar_badge_text, flux_avatar_setbadgetext, str_or_empty(v))
SETTER(avatar_initials, flux_avatar_setinitials, str_or_empty(v))
SETTER(avatar_group, flux_avatar_setgroup, v->u.b)

FluxPropHandler const flux_props_avatar [] = {
  ON(WIDTH, F32, avatar_diameter),
  ON(HEIGHT, F32, avatar_diameter),
  ON(TEXT, STRING, avatar_name),
  ON(IMAGE_SOURCE, RESOURCE, avatar_image),
  ON(INITIALS, STRING, avatar_initials),
  ON(BADGE_GLYPH, STRING, avatar_badge_prop),
  ON(BADGE_VALUE, I32, avatar_badge_prop),
  ON(BADGE_IMAGE_SOURCE, RESOURCE, avatar_badge_image),
  ON(BADGE_TEXT, STRING, avatar_badge_text),
  ON(IS_GROUP, BOOL, avatar_group),
  END,
};

static void pager_config(FluxHostState *R, XtkCtrl control, XentNodeId node) {
	flux_pager_configure(
	  R->store, node, stored_i32(R, control, XTK_PROP_ITEM_COUNT), stored_i32(R, control, XTK_PROP_SELECTED_INDEX),
	  ( int ) stored_enum(R, control, XTK_PROP_DISPLAY_MODE)
	);
}

static void pager_buttons(FluxHostState *R, XtkCtrl control, XentNodeId node) {
	flux_pager_setbuttons(
	  R->store, node, ( int ) stored_enum(R, control, XTK_PROP_FIRST_BUTTON),
	  ( int ) stored_enum(R, control, XTK_PROP_PREVIOUS_BUTTON), ( int ) stored_enum(R, control, XTK_PROP_NEXT_BUTTON),
	  ( int ) stored_enum(R, control, XTK_PROP_LAST_BUTTON)
	);
}

static void pager_text(FluxHostState *R, XtkCtrl control, XentNodeId node) {
	flux_pager_settext(
	  R->store, node, stored_string(R, control, XTK_PROP_PREFIX), stored_string(R, control, XTK_PROP_SUFFIX)
	);
}

HANDLER(pager_count) {
	( void ) control;
	FluxPagerState *pd = component(R, node);
	if (pd) flux_pager_configure(R->store, node, v->u.i32, pd->selected, pd->display_mode);
	return true;
}

CONFIG(pager_config_prop, pager_config)
CONFIG(pager_buttons_prop, pager_buttons)
CONFIG(pager_text_prop, pager_text)
SETTER(pager_selected, flux_pager_setselected, v->u.i32)
SETTER(pager_ends, flux_pager_setends, v->u.b)

FluxPropHandler const flux_props_pager [] = {
  ON(ITEM_COUNT, I32, pager_count),
  ON(SELECTED_INDEX, I32, pager_selected),
  ON(DISPLAY_MODE, ENUM, pager_config_prop),
  ON(FIRST_BUTTON, ENUM, pager_buttons_prop),
  ON(PREVIOUS_BUTTON, ENUM, pager_buttons_prop),
  ON(NEXT_BUTTON, ENUM, pager_buttons_prop),
  ON(LAST_BUTTON, ENUM, pager_buttons_prop),
  ON(PREFIX, STRING, pager_text_prop),
  ON(SUFFIX, STRING, pager_text_prop),
  ON(HIDE_ENDS, BOOL, pager_ends),
  END,
};

static void splitview_config(FluxHostState *R, XtkCtrl control, XentNodeId node) {
	flux_splitview_configure(
	  R->store, node, ( int ) stored_enum(R, control, XTK_PROP_DISPLAY_MODE),
	  ( int ) stored_enum(R, control, XTK_PROP_PANE_PLACEMENT), stored_f32(R, control, XTK_PROP_OPEN_PANE_LENGTH),
	  stored_f32(R, control, XTK_PROP_COMPACT_PANE_LENGTH)
	);
}

CONFIG(splitview_config_prop, splitview_config)
SETTER(splitview_open, flux_splitview_setopen, v->u.b)
SETTER(splitview_overlay, flux_splitview_setoverlay, v->u.u32)

FluxPropHandler const flux_props_splitview [] = {
  ON(OPEN, BOOL, splitview_open),
  ON(DISPLAY_MODE, ENUM, splitview_config_prop),
  ON(PANE_PLACEMENT, ENUM, splitview_config_prop),
  ON(OPEN_PANE_LENGTH, F32, splitview_config_prop),
  ON(COMPACT_PANE_LENGTH, F32, splitview_config_prop),
  ON(OVERLAY_MODE, ENUM, splitview_overlay),
  END,
};

static void titlebar_back(FluxHostState *R, XtkCtrl control, XentNodeId node) {
	flux_titlebar_setback(
	  R->store, node, stored_bool(R, control, XTK_PROP_SHOW_BACK), stored_bool(R, control, XTK_PROP_BACK_DISABLED)
	);
}

HANDLER(titlebar_title) {
	( void ) control;
	FluxTitleBarState *d = component(R, node);
	flux_titlebar_settitle(R->store, node, str_or_empty(v), d ? d->subtitle : NULL);
	return true;
}

HANDLER(titlebar_subtitle) {
	( void ) control;
	FluxTitleBarState *d = component(R, node);
	flux_titlebar_settitle(R->store, node, d ? d->title : NULL, str_or_empty(v));
	return true;
}

CONFIG(titlebar_back_prop, titlebar_back)
SETTER(titlebar_icon, flux_titlebar_seticon, str_or_empty(v))
SETTER(titlebar_icon_image, flux_titlebar_seticonimage, flux_resource_path(( XentResourceId ) v->u.resource))
SETTER(titlebar_toggle, flux_titlebar_settoggle, v->u.b)
SETTER(titlebar_integrate, flux_titlebar_setwindowintegration, v->u.b)

FluxPropHandler const flux_props_titlebar [] = {
  ON(TEXT, STRING, titlebar_title),
  ON(SUBTITLE, STRING, titlebar_subtitle),
  ON(ICON, STRING, titlebar_icon),
  ON(IMAGE_SOURCE, RESOURCE, titlebar_icon_image),
  ON(CHECKED, BOOL, titlebar_toggle),
  ON(SHOW_PANE_TOGGLE, BOOL, titlebar_toggle),
  ON(SHOW_BACK, BOOL, titlebar_back_prop),
  ON(BACK_DISABLED, BOOL, titlebar_back_prop),
  ON(INTEGRATE_WINDOW, BOOL, titlebar_integrate),
  END,
};

HANDLER(scrollbar_orientation) {
	flux_scrollbar_setorientation(R->ctx, R->store, node, v->u.u32);
	if (flux_host_propfindc(R, control, XTK_PROP_WIDTH))
		xent_setw(R->ctx, node, stored_f32(R, control, XTK_PROP_WIDTH));
	if (flux_host_propfindc(R, control, XTK_PROP_HEIGHT))
		xent_seth(R->ctx, node, stored_f32(R, control, XTK_PROP_HEIGHT));
	return true;
}

SETTER(scrollbar_enabled, flux_scrollbar_setenabled, v->u.b)
SETTER(scrollbar_value, flux_scrollbar_setvalue, v->u.f64)
SETTER(scrollbar_max, flux_scrollbar_setmaximum, v->u.f64)
SETTER(scrollbar_min, flux_scrollbar_setminimum, v->u.f64)
SETTER(scrollbar_small, flux_scrollbar_setsmallchange, v->u.f32)
SETTER(scrollbar_large, flux_scrollbar_setlargechange, v->u.f32)
SETTER(scrollbar_viewport, flux_scrollbar_setviewport, v->u.f64)
SETTER(scrollbar_indicator, flux_scrollbar_setindicator, v->u.u32)

FluxPropHandler const flux_props_scrollbar [] = {
  ON(ORIENTATION, ENUM, scrollbar_orientation),
  ON(ENABLED, BOOL, scrollbar_enabled),
  ON(VALUE_F64, F64, scrollbar_value),
  ON(MAX_F64, F64, scrollbar_max),
  ON(MIN_F64, F64, scrollbar_min),
  ON(SMALL_CHANGE, F32, scrollbar_small),
  ON(LARGE_CHANGE, F32, scrollbar_large),
  ON(VIEWPORT_SIZE, F64, scrollbar_viewport),
  ON(INDICATOR_MODE, ENUM, scrollbar_indicator),
  END,
};

SETTER(picker_enabled, flux_picker_setenabled, v->u.b)
SETTER(picker_header, flux_picker_setheader, str_or_empty(v))
SETTER(datepicker_date, flux_datepicker_setdate, v->u.i32)
SETTER(datepicker_min_year, flux_datepicker_setminyear, v->u.i32)
SETTER(datepicker_max_year, flux_datepicker_setmaxyear, v->u.i32)
SETTER(datepicker_calendar, flux_datepicker_setcalendar, str_or_empty(v))
SETTER(timepicker_time, flux_timepicker_settime, v->u.i32)
SETTER(timepicker_clock, flux_timepicker_setclock, ( int ) v->u.u32)
SETTER(timepicker_step, flux_timepicker_setstep, v->u.i32)

HANDLER(datepicker_day_vis) {
	( void ) control;
	flux_datepicker_setvisible(R->store, node, 0, v->u.b);
	return true;
}

HANDLER(datepicker_month_vis) {
	( void ) control;
	flux_datepicker_setvisible(R->store, node, 1, v->u.b);
	return true;
}

HANDLER(datepicker_year_vis) {
	( void ) control;
	flux_datepicker_setvisible(R->store, node, 2, v->u.b);
	return true;
}

HANDLER(datepicker_day_fmt) {
	( void ) control;
	flux_datepicker_setformat(R->store, node, 0, str_or_empty(v));
	return true;
}

HANDLER(datepicker_month_fmt) {
	( void ) control;
	flux_datepicker_setformat(R->store, node, 1, str_or_empty(v));
	return true;
}

HANDLER(datepicker_year_fmt) {
	( void ) control;
	flux_datepicker_setformat(R->store, node, 2, str_or_empty(v));
	return true;
}

FluxPropHandler const flux_props_datepicker [] = {
  ON(ENABLED, BOOL, picker_enabled),
  ON(HEADER, STRING, picker_header),
  ON(DATE, I32, datepicker_date),
  ON(MIN_YEAR, I32, datepicker_min_year),
  ON(MAX_YEAR, I32, datepicker_max_year),
  ON(DAY_VISIBLE, BOOL, datepicker_day_vis),
  ON(MONTH_VISIBLE, BOOL, datepicker_month_vis),
  ON(YEAR_VISIBLE, BOOL, datepicker_year_vis),
  ON(DAY_FORMAT, STRING, datepicker_day_fmt),
  ON(MONTH_FORMAT, STRING, datepicker_month_fmt),
  ON(YEAR_FORMAT, STRING, datepicker_year_fmt),
  ON(CALENDAR_ID, STRING, datepicker_calendar),
  END,
};

FluxPropHandler const flux_props_timepicker [] = {
  ON(ENABLED, BOOL, picker_enabled),
  ON(HEADER, STRING, picker_header),
  ON(TIME, I32, timepicker_time),
  ON(CLOCK, ENUM, timepicker_clock),
  ON(MINUTE_INCREMENT, I32, timepicker_step),
  END,
};

#define FORWARD(name, fn, id)               \
	HANDLER(name) {                         \
		( void ) control;                   \
		( void ) fn(R->store, node, id, v); \
		return true;                        \
	}

FORWARD(calendar_mode, flux_calendar_set, XTK_PROP_SELECTION_MODE)
FORWARD(calendar_display, flux_calendar_set, XTK_PROP_DISPLAY_MODE)
FORWARD(calendar_date, flux_calendar_set, XTK_PROP_DATE)
FORWARD(calendar_min_date, flux_calendar_set, XTK_PROP_MIN_DATE)
FORWARD(calendar_max_date, flux_calendar_set, XTK_PROP_MAX_DATE)
FORWARD(calendar_first_day, flux_calendar_set, XTK_PROP_FIRST_DAY)
FORWARD(calendar_weeks, flux_calendar_set, XTK_PROP_WEEKS_IN_VIEW)
FORWARD(calendar_out_of_scope, flux_calendar_set, XTK_PROP_OUT_OF_SCOPE_ENABLED)
FORWARD(calendar_today_hl, flux_calendar_set, XTK_PROP_TODAY_HIGHLIGHTED)
FORWARD(calendar_group_label, flux_calendar_set, XTK_PROP_GROUP_LABEL_VISIBLE)
FORWARD(calendar_dow_format, flux_calendar_set, XTK_PROP_DAY_OF_WEEK_FORMAT)
FORWARD(calendar_sel_dates, flux_calendar_set, XTK_PROP_SELECTED_DATES)
FORWARD(calendar_blk_dates, flux_calendar_set, XTK_PROP_BLACKOUT_DATES)
FORWARD(calendar_densities, flux_calendar_set, XTK_PROP_DENSITY_BARS)

FluxPropHandler const flux_props_calendar [] = {
  ON(SELECTION_MODE, ENUM, calendar_mode),
  ON(DISPLAY_MODE, ENUM, calendar_display),
  ON(DATE, I32, calendar_date),
  ON(MIN_DATE, I32, calendar_min_date),
  ON(MAX_DATE, I32, calendar_max_date),
  ON(FIRST_DAY, I32, calendar_first_day),
  ON(WEEKS_IN_VIEW, I32, calendar_weeks),
  ON(OUT_OF_SCOPE_ENABLED, BOOL, calendar_out_of_scope),
  ON(TODAY_HIGHLIGHTED, BOOL, calendar_today_hl),
  ON(GROUP_LABEL_VISIBLE, BOOL, calendar_group_label),
  ON(DAY_OF_WEEK_FORMAT, STRING, calendar_dow_format),
  ON(SELECTED_DATES, BYTES, calendar_sel_dates),
  ON(BLACKOUT_DATES, BYTES, calendar_blk_dates),
  ON(DENSITY_BARS, BYTES, calendar_densities),
  END,
};

FORWARD(colorpicker_color, flux_colorpicker_set, XTK_PROP_COLOR)
FORWARD(colorpicker_prev_color, flux_colorpicker_set, XTK_PROP_PREV_COLOR)
FORWARD(colorpicker_has_prev, flux_colorpicker_set, XTK_PROP_HAS_PREV_COLOR)
FORWARD(colorpicker_alpha, flux_colorpicker_set, XTK_PROP_ALPHA_ENABLED)
FORWARD(colorpicker_more, flux_colorpicker_set, XTK_PROP_MORE_BUTTON_VISIBLE)
FORWARD(colorpicker_spectrum, flux_colorpicker_set, XTK_PROP_SPECTRUM)
FORWARD(colorpicker_shape, flux_colorpicker_set, XTK_PROP_SPECTRUM_SHAPE)
FORWARD(colorpicker_spec_vis, flux_colorpicker_set, XTK_PROP_SPECTRUM_VISIBLE)
FORWARD(colorpicker_prev_vis, flux_colorpicker_set, XTK_PROP_COLOR_PREVIEW_VISIBLE)
FORWARD(colorpicker_slider_vis, flux_colorpicker_set, XTK_PROP_COLOR_SLIDER_VISIBLE)
FORWARD(colorpicker_aslider_vis, flux_colorpicker_set, XTK_PROP_ALPHA_SLIDER_VISIBLE)
FORWARD(colorpicker_chan_vis, flux_colorpicker_set, XTK_PROP_CHANNEL_INPUT_VISIBLE)
FORWARD(colorpicker_ainput_vis, flux_colorpicker_set, XTK_PROP_ALPHA_INPUT_VISIBLE)
FORWARD(colorpicker_hex_vis, flux_colorpicker_set, XTK_PROP_HEX_INPUT_VISIBLE)
FORWARD(colorpicker_min_hue, flux_colorpicker_set, XTK_PROP_MIN_HUE)
FORWARD(colorpicker_max_hue, flux_colorpicker_set, XTK_PROP_MAX_HUE)
FORWARD(colorpicker_min_sat, flux_colorpicker_set, XTK_PROP_MIN_SATURATION)
FORWARD(colorpicker_max_sat, flux_colorpicker_set, XTK_PROP_MAX_SATURATION)
FORWARD(colorpicker_min_val, flux_colorpicker_set, XTK_PROP_MIN_VALUE)
FORWARD(colorpicker_max_val, flux_colorpicker_set, XTK_PROP_MAX_VALUE)

FluxPropHandler const flux_props_colorpicker [] = {
  ON(COLOR, COLOR, colorpicker_color),
  ON(PREV_COLOR, COLOR, colorpicker_prev_color),
  ON(HAS_PREV_COLOR, BOOL, colorpicker_has_prev),
  ON(ALPHA_ENABLED, BOOL, colorpicker_alpha),
  ON(MORE_BUTTON_VISIBLE, BOOL, colorpicker_more),
  ON(SPECTRUM, ENUM, colorpicker_spectrum),
  ON(SPECTRUM_SHAPE, ENUM, colorpicker_shape),
  ON(SPECTRUM_VISIBLE, BOOL, colorpicker_spec_vis),
  ON(COLOR_PREVIEW_VISIBLE, BOOL, colorpicker_prev_vis),
  ON(COLOR_SLIDER_VISIBLE, BOOL, colorpicker_slider_vis),
  ON(ALPHA_SLIDER_VISIBLE, BOOL, colorpicker_aslider_vis),
  ON(CHANNEL_INPUT_VISIBLE, BOOL, colorpicker_chan_vis),
  ON(ALPHA_INPUT_VISIBLE, BOOL, colorpicker_ainput_vis),
  ON(HEX_INPUT_VISIBLE, BOOL, colorpicker_hex_vis),
  ON(MIN_HUE, I32, colorpicker_min_hue),
  ON(MAX_HUE, I32, colorpicker_max_hue),
  ON(MIN_SATURATION, I32, colorpicker_min_sat),
  ON(MAX_SATURATION, I32, colorpicker_max_sat),
  ON(MIN_VALUE, I32, colorpicker_min_val),
  ON(MAX_VALUE, I32, colorpicker_max_val),
  END,
};

SETTER(colheader_scroll_x, flux_colheader_setscrollx, v->u.f32)

FluxPropHandler const flux_props_colheader [] = {
  ON(SCROLL_X, F32, colheader_scroll_x),
  END,
};

SETTER(colitem_text, flux_colitem_settext, str_or_empty(v))
SETTER(colitem_width, flux_colitem_setwidth, v->u.f32)
SETTER(colitem_min, flux_colitem_setmin, v->u.f32)
SETTER(colitem_max, flux_colitem_setmax, v->u.f32)
SETTER(colitem_align, flux_colitem_setalign, v->u.u32)
SETTER(colitem_sort, flux_colitem_setsort, v->u.u32)
SETTER(colitem_sortable, flux_colitem_setsortable, v->u.b)
SETTER(colitem_resizable, flux_colitem_setresizable, v->u.b)

HANDLER(colitem_padding) {
	( void ) v;
	XentInsets pad = {
	  stored_f32_or(R, control, XTK_PROP_PADDING_LEFT, FLUX_COL_PAD_H), stored_f32(R, control, XTK_PROP_PADDING_TOP),
	  stored_f32_or(R, control, XTK_PROP_PADDING_RIGHT, FLUX_COL_PAD_H),
	  stored_f32(R, control, XTK_PROP_PADDING_BOTTOM)};
	flux_colitem_setpad(R->store, node, pad);
	return true;
}

FluxPropHandler const flux_props_colitem [] = {
  ON(TEXT, STRING, colitem_text),
  ON(WIDTH, F32, colitem_width),
  ON(MIN_WIDTH, F32, colitem_min),
  ON(MAX_WIDTH, F32, colitem_max),
  ON(TEXT_ALIGN, ENUM, colitem_align),
  ON(SORT_DIRECTION, ENUM, colitem_sort),
  ON(ENABLED, BOOL, colitem_sortable),
  ON(RESIZABLE, BOOL, colitem_resizable),
  ON(PADDING_LEFT, F32, colitem_padding),
  ON(PADDING_TOP, F32, colitem_padding),
  ON(PADDING_RIGHT, F32, colitem_padding),
  ON(PADDING_BOTTOM, F32, colitem_padding),
  END,
};

SETTER(cmdbar_open, flux_cmdbar_setopen, v->u.b)
SETTER(cmdbar_sticky, flux_cmdbar_setsticky, v->u.b)
SETTER(cmdbar_mode, flux_cmdbar_setmode, v->u.u32)
SETTER(cmdbar_labels, flux_cmdbar_setlabels, v->u.u32)
SETTER(cmdbar_more, flux_cmdbar_setmore, v->u.u32)
SETTER(cmdbar_dynamic, flux_cmdbar_setdynamic, v->u.b)
SETTER(cmdbar_flat, flux_cmdbar_setflat, v->u.b)
SETTER(cmdbar_enabled, flux_cmdbar_setenabled, v->u.b)

FluxPropHandler const flux_props_commandbar [] = {
  ON(OPEN, BOOL, cmdbar_open),
  ON(IS_STICKY, BOOL, cmdbar_sticky),
  ON(CLOSED_DISPLAY_MODE, ENUM, cmdbar_mode),
  ON(DEFAULT_LABEL_POSITION, ENUM, cmdbar_labels),
  ON(OVERFLOW_BUTTON_VISIBILITY, ENUM, cmdbar_more),
  ON(DYNAMIC_OVERFLOW, BOOL, cmdbar_dynamic),
  ON(FLAT, BOOL, cmdbar_flat),
  ON(ENABLED, BOOL, cmdbar_enabled),
  END,
};

SETTER(appbar_text, flux_appbar_settext, str_or_empty(v))
SETTER(appbar_icon, flux_appbar_seticon, str_or_empty(v))
SETTER(appbar_accel, flux_appbar_setaccel, str_or_empty(v))
SETTER(appbar_enabled, flux_appbar_setenabled, v->u.b)
SETTER(appbar_checked, flux_appbar_setchecked, v->u.b)
SETTER(appbar_secondary, flux_appbar_setsecondary, v->u.b)
SETTER(appbar_order, flux_appbar_setorder, v->u.i32)
SETTER(appbar_labelpos, flux_appbar_setlabelpos, v->u.u32)
SETTER(appbar_width, flux_appbar_setwidth, v->u.f32)

HANDLER(appbar_padding) {
	( void ) v;
	flux_appbar_setpad(
	  R->store, node,
	  (XentInsets) {
		stored_f32(R, control, XTK_PROP_PADDING_LEFT),
		stored_f32(R, control, XTK_PROP_PADDING_TOP),
		stored_f32(R, control, XTK_PROP_PADDING_RIGHT),
		stored_f32(R, control, XTK_PROP_PADDING_BOTTOM),
	  }
	);
	return true;
}

FluxPropHandler const flux_props_appbar [] = {
  ON(TEXT, STRING, appbar_text),
  ON(ICON, STRING, appbar_icon),
  ON(ACCELERATOR_TEXT, STRING, appbar_accel),
  ON(ENABLED, BOOL, appbar_enabled),
  ON(CHECKED, BOOL, appbar_checked),
  ON(SECONDARY, BOOL, appbar_secondary),
  ON(DYNAMIC_OVERFLOW_ORDER, I32, appbar_order),
  ON(LABEL_POSITION, ENUM, appbar_labelpos),
  ON(WIDTH, F32, appbar_width),
  ON(PADDING_LEFT, F32, appbar_padding),
  ON(PADDING_TOP, F32, appbar_padding),
  ON(PADDING_RIGHT, F32, appbar_padding),
  ON(PADDING_BOTTOM, F32, appbar_padding),
  END,
};

HANDLER(prop_click_mode) {
	( void ) control;
	FluxNodeRec *nd = flux_store_find(R->store, node);
	if (nd) nd->click_mode = ( uint8_t ) v->u.u32;
	return true;
}

static FluxPropHandler const core_props [] = {
  ON(WIDTH, F32, prop_width),
  ON(HEIGHT, F32, prop_height),
  ON(GROW, F32, prop_grow),
  ON(SHRINK, F32, prop_shrink),
  ON(ALIGN_SELF, ENUM, prop_align_self),
  ON(FLOW_DIRECTION, ENUM, prop_flow),
  ON(MARGIN_LEFT, F32, prop_margin),
  ON(MARGIN_TOP, F32, prop_margin),
  ON(MARGIN_RIGHT, F32, prop_margin),
  ON(MARGIN_BOTTOM, F32, prop_margin),
  ON(PADDING_LEFT, F32, prop_padding),
  ON(PADDING_TOP, F32, prop_padding),
  ON(PADDING_RIGHT, F32, prop_padding),
  ON(PADDING_BOTTOM, F32, prop_padding),
  ON(ORIENTATION, ENUM, prop_orientation),
  ON(ALIGN_ITEMS, ENUM, prop_align_items),
  ON(JUSTIFY_CONTENT, ENUM, prop_justify),
  ON(GAP, F32, prop_gap),
  ON(FILL, BOOL, prop_fill),
  ON(FIT_WIDTH, BOOL, prop_fit_width),
  ON(FIT_HEIGHT, BOOL, prop_fit_height),
  ON(WRAP, ENUM, prop_wrap),
  ON(TOOLTIP, STRING, prop_tooltip),
  ON(A11Y_NAME, STRING, a11y_name),
  ON(A11Y_ID, STRING, a11y_id),
  ON(A11Y_HELP, STRING, a11y_help),
  ON(A11Y_DESCRIPTION, STRING, a11y_description),
  ON(A11Y_ITEM_STATUS, STRING, a11y_item_status),
  ON(A11Y_ITEM_TYPE, STRING, a11y_item_type),
  ON(A11Y_CONTROL_TYPE, STRING, a11y_control_type),
  ON(A11Y_ACCELERATOR, STRING, a11y_accelerator),
  ON(A11Y_ACCESS_KEY, STRING, a11y_access_key),
  ON(A11Y_LANDMARK_NAME, STRING, a11y_landmark_name),
  ON(DIALOG_DEFAULT_BUTTON, ENUM, prop_none),
  ON(A11Y_LABELED_BY, STRING, a11y_labeled_by),
  ON(A11Y_DESCRIBED_BY, STRING, a11y_described_by),
  ON(A11Y_FLOWS_TO, STRING, a11y_flows_to),
  ON(A11Y_FLOWS_FROM, STRING, a11y_flows_from),
  ON(A11Y_CONTROLLED, STRING, a11y_controlled),
  ON(A11Y_LANDMARK, ENUM, a11y_landmark),
  ON(A11Y_LIVE, ENUM, a11y_live),
  ON(A11Y_HEADING, ENUM, a11y_heading),
  ON(A11Y_VIEW, ENUM, a11y_view),
  ON(A11Y_REQUIRED, BOOL, a11y_required),
  ON(A11Y_DATA_VALID, BOOL, a11y_data_valid),
  ON(A11Y_PERIPHERAL, BOOL, a11y_peripheral),
  ON(A11Y_DIALOG, BOOL, a11y_dialog),
  ON(A11Y_POSITION, I32, a11y_position),
  ON(A11Y_SIZE, I32, a11y_size),
  ON(A11Y_LEVEL, I32, a11y_level),
  ON(A11Y_CULTURE, I32, a11y_culture),
  ON(DROP_OPERATION, ENUM, prop_drop),
  ON(DRAG_TEXT, STRING, prop_dragtext),
  ON(DRAG_FILES, STRING, prop_dragfiles),
  ON(TEXT, STRING, prop_none),
  ON(ICON, STRING, prop_none),
  ON(ENABLED, BOOL, prop_none),
  ON(BUTTON_STYLE, ENUM, prop_none),
  ON(CHECKED, BOOL, prop_none),
  ON(MIN_F32, F32, prop_none),
  ON(MAX_F32, F32, prop_none),
  ON(VALUE_F32, F32, prop_none),
  ON(VALUE_F64, F64, prop_none),
  ON(MIN_F64, F64, prop_none),
  ON(MAX_F64, F64, prop_none),
  ON(STEP_F32, F32, prop_none),
  ON(TICK_FREQUENCY, F32, prop_none),
  ON(TICK_PLACEMENT, ENUM, prop_none),
  ON(SLIDER_SNAPS_TO, ENUM, prop_none),
  ON(SMALL_CHANGE, F32, prop_none),
  ON(LARGE_CHANGE, F32, prop_none),
  ON(VIEWPORT_SIZE, F64, prop_none),
  ON(INDICATOR_MODE, ENUM, prop_none),
  ON(STEP_F64, F64, prop_none),
  ON(INDETERMINATE, BOOL, prop_none),
  ON(FONT_SIZE, F32, prop_none),
  ON(FONT_WEIGHT, ENUM, prop_none),
  ON(TEXT_ALIGN, ENUM, prop_none),
  ON(FOREGROUND, COLOR, prop_none),
  ON(ITEM_COUNT, I32, prop_none),
  ON(ITEMS, BYTES, prop_none),
  ON(SHOULD_LOOP, BOOL, prop_none),
  ON(ITEM_HEIGHT, F32, prop_none),
  ON(ITEM_WIDTH, F32, prop_none),
  ON(COLUMN_COUNT, I32, prop_none),
  ON(REALIZED_FIRST, I32, prop_none),
  ON(SCROLL_X, F32, prop_none),
  ON(SCROLL_Y, F32, prop_none),
  ON(SELECTED_INDEX, I32, prop_none),
  ON(SELECTED, BOOL, prop_none),
  ON(OPEN, BOOL, prop_none),
  ON(EXPANDED, BOOL, prop_none),
  ON(CONTENT_WIDTH, F32, prop_none),
  ON(CONTENT_HEIGHT, F32, prop_none),
  ON(MESSAGE, STRING, prop_none),
  ON(SEVERITY, ENUM, prop_none),
  ON(CLOSABLE, BOOL, prop_none),
  ON(PULL_DIRECTION, ENUM, prop_none),
  ON(VISUALIZER_SIZE, F32, prop_none),
  ON(THRESHOLD_RATIO, F32, prop_none),
  ON(REFRESHING, BOOL, prop_none),
  ON(SELECTION_MODE, ENUM, prop_none),
  ON(ITEM_INVOKED_ENABLED, BOOL, prop_none),
  ON(MAX_VISIBLE, I32, prop_none),
  ON(NAV_VISIBILITY, ENUM, prop_none),
  ON(PLACEHOLDER, STRING, prop_none),
  ON(IMAGE_SOURCE, RESOURCE, prop_none),
  ON(IMAGE_STRETCH, ENUM, prop_none),
  ON(NAV_MODEL, BYTES, prop_none),
  ON(SUBTITLE, STRING, prop_none),
  ON(PRIMARY_TEXT, STRING, prop_none),
  ON(SECONDARY_TEXT, STRING, prop_none),
  ON(CLOSE_TEXT, STRING, prop_none),
  ON(ACTION_TEXT, STRING, prop_none),
  ON(PREFIX, STRING, prop_none),
  ON(SUFFIX, STRING, prop_none),
  ON(INITIALS, STRING, prop_none),
  ON(BADGE_GLYPH, STRING, prop_none),
  ON(BADGE_IMAGE_SOURCE, RESOURCE, prop_none),
  ON(BADGE_TEXT, STRING, prop_none),
  ON(BADGE_MODE, ENUM, prop_none),
  ON(BADGE_VALUE, I32, prop_none),
  ON(DISPLAY_MODE, ENUM, prop_none),
  ON(PLACEMENT, ENUM, prop_none),
  ON(TAIL_VISIBILITY, ENUM, prop_none),
  ON(FIRST_BUTTON, ENUM, prop_none),
  ON(PREVIOUS_BUTTON, ENUM, prop_none),
  ON(NEXT_BUTTON, ENUM, prop_none),
  ON(LAST_BUTTON, ENUM, prop_none),
  ON(PANE_PLACEMENT, ENUM, prop_none),
  ON(ACTION_ACCENT, BOOL, prop_none),
  ON(UNTARGETED, BOOL, prop_none),
  ON(LIGHT_DISMISS, BOOL, prop_none),
  ON(IS_GROUP, BOOL, prop_none),
  ON(READ_ONLY, BOOL, prop_none),
  ON(MULTILINE, BOOL, prop_none),
  ON(MAX_LINES, I32, prop_none),
  ON(TEXT_TRIM, ENUM, prop_none),
  ON(TEXT_WRAP, BOOL, prop_none),
  ON(SELECTABLE, BOOL, prop_none),
  ON(CLEAR_ENABLED, BOOL, prop_none),
  ON(BACK_DISABLED, BOOL, prop_none),
  ON(INTEGRATE_WINDOW, BOOL, prop_none),
  ON(SPIN_PLACEMENT, ENUM, prop_none),
  ON(DESCRIPTION, STRING, prop_none),
  ON(MAX_LENGTH, I32, prop_none),
  ON(CHARACTER_CASING, ENUM, prop_none),
  ON(PASSWORD_CHAR, STRING, prop_none),
  ON(REVEAL_MODE, ENUM, prop_none),
  ON(LARGE_STEP_F64, F64, prop_none),
  ON(VALIDATION_MODE, ENUM, prop_none),
  ON(WRAP_ENABLED, BOOL, prop_none),
  ON(ACCEPTS_EXPRESSION, BOOL, prop_none),
  ON(SELECTION_START, I32, prop_none),
  ON(SELECTION_LENGTH, I32, prop_none),
  ON(FONT_STYLE, ENUM, prop_none),
  ON(TEXT_DECORATIONS, I32, prop_none),
  ON(MAX_DROPDOWN_HEIGHT, F32, prop_none),
  ON(TEXT_SEARCH, BOOL, prop_none),
  ON(MAX_SUGGESTION_HEIGHT, F32, prop_none),
  ON(UPDATE_TEXT_ON_SELECT, BOOL, prop_none),
  ON(HIDE_ENDS, BOOL, prop_none),
  ON(SHOW_BACK, BOOL, prop_none),
  ON(SHOW_PANE_TOGGLE, BOOL, prop_none),
  ON(OPEN_PANE_LENGTH, F32, prop_none),
  ON(COMPACT_PANE_LENGTH, F32, prop_none),
  ON(PLACEMENT_MARGIN, F32, prop_none),
  ON(PLACEHOLDER_F64, F64, prop_none),
  ON(INITIAL_VALUE, I32, prop_none),
  ON(URL, STRING, prop_none),
  ON(ADD_VISIBLE, BOOL, prop_none),
  ON(HEADER, STRING, prop_none),
  ON(DATE, I32, prop_none),
  ON(TIME, I32, prop_none),
  ON(MIN_YEAR, I32, prop_none),
  ON(MAX_YEAR, I32, prop_none),
  ON(MIN_DATE, I32, prop_none),
  ON(MAX_DATE, I32, prop_none),
  ON(FIRST_DAY, I32, prop_none),
  ON(CLOCK, ENUM, prop_none),
  ON(MINUTE_INCREMENT, I32, prop_none),
  ON(COLOR, COLOR, prop_none),
  ON(ALPHA_ENABLED, BOOL, prop_none),
  ON(MORE_BUTTON_VISIBLE, BOOL, prop_none),
  ON(SPECTRUM, ENUM, prop_none),
  ON(IS_THREE_STATE, BOOL, prop_none),
  ON(PROGRESS_STATE, ENUM, prop_none),
  ON(PROGRESS_ACTIVE, BOOL, prop_none),
  ON(PROGRESS_BORDER_WIDTH, F32, prop_none),
  ON(IS_EDITABLE, BOOL, prop_none),
  ON(IS_RANGE, BOOL, prop_none),
  ON(RANGE_START, F32, prop_none),
  ON(RANGE_END, F32, prop_none),
  ON(MIN_WIDTH, F32, prop_none),
  ON(MAX_WIDTH, F32, prop_none),
  ON(RESIZABLE, BOOL, prop_none),
  ON(SORT_DIRECTION, ENUM, prop_none),
  ON(IS_STICKY, BOOL, prop_none),
  ON(CLOSED_DISPLAY_MODE, ENUM, prop_none),
  ON(DEFAULT_LABEL_POSITION, ENUM, prop_none),
  ON(OVERFLOW_BUTTON_VISIBILITY, ENUM, prop_none),
  ON(DYNAMIC_OVERFLOW, BOOL, prop_none),
  ON(FLAT, BOOL, prop_none),
  ON(SECONDARY, BOOL, prop_none),
  ON(DYNAMIC_OVERFLOW_ORDER, I32, prop_none),
  ON(LABEL_POSITION, ENUM, prop_none),
  ON(ACCELERATOR_TEXT, STRING, prop_none),
  ON(GROUPS, BYTES, prop_none),
  ON(RECTANGLE_SELECTION, BOOL, prop_none),
  ON(NINE_GRID_LEFT, F32, prop_none),
  ON(NINE_GRID_TOP, F32, prop_none),
  ON(NINE_GRID_RIGHT, F32, prop_none),
  ON(NINE_GRID_BOTTOM, F32, prop_none),
  ON(SETTINGS_VISIBLE, BOOL, prop_none),
  ON(ALWAYS_SHOW_HEADER, BOOL, prop_none),
  ON(NAV_BACK_BUTTON, ENUM, prop_none),
  ON(NAV_BACK_ENABLED, BOOL, prop_none),
  ON(PANE_TITLE, STRING, prop_none),
  ON(NAV_SLOT, ENUM, prop_none),
  ON(STYLE_BG, COLOR, prop_style_bg),
  ON(STYLE_BORDER, COLOR, prop_style_border),
  ON(STYLE_RADIUS, F32, prop_style_radius),
  ON(STYLE_BORDER_W, F32, prop_style_border_w),
  ON(STYLE_OPACITY, F32, prop_style_opacity),
  ON(STYLE_TX, F32, prop_style_tx),
  ON(STYLE_TY, F32, prop_style_ty),
  ON(STYLE_SX, F32, prop_style_sx),
  ON(STYLE_SY, F32, prop_style_sy),
  ON(STYLE_ROTATION, F32, prop_style_rotation),
  ON(MOTION_IMPLICIT, BYTES, prop_motion_implicit),
  ON(MOTION_ENTER_EXIT, ENUM, prop_motion_enter_exit),
  ON(CONNECTED_KEY, STRING, prop_connected_key),
  ON(CONNECTED_CONFIG, BYTES, prop_connected_config),
  ON(CONNECTED_COORD, STRING, prop_connected_coord),
  ON(FRAME_TRANSITION, ENUM, prop_none),
  ON(FRAME_BACK, BOOL, prop_none),
  ON(FRAME_PAGE_KEY, I32, prop_none),
  ON(FONT_FAMILY, STRING, prop_none),
  ON(MIRROR_RTL, BOOL, prop_none),
  ON(LANG, STRING, prop_lang),
  ON(TAB_STOP, BOOL, prop_tab_stop),
  ON(TAB_INDEX, I32, prop_tab_index),
  ON(TAB_NAV, ENUM, prop_tab_nav),
  ON(SELECTED_RANGES, BYTES, prop_none),
  ON(CANVAS_DL, BYTES, prop_none),
  ON(SHAPE_FILL, COLOR, prop_none),
  ON(SHAPE_FILL_GRAD, BYTES, prop_none),
  ON(SHAPE_STROKE, COLOR, prop_none),
  ON(SHAPE_STROKE_GRAD, BYTES, prop_none),
  ON(STROKE_WIDTH, F32, prop_none),
  ON(STROKE_MITER_LIMIT, F32, prop_none),
  ON(STROKE_START_CAP, ENUM, prop_none),
  ON(STROKE_END_CAP, ENUM, prop_none),
  ON(STROKE_DASH_CAP, ENUM, prop_none),
  ON(STROKE_JOIN, ENUM, prop_none),
  ON(STROKE_DASH_OFFSET, F32, prop_none),
  ON(STROKE_DASH_ARRAY, BYTES, prop_none),
  ON(SHAPE_STRETCH, ENUM, prop_none),
  ON(RADIUS_X, F32, prop_none),
  ON(RADIUS_Y, F32, prop_none),
  ON(LINE_X1, F32, prop_none),
  ON(LINE_Y1, F32, prop_none),
  ON(LINE_X2, F32, prop_none),
  ON(LINE_Y2, F32, prop_none),
  ON(SHAPE_POINTS, BYTES, prop_none),
  ON(FILL_RULE, ENUM, prop_none),
  ON(PATH_DATA, STRING, prop_none),
  ON(CLICK_MODE, ENUM, prop_click_mode),
  ON(REPEAT_DELAY, I32, prop_none),
  ON(REPEAT_INTERVAL, I32, prop_none),
  ON(GROUP_NAME, STRING, prop_none),
  ON(ON_CONTENT, STRING, prop_none),
  ON(OFF_CONTENT, STRING, prop_none),
  ON(DIRECTION_REVERSED, BOOL, prop_none),
  ON(THUMB_TOOLTIP, BOOL, prop_none),
  ON(VERTICAL_TIP_PLACEMENT, ENUM, prop_none),
  ON(RATING_GLYPH, STRING, prop_none),
  ON(RATING_UNSET_GLYPH, STRING, prop_none),
  ON(RATING_IMAGE, RESOURCE, prop_none),
  ON(RATING_UNSET_IMAGE, RESOURCE, prop_none),
  ON(RATING_PLACEHOLDER_GLYPH, STRING, prop_none),
  ON(RATING_PLACEHOLDER_IMAGE, RESOURCE, prop_none),
  ON(RATING_HOVER_GLYPH, STRING, prop_none),
  ON(RATING_HOVER_IMAGE, RESOURCE, prop_none),
  ON(RATING_HOVER_PLACEHOLDER_GLYPH, STRING, prop_none),
  ON(RATING_HOVER_PLACEHOLDER_IMAGE, RESOURCE, prop_none),
  ON(RATING_DISABLED_GLYPH, STRING, prop_none),
  ON(RATING_DISABLED_IMAGE, RESOURCE, prop_none),
  ON(H_SCROLLBAR_VIS, ENUM, prop_none),
  ON(V_SCROLLBAR_VIS, ENUM, prop_none),
  ON(H_SCROLL_MODE, ENUM, prop_none),
  ON(V_SCROLL_MODE, ENUM, prop_none),
  ON(H_ANCHOR_RATIO, F32, prop_none),
  ON(V_ANCHOR_RATIO, F32, prop_none),
  ON(MULTI_CHECKBOX, BOOL, prop_none),
  ON(SELECTION_FOLLOWS_FOCUS, BOOL, prop_none),
  ON(CACHE_LENGTH, F32, prop_none),
  ON(EXPANDED_GLYPH, STRING, prop_none),
  ON(COLLAPSED_GLYPH, STRING, prop_none),
  ON(TAB_WIDTH_MODE, ENUM, prop_none),
  ON(CLOSE_OVERLAY_MODE, ENUM, prop_none),
  ON(TAB_NOT_CLOSABLE, BYTES, prop_none),
  ON(CAN_REORDER, BOOL, prop_none),
  ON(WRAP_MODE, ENUM, prop_none),
  ON(PREV_VISIBILITY, ENUM, prop_none),
  ON(NEXT_VISIBILITY, ENUM, prop_none),
  ON(COMPACT_THRESHOLD, F32, prop_none),
  ON(EXPANDED_THRESHOLD, F32, prop_none),
  ON(SHOW_MODE, ENUM, prop_none),
  ON(OVERLAY_MODE, ENUM, prop_none),
  ON(OPEN_CLOSE_ANIM, BOOL, prop_none),
  ON(OFFSET_X, F32, prop_none),
  ON(OFFSET_Y, F32, prop_none),
  ON(TARGET_ID, STRING, prop_none),
  ON(MENU_ITEM_KIND, ENUM, prop_none),
  ON(PRIMARY_ENABLED, BOOL, prop_none),
  ON(SECONDARY_ENABLED, BOOL, prop_none),
  ON(FULL_SIZE, BOOL, prop_none),
  ON(DEFER_CLOSE, BOOL, prop_none),
  ON(CONSTRAIN_TO_ROOT, BOOL, prop_none),
  ON(ICON_VISIBLE, BOOL, prop_none),
  ON(EXPAND_DIRECTION, ENUM, prop_none),
  ON(HERO_PLACEMENT, ENUM, prop_none),
  ON(DAY_VISIBLE, BOOL, prop_none),
  ON(MONTH_VISIBLE, BOOL, prop_none),
  ON(YEAR_VISIBLE, BOOL, prop_none),
  ON(DAY_FORMAT, STRING, prop_none),
  ON(MONTH_FORMAT, STRING, prop_none),
  ON(YEAR_FORMAT, STRING, prop_none),
  ON(CALENDAR_ID, STRING, prop_none),
  ON(WEEKS_IN_VIEW, I32, prop_none),
  ON(OUT_OF_SCOPE_ENABLED, BOOL, prop_none),
  ON(TODAY_HIGHLIGHTED, BOOL, prop_none),
  ON(GROUP_LABEL_VISIBLE, BOOL, prop_none),
  ON(DAY_OF_WEEK_FORMAT, STRING, prop_none),
  ON(SELECTED_DATES, BYTES, prop_none),
  ON(BLACKOUT_DATES, BYTES, prop_none),
  ON(DENSITY_BARS, BYTES, prop_none),
  ON(PREV_COLOR, COLOR, prop_none),
  ON(HAS_PREV_COLOR, BOOL, prop_none),
  ON(SPECTRUM_VISIBLE, BOOL, prop_none),
  ON(COLOR_PREVIEW_VISIBLE, BOOL, prop_none),
  ON(COLOR_SLIDER_VISIBLE, BOOL, prop_none),
  ON(ALPHA_SLIDER_VISIBLE, BOOL, prop_none),
  ON(CHANNEL_INPUT_VISIBLE, BOOL, prop_none),
  ON(ALPHA_INPUT_VISIBLE, BOOL, prop_none),
  ON(HEX_INPUT_VISIBLE, BOOL, prop_none),
  ON(SPECTRUM_SHAPE, ENUM, prop_none),
  ON(MIN_HUE, I32, prop_none),
  ON(MAX_HUE, I32, prop_none),
  ON(MIN_SATURATION, I32, prop_none),
  ON(MAX_SATURATION, I32, prop_none),
  ON(MIN_VALUE, I32, prop_none),
  ON(MAX_VALUE, I32, prop_none),
  ON(SEGMENTED_STYLE, ENUM, prop_none),
  ON(CONTENT_ALIGN, ENUM, prop_none),
  ON(CLICK_ENABLED, BOOL, prop_none),
  ON(ACTION_ICON, STRING, prop_none),
  ON(ACTION_TOOLTIP, STRING, prop_none),
  ON(ACTION_VISIBLE, BOOL, prop_none),
  ON(WRAP_THRESHOLD, F32, prop_none),
  ON(WRAP_NO_ICON_THRESHOLD, F32, prop_none),
  END,
};

static FluxPropHandler const *core_prop(XtkPropPatch const *patch) {
	for (FluxPropHandler const *p = core_props; p->fn; p++)
		if (p->id == patch->id && p->kind == patch->value.kind) return p;
	return NULL;
}

bool flux_host_canproject(XtkCtrlId type, XtkPropPatch const *patch) {
	if (!core_prop(patch)) return false;
	if (patch->id == XTK_PROP_MIN_F32)
		return type == XTK_CTRL_SLIDER || type == XTK_CTRL_PROGRESS || type == XTK_CTRL_PROGRESSRING;
	return true;
}

bool flux_host_applynative(FluxHostState *R, XtkCtrl control, XtkPropPatch const *patch) {
	XentNodeId             node    = flux_host_asnode(control);
	XtkCtrlId              type    = flux_host_typesget(R, node);
	FluxPropHandler const *module  = flux_module_prop(( FluxControlType ) type, patch->id, patch->value.kind);
	bool                   applied = (module && module->fn(R, control, node, &patch->value));
	if (!applied) {
		FluxPropHandler const *core = core_prop(patch);
		applied                     = core && core->fn(R, control, node, &patch->value);
	}
	if (applied)
		flux_uia_markdirty(R->store, node, FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN | FLUX_UIA_DIRTY_TREE);
	return applied;
}

bool flux_host_enablecontent(FluxStore *store, XentNodeId root, bool enabled) {
	FluxHostState *R       = flux_host_state(flux_store_host(store));
	bool           changed = false;
	if (!R) return false;
	for (XentNodeId child = xent_node_first(R->ctx, root); child != XENT_NODE_INVALID;
	  child               = xent_node_next(R->ctx, child))
	{
		XtkCtrl                control = flux_host_ascontrol(child);
		FluxPropHandler const *handler
		  = flux_module_prop(flux_node_type(store, child), XTK_PROP_ENABLED, XTK_VALUE_BOOL);
		if (!handler) {
			changed |= flux_host_enablecontent(store, child, enabled);
			continue;
		}
		PropEntry const *own  = flux_host_propfindc(R, control, XTK_PROP_ENABLED);
		XtkValue         want = {.kind = XTK_VALUE_BOOL, .u.b = enabled && (!own || own->value.u.b)};
		if (xent_sem_enabled(R->ctx, child) == want.u.b) continue;
		changed |= handler->fn(R, control, child, &want);
	}
	return changed;
}
