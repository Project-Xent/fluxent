#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include "controls/factory/flux_factory.h"
#include "store/flux_node_rec.h"
#include "render/flux_fluent.h"
#include "runtime/flux_anim_driver.h"
#include "runtime/flux_str.h"

#include "controls/state/flux_teaching_tip_state.h"
#include "controls/draw/flux_teachtip_internal.h"
#include "controls/factory/flux_init_popup.h"
#include "controls/factory/flux_init_basic.h"
#include "controls/factory/flux_init_container.h"
#include "input/flux_input_internal.h"
#include "controls/state/flux_button_state.h"
#include "a11y/flux_uia_app.h"
#include "a11y/flux_uia_ids.h"
#include "controls/flux_module.h"
#include "popup/flux_popup_tree.h"
#include "render/flux_render_snap.h"
#include "render/flux_icon.h"
#include "fluxent/flux_host.h"
#include "fluxent/flux_input.h"
#include "fluxent/flux_popup.h"
#include "fluxent/flux_window.h"
#include <xtk/xtk_catalog.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define TIP_MIN_W        320.0f
#define TIP_MAX_W        336.0f
#define TIP_MIN_H        40.0f
#define TIP_MAX_H        520.0f
#define TIP_BORDER       1.0f
#define TIP_CLIP_RADIUS  7.0f
#define TIP_PAD          12.0f
#define TIP_CONTENT_TOP  12.0f
#define TIP_TAIL_BAND    8.0f
#define TIP_TAIL_LONG    20.0f
#define TIP_ICON_SIZE    16.0f
#define TIP_ICON_GAP     12.0f
#define TIP_X_SIZE       40.0f
#define TIP_X_RESERVE    28.0f
#define TIP_BTN_H        32.0f
#define TIP_BTN_GUTTER   4.0f
#define TIP_BTN_TOP      12.0f
#define TIP_BTN_INSET    24.0f
#define TIP_EDGE_MARGIN  24.0f
#define TIP_TAIL_CENTER  28.0f
#define TIP_SCALE_CORNER 19.0f
#define TIP_EXPAND_MS    300.0f
#define TIP_CONTRACT_MS  200.0f

typedef struct FluxTipRuntime {
	FluxTeachingTipState       model;
	FluxStore                 *store;
	XentNodeId                 node;
	XentNodeId                 target;
	XentCtx                   *ctx;
	FluxWindow                *window;
	FluxText                  *text;
	FluxTheme                 *theme;
	FluxInput                 *input;
	FluxPopup                 *popup;
	char const                *target_id;

	float                      tip_w, tip_h;
	float                      hero_h, custom_h;
	float                      title_h, subtitle_h;
	float                      stack_h;
	RECT                       client;
	uint8_t                    tail_edge;
	float                      tail_center;
	float                      scale_cx, scale_cy;
	XentNodeId                 surface;
	XentNodeId                 card;
	XentNodeId                 hero_content;
	XentNodeId                 custom_content;
	XentNodeId                 body_scroll;
	XentNodeId                 body;
	XentNodeId                 icon;
	XentNodeId                 parts [5];
	FluxTeachTipPaint          paint;
	FluxTeachTipPaint          icon_paint;

	bool                       anim_expand;
	bool                       anim_contract;
	DWORD                      anim_start;
	float                      from_sx, from_sy;
	float                      to_sx, to_sy;
	float                      cur_sx, cur_sy;
	bool                       pending_hide;
	bool                       hiding;
	FluxTeachingTipCloseReason close_reason;
	FluxTeachingTipCloseReason pending_reason;

	XentNodeId                 prev_focus;
} FluxTipRuntime;

static void            tip_open(FluxTipRuntime *rt);
static void            tip_close(FluxTipRuntime *rt, FluxTeachingTipCloseReason reason);

static FluxTipRuntime *tip_runtime(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_TEACHING_TIP || !nd->component_data) return NULL;
	return ( FluxTipRuntime * ) nd->component_data;
}

static uint32_t tip_route(FluxTipRuntime *rt, XtkEventId id, XtkEventPayload payload, XtkEventCause cause) {
	XtkHost *host = flux_store_host(rt->store);
	if (!host) return 0u;
	XtkEvent event = {
	  .id             = id,
	  .target         = ( XtkCtrl ) rt->node,
	  .source         = ( XtkCtrl ) rt->node,
	  .current_target = ( XtkCtrl ) rt->node,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = cause,
	  .payload        = payload,
	};
	return flux_host_route(host, &event);
}

static uint32_t tip_route_closing(FluxTipRuntime *rt, FluxTeachingTipCloseReason reason) {
	XtkEventCause cause = reason == FLUX_TIP_CLOSE_PROGRAMMATIC ? XTK_EVENT_CAUSE_PROGRAM : XTK_EVENT_CAUSE_USER;
	return tip_route(rt, XTK_EVENT_CLOSING, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = reason}, cause);
}

static void tip_route_close(FluxTipRuntime *rt, FluxTeachingTipCloseReason reason) {
	XtkEventCause cause = reason == FLUX_TIP_CLOSE_PROGRAMMATIC ? XTK_EVENT_CAUSE_PROGRAM : XTK_EVENT_CAUSE_USER;
	( void ) tip_route(rt, XTK_EVENT_CLOSE, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = reason}, cause);
}

static void tip_repaint_owner(FluxTipRuntime *rt) {
	HWND h = flux_window_hwnd(rt->window);
	if (h) InvalidateRect(h, NULL, FALSE);
}

static void tip_repaint_popup(FluxTipRuntime *rt) {
	HWND h = flux_popup_hwnd(rt->popup);
	if (h) InvalidateRect(h, NULL, FALSE);
}

static void tip_resolve_theme(FluxTipRuntime *rt, FluxThemeColors const **theme, bool *is_dark) {
	if (rt->theme) {
		*theme          = flux_theme_colors(rt->theme);
		FluxThemeMode m = flux_theme_mode(rt->theme);
		*is_dark        = (m == FLUX_THEME_DARK) || (m == FLUX_THEME_SYSTEM && flux_theme_systemdark());
		return;
	}
	*theme   = flux_theme_defaults();
	*is_dark = false;
}

static float tip_owner_scale(FluxTipRuntime const *rt) {
	FluxDpi dpi = flux_window_dpi(rt->window);
	return dpi.dpi_x > 0.0f ? dpi.dpi_x / FLUX_DPI_BASE : 1.0f;
}

static bool tip_has_action(FluxTeachingTipState const *m) { return m->action_text && m->action_text [0]; }

static bool tip_has_close(FluxTeachingTipState const *m) { return m->close_text && m->close_text [0]; }

static bool tip_shows_x(FluxTeachingTipState const *m) { return !tip_has_close(m) && !m->light_dismiss; }

static bool tip_tail_shown(FluxTipRuntime const *rt) {
	if (rt->model.tail_visibility != FLUX_TIP_TAIL_AUTO) return rt->model.tail_visibility == FLUX_TIP_TAIL_VISIBLE;
	return !rt->model.untargeted && rt->target != XENT_NODE_INVALID;
}

static bool tip_hero_at_bottom(FluxTipRuntime const *rt) {
	if (rt->model.hero_placement != XTK_TIP_HERO_AUTO) return rt->model.hero_placement == XTK_TIP_HERO_BOTTOM;
	if (!tip_tail_shown(rt)) return false;
	FluxTeachingTipPlacement eff = rt->model.effective;
	return eff == FLUX_TIP_PLACE_BOTTOM
	    || eff == FLUX_TIP_PLACE_BOTTOM_LEFT
	    || eff == FLUX_TIP_PLACE_BOTTOM_RIGHT
	    || eff == FLUX_TIP_PLACE_LEFT_BOTTOM
	    || eff == FLUX_TIP_PLACE_RIGHT_BOTTOM;
}

static float tip_icon_reserve(FluxTeachingTipState const *m) {
	return m->icon_glyph ? TIP_ICON_SIZE + TIP_ICON_GAP : 0.0f;
}

static float tip_header_height(FluxTipRuntime const *rt) {
	return flux_maxf(rt->title_h + rt->subtitle_h, rt->model.icon_glyph ? TIP_ICON_SIZE : 0.0f);
}

static float tip_content_width(FluxTipRuntime const *rt) {
	return rt->tip_w - 2.0f * (TIP_TAIL_BAND + TIP_BORDER + TIP_PAD);
}

static float tip_slot_width(XentCtx *ctx, XentNodeId slot, float available) {
	float width = 0.0f;
	for (XentNodeId n = xent_node_first(ctx, slot); n != XENT_NODE_INVALID; n = xent_node_next(ctx, n)) {
		XentSize size = {0};
		if (xent_desired_size(ctx, n, (XentSize) {available, INFINITY}, &size)) width = flux_maxf(width, size.w);
	}
	return flux_minf(width, available);
}

static float tip_button_width(FluxTipRuntime const *rt, char const *label, float available) {
	if (!label || !label [0]) return 0.0f;
	return flux_teachtip_textsize(rt->text, label, false, available).w + TIP_BTN_INSET;
}

static float tip_natural_width(FluxTipRuntime *rt) {
	FluxTeachingTipState const *m       = &rt->model;
	float                       chrome  = 2.0f * (TIP_TAIL_BAND + TIP_BORDER);
	float                       content = TIP_MAX_W - chrome - 2.0f * TIP_PAD;
	float                       reserve = tip_icon_reserve(m) + (tip_shows_x(m) ? TIP_X_RESERVE : 0.0f);
	float                       title   = flux_teachtip_textsize(rt->text, m->title, true, content - reserve).w;
	float                       sub     = flux_teachtip_textsize(rt->text, m->subtitle, false, content - reserve).w;
	float                       action  = tip_button_width(rt, m->action_text, content);
	float                       close   = tip_button_width(rt, m->close_text, content);
	float                       gutter  = action > 0.0f && close > 0.0f ? 2.0f * TIP_BTN_GUTTER : 0.0f;
	float                       body    = flux_maxf(flux_maxf(title, sub) + reserve, action + close + gutter);
	body       = flux_maxf(body, tip_slot_width(rt->ctx, rt->custom_content, content)) + 2.0f * TIP_PAD;
	float hero = tip_slot_width(rt->ctx, rt->hero_content, TIP_MAX_W - chrome);
	return ceilf(flux_maxf(body, hero) + chrome);
}

static float tip_measure_slot(XentCtx *ctx, XentNodeId slot, float width) {
	if (xent_node_first(ctx, slot) == XENT_NODE_INVALID) return 0.0f;
	xent_setcollapsed(ctx, slot, false);
	xent_setpos(ctx, slot, (XentPoint) {0.0f, 0.0f});
	xent_setsize(ctx, slot, (XentSize) {width, NAN});
	xent_setfit(ctx, slot, false, true);
	xent_layout(ctx, slot, width, TIP_MAX_H);
	XentRect r = {0};
	return xent_layout_rect(ctx, slot, &r) && r.h > 0.0f ? r.h : 0.0f;
}

static void tip_layout(FluxTipRuntime *rt) {
	FluxTeachingTipState const *m      = &rt->model;
	float                       chrome = 2.0f * (TIP_TAIL_BAND + TIP_BORDER);
	float                       old_w  = rt->tip_w;
	float                       old_h  = rt->tip_h;
	rt->tip_w                          = flux_clampf(tip_natural_width(rt), TIP_MIN_W, TIP_MAX_W);
	float content                      = tip_content_width(rt);
	float text_w                       = content - tip_icon_reserve(m) - (tip_shows_x(m) ? TIP_X_RESERVE : 0.0f);

	rt->title_h                        = flux_teachtip_textsize(rt->text, m->title, true, text_w).h;
	rt->subtitle_h                     = flux_teachtip_textsize(rt->text, m->subtitle, false, text_w).h;
	rt->hero_h                         = tip_measure_slot(rt->ctx, rt->hero_content, rt->tip_w - chrome);
	rt->custom_h                       = tip_measure_slot(rt->ctx, rt->custom_content, content);
	rt->stack_h                        = 2.0f * TIP_PAD + tip_header_height(rt);
	if (rt->custom_h > 0.0f) rt->stack_h += TIP_CONTENT_TOP + rt->custom_h;
	if (tip_has_action(m) || tip_has_close(m)) rt->stack_h += TIP_BTN_TOP + TIP_BTN_H;
	rt->tip_h = flux_clampf(rt->hero_h + rt->stack_h + chrome, TIP_MIN_H, TIP_MAX_H);
	if (rt->tip_w != old_w || rt->tip_h != old_h) rt->model.effective = FLUX_TIP_PLACE_AUTO;
}

typedef struct TipGeom {
	FluxRect win;
	FluxRect tgt;
	float    tip_w, tip_h;
	float    margin;
	float    hero_h;
	uint8_t  hero_placement;
} TipGeom;

static FluxTeachingTipPlacement const kTipOrderBase [13] = {
  FLUX_TIP_PLACE_TOP, FLUX_TIP_PLACE_BOTTOM, FLUX_TIP_PLACE_LEFT, FLUX_TIP_PLACE_RIGHT, FLUX_TIP_PLACE_TOP_LEFT,
  FLUX_TIP_PLACE_TOP_RIGHT, FLUX_TIP_PLACE_BOTTOM_LEFT, FLUX_TIP_PLACE_BOTTOM_RIGHT, FLUX_TIP_PLACE_LEFT_TOP,
  FLUX_TIP_PLACE_LEFT_BOTTOM, FLUX_TIP_PLACE_RIGHT_TOP, FLUX_TIP_PLACE_RIGHT_BOTTOM, FLUX_TIP_PLACE_CENTER};

static FluxTeachingTipPlacement const kTipOrderBottom [13] = {
  FLUX_TIP_PLACE_BOTTOM, FLUX_TIP_PLACE_TOP, FLUX_TIP_PLACE_LEFT, FLUX_TIP_PLACE_RIGHT, FLUX_TIP_PLACE_BOTTOM_LEFT,
  FLUX_TIP_PLACE_BOTTOM_RIGHT, FLUX_TIP_PLACE_TOP_LEFT, FLUX_TIP_PLACE_TOP_RIGHT, FLUX_TIP_PLACE_LEFT_TOP,
  FLUX_TIP_PLACE_LEFT_BOTTOM, FLUX_TIP_PLACE_RIGHT_TOP, FLUX_TIP_PLACE_RIGHT_BOTTOM, FLUX_TIP_PLACE_CENTER};

static FluxTeachingTipPlacement const kTipOrderLeft [13] = {
  FLUX_TIP_PLACE_LEFT, FLUX_TIP_PLACE_RIGHT, FLUX_TIP_PLACE_TOP, FLUX_TIP_PLACE_BOTTOM, FLUX_TIP_PLACE_LEFT_TOP,
  FLUX_TIP_PLACE_LEFT_BOTTOM, FLUX_TIP_PLACE_RIGHT_TOP, FLUX_TIP_PLACE_RIGHT_BOTTOM, FLUX_TIP_PLACE_TOP_LEFT,
  FLUX_TIP_PLACE_TOP_RIGHT, FLUX_TIP_PLACE_BOTTOM_LEFT, FLUX_TIP_PLACE_BOTTOM_RIGHT, FLUX_TIP_PLACE_CENTER};

static FluxTeachingTipPlacement const kTipOrderRight [13] = {
  FLUX_TIP_PLACE_RIGHT, FLUX_TIP_PLACE_LEFT, FLUX_TIP_PLACE_TOP, FLUX_TIP_PLACE_BOTTOM, FLUX_TIP_PLACE_RIGHT_TOP,
  FLUX_TIP_PLACE_RIGHT_BOTTOM, FLUX_TIP_PLACE_LEFT_TOP, FLUX_TIP_PLACE_LEFT_BOTTOM, FLUX_TIP_PLACE_TOP_LEFT,
  FLUX_TIP_PLACE_TOP_RIGHT, FLUX_TIP_PLACE_BOTTOM_LEFT, FLUX_TIP_PLACE_BOTTOM_RIGHT, FLUX_TIP_PLACE_CENTER};

static bool tip_bottom_family(FluxTeachingTipPlacement p) {
	return p == FLUX_TIP_PLACE_BOTTOM || p == FLUX_TIP_PLACE_BOTTOM_LEFT || p == FLUX_TIP_PLACE_BOTTOM_RIGHT;
}

static bool tip_left_family(FluxTeachingTipPlacement p) {
	return p == FLUX_TIP_PLACE_LEFT || p == FLUX_TIP_PLACE_LEFT_TOP || p == FLUX_TIP_PLACE_LEFT_BOTTOM;
}

static bool tip_right_family(FluxTeachingTipPlacement p) {
	return p == FLUX_TIP_PLACE_RIGHT || p == FLUX_TIP_PLACE_RIGHT_TOP || p == FLUX_TIP_PLACE_RIGHT_BOTTOM;
}

static FluxTeachingTipPlacement const *tip_family_order(FluxTeachingTipPlacement pref) {
	if (tip_bottom_family(pref)) return kTipOrderBottom;
	if (tip_left_family(pref)) return kTipOrderLeft;
	if (tip_right_family(pref)) return kTipOrderRight;
	return kTipOrderBase;
}

static void tip_priority(FluxTeachingTipPlacement pref, FluxTeachingTipPlacement order [13]) {
	memcpy(order, tip_family_order(pref), 13 * sizeof(order [0]));
	if (pref == FLUX_TIP_PLACE_AUTO) return;

	int idx = 0;
	while (idx < 13 && order [idx] != pref) idx++;
	for (; idx > 0; idx--) order [idx] = order [idx - 1];
	order [0] = pref;
}

static void tip_prune(bool avail [14], FluxTeachingTipPlacement const *set, int count) {
	for (int i = 0; i < count; i++) avail [set [i]] = false;
}

static void tip_prune_offscreen(bool avail [14], TipGeom const *g) {
	FluxRect const                *w      = &g->win;
	FluxRect const                *t      = &g->tgt;

	FluxTeachingTipPlacement const top [] = {FLUX_TIP_PLACE_TOP, FLUX_TIP_PLACE_TOP_LEFT, FLUX_TIP_PLACE_TOP_RIGHT};
	FluxTeachingTipPlacement const bot []
	  = {FLUX_TIP_PLACE_BOTTOM, FLUX_TIP_PLACE_BOTTOM_LEFT, FLUX_TIP_PLACE_BOTTOM_RIGHT};
	FluxTeachingTipPlacement const lef [] = {FLUX_TIP_PLACE_LEFT, FLUX_TIP_PLACE_LEFT_TOP, FLUX_TIP_PLACE_LEFT_BOTTOM};
	FluxTeachingTipPlacement const rig []
	  = {FLUX_TIP_PLACE_RIGHT, FLUX_TIP_PLACE_RIGHT_TOP, FLUX_TIP_PLACE_RIGHT_BOTTOM};

	if (t->y < w->y) tip_prune(avail, top, 3);
	if (t->y + t->h > w->y + w->h) tip_prune(avail, bot, 3);
	if (t->x < w->x) tip_prune(avail, lef, 3);
	if (t->x + t->w > w->x + w->w) tip_prune(avail, rig, 3);

	float cx = t->x + t->w * 0.5f;
	float cy = t->y + t->h * 0.5f;
	if (cx < w->x || cx > w->x + w->w) {
		tip_prune(avail, top, 3);
		tip_prune(avail, bot, 3);
		avail [FLUX_TIP_PLACE_CENTER] = false;
	}
	if (cy < w->y || cy > w->y + w->h) {
		tip_prune(avail, lef, 3);
		tip_prune(avail, rig, 3);
		avail [FLUX_TIP_PLACE_CENTER] = false;
	}
}

static void tip_prune_hero(bool avail [14], TipGeom const *g) {
	if (g->hero_h <= 0.0f) return;
	float rest = g->tip_h - 2.0f * (TIP_TAIL_BAND + TIP_BORDER) - g->hero_h;
	if (g->hero_h > rest - TIP_TAIL_LONG) avail [FLUX_TIP_PLACE_LEFT] = avail [FLUX_TIP_PLACE_RIGHT] = false;
	FluxTeachingTipPlacement const top [] = {
	  FLUX_TIP_PLACE_TOP, FLUX_TIP_PLACE_TOP_RIGHT, FLUX_TIP_PLACE_TOP_LEFT, FLUX_TIP_PLACE_RIGHT_TOP,
	  FLUX_TIP_PLACE_LEFT_TOP, FLUX_TIP_PLACE_CENTER};
	FluxTeachingTipPlacement const bottom [] = {
	  FLUX_TIP_PLACE_BOTTOM, FLUX_TIP_PLACE_BOTTOM_LEFT, FLUX_TIP_PLACE_BOTTOM_RIGHT, FLUX_TIP_PLACE_RIGHT_BOTTOM,
	  FLUX_TIP_PLACE_LEFT_BOTTOM};
	if (g->hero_placement == XTK_TIP_HERO_BOTTOM) tip_prune(avail, top, 6);
	else if (g->hero_placement == XTK_TIP_HERO_TOP) tip_prune(avail, bottom, 5);
}

static void tip_prune_fit_vertical(bool avail [14], TipGeom const *g, float above, float below, float half_h) {
	float content_h = g->tip_h;
	float tip_h     = content_h + TIP_TAIL_BAND;

	if (tip_h > above)
		avail [FLUX_TIP_PLACE_TOP] = avail [FLUX_TIP_PLACE_TOP_LEFT] = avail [FLUX_TIP_PLACE_TOP_RIGHT] = false;
	if (tip_h > above + half_h) avail [FLUX_TIP_PLACE_CENTER] = false;
	if (content_h - TIP_TAIL_CENTER > above + half_h)
		avail [FLUX_TIP_PLACE_RIGHT_TOP] = avail [FLUX_TIP_PLACE_LEFT_TOP] = false;
	if (content_h * 0.5f > above + half_h || content_h * 0.5f > below + half_h)
		avail [FLUX_TIP_PLACE_LEFT] = avail [FLUX_TIP_PLACE_RIGHT] = false;
	if (content_h - TIP_TAIL_CENTER > below + half_h)
		avail [FLUX_TIP_PLACE_RIGHT_BOTTOM] = avail [FLUX_TIP_PLACE_LEFT_BOTTOM] = false;
	if (tip_h > below) {
		avail [FLUX_TIP_PLACE_BOTTOM] = avail [FLUX_TIP_PLACE_BOTTOM_LEFT] = avail [FLUX_TIP_PLACE_BOTTOM_RIGHT]
		  = false;
	}
}

static void tip_prune_fit_horizontal(bool avail [14], TipGeom const *g, float left, float right, float half_w) {
	float content_w = g->tip_w;
	float tip_w     = content_w + TIP_TAIL_BAND;

	if (tip_w > left)
		avail [FLUX_TIP_PLACE_LEFT] = avail [FLUX_TIP_PLACE_LEFT_TOP] = avail [FLUX_TIP_PLACE_LEFT_BOTTOM] = false;
	if (content_w - TIP_TAIL_CENTER > left + half_w)
		avail [FLUX_TIP_PLACE_TOP_LEFT] = avail [FLUX_TIP_PLACE_BOTTOM_LEFT] = false;
	if (content_w * 0.5f > left + half_w || content_w * 0.5f > right + half_w)
		avail [FLUX_TIP_PLACE_TOP] = avail [FLUX_TIP_PLACE_BOTTOM] = avail [FLUX_TIP_PLACE_CENTER] = false;
	if (content_w - TIP_TAIL_CENTER > right + half_w)
		avail [FLUX_TIP_PLACE_TOP_RIGHT] = avail [FLUX_TIP_PLACE_BOTTOM_RIGHT] = false;
	if (tip_w > right)
		avail [FLUX_TIP_PLACE_RIGHT] = avail [FLUX_TIP_PLACE_RIGHT_TOP] = avail [FLUX_TIP_PLACE_RIGHT_BOTTOM] = false;
}

static FluxTeachingTipPlacement tip_solve(TipGeom const *g, FluxTeachingTipPlacement pref) {
	bool avail [14];
	for (int i = 0; i < 14; i++) avail [i] = true;

	tip_prune_hero(avail, g);
	tip_prune_offscreen(avail, g);
	float above = g->tgt.y - g->win.y;
	float below = (g->win.y + g->win.h) - (g->tgt.y + g->tgt.h);
	float left  = g->tgt.x - g->win.x;
	float right = (g->win.x + g->win.w) - (g->tgt.x + g->tgt.w);
	tip_prune_fit_vertical(avail, g, above, below, g->tgt.h * 0.5f);
	tip_prune_fit_horizontal(avail, g, left, right, g->tgt.w * 0.5f);

	FluxTeachingTipPlacement order [13];
	tip_priority(pref, order);
	for (int i = 0; i < 13; i++)
		if (avail [order [i]]) return order [i];
	return FLUX_TIP_PLACE_AUTO;
}

typedef enum TipAlign
{
	TIP_NEAR,
	TIP_MIDDLE,
	TIP_FAR,
} TipAlign;

typedef struct TipPlacement {
	TipAlign x;
	TipAlign y;
	uint8_t  tail_edge;
} TipPlacement;

static TipPlacement tip_placement(FluxTeachingTipPlacement p) {
	static TipPlacement const placements [] = {
	  [FLUX_TIP_PLACE_TOP]          = {TIP_MIDDLE, TIP_NEAR,   FLUX_TIP_TAIL_EDGE_BOTTOM},
	  [FLUX_TIP_PLACE_BOTTOM]       = {TIP_MIDDLE, TIP_FAR,    FLUX_TIP_TAIL_EDGE_TOP   },
	  [FLUX_TIP_PLACE_LEFT]         = {TIP_NEAR,   TIP_MIDDLE, FLUX_TIP_TAIL_EDGE_RIGHT },
	  [FLUX_TIP_PLACE_RIGHT]        = {TIP_FAR,    TIP_MIDDLE, FLUX_TIP_TAIL_EDGE_LEFT  },
	  [FLUX_TIP_PLACE_TOP_RIGHT]    = {TIP_FAR,    TIP_NEAR,   FLUX_TIP_TAIL_EDGE_BOTTOM},
	  [FLUX_TIP_PLACE_TOP_LEFT]     = {TIP_NEAR,   TIP_NEAR,   FLUX_TIP_TAIL_EDGE_BOTTOM},
	  [FLUX_TIP_PLACE_BOTTOM_RIGHT] = {TIP_FAR,    TIP_FAR,    FLUX_TIP_TAIL_EDGE_TOP   },
	  [FLUX_TIP_PLACE_BOTTOM_LEFT]  = {TIP_NEAR,   TIP_FAR,    FLUX_TIP_TAIL_EDGE_TOP   },
	  [FLUX_TIP_PLACE_LEFT_TOP]     = {TIP_NEAR,   TIP_NEAR,   FLUX_TIP_TAIL_EDGE_RIGHT },
	  [FLUX_TIP_PLACE_LEFT_BOTTOM]  = {TIP_NEAR,   TIP_FAR,    FLUX_TIP_TAIL_EDGE_RIGHT },
	  [FLUX_TIP_PLACE_RIGHT_TOP]    = {TIP_FAR,    TIP_NEAR,   FLUX_TIP_TAIL_EDGE_LEFT  },
	  [FLUX_TIP_PLACE_RIGHT_BOTTOM] = {TIP_FAR,    TIP_FAR,    FLUX_TIP_TAIL_EDGE_LEFT  },
	  [FLUX_TIP_PLACE_CENTER]       = {TIP_MIDDLE, TIP_MIDDLE, FLUX_TIP_TAIL_EDGE_BOTTOM},
	};
	if (p != FLUX_TIP_PLACE_AUTO && ( unsigned ) p < sizeof(placements) / sizeof(placements [0])) return placements [p];
	return (TipPlacement) {TIP_MIDDLE, TIP_FAR, FLUX_TIP_TAIL_EDGE_NONE};
}

static bool tip_tail_on_side(TipPlacement p) {
	return p.tail_edge == FLUX_TIP_TAIL_EDGE_LEFT || p.tail_edge == FLUX_TIP_TAIL_EDGE_RIGHT;
}

static FluxPoint tip_origin_targeted(TipGeom const *g, TipPlacement p) {
	FluxRect const *t = &g->tgt;
	float           w = g->tip_w, h = g->tip_h, m = g->margin;
	float           cx = t->x + t->w * 0.5f, cy = t->y + t->h * 0.5f;
	if (tip_tail_on_side(p)) {
		float const x [] = {t->x - w - m, cx - w * 0.5f, t->x + t->w + m};
		float const y [] = {cy - h + TIP_TAIL_CENTER, cy - h * 0.5f, cy - TIP_TAIL_CENTER};
		return (FluxPoint) {x [p.x], y [p.y]};
	}
	float const x [] = {cx - w + TIP_TAIL_CENTER, cx - w * 0.5f, cx - TIP_TAIL_CENTER};
	float const y [] = {t->y - h - m, cy - h - m, t->y + t->h + m};
	return (FluxPoint) {x [p.x], y [p.y]};
}

static FluxPoint tip_origin_untargeted(TipGeom const *g, TipPlacement p) {
	FluxRect const *win  = &g->win;
	float           e    = TIP_EDGE_MARGIN + g->margin;
	float const     x [] = {win->x + e, win->x + (win->w - g->tip_w) * 0.5f, win->x + win->w - g->tip_w - e};
	float const     y [] = {win->y + e, win->y + (win->h - g->tip_h) * 0.5f, win->y + win->h - g->tip_h - e};
	return (FluxPoint) {x [p.x], y [p.y]};
}

static float tip_tail_offset(float extent, TipAlign align, float inset) {
	float const offsets [] = {extent - inset, extent * 0.5f, inset};
	return offsets [align];
}

static void tip_set_tail(FluxTipRuntime *rt, TipPlacement p, bool visible) {
	float w = rt->tip_w, h = rt->tip_h;
	bool  side      = tip_tail_on_side(p);
	rt->tail_edge   = visible ? p.tail_edge : FLUX_TIP_TAIL_EDGE_NONE;
	rt->tail_center = side ? tip_tail_offset(h, p.y, TIP_TAIL_CENTER) : tip_tail_offset(w, p.x, TIP_TAIL_CENTER);
	rt->scale_cx    = w * 0.5f;
	rt->scale_cy    = h * 0.5f;
	if (rt->tail_edge == FLUX_TIP_TAIL_EDGE_NONE) return;
	if (side) {
		rt->scale_cx = p.tail_edge == FLUX_TIP_TAIL_EDGE_LEFT ? TIP_TAIL_BAND : w - TIP_TAIL_BAND;
		rt->scale_cy = tip_tail_offset(h, p.y, TIP_SCALE_CORNER);
		return;
	}
	rt->scale_cx = tip_tail_offset(w, p.x, TIP_SCALE_CORNER);
	rt->scale_cy = p.tail_edge == FLUX_TIP_TAIL_EDGE_TOP ? TIP_TAIL_BAND : h - TIP_TAIL_BAND;
}

static FluxTeachingTipPlacement tip_flow_placement(FluxTeachingTipPlacement p) {
	static FluxTeachingTipPlacement const mirrored [] = {
	  [FLUX_TIP_PLACE_AUTO]         = FLUX_TIP_PLACE_AUTO,
	  [FLUX_TIP_PLACE_TOP]          = FLUX_TIP_PLACE_TOP,
	  [FLUX_TIP_PLACE_BOTTOM]       = FLUX_TIP_PLACE_BOTTOM,
	  [FLUX_TIP_PLACE_LEFT]         = FLUX_TIP_PLACE_RIGHT,
	  [FLUX_TIP_PLACE_RIGHT]        = FLUX_TIP_PLACE_LEFT,
	  [FLUX_TIP_PLACE_TOP_RIGHT]    = FLUX_TIP_PLACE_TOP_LEFT,
	  [FLUX_TIP_PLACE_TOP_LEFT]     = FLUX_TIP_PLACE_TOP_RIGHT,
	  [FLUX_TIP_PLACE_BOTTOM_RIGHT] = FLUX_TIP_PLACE_BOTTOM_LEFT,
	  [FLUX_TIP_PLACE_BOTTOM_LEFT]  = FLUX_TIP_PLACE_BOTTOM_RIGHT,
	  [FLUX_TIP_PLACE_LEFT_TOP]     = FLUX_TIP_PLACE_RIGHT_TOP,
	  [FLUX_TIP_PLACE_LEFT_BOTTOM]  = FLUX_TIP_PLACE_RIGHT_BOTTOM,
	  [FLUX_TIP_PLACE_RIGHT_TOP]    = FLUX_TIP_PLACE_LEFT_TOP,
	  [FLUX_TIP_PLACE_RIGHT_BOTTOM] = FLUX_TIP_PLACE_LEFT_BOTTOM,
	  [FLUX_TIP_PLACE_CENTER]       = FLUX_TIP_PLACE_CENTER,
	};
	return ( unsigned ) p < sizeof(mirrored) / sizeof(mirrored [0]) ? mirrored [p] : p;
}

static void tip_logical_tail(FluxTipRuntime *rt) {
	if (rt->tail_edge == FLUX_TIP_TAIL_EDGE_LEFT) rt->tail_edge = FLUX_TIP_TAIL_EDGE_RIGHT;
	else if (rt->tail_edge == FLUX_TIP_TAIL_EDGE_RIGHT) rt->tail_edge = FLUX_TIP_TAIL_EDGE_LEFT;
	else rt->tail_center = rt->tip_w - rt->tail_center;
	rt->scale_cx = rt->tip_w - rt->scale_cx;
}

static FluxRect tip_window_rect_px(FluxTipRuntime *rt) {
	HWND hwnd = flux_window_hwnd(rt->window);
	RECT rc   = {0};
	if (!hwnd || !GetClientRect(hwnd, &rc)) return (FluxRect) {0};
	rt->client = rc;
	POINT tl   = {rc.left, rc.top};
	ClientToScreen(hwnd, &tl);
	return (FluxRect) {( float ) tl.x, ( float ) tl.y, ( float ) (rc.right - rc.left), ( float ) (rc.bottom - rc.top)};
}

static XentNodeId tip_find_a11y_id(XentCtx *ctx, FluxStore *store, XentNodeId n, char const *id) {
	if (n == XENT_NODE_INVALID) return XENT_NODE_INVALID;
	char const *aid = flux_uia_apptext(store, n, FLUX_A11Y_ID);
	if (aid && strcmp(aid, id) == 0) return n;
	for (XentNodeId c = xent_node_first(ctx, n); c != XENT_NODE_INVALID; c = xent_node_next(ctx, c)) {
		XentNodeId found = tip_find_a11y_id(ctx, store, c, id);
		if (found != XENT_NODE_INVALID) return found;
	}
	return XENT_NODE_INVALID;
}

static XentNodeId tip_resolve_target(FluxTipRuntime const *rt) {
	if (rt->model.untargeted) return XENT_NODE_INVALID;
	if (rt->target_id && rt->target_id [0]) {
		XentNodeId root = rt->node;
		while (xent_node_parent(rt->ctx, root) != XENT_NODE_INVALID) root = xent_node_parent(rt->ctx, root);
		return tip_find_a11y_id(rt->ctx, rt->store, root, rt->target_id);
	}
	return xent_node_parent(rt->ctx, rt->node);
}

static void               tip_uia_close(FluxStore *store, XentNodeId node);
static FluxUiaHooks const tip_window_uia;
static FluxUiaHooks const tip_pane_uia;

static void               tip_place(FluxTipRuntime *rt, XentNodeId node, FluxRect r) {
	bool shown = r.w > 0.0f && r.h > 0.0f;
	xent_setcollapsed(rt->ctx, node, !shown);
	if (!shown) return;
	xent_setpos(rt->ctx, node, (XentPoint) {r.x, r.y});
	xent_setsize(rt->ctx, node, (XentSize) {r.w, r.h});
}

static void tip_place_buttons(FluxTipRuntime *rt, float width, float y) {
	bool     action = tip_has_action(&rt->model);
	bool     close  = tip_has_close(&rt->model);
	float    half   = width * 0.5f;
	FluxRect none   = {0};
	FluxRect whole  = {TIP_PAD, y, width, TIP_BTN_H};
	FluxRect left   = {TIP_PAD, y, half - TIP_BTN_GUTTER, TIP_BTN_H};
	FluxRect right  = {TIP_PAD + half + TIP_BTN_GUTTER, y, half - TIP_BTN_GUTTER, TIP_BTN_H};
	tip_place(rt, rt->parts [2], !action ? none : close ? left : whole);
	tip_place(rt, rt->parts [3], !close ? none : action ? right : whole);
}

static void tip_place_slot(FluxTipRuntime *rt, XentNodeId slot, FluxRect r) {
	tip_place(rt, slot, r);
	if (r.h > 0.0f) xent_setfit(rt->ctx, slot, false, false);
}

static void tip_place_body(FluxTipRuntime *rt) {
	FluxTeachingTipState const *m       = &rt->model;
	float                       width   = tip_content_width(rt);
	float                       reserve = tip_icon_reserve(m);
	float                       text_w  = width - reserve - (tip_shows_x(m) ? TIP_X_RESERVE : 0.0f);
	float                       y       = TIP_PAD + tip_header_height(rt);
	float                       icon    = m->icon_glyph ? TIP_ICON_SIZE : 0.0f;
	tip_place(rt, rt->icon, (FluxRect) {TIP_PAD, TIP_PAD, icon, icon});
	tip_place(rt, rt->parts [0], (FluxRect) {TIP_PAD + reserve, TIP_PAD, text_w, rt->title_h});
	tip_place(rt, rt->parts [1], (FluxRect) {TIP_PAD + reserve, TIP_PAD + rt->title_h, text_w, rt->subtitle_h});
	tip_place_slot(rt, rt->custom_content, (FluxRect) {TIP_PAD, y + TIP_CONTENT_TOP, width, rt->custom_h});
	if (rt->custom_h > 0.0f) y += TIP_CONTENT_TOP + rt->custom_h;
	tip_place_buttons(rt, width, y + TIP_BTN_TOP);
}

static void tip_sync_labels(FluxTipRuntime *rt) {
	FluxTeachingTipState const *m = &rt->model;
	flux_prop_textcontent(rt->store, rt->parts [0], m->title ? m->title : "");
	flux_prop_textcontent(rt->store, rt->parts [1], m->subtitle ? m->subtitle : "");
	flux_prop_buttonlabel(rt->store, rt->parts [2], m->action_text ? m->action_text : "");
	flux_prop_buttonstyle(rt->store, rt->parts [2], m->action_accent ? FLUX_BUTTON_ACCENT : FLUX_BUTTON_STANDARD);
	flux_prop_buttonlabel(rt->store, rt->parts [3], m->close_text ? m->close_text : "");
}

static void tip_place_parts(FluxTipRuntime *rt) {
	bool  bottom = tip_hero_at_bottom(rt);
	bool  has_x  = tip_shows_x(&rt->model);
	float edge   = TIP_TAIL_BAND + TIP_BORDER;
	float width  = rt->tip_w - 2.0f * edge;
	float body_h = rt->tip_h - 2.0f * edge - rt->hero_h;
	float body_y = bottom ? 0.0f : rt->hero_h;
	tip_sync_labels(rt);
	tip_place(rt, rt->card, (FluxRect) {edge, edge, width, rt->tip_h - 2.0f * edge});
	tip_place_slot(rt, rt->hero_content, (FluxRect) {0.0f, bottom ? body_h : 0.0f, width, rt->hero_h});
	tip_place(rt, rt->body_scroll, (FluxRect) {0.0f, body_y, width, body_h});
	xent_setsize(rt->ctx, rt->body, (XentSize) {width, rt->stack_h});
	tip_place_body(rt);
	tip_place(rt, rt->parts [4], (FluxRect) {width - TIP_X_SIZE, body_y, has_x ? TIP_X_SIZE : 0.0f, TIP_X_SIZE});

	xent_setpos(rt->ctx, rt->surface, (XentPoint) {0.0f, 0.0f});
	xent_setsize(rt->ctx, rt->surface, (XentSize) {rt->tip_w, rt->tip_h});
	xent_layout(rt->ctx, rt->surface, rt->tip_w, rt->tip_h);
	FluxNodeRec *nd = flux_store_find(rt->store, rt->surface);
	if (nd) nd->uia = rt->model.light_dismiss ? &tip_window_uia : &tip_pane_uia;
}

static FluxTeachingTipPlacement
tip_effective_placement(FluxTipRuntime const *rt, TipGeom const *g, FluxTeachingTipPlacement preferred, bool targeted) {
	if (!rt->model.constrain_to_root) return preferred == FLUX_TIP_PLACE_AUTO ? FLUX_TIP_PLACE_TOP : preferred;
	if (rt->model.effective != FLUX_TIP_PLACE_AUTO) return rt->model.effective;
	if (targeted) return tip_solve(g, preferred);
	return g->win.w > g->tip_w && g->win.h > g->tip_h ? FLUX_TIP_PLACE_BOTTOM : FLUX_TIP_PLACE_AUTO;
}

static bool tip_position(FluxTipRuntime *rt) {
	float    scale    = tip_owner_scale(rt);
	FluxRect wpx      = tip_window_rect_px(rt);
	bool     targeted = !rt->model.untargeted && rt->target != XENT_NODE_INVALID;
	TipGeom  g        = {
	  .win            = {wpx.x / scale, wpx.y / scale, wpx.w / scale, wpx.h / scale},
	  .tip_w          = rt->tip_w,
	  .tip_h          = rt->tip_h,
	  .margin         = rt->model.placement_margin,
	  .hero_h         = rt->hero_h,
	  .hero_placement = rt->model.hero_placement,
	};
	if (targeted) {
		FluxRect a = flux_binding_screenanchor(rt->window, rt->ctx, rt->store, rt->target);
		g.tgt      = (FluxRect) {a.x / scale, a.y / scale, a.w / scale, a.h / scale};
	}
	bool                     rtl  = xent_resolved_dir(rt->ctx, rt->node) == XENT_DIRECTION_RTL;
	FluxTeachingTipPlacement pref = rtl ? tip_flow_placement(rt->model.preferred) : rt->model.preferred;
	FluxTeachingTipPlacement eff  = tip_effective_placement(rt, &g, pref, targeted);
	if (eff == FLUX_TIP_PLACE_AUTO) return false;

	TipPlacement p      = tip_placement(eff);
	FluxPoint    origin = targeted ? tip_origin_targeted(&g, p) : tip_origin_untargeted(&g, tip_placement(pref));
	rt->model.effective = eff;
	tip_set_tail(rt, p, tip_tail_shown(rt));
	if (rtl) tip_logical_tail(rt);

	tip_place_parts(rt);
	flux_popup_setsize(rt->popup, rt->tip_w, rt->tip_h);
	flux_popup_setrtl(rt->popup, rtl);
	FluxRect anchor = {origin.x * scale, origin.y * scale, 0.0f, 0.0f};
	flux_popup_show(rt->popup, anchor, FLUX_PLACEMENT_BOTTOM);
	return true;
}

static void tip_reposition(FluxTipRuntime *rt) {
	if (tip_position(rt)) tip_repaint_popup(rt);
	else tip_close(rt, FLUX_TIP_CLOSE_PROGRAMMATIC);
}

static void tip_uia_opened(FluxTipRuntime *rt) {
	char text [512];
	snprintf(text, sizeof(text), "Press F6 to go to new notification, %s.", rt->model.title ? rt->model.title : "");
	flux_uia_notify(
	  rt->store, rt->surface, FLUX_UIA_NOTE_OTHER, FLUX_UIA_PROC_CURRENT_RECENT, text, "TeachingTipOpenedActivityId"
	);
	if (rt->model.light_dismiss) flux_uia_note(rt->store, rt->surface, -1, FLUX_UIA_EVT_WINDOW_OPENED);
}

static void tip_uia_closed(FluxTipRuntime const *rt) {
	if (rt->model.light_dismiss) flux_uia_note(rt->store, rt->surface, -1, FLUX_UIA_EVT_WINDOW_CLOSED);
}

static bool tip_owns_focus(FluxTipRuntime const *rt) {
	return rt->input && input_within(rt->ctx, flux_input_focus(rt->input), rt->surface);
}

static void tip_restore_focus(FluxTipRuntime *rt) {
	XentNodeId previous = rt->prev_focus;
	rt->prev_focus      = XENT_NODE_INVALID;
	if (!tip_owns_focus(rt)) return;
	if (previous != XENT_NODE_INVALID && !xent_node_valid(rt->ctx, previous)) previous = XENT_NODE_INVALID;
	flux_input_setfocus(rt->input, previous, true);
}

static void tip_apply_scale(FluxTipRuntime *rt) {
	float cx = flux_popup_rtl(rt->popup) ? rt->tip_w - rt->scale_cx : rt->scale_cx;
	flux_popup_setscale(rt->popup, rt->cur_sx, rt->cur_sy, cx, rt->scale_cy);
}

static bool tip_anim_finish(FluxTipRuntime *rt) {
	bool was_contract = rt->anim_contract;
	rt->anim_expand   = false;
	rt->anim_contract = false;
	rt->cur_sx        = 1.0f;
	rt->cur_sy        = 1.0f;
	tip_apply_scale(rt);

	if (was_contract) {
		FluxStore                 *store                                         = rt->store;
		XentNodeId                 node                                          = rt->node;
		void                       (*notify)(void *, FluxTeachingTipCloseReason) = rt->model.on_close;
		void                      *notify_ctx                                    = rt->model.close_ctx;
		FluxTeachingTipCloseReason reason                                        = rt->close_reason;
		rt->hiding                                                               = true;
		flux_popup_dismiss(rt->popup);
		rt->hiding = false;
		tip_uia_closed(rt);
		tip_restore_focus(rt);
		rt = tip_runtime(store, node);
		if (!rt) return false;
		tip_repaint_owner(rt);
		tip_route_close(rt, reason);
		if (notify) notify(notify_ctx, reason);
		rt = tip_runtime(store, node);
		if (!rt) return false;
	}
	else {
		FluxStore *store = rt->store;
		XentNodeId node  = rt->node;
		( void ) tip_route(rt, XTK_EVENT_OPENED, (XtkEventPayload) {0}, XTK_EVENT_CAUSE_PROGRAM);
		rt = tip_runtime(store, node);
		if (!rt) return false;
	}

	if (!rt->pending_hide) return false;
	rt->pending_hide = false;
	tip_close(rt, rt->pending_reason);
	return rt->anim_contract;
}

static bool tip_anim_step(void *ctx, unsigned long now) {
	FluxTipRuntime *rt  = ( FluxTipRuntime * ) ctx;
	float           dur = rt->anim_expand ? TIP_EXPAND_MS : TIP_CONTRACT_MS;
	float           t   = flux_clamp01(( float ) (( DWORD ) now - rt->anim_start) / dur);
	float           eased
	  = rt->anim_expand ? flux_cubic_bezier(t, 0.1f, 0.9f, 0.2f, 1.0f) : flux_cubic_bezier(t, 0.7f, 0.0f, 1.0f, 0.5f);
	rt->cur_sx = rt->from_sx + (rt->to_sx - rt->from_sx) * eased;
	rt->cur_sy = rt->from_sy + (rt->to_sy - rt->from_sy) * eased;
	tip_apply_scale(rt);
	tip_repaint_popup(rt);
	if (t < 1.0f) return true;
	return tip_anim_finish(rt);
}

static void tip_anim_start(FluxTipRuntime *rt, bool expand) {
	rt->anim_expand   = expand;
	rt->anim_contract = !expand;
	rt->anim_start    = flux_anim_now();
	if (expand) {
		rt->from_sx = flux_minf(0.01f, 20.0f / rt->tip_w);
		rt->from_sy = flux_minf(0.01f, 20.0f / rt->tip_h);
		rt->to_sx   = 1.0f;
		rt->to_sy   = 1.0f;
	}
	else {
		rt->from_sx = rt->cur_sx;
		rt->from_sy = rt->cur_sy;
		rt->to_sx   = 20.0f / rt->tip_w;
		rt->to_sy   = 20.0f / rt->tip_h;
	}
	rt->cur_sx = rt->from_sx;
	rt->cur_sy = rt->from_sy;
	if (!flux_animations_enabled()) {
		( void ) tip_anim_finish(rt);
		return;
	}
	tip_apply_scale(rt);
	flux_anim_register(rt, tip_anim_step);
}

static void tip_open_failed(FluxTipRuntime *rt) {
	FluxStore *store = rt->store;
	XentNodeId node  = rt->node;
	( void ) tip_route_closing(rt, FLUX_TIP_CLOSE_PROGRAMMATIC);
	rt = tip_runtime(store, node);
	if (!rt) return;
	void  (*notify)(void *, FluxTeachingTipCloseReason) = rt->model.on_close;
	void *notify_ctx                                    = rt->model.close_ctx;
	rt->model.effective                                 = FLUX_TIP_PLACE_AUTO;
	tip_route_close(rt, FLUX_TIP_CLOSE_PROGRAMMATIC);
	if (notify) notify(notify_ctx, FLUX_TIP_CLOSE_PROGRAMMATIC);
}

static FluxTipRuntime *tip_focus_on_open(FluxTipRuntime *rt) {
	if (!rt->model.light_dismiss || !rt->input) return rt;
	FluxStore *store = rt->store;
	XentNodeId node  = rt->node;
	rt->prev_focus   = flux_input_focus(rt->input);
	( void ) flux_input_focuswithin(rt->input, rt->surface, true);
	return tip_runtime(store, node);
}

static void tip_open(FluxTipRuntime *rt) {
	if (rt->anim_expand || rt->anim_contract) {
		rt->pending_hide = false;
		return;
	}
	if (rt->model.open || !rt->popup) return;
	rt->target = tip_resolve_target(rt);

	tip_layout(rt);
	flux_popup_setdismissoutside(rt->popup, rt->model.light_dismiss);
	if (!tip_position(rt)) {
		tip_open_failed(rt);
		return;
	}

	rt->model.open = true;
	tip_uia_opened(rt);
	rt = tip_focus_on_open(rt);
	if (!rt) return;
	tip_repaint_owner(rt);
	tip_anim_start(rt, true);
}

static void tip_close(FluxTipRuntime *rt, FluxTeachingTipCloseReason reason) {
	if (rt->anim_expand || rt->anim_contract) {
		rt->pending_hide   = rt->anim_expand;
		rt->pending_reason = reason;
		return;
	}
	if (!rt->model.open) return;
	FluxStore *store = rt->store;
	XentNodeId node  = rt->node;
	uint32_t   flags = tip_route_closing(rt, reason);
	rt               = tip_runtime(store, node);
	if (!rt || !rt->model.open || (flags & XTK_EVENT_PREVENT_DEFAULT) != 0u) return;
	rt->model.open      = false;
	rt->model.effective = FLUX_TIP_PLACE_AUTO;
	rt->close_reason    = reason;
	tip_anim_start(rt, false);
}

static bool tip_closing(void *ctx) {
	FluxTipRuntime *rt = ( FluxTipRuntime * ) ctx;
	if (rt->hiding) return true;
	if (rt->model.light_dismiss) tip_close(rt, FLUX_TIP_CLOSE_LIGHT_DISMISS);
	else if (rt->model.open && !IsIconic(flux_window_hwnd(rt->window))) tip_reposition(rt);
	return false;
}

static void tip_action_click(void *ctx) {
	FluxTipRuntime *rt = ( FluxTipRuntime * ) ctx;
	tip_route(rt, XTK_EVENT_INVOKE, (XtkEventPayload) {0}, XTK_EVENT_CAUSE_USER);
	if (rt->model.on_action) rt->model.on_action(rt->model.action_ctx);
}

static void tip_close_click(void *ctx) { tip_close(( FluxTipRuntime * ) ctx, FLUX_TIP_CLOSE_BUTTON); }

static bool tip_owner_key(void *ctx, FluxKey key) {
	FluxTipRuntime *rt = ( FluxTipRuntime * ) ctx;
	if (key != FLUX_KEY_F6 || !rt->input || !rt->model.open) return false;
	if (tip_owns_focus(rt)) {
		tip_restore_focus(rt);
		return true;
	}
	XentNodeId previous = flux_input_focus(rt->input);
	XentNodeId button   = tip_has_close(&rt->model) ? rt->parts [3] : rt->parts [4];
	XentNodeId target   = rt->model.light_dismiss ? rt->surface : button;
	if (!flux_input_focuswithin(rt->input, target, false)) return false;
	rt->prev_focus = previous;
	return true;
}

void flux_snap_teachtip(FluxSnapCtx const *ctx) {
	FluxTipRuntime *rt           = ( FluxTipRuntime * ) ctx->data;
	ctx->snap->u.teach_tip.paint = NULL;
	if (rt && ctx->node == rt->icon) {
		rt->icon_paint               = (FluxTeachTipPaint) {.glyph = rt->model.icon_glyph};
		ctx->snap->u.teach_tip.paint = &rt->icon_paint;
		return;
	}
	if (!rt || ctx->node != rt->surface) return;
	FluxThemeColors const *theme   = NULL;
	bool                   is_dark = false;
	tip_resolve_theme(rt, &theme, &is_dark);
	FluxColor bg = theme->solid_background_tertiary;
	if (!theme->contrast.active && rt->model.light_dismiss)
		bg = flux_popup_acrylictint(rt->popup, is_dark ? flux_color_rgb(0x2c, 0x2c, 0x2c) : bg);
	rt->paint = (FluxTeachTipPaint) {
	  .tip_w       = rt->tip_w,
	  .tip_h       = rt->tip_h,
	  .tail_edge   = rt->tail_edge,
	  .tail_center = rt->tail_center,
	  .background  = bg};
	ctx->snap->u.teach_tip.paint = &rt->paint;
}

static void tip_destroy(void *component_data) {
	FluxTipRuntime *rt = ( FluxTipRuntime * ) component_data;
	if (!rt) return;
	flux_anim_unregister(rt);
	flux_str_free(rt->model.title);
	flux_str_free(rt->model.subtitle);
	flux_str_free(rt->model.action_text);
	flux_str_free(rt->model.close_text);
	flux_str_free(rt->target_id);
	if (rt->popup) flux_popup_destroy(rt->popup);
	if (rt->surface) xent_node_destroy(rt->ctx, rt->surface);
	free(rt);
}

static void tip_init_runtime(FluxTipRuntime *rt, XentNodeId node, FluxTeachingTipDesc const *info) {
	rt->model.title             = flux_str_dup(info->title);
	rt->model.subtitle          = flux_str_dup(info->subtitle);
	rt->model.icon_glyph        = info->icon_glyph;
	rt->model.action_text       = flux_str_dup(info->action_text);
	rt->model.action_accent     = info->action_accent;
	rt->model.close_text        = flux_str_dup(info->close_text);
	rt->model.preferred         = info->preferred_placement;
	rt->model.effective         = FLUX_TIP_PLACE_AUTO;
	rt->model.tail_visibility   = info->tail_visibility;
	rt->model.light_dismiss     = info->light_dismiss;
	rt->model.untargeted        = info->untargeted;
	rt->model.constrain_to_root = true;
	rt->model.hero_placement    = XTK_TIP_HERO_AUTO;
	rt->model.placement_margin  = info->placement_margin;
	rt->model.on_action         = info->on_action;
	rt->model.action_ctx        = info->action_ctx;
	rt->model.on_close          = info->on_close;
	rt->model.close_ctx         = info->close_ctx;
	rt->store                   = info->store;
	rt->node                    = node;
	rt->target                  = info->untargeted ? XENT_NODE_INVALID : info->parent;
	rt->ctx                     = info->ctx;
	rt->window                  = info->window;
	rt->text                    = info->text;
	rt->theme                   = info->theme;
	rt->input                   = info->input;
	rt->cur_sx                  = 1.0f;
	rt->cur_sy                  = 1.0f;
	rt->prev_focus              = XENT_NODE_INVALID;
}

static void tip_uia_close(FluxStore *store, XentNodeId node) {
	FluxNodeRec const *nd = flux_store_find(store, node);
	if (nd && nd->component_data) tip_close(( FluxTipRuntime * ) nd->component_data, FLUX_TIP_CLOSE_PROGRAMMATIC);
}

static FluxUiaHooks const tip_window_uia
  = {.role = FLUX_UIA_WINDOW, .patterns = FLUX_UIA_P_WINDOW, .close = tip_uia_close, .modal = true};
static FluxUiaHooks const tip_pane_uia = {.role = FLUX_UIA_PANE, .patterns = FLUX_UIA_P_WINDOW, .close = tip_uia_close};

static void               tip_press_noop(void *ctx, float x, float y, int clicks) {
	( void ) ctx;
	( void ) x;
	( void ) y;
	( void ) clicks;
}

static XentNodeId tip_text_part(FluxTipRuntime *rt, bool title) {
	XentNodeId n = flux_text_init(&(FluxTextDesc) {
	  .ctx = rt->ctx, .store = rt->store, .parent = rt->body, .content = "", .font_size = 14.0f, .text = rt->text});
	if (n == XENT_NODE_INVALID) return n;
	flux_prop_textwrap(rt->store, n, true);
	flux_prop_textweight(rt->store, n, title ? FLUX_FONT_SEMI_BOLD : FLUX_FONT_REGULAR);
	return n;
}

static XentNodeId tip_button_part(FluxTipRuntime *rt, void (*click)(void *), char const *icon) {
	XentNodeId n = flux_button_init(&(FluxButtonDesc) {
	  .ctx = rt->ctx, .store = rt->store, .parent = icon ? rt->card : rt->body, .on_click = click, .userdata = rt});
	if (n == XENT_NODE_INVALID || !icon) return n;
	flux_prop_buttonstyle(rt->store, n, FLUX_BUTTON_SUBTLE);
	flux_prop_buttonicon(rt->store, n, icon);
	xent_sem_setlabel(rt->ctx, n, "Close");
	FluxNodeRec *nd = flux_store_find(rt->store, n);
	if (nd && nd->component_data) {
		nd->tooltip_text           = flux_str_dup("Close");
		FluxButtonState *button    = ( FluxButtonState * ) nd->component_data;
		button->teaching_tip_close = true;
		button->font_size          = 16.0f / FLUX_BTN_ICON_SIZE_MUL;
	}
	return n;
}

static XentNodeId tip_slot_container(FluxTipRuntime *rt, XentNodeId parent, bool clip) {
	XentNodeId n = flux_factory_createnode(rt->ctx, rt->store, parent, FLUX_CONTROL_CONTAINER);
	if (n == XENT_NODE_INVALID) return n;
	xent_setproto(rt->ctx, n, XENT_PROTOCOL_FLEX);
	xent_setflexdir(rt->ctx, n, XENT_FLEX_COLUMN);
	xent_setitems(rt->ctx, n, XENT_FLEX_ALIGN_STRETCH);
	xent_setfit(rt->ctx, n, false, true);
	xent_setcollapsed(rt->ctx, n, true);
	FluxNodeRec *nd = flux_store_find(rt->store, n);
	if (nd && clip) nd->clips_children = true;
	return n;
}

static bool tip_build_body(FluxTipRuntime *rt) {
	rt->body_scroll = flux_scroll_init(&(FluxContainerDesc) {rt->ctx, rt->store, rt->card});
	if (rt->body_scroll == XENT_NODE_INVALID) return false;
	rt->body = flux_factory_createnode(rt->ctx, rt->store, rt->body_scroll, FLUX_CONTROL_CONTAINER);
	if (rt->body == XENT_NODE_INVALID) return false;
	rt->icon        = flux_factory_createnode(rt->ctx, rt->store, rt->body, FLUX_CONTROL_TEACHING_TIP);
	FluxNodeRec *nd = rt->icon != XENT_NODE_INVALID ? flux_store_find(rt->store, rt->icon) : NULL;
	if (!nd) return false;
	xent_setproto(rt->ctx, rt->body, XENT_PROTOCOL_ABSOLUTE);
	xent_setshrink(rt->ctx, rt->body, 0.0f);
	nd->component_data = &rt->model;
	return true;
}

static bool tip_build_content(FluxTipRuntime *rt) {
	rt->surface     = flux_factory_createnode(rt->ctx, rt->store, XENT_NODE_INVALID, FLUX_CONTROL_TEACHING_TIP);
	FluxNodeRec *nd = rt->surface ? flux_store_find(rt->store, rt->surface) : NULL;
	if (!nd) return false;
	xent_setproto(rt->ctx, rt->surface, XENT_PROTOCOL_ABSOLUTE);
	nd->component_data           = &rt->model;
	nd->behavior.on_pointer_down = tip_press_noop;
	rt->card                     = flux_factory_createnode(rt->ctx, rt->store, rt->surface, FLUX_CONTROL_CONTAINER);
	FluxNodeRec *card            = rt->card ? flux_store_find(rt->store, rt->card) : NULL;
	if (!card) return false;
	xent_setproto(rt->ctx, rt->card, XENT_PROTOCOL_ABSOLUTE);
	card->clips_children = true;
	card->clip_radius    = TIP_CLIP_RADIUS;
	rt->hero_content     = tip_slot_container(rt, rt->card, true);
	if (!tip_build_body(rt)) return false;
	rt->custom_content = tip_slot_container(rt, rt->body, false);
	if (rt->hero_content == XENT_NODE_INVALID || rt->custom_content == XENT_NODE_INVALID) return false;
	rt->parts [0] = tip_text_part(rt, true);
	rt->parts [1] = tip_text_part(rt, false);
	rt->parts [2] = tip_button_part(rt, tip_action_click, NULL);
	rt->parts [3] = tip_button_part(rt, tip_close_click, NULL);
	rt->parts [4] = tip_button_part(rt, tip_close_click, "Cancel");
	for (int i = 0; i < 5; i++)
		if (rt->parts [i] == XENT_NODE_INVALID) return false;
	return flux_popup_setcontent(rt->popup, rt->ctx, rt->store, rt->surface)
	    && (!rt->input || flux_popup_sethost(rt->popup, rt->input, rt->node));
}

XentNodeId flux_teachtip_init(FluxTeachingTipDesc const *info) {
	if (!info || !info->ctx || !info->store || !info->window) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_TEACHING_TIP);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec    *nd = flux_store_find(info->store, node);
	FluxTipRuntime *rt = nd ? ( FluxTipRuntime * ) calloc(1, sizeof(*rt)) : NULL;
	if (!nd || !rt) {
		free(rt);
		return node;
	}
	tip_init_runtime(rt, node, info);

	rt->popup = flux_popup_create(info->window);
	if (rt->popup) {
		flux_popup_setanim(rt->popup, FLUX_POPUP_ANIM_NONE);
		flux_popup_onclosing(rt->popup, tip_closing, rt);
		flux_popup_onownerkey(rt->popup, tip_owner_key, rt);
	}
	if (rt->popup && !tip_build_content(rt)) {
		flux_popup_destroy(rt->popup);
		rt->popup = NULL;
	}

	nd->component_data         = &rt->model;
	nd->destroy_component_data = tip_destroy;

	xent_setpos(info->ctx, node, (XentPoint) {0.0f, 0.0f});
	xent_setsize(info->ctx, node, (XentSize) {0.0f, 0.0f});
	return node;
}

void flux_teachtip_retarget(XentCtx *ctx, FluxStore *store, XentNodeId tip) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (!rt) return;
	rt->ctx   = ctx;
	rt->store = store;
	rt->node  = tip;
	if (rt->popup && rt->input) ( void ) flux_popup_sethost(rt->popup, rt->input, tip);
}

void flux_teachtip_refresh(FluxStore *store, XentNodeId tip) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (!rt || !rt->model.open) return;
	rt->target = tip_resolve_target(rt);
	tip_layout(rt);
	tip_reposition(rt);
}

uint32_t flux_teachtip_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd) {
	( void ) ctx;
	( void ) nd;
	FluxTipRuntime const *rt = tip_runtime(store, node);
	RECT                  rc = {0};
	if (!rt || node != rt->node || !rt->model.open || !GetClientRect(flux_window_hwnd(rt->window), &rc)) return 0u;
	return IsRectEmpty(&rc) || EqualRect(&rc, &rt->client) ? 0u : FLUX_FRAME_DEFER;
}

XentNodeId flux_teachtip_contentnode(FluxStore *store, XentNodeId tip) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	return rt ? rt->custom_content : XENT_NODE_INVALID;
}

XentNodeId flux_teachtip_slot(FluxStore *store, XentNodeId tip, uint32_t slot) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (!rt) return XENT_NODE_INVALID;
	return slot == XTK_TIP_SLOT_HERO ? rt->hero_content : rt->custom_content;
}

void flux_teachtip_slotchanged(FluxStore *store, XentNodeId node) {
	XentCtx     *ctx     = flux_store_ctx(store);
	FluxNodeRec *nd      = flux_store_find(store, node);
	XentNodeId   parent  = nd ? xent_node_parent(ctx, node) : XENT_NODE_INVALID;
	XentNodeId   surface = parent;
	while (surface != XENT_NODE_INVALID && !tip_runtime(store, surface)) surface = xent_node_parent(ctx, surface);
	FluxTipRuntime *rt = tip_runtime(store, surface);
	if (!rt || (parent != rt->hero_content && parent != rt->custom_content)) return;
	XentNodeId host = flux_teachtip_slot(store, rt->node, nd->nav_slot);
	if (host == parent || !xent_node_reparent(ctx, host, node, XENT_NODE_INVALID)) return;
	flux_teachtip_refresh(store, rt->node);
}

void flux_teachtip_settargetid(FluxStore *store, XentNodeId tip, char const *target_id) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (!rt) return;
	flux_str_replace(&rt->target_id, target_id);
	flux_teachtip_refresh(store, tip);
}

void flux_teachtip_setconstrain(FluxStore *store, XentNodeId tip, bool constrain) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (!rt || rt->model.constrain_to_root == constrain) return;
	rt->model.constrain_to_root = constrain;
	flux_teachtip_refresh(store, tip);
}

void flux_teachtip_setheroplacement(FluxStore *store, XentNodeId tip, uint32_t placement) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (!rt || rt->model.hero_placement == ( uint8_t ) placement) return;
	rt->model.hero_placement = ( uint8_t ) placement;
	rt->model.effective      = FLUX_TIP_PLACE_AUTO;
	flux_teachtip_refresh(store, tip);
}

void flux_teachtip_show(FluxStore *store, XentNodeId tip) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (rt) tip_open(rt);
}

void flux_teachtip_hide(FluxStore *store, XentNodeId tip) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (rt) tip_close(rt, FLUX_TIP_CLOSE_PROGRAMMATIC);
}

void flux_teachtip_settarget(FluxStore *store, XentNodeId tip, XentNodeId target) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (!rt) return;
	rt->target           = target;
	rt->model.untargeted = target == XENT_NODE_INVALID;
	if (rt->model.open) tip_reposition(rt);
}

void flux_teachtip_setplacement(FluxStore *store, XentNodeId tip, FluxTeachingTipPlacement placement) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (!rt) return;
	rt->model.preferred = placement;
	if (rt->model.open) tip_reposition(rt);
}

void flux_teachtip_settexts(FluxStore *store, XentNodeId tip, char const *title, char const *subtitle) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (!rt) return;
	flux_str_replace(&rt->model.title, title);
	flux_str_replace(&rt->model.subtitle, subtitle);
	if (!rt->model.open) return;
	tip_layout(rt);
	tip_reposition(rt);
}

void flux_teachtip_configure(
  FluxStore *store, XentNodeId tip, char const *icon, char const *action_text, bool action_accent,
  char const *close_text, bool light_dismiss, int tail_visibility, float placement_margin
) {
	FluxTipRuntime *rt = tip_runtime(store, tip);
	if (!rt) return;
	wchar_t const *glyph       = flux_icon_lookup(icon);
	rt->model.icon_glyph       = glyph ? ( uint32_t ) glyph [0] : 0u;
	rt->model.action_accent    = action_accent;
	rt->model.light_dismiss    = light_dismiss;
	rt->model.tail_visibility  = ( int8_t ) tail_visibility;
	rt->model.placement_margin = placement_margin;
	flux_str_replace(&rt->model.action_text, action_text);
	flux_str_replace(&rt->model.close_text, close_text);
	flux_popup_setdismissoutside(rt->popup, light_dismiss);
	if (!rt->model.open) return;
	tip_layout(rt);
	tip_reposition(rt);
}
