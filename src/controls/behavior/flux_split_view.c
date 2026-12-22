#include "controls/flux_control_uia.h"
#include "bridge/flux_internal.h"
#include "controls/factory/flux_factory.h"
#include "input/flux_input_internal.h"
#include "render/flux_anim.h"
#include "runtime/flux_anim_driver.h"
#include "store/flux_node_rec.h"
#include "controls/factory/flux_init_container.h"
#include "fluxent/flux_window.h"

#include <math.h>
#include <stdlib.h>
#include <windows.h>

static bool     split_anim_start(FluxSplitViewState *d, bool open, XtkEventCause cause);

static uint32_t split_route(FluxSplitViewState *d, XtkEventId id, XtkEventCause cause) {
	XtkHost *host = flux_store_host(d->store);
	if (!host) return 0u;
	XtkEvent event = {
	  .id             = id,
	  .target         = ( XtkCtrl ) d->node,
	  .source         = ( XtkCtrl ) d->node,
	  .current_target = ( XtkCtrl ) d->node,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = cause,
	};
	return flux_host_route(host, &event);
}

static void split_destroy(void *p) {
	flux_anim_unregister(p);
	free(p);
}

static void split_repaint(FluxSplitViewState const *d) {
	HWND h = d->window ? flux_window_hwnd(d->window) : NULL;
	if (h) InvalidateRect(h, NULL, FALSE);
}

static FluxSplitViewState *split_data(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_SPLIT_VIEW || !nd->component_data) return NULL;
	return ( FluxSplitViewState * ) nd->component_data;
}

static void split_clear_dismiss(FluxSplitViewState *d) {
	if (d->dismiss_pane == XENT_NODE_INVALID) return;
	d->dismiss_pane = XENT_NODE_INVALID;
	flux_input_setdismisslayer(flux_store_input(d->store), d->node, XENT_NODE_INVALID);
}

static void split_save_focus(FluxSplitViewState *d) {
	FluxInput *input = flux_store_input(d->store);
	XentRect   rect  = {0};
	if (!input || !xent_layout_rect(d->ctx, d->node, &rect) || rect.w <= 0.0f) return;
	d->previous_focus           = flux_input_focus(input);
	FluxNodeRec const *previous = flux_store_find(d->store, d->previous_focus);
	d->previous_suppressed      = !previous || previous->state.suppress_focus;
	d->focus_pane               = true;
}

static void split_focus_pane(FluxSplitViewState *d, XentNodeId pane) {
	XentRect rect = {0};
	if (!d->focus_pane || !xent_layout_rect(d->ctx, pane, &rect) || rect.w <= 0.0f) return;
	d->focus_pane = false;
	flux_input_focuswithin(flux_store_input(d->store), pane, d->previous_suppressed);
}

static void split_restore_focus(FluxSplitViewState *d) {
	FluxInput *input      = flux_store_input(d->store);
	XentNodeId previous   = d->previous_focus;
	bool       suppressed = d->previous_suppressed;
	XentCtx   *ctx        = d->ctx;
	d->previous_focus     = XENT_NODE_INVALID;
	d->focus_pane         = false;
	if (!input) return;
	XentNodeId content = xent_node_first(ctx, d->node);
	XentNodeId pane    = content != XENT_NODE_INVALID ? xent_node_next(ctx, content) : XENT_NODE_INVALID;
	if (previous == XENT_NODE_INVALID && !input_within(ctx, flux_input_focus(input), pane)) return;
	if (flux_input_focuswithin(input, previous, suppressed)) return;
	if (flux_input_focuswithin(input, content, suppressed)) return;
	if (input_within(ctx, flux_input_focus(input), pane)) flux_input_setfocus(input, XENT_NODE_INVALID, true);
}

static void split_light_dismiss(FluxStore *store, XentNodeId node) {
	FluxSplitViewState *d = split_data(store, node);
	if (!d || !d->pane_open || !flux_splitview_overlay(d->display_mode)) return;
	if (!split_anim_start(d, false, XTK_EVENT_CAUSE_USER)) return;
	d = split_data(store, node);
	if (!d || d->pane_open) return;
	split_clear_dismiss(d);
	XtkHost *host = flux_store_host(store);
	if (host)
		flux_input_routeevent(
		  host, node, XTK_EVENT_OPEN, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_BOOL}, XTK_EVENT_CAUSE_USER
		);
}

static void split_sync_dismiss(FluxSplitViewState *d, XentNodeId pane, bool active) {
	if (!active || pane == XENT_NODE_INVALID) {
		split_clear_dismiss(d);
		return;
	}
	if (d->dismiss_pane == pane) return;
	FluxInput *input = flux_store_input(d->store);
	if (!flux_input_setdismissaction(input, d->node, pane, split_light_dismiss)) return;
	d->dismiss_pane = pane;
}

static void split_wrap_layout(XentCtx *ctx, XentNodeId n) {
	xent_setproto(ctx, n, XENT_PROTOCOL_FLEX);
	xent_setflexdir(ctx, n, XENT_FLEX_COLUMN);
	xent_setitems(ctx, n, XENT_FLEX_ALIGN_STRETCH);
}

XentNodeId flux_splitbody_init(XentCtx *ctx, FluxStore *store, XentNodeId parent) {
	XentNodeId n = flux_factory_createnode(ctx, store, parent, FLUX_CONTROL_SPLIT_VIEW_CONTENT);
	if (n != XENT_NODE_INVALID) split_wrap_layout(ctx, n);
	return n;
}

XentNodeId flux_splitpane_init(XentCtx *ctx, FluxStore *store, XentNodeId parent) {
	XentNodeId n = flux_factory_createnode(ctx, store, parent, FLUX_CONTROL_SPLIT_VIEW_PANE);
	if (n == XENT_NODE_INVALID) return n;

	FluxNodeRec        *nd = flux_store_find(store, n);
	FluxSplitPaneState *pd = nd ? ( FluxSplitPaneState * ) calloc(1, sizeof(*pd)) : NULL;
	if (!nd || !pd) {
		free(pd);
		return flux_factory_failnode(ctx, store, n);
	}
	nd->component_data         = pd;
	nd->destroy_component_data = free;
	nd->clips_children         = true;
	split_wrap_layout(ctx, n);
	return n;
}

XentNodeId flux_splitview_init(FluxSplitViewDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_SPLIT_VIEW);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec        *nd = flux_store_find(info->store, node);
	FluxSplitViewState *d  = nd ? ( FluxSplitViewState * ) calloc(1, sizeof(*d)) : NULL;
	if (!nd || !d) {
		free(d);
		return flux_factory_failnode(info->ctx, info->store, node);
	}

	d->ctx             = info->ctx;
	d->store           = info->store;
	d->window          = info->window;
	d->node            = node;
	d->dismiss_pane    = XENT_NODE_INVALID;
	d->previous_focus  = XENT_NODE_INVALID;
	d->display_mode    = ( uint8_t ) info->display_mode;
	d->placement       = ( uint8_t ) info->pane_placement;
	d->pane_open       = info->pane_open;
	d->anim_t          = info->pane_open ? 1.0f : 0.0f;
	d->open_len        = info->open_pane_length > 0.0f ? info->open_pane_length : FLUX_SPLITVIEW_OPEN_LEN;
	d->compact_len     = info->compact_pane_length > 0.0f ? info->compact_pane_length : FLUX_SPLITVIEW_COMPACT_LEN;

	nd->component_data = d;
	nd->destroy_component_data = split_destroy;
	nd->clips_children         = true;

	xent_setproto(info->ctx, node, XENT_PROTOCOL_ABSOLUTE);
	xent_sem_setrole(info->ctx, node, XENT_SEM_ROLE_CONTAINER);
	return node;
}

typedef struct SplitGeometry {
	float content_x;
	float content_w;
	float pane_x;
	float pane_w;
	bool  overlay;
} SplitGeometry;

static SplitGeometry split_geometry(FluxSplitViewState const *d, float width) {
	bool  compact = flux_splitview_compact(d->display_mode);
	bool  overlay = flux_splitview_overlay(d->display_mode);
	float closed  = compact ? d->compact_len : 0.0f;
	float open_w  = fminf(d->open_len, width);
	float pane_w  = compact && d->anim_active ? closed + d->anim_t * fmaxf(0.0f, open_w - closed)
	                                          : ((d->pane_open || d->anim_active) ? open_w : closed);
	float inset_w = d->pane_open ? open_w : closed;
	float inset   = overlay ? closed : inset_w;
	if (d->placement == FLUX_SPLITVIEW_RIGHT)
		return (SplitGeometry) {0.0f, fmaxf(0.0f, width - inset), width - pane_w, pane_w, overlay};
	return (SplitGeometry) {inset, fmaxf(0.0f, width - inset), 0.0f, pane_w, overlay};
}

static FluxSplitPaneState *split_pane_data(FluxSplitViewState *d, XentNodeId pane) {
	FluxNodeRec *nd = flux_store_find(d->store, pane);
	if (!nd) return NULL;
	if (!nd->component_data) {
		FluxSplitPaneState *data = ( FluxSplitPaneState * ) calloc(1, sizeof(*data));
		if (!data) return NULL;
		nd->component_data         = data;
		nd->destroy_component_data = free;
		nd->clips_children         = true;
	}
	return ( FluxSplitPaneState * ) nd->component_data;
}

static void split_layout_pane(
  XentCtx *ctx, FluxSplitViewState *d, XentNodeId pane, SplitGeometry const *g, float width, float height
) {
	if (pane == XENT_NODE_INVALID) return;
	xent_setpos(ctx, pane, (XentPoint) {g->pane_x, 0.0f});
	xent_setsize(ctx, pane, (XentSize) {g->pane_w, height});
	xent_setcollapsed(ctx, pane, g->pane_w <= 0.0f);
	xent_setitems(ctx, pane, d->placement == FLUX_SPLITVIEW_RIGHT ? XENT_FLEX_ALIGN_END : XENT_FLEX_ALIGN_START);
	XentNodeId inner = xent_node_first(ctx, pane);
	if (inner != XENT_NODE_INVALID) {
		xent_setw(ctx, inner, fminf(d->open_len, width > 0.0f ? width : d->open_len));
		xent_seth(ctx, inner, height);
	}
	FluxSplitPaneState *pd = split_pane_data(d, pane);
	if (!pd) return;
	pd->overlay     = g->overlay;
	pd->open        = d->pane_open;
	pd->placement   = d->placement;
	pd->divider     = g->pane_w > 0.5f;
	FluxNodeRec *nd = flux_store_find(d->store, pane);
	nd->tab_cycle   = pd->overlay && pd->open;
}

static void split_set_tx(FluxSplitViewState const *d, XentNodeId node, float tx) {
	FluxNodeRec *nd = node != XENT_NODE_INVALID ? flux_store_find(d->store, node) : NULL;
	if (nd) nd->render_translate_x = tx;
}

static float split_content_shift(FluxSplitViewState const *d, float span) {
	float t = d->anim_t;
	return (d->anim_opening ? -(1.0f - t) : t) * span;
}

static void split_apply_anim(FluxSplitViewState const *d, XentNodeId content, XentNodeId pane, float width) {
	if (!d->anim_active) {
		split_set_tx(d, content, 0.0f);
		split_set_tx(d, pane, 0.0f);
		return;
	}
	bool  compact = flux_splitview_compact(d->display_mode);
	bool  overlay = flux_splitview_overlay(d->display_mode);
	bool  right   = d->placement == FLUX_SPLITVIEW_RIGHT;
	float flip    = xent_resolved_dir(d->ctx, d->node) == XENT_DIRECTION_RTL ? -1.0f : 1.0f;
	float open_w  = fminf(d->open_len, width);
	float span    = open_w - (compact ? d->compact_len : 0.0f);
	float side    = right ? 1.0f : -1.0f;
	split_set_tx(d, pane, compact ? 0.0f : flip * side * (1.0f - d->anim_t) * open_w);
	if (overlay || (compact && right)) {
		split_set_tx(d, content, 0.0f);
		return;
	}
	split_set_tx(d, content, flip * -side * split_content_shift(d, fmaxf(0.0f, span)));
}

static bool split_anim_step(void *ctx, unsigned long now) {
	FluxSplitViewState *d       = ( FluxSplitViewState * ) ctx;
	bool                overlay = flux_splitview_overlay(d->display_mode);
	float               dur     = overlay ? (d->anim_opening ? 350.0f : 120.0f) : (d->anim_opening ? 200.0f : 100.0f);
	float               elapsed = ( float ) (now - d->anim_start);
	float               u       = elapsed / dur;
	if (u < 0.0f) u = 0.0f;
	if (u > 1.0f) u = 1.0f;
	float e   = overlay ? flux_cubic_bezier(u, 0.1f, 0.9f, 0.2f, 1.0f) : flux_cubic_bezier(u, 0.0f, 0.35f, 0.15f, 1.0f);
	d->anim_t = d->anim_opening ? e : (1.0f - e);
	bool done = elapsed >= dur;
	bool opening = d->anim_opening;
	if (done) {
		d->anim_active = false;
		d->anim_t      = opening ? 1.0f : 0.0f;
	}
	FluxNodeRec *nd = flux_store_find(d->store, d->node);
	if (nd) flux_splitview_sync(d->ctx, d->node, nd);
	split_repaint(d);
	if (done) ( void ) split_route(d, opening ? XTK_EVENT_OPENED : XTK_EVENT_CLOSED, XTK_EVENT_CAUSE_PROGRAM);
	return !done;
}

static bool split_anim_start(FluxSplitViewState *d, bool open, XtkEventCause cause) {
	if (d->pane_open == open) return false;
	FluxStore *store = d->store;
	XentNodeId node  = d->node;
	uint32_t   flags = split_route(d, open ? XTK_EVENT_OPENING : XTK_EVENT_CLOSING, cause);
	d                = split_data(store, node);
	if (!d || d->pane_open == open) return false;
	if (!open && cause == XTK_EVENT_CAUSE_USER && (flags & XTK_EVENT_PREVENT_DEFAULT) != 0u) return false;
	d->pane_open = open;
	if (!open) split_clear_dismiss(d);
	if (flux_splitview_overlay(d->display_mode)) {
		if (open) split_save_focus(d);
		else split_restore_focus(d);
		d = split_data(store, node);
		if (!d || d->pane_open != open) return false;
	}
	if (!flux_animations_enabled() || !d->window) {
		flux_anim_unregister(d);
		d->anim_active  = false;
		d->anim_t       = open ? 1.0f : 0.0f;
		FluxNodeRec *nd = flux_store_find(d->store, d->node);
		if (nd) flux_splitview_sync(d->ctx, d->node, nd);
		split_repaint(d);
		( void ) split_route(d, open ? XTK_EVENT_OPENED : XTK_EVENT_CLOSED, cause);
		return true;
	}
	d->anim_active  = true;
	d->anim_opening = open;
	d->anim_start   = flux_anim_now();
	d->anim_t       = open ? 0.0f : 1.0f;
	flux_anim_register(d, split_anim_step);
	split_repaint(d);
	return true;
}

void flux_splitview_sync(XentCtx *ctx, XentNodeId node, struct FluxNodeRec *nd) {
	FluxSplitViewState *d = ( FluxSplitViewState * ) nd->component_data;
	XentRect            r = {0};
	if (!d || !xent_layout_rect(ctx, node, &r) || r.w <= 0.0f || r.h <= 0.0f) return;

	XentNodeId content = xent_node_first(ctx, node);
	if (content == XENT_NODE_INVALID) {
		split_clear_dismiss(d);
		return;
	}
	FluxNodeRec *cnd = flux_store_find(d->store, content);
	if (cnd) cnd->component_data = d;
	XentNodeId    pane = xent_node_next(ctx, content);
	SplitGeometry g    = split_geometry(d, r.w);
	xent_setpos(ctx, content, (XentPoint) {g.content_x, 0.0f});
	xent_setsize(ctx, content, (XentSize) {g.content_w, r.h});
	split_layout_pane(ctx, d, pane, &g, r.w, r.h);
	split_apply_anim(d, content, pane, r.w);
	bool active = g.overlay && d->pane_open && g.pane_w > 0.0f;
	split_sync_dismiss(d, pane, active);
	if (active && pane != XENT_NODE_INVALID) split_focus_pane(d, pane);
}

void flux_splitview_setopen(FluxStore *store, XentNodeId id, bool open) {
	FluxSplitViewState *d = split_data(store, id);
	if (d) ( void ) split_anim_start(d, open, XTK_EVENT_CAUSE_PROGRAM);
}

void flux_splitview_setoverlay(FluxStore *store, XentNodeId id, uint32_t mode) {
	FluxSplitViewState *d = split_data(store, id);
	if (!d || d->overlay_mode == ( uint8_t ) mode) return;
	d->overlay_mode = ( uint8_t ) mode;
	split_repaint(d);
}

void flux_splitview_configure(
  FluxStore *store, XentNodeId id, int display_mode, int placement, float open_len, float compact_len
) {
	FluxSplitViewState *d = split_data(store, id);
	if (!d) return;
	bool moved      = d->display_mode != ( uint8_t ) display_mode;
	d->display_mode = ( uint8_t ) display_mode;
	if (!flux_splitview_overlay(d->display_mode)) split_clear_dismiss(d);
	if (moved && d->previous_focus != XENT_NODE_INVALID) split_restore_focus(d);
	d->placement = ( uint8_t ) placement;
	if (open_len > 0.0f) d->open_len = open_len;
	if (compact_len > 0.0f) d->compact_len = compact_len;
}

bool flux_splitview_uiaadmits(FluxStore *store, XentNodeId node, XentNodeId child) {
	( void ) node;
	FluxNodeRec              *nd = flux_store_find(store, child);
	FluxSplitPaneState const *pd = nd && nd->component_type == FLUX_CONTROL_SPLIT_VIEW_PANE ? nd->component_data : NULL;
	return !pd || pd->divider;
}

unsigned flux_splitpane_uialive(FluxStore *store, XentNodeId node) {
	FluxNodeRec              *nd = flux_store_find(store, node);
	FluxSplitPaneState const *pd = nd && nd->component_type == FLUX_CONTROL_SPLIT_VIEW_PANE ? nd->component_data : NULL;
	return pd && pd->open && pd->overlay ? ~0u : 0u;
}
