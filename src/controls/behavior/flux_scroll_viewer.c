#include "controls/factory/flux_init_container.h"
#include "fluxent/flux_host.h"

#include <xtk/xtk_catalog.h>

#include "runtime/flux_anim_driver.h"
#include "input/flux_dmanip.h"
#include "fluxent/flux_window.h"

#include <stdlib.h>
#include <math.h>

void flux_scroll_measure(XentCtx const *ctx, XentNodeId node, FluxScrollState *sd) {
	XentRect rect = {0}, cr = {0};
	if (sd) sd->rtl = xent_resolved_dir(ctx, node) == XENT_DIRECTION_RTL;
	if (!sd || sd->content_manual || !xent_layout_rect(ctx, node, &rect)) return;
	float max_r = 0.0f, max_b = 0.0f;
	for (XentNodeId child = xent_node_first(ctx, node); child != XENT_NODE_INVALID; child = xent_node_next(ctx, child))
	{
		if (!xent_layout_rect(ctx, child, &cr)) continue;
		XentRect origin = {rect.x, rect.y, rect.w, 0.0f};
		max_r           = fmaxf(max_r, flux_scroll_start(sd, &cr, &origin) + cr.w);
		max_b           = fmaxf(max_b, cr.y + cr.h - rect.y);
	}
	XentResolvedInsets pad = {0};
	xent_resolved_p(ctx, node, XENT_AXIS_VERTICAL, &pad);
	sd->content_w = max_r + pad.cross_end;
	sd->content_h = max_b + pad.main_end;
}

void flux_scroll_datadestroy(void *data) {
	flux_anim_unregister(data);
	free(data);
}

static bool scroll_wheel_step(void *data, unsigned long now) {
	FluxScrollState *sd = data;
	if (!sd->wheel_active) return false;
	float t        = fminf(( float ) (now - sd->wheel_start) / 160.0f, 1.0f);
	float eased    = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
	sd->scroll_x   = sd->wheel_from_x + (sd->wheel_target_x - sd->wheel_from_x) * eased;
	sd->scroll_y   = sd->wheel_from_y + (sd->wheel_target_y - sd->wheel_from_y) * eased;
	sd->user_moved = 1;
	flux_scroll_offsetchanged(sd);
	if (sd->wheel_window) flux_window_redraw(sd->wheel_window);
	sd->wheel_active = t < 1.0f;
	return sd->wheel_active;
}

void flux_scroll_wheelanimate(FluxScrollState *sd, FluxWindow *window, float x, float y) {
	sd->wheel_window   = window;
	sd->wheel_from_x   = sd->scroll_x;
	sd->wheel_from_y   = sd->scroll_y;
	sd->wheel_target_x = x;
	sd->wheel_target_y = y;
	sd->wheel_start    = flux_anim_now();
	sd->wheel_active   = 1;
	flux_anim_register(sd, scroll_wheel_step);
}

static FluxScrollState *reporting_scroll(FluxStore *store, XentNodeId node) {
	FluxNodeRec     *nd = flux_store_find(store, node);
	FluxScrollState *sd
	  = nd && nd->component_type == FLUX_CONTROL_SCROLL ? ( FluxScrollState * ) nd->component_data : NULL;
	return sd && sd->reports ? sd : NULL;
}

static float scroll_max(float content, float viewport) { return content > viewport ? content - viewport : 0.0f; }

static bool  scroll_target(float requested, float reported) {
	return !isnan(requested) && !isinf(requested) && requested != reported;
}

void flux_scroll_request(FluxStore *store, XentNodeId node, float x, float y) {
	FluxScrollState *sd = reporting_scroll(store, node);
	if (!sd) return;
	if (!isnan(y)) sd->pin_end = isinf(y) && y > 0.0f;
	bool cx = scroll_target(x, sd->reported_x);
	bool cy = scroll_target(y, sd->reported_y);
	if (cx) sd->scroll_x = sd->reported_x = x;
	if (cy) sd->scroll_y = sd->reported_y = y;
	if (cx || cy) flux_scroll_offsetchanged(sd);
}

static float constexpr SCROLL_EDGE_TOLERANCE = 0.1f;

static XentRect scroll_content_bounds(FluxScrollState const *sd, XentRect const *viewport, XentRect const *r) {
	return (XentRect) {flux_scroll_start(sd, r, viewport), r->y - viewport->y, r->w, r->h};
}

typedef struct ScrollAnchorSearch {
	XentCtx         *ctx;
	FluxStore       *store;
	FluxScrollState *sd;
	XentRect         viewport;
	float            best;
} ScrollAnchorSearch;

static float scroll_edge_distance(float anchor, float viewport, float viewport_len, float start, float len) {
	if (anchor <= 0.0f) return 0.0f;
	float point = viewport + anchor * viewport_len;
	float head  = point - start;
	float tail  = point - start - len;
	return head * head + tail * tail;
}

static bool scroll_find_anchor(ScrollAnchorSearch *s, XentNodeId parent) {
	FluxScrollState *sd    = s->sd;
	bool             found = false;
	for (XentNodeId c = xent_node_first(s->ctx, parent); c != XENT_NODE_INVALID; c = xent_node_next(s->ctx, c)) {
		XentRect r = {0};
		if (!xent_layout_rect(s->ctx, c, &r) || r.w <= 0.0f || r.h <= 0.0f) continue;
		XentRect b = scroll_content_bounds(sd, &s->viewport, &r);
		if (b.x >= sd->scroll_x + s->viewport.w || b.x + b.w <= sd->scroll_x) continue;
		if (b.y >= sd->scroll_y + s->viewport.h || b.y + b.h <= sd->scroll_y) continue;
		found = true;
		if (flux_node_type(s->store, c) != FLUX_CONTROL_SCROLL && scroll_find_anchor(s, c)) continue;
		float dist = scroll_edge_distance(sd->h_anchor, sd->scroll_x, s->viewport.w, b.x, b.w)
		           + scroll_edge_distance(sd->v_anchor, sd->scroll_y, s->viewport.h, b.y, b.h);
		if (dist > s->best) continue;
		s->best           = dist;
		sd->anchor_node   = c;
		sd->anchor_bounds = b;
	}
	return found;
}

static void scroll_select_anchor(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxScrollState *sd, XentRect rect) {
	sd->anchor_node     = XENT_NODE_INVALID;
	sd->anchor_viewport = (XentSize) {rect.w, rect.h};
	if (sd->virtualized || sd->content_manual || (sd->h_anchor <= 0.0f && sd->v_anchor <= 0.0f)) return;
	ScrollAnchorSearch search = {.ctx = ctx, .store = store, .sd = sd, .viewport = rect, .best = INFINITY};
	( void ) scroll_find_anchor(&search, node);
}

static bool scroll_anchor_bounds(XentCtx *ctx, XentNodeId node, FluxScrollState *sd, XentRect rect, XentRect *out) {
	if (sd->anchor_node == XENT_NODE_INVALID || !xent_node_valid(ctx, sd->anchor_node)) return false;
	XentNodeId p = xent_node_parent(ctx, sd->anchor_node);
	while (p != XENT_NODE_INVALID && p != node) p = xent_node_parent(ctx, p);
	XentRect r = {0};
	if (p != node || !xent_layout_rect(ctx, sd->anchor_node, &r) || r.w <= 0.0f || r.h <= 0.0f) return false;
	*out = scroll_content_bounds(sd, &rect, &r);
	return true;
}

static float scroll_anchored(float offset, float anchor, float old_max, float new_max, float element_delta) {
	if (anchor <= 0.0f) return offset;
	if (anchor >= 1.0f && offset > old_max - SCROLL_EDGE_TOLERANCE) return new_max;
	return offset + element_delta;
}

static void
scroll_apply_anchor(XentCtx *ctx, XentNodeId node, FluxScrollState *sd, XentRect rect, float max_x, float max_y) {
	if (sd->wheel_active || sd->anchor_viewport.h <= 0.0f) return;
	XentRect now = {0};
	XentRect old = sd->anchor_bounds;
	float    dx  = 0.0f;
	float    dy  = 0.0f;
	if (scroll_anchor_bounds(ctx, node, sd, rect, &now)) {
		dx = now.x - old.x + sd->h_anchor * (now.w - old.w - rect.w + sd->anchor_viewport.w);
		dy = now.y - old.y + sd->v_anchor * (now.h - old.h - rect.h + sd->anchor_viewport.h);
	}
	sd->scroll_x = scroll_anchored(sd->scroll_x, sd->h_anchor, sd->max_x, max_x, dx);
	sd->scroll_y = scroll_anchored(sd->scroll_y, sd->v_anchor, sd->max_y, max_y, dy);
}

static void scroll_sync_dmanip_flag(FluxScrollState *sd) {
	if (!sd->dmanip_viewport) return;
	if (flux_dmanip_vpactive(( FluxDManipViewport const * ) sd->dmanip_viewport))
		sd->interacting |= FLUX_SCROLL_INT_DMANIP;
	else sd->interacting &= ( uint8_t ) ~FLUX_SCROLL_INT_DMANIP;
}

bool flux_scroll_sync(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd) {
	FluxScrollState *sd   = ( FluxScrollState * ) nd->component_data;
	XentRect         rect = {0};
	if (!sd || !xent_layout_rect(ctx, node, &rect)) return false;
	scroll_sync_dmanip_flag(sd);
	flux_scroll_measure(ctx, node, sd);
	float max_x = scroll_max(sd->content_w, rect.w);
	float max_y = scroll_max(sd->content_h, rect.h);
	bool  moved = sd->reports && sd->user_moved;
	if (moved) sd->pin_end = 0;
	scroll_apply_anchor(ctx, node, sd, rect, max_x, max_y);
	if (sd->pin_end) sd->scroll_y = max_y;
	sd->scroll_x = fminf(fmaxf(sd->scroll_x, 0.0f), max_x);
	sd->scroll_y = fminf(fmaxf(sd->scroll_y, 0.0f), max_y);
	sd->max_x    = max_x;
	sd->max_y    = max_y;
	scroll_select_anchor(ctx, store, node, sd, rect);
	if (!sd->reports) return false;
	moved             |= sd->sent_early && (sd->scroll_x != sd->reported_x || sd->scroll_y != sd->reported_y);
	sd->sent_early     = 0;
	bool settled       = sd->settle_pending && !sd->wheel_active && !sd->interacting;
	sd->user_moved     = 0;
	sd->reported_x     = sd->scroll_x;
	sd->reported_y     = sd->scroll_y;
	sd->report_scroll  = ( uint8_t ) (moved ? 1 : 0);
	return moved || settled;
}

static XentNodeId scroll_report_target(FluxStore *store, XentNodeId node) {
	XentCtx   *ctx    = flux_store_ctx(store);
	XentNodeId parent = ctx ? xent_node_parent(ctx, node) : XENT_NODE_INVALID;
	if (parent == XENT_NODE_INVALID) return node;
	FluxControlType pt = flux_node_type(store, parent);
	if (pt == FLUX_CONTROL_LIST) {
		XentNodeId gp = xent_node_parent(ctx, parent);
		if (gp != XENT_NODE_INVALID && flux_node_type(store, gp) == FLUX_CONTROL_TREE_VIEW) return gp;
		return parent;
	}
	if (pt == FLUX_CONTROL_LIST_BOX
	    || pt == FLUX_CONTROL_GRID_VIEW
	    || pt == FLUX_CONTROL_ITEMS_REPEATER
	    || pt == FLUX_CONTROL_ITEMS_VIEW)
		return parent;
	return node;
}

static void scroll_emit_event(XtkHost *host, XtkCtrl target, XtkEventId id, FluxScrollState const *sd) {
	XtkEvent event = {
	  .id             = id,
	  .target         = target,
	  .source         = target,
	  .current_target = target,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = XTK_EVENT_CAUSE_USER,
	  .payload        = {
		.kind     = XTK_EVENT_PAYLOAD_SCROLL,
		.u.scroll = {sd->scroll_x, sd->scroll_y, sd->max_x, sd->max_y},
	  },
	};
	flux_host_route(host, &event);
}

void flux_scroll_reportmoved(FluxStore *store, XentNodeId node) {
	FluxScrollState *sd   = reporting_scroll(store, node);
	XtkHost         *host = flux_store_host(store);
	if (!sd || !host || !sd->user_moved) return;
	sd->user_moved = 0;
	sd->sent_early = 1;
	sd->pin_end    = 0;
	sd->scroll_x   = fminf(fmaxf(sd->scroll_x, 0.0f), sd->max_x);
	sd->scroll_y   = fminf(fmaxf(sd->scroll_y, 0.0f), sd->max_y);
	sd->reported_x = sd->scroll_x;
	sd->reported_y = sd->scroll_y;
	scroll_emit_event(host, ( XtkCtrl ) scroll_report_target(store, node), XTK_EVENT_SCROLL, sd);
}

void flux_scroll_report(FluxStore *store, XentNodeId node) {
	FluxScrollState *sd   = reporting_scroll(store, node);
	XtkHost         *host = flux_store_host(store);
	if (!sd || !host) return;
	XtkCtrl target = ( XtkCtrl ) scroll_report_target(store, node);
	if (sd->report_scroll) {
		sd->report_scroll = 0;
		scroll_emit_event(host, target, XTK_EVENT_SCROLL, sd);
	}
	if (sd->settle_pending && !sd->wheel_active && !sd->interacting) {
		sd->settle_pending = 0;
		scroll_emit_event(host, target, XTK_EVENT_SCROLL_COMPLETED, sd);
	}
}
