#include "a11y/flux_uia_ids.h"
#include "controls/behavior/flux_colheader.h"
#include "controls/flux_module.h"
#include "controls/factory/flux_factory.h"
#include "controls/state/flux_scroll_state.h"
#include "controls/factory/flux_init_container.h"
#include "render/flux_anim.h"
#include "runtime/flux_anim_driver.h"
#include "runtime/flux_str.h"
#include "store/flux_node_rec.h"
#include "render/flux_render_snap.h"
#include "fluxent/flux_host.h"
#include "fluxent/flux_window.h"

#include <math.h>
#include <stdlib.h>
#include <windows.h>

static FluxColItemState *item_data(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	return nd && nd->component_type == FLUX_CONTROL_COLITEM ? ( FluxColItemState * ) nd->component_data : NULL;
}

static FluxColHeaderState *header_data(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	return nd && nd->component_type == FLUX_CONTROL_COLHEADER ? ( FluxColHeaderState * ) nd->component_data : NULL;
}

static XentNodeId header_track(FluxColHeaderState const *h) {
	return h && h->track != XENT_NODE_INVALID ? h->track : (h ? h->node : XENT_NODE_INVALID);
}

static FluxColHeaderState *item_header(FluxColItemState const *d) {
	XentNodeId          p = xent_node_parent(d->ctx, d->node);
	FluxColHeaderState *h = header_data(d->store, p);
	return h ? h : header_data(d->store, xent_node_parent(d->ctx, p));
}

static void apply_track_scroll(FluxColHeaderState *h) {
	FluxNodeRec *tnd = flux_store_find(h->store, header_track(h));
	if (tnd) tnd->render_translate_x = -h->scroll_x;
}

static void repaint(FluxColHeaderState const *h) {
	if (h && h->window) flux_window_redraw(h->window);
}

static void route(FluxColItemState const *d, XtkEventId id, XtkEventPayload payload) {
	XtkHost *host = flux_store_host(d->store);
	if (!host) return;
	XtkEvent event = {
	  .id             = id,
	  .target         = ( XtkCtrl ) d->node,
	  .source         = ( XtkCtrl ) d->node,
	  .current_target = ( XtkCtrl ) d->node,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = XTK_EVENT_CAUSE_USER,
	  .payload        = payload,
	};
	flux_host_route(host, &event);
}

static FluxColPart part_at(FluxColItemState const *d, float x) {
	return d->resizable && x >= d->width - FLUX_COL_SPLITTER_W ? FLUX_COL_PART_SPLITTER : FLUX_COL_PART_BUTTON;
}

static float clamp_width(FluxColItemState const *d, float w) {
	if (w < d->min_width) w = d->min_width;
	if (w > d->max_width) w = d->max_width;
	return fmaxf(w, 2.0f * FLUX_COL_SPLITTER_W + 1.0f);
}

static void apply_width(FluxColItemState *d, float w) {
	d->width = w;
	xent_setw(d->ctx, d->node, w);
}

static void user_resize(FluxColItemState *d, float w) {
	w = clamp_width(d, w);
	if (w == d->width) return;
	apply_width(d, w);
	route(d, XTK_EVENT_RESIZE, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_F32, .u.f32 = w});
}

static float item_left(FluxColHeaderState const *h, XentNodeId node) {
	XentRect tr = {0}, ir = {0};
	xent_layout_rect(h->ctx, header_track(h), &tr);
	xent_layout_rect(h->ctx, node, &ir);
	return ir.x - tr.x;
}

static float item_width(FluxColHeaderState const *h, XentNodeId node) {
	XentRect ir = {0};
	xent_layout_rect(h->ctx, node, &ir);
	return ir.w;
}

static void set_offset(FluxColHeaderState *h, XentNodeId node, float offset, bool animate) {
	FluxColItemState *d  = item_data(h->store, node);
	FluxNodeRec      *nd = flux_store_find(h->store, node);
	if (!d || !nd || (d->offset_to == offset && (animate || !d->offset_anim))) return;
	d->offset_from  = nd->render_translate_x;
	d->offset_to    = offset;
	d->offset_start = flux_anim_now();
	d->offset_anim  = animate;
	if (!animate) nd->render_translate_x = offset;
	if (animate && !h->animating) {
		h->animating = true;
		flux_anim_register(h, flux_colheader_step);
	}
}

static bool step_item(FluxColHeaderState *h, XentNodeId node, unsigned long now) {
	FluxColItemState *d  = item_data(h->store, node);
	FluxNodeRec      *nd = flux_store_find(h->store, node);
	if (!d || !nd || !d->offset_anim) return false;
	float t = ( float ) (now - d->offset_start) / ( float ) FLUX_COL_REORDER_MS;
	if (t >= 1.0f) {
		nd->render_translate_x = d->offset_to;
		d->offset_anim         = false;
		return false;
	}
	float e                = flux_cubic_bezier(t, 0.8f, 0.0f, 0.2f, 1.0f);
	nd->render_translate_x = d->offset_from + (d->offset_to - d->offset_from) * e;
	return true;
}

bool flux_colheader_step(void *ctx, unsigned long now) {
	FluxColHeaderState *h      = ( FluxColHeaderState * ) ctx;
	bool                active = false;
	for (XentNodeId c = xent_node_first(h->ctx, header_track(h)); c != XENT_NODE_INVALID; c = xent_node_next(h->ctx, c))
		active |= step_item(h, c, now);
	repaint(h);
	h->animating = active;
	return active;
}

static void set_opacity(FluxStore *store, XentNodeId node, float opacity) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (nd) nd->render_opacity = opacity;
}

static void end_reorder(FluxColHeaderState *h, bool committed) {
	if (h->drag != XENT_NODE_INVALID && h->reordering) {
		for (XentNodeId c = xent_node_first(h->ctx, header_track(h)); c != XENT_NODE_INVALID;
		  c               = xent_node_next(h->ctx, c))
			set_offset(h, c, 0.0f, !committed);
		set_opacity(h->store, h->drag, 1.0f);
	}
	h->drag       = XENT_NODE_INVALID;
	h->reordering = false;
	h->target     = -1;
	repaint(h);
}

static float last_right(FluxColHeaderState const *h) {
	XentNodeId last = xent_node_last(h->ctx, header_track(h));
	return last == XENT_NODE_INVALID ? 0.0f : item_left(h, last) + item_width(h, last);
}

static void reflow_one(FluxColHeaderState *h, XentNodeId c, int i, int dragged, float x, float dw, bool *found) {
	float left   = item_left(h, c);
	float center = left + item_width(h, c) * 0.5f;
	float offset = 0.0f;
	if (i > dragged && x > center) {
		offset    = -dw;
		h->target = i;
	}
	else if (i < dragged && x < center) {
		offset = dw;
		if (!*found) h->target = i;
		*found = true;
	}
	set_offset(h, c, offset, true);
}

static void reflow(FluxColHeaderState *h, float x) {
	int        dragged = 0;
	float      dw      = item_width(h, h->drag);
	XentNodeId track   = header_track(h);
	for (XentNodeId c = xent_node_first(h->ctx, track); c != h->drag && c != XENT_NODE_INVALID;
	  c               = xent_node_next(h->ctx, c))
		dragged++;
	bool found = false;
	int  i     = 0;
	h->target  = -1;
	for (XentNodeId c = xent_node_first(h->ctx, track); c != XENT_NODE_INVALID; c = xent_node_next(h->ctx, c), i++)
		if (c != h->drag) reflow_one(h, c, i, dragged, x, dw, &found);
}

static XentNodeId scroll_owner(FluxColHeaderState const *h) {
	for (XentNodeId p = xent_node_parent(h->ctx, h->node); p != XENT_NODE_INVALID; p = xent_node_parent(h->ctx, p))
		if (flux_node_type(h->store, p) == FLUX_CONTROL_SCROLL) return p;
	return XENT_NODE_INVALID;
}

static float edge_step(float at, float span) {
	if (at < FLUX_COL_SCROLL_MARGIN) return -FLUX_COL_SCROLL_STEP;
	return at > span - FLUX_COL_SCROLL_MARGIN ? FLUX_COL_SCROLL_STEP : 0.0f;
}

static void autoscroll_self(FluxColHeaderState *h, float x, float w) {
	if (h->max_scroll_x <= 0.0f) return;
	float next = fminf(fmaxf(h->scroll_x + edge_step(x - h->scroll_x, w), 0.0f), h->max_scroll_x);
	if (next == h->scroll_x) return;
	h->scroll_x   = next;
	h->user_moved = true;
	apply_track_scroll(h);
}

static void autoscroll(FluxColHeaderState *h, float x) {
	XentNodeId       scroll = scroll_owner(h);
	FluxNodeRec     *nd     = scroll == XENT_NODE_INVALID ? NULL : flux_store_find(h->store, scroll);
	FluxScrollState *sd     = nd ? ( FluxScrollState * ) nd->component_data : NULL;
	XentRect         sr = {0}, hr = {0};
	xent_layout_rect(h->ctx, h->node, &hr);
	if (!sd) {
		autoscroll_self(h, x, hr.w);
		return;
	}
	xent_layout_rect(h->ctx, scroll, &sr);
	float max = sd->content_w - sr.w;
	float dx  = edge_step(flux_scroll_start(sd, &hr, &sr) + x - sd->scroll_x, sr.w);
	if (max > 0.0f && dx != 0.0f)
		flux_scroll_request(h->store, scroll, fminf(fmaxf(sd->scroll_x + dx, 0.0f), max), NAN);
}

static bool begin_reorder(FluxColHeaderState *h, float x) {
	float threshold = h->touch ? FLUX_COL_DRAG_TOUCH : FLUX_COL_DRAG_MOUSE;
	if (fabsf(x - h->press_x) < threshold) return false;
	h->reordering = true;
	h->ghost_left = item_left(h, h->drag);
	h->ghost_w    = item_width(h, h->drag);
	set_opacity(h->store, h->drag, 0.0f);
	return true;
}

static void move_reorder(FluxColHeaderState *h, float x) {
	if (h->drag == XENT_NODE_INVALID || (!h->reordering && !begin_reorder(h, x))) return;
	float max  = fmaxf(0.0f, last_right(h) - h->ghost_w);
	h->ghost_x = fminf(fmaxf(h->ghost_left + x - h->press_x, 0.0f), max);
	autoscroll(h, x);
	reflow(h, x);
	repaint(h);
}

static void commit_reorder(FluxColHeaderState *h) {
	FluxColItemState *d      = item_data(h->store, h->drag);
	int               target = h->target;
	end_reorder(h, target >= 0);
	if (d && target >= 0)
		route(d, XTK_EVENT_REORDER, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = target});
}

static float header_x(FluxColItemState const *d, FluxColHeaderState const *h, float local_x) {
	return item_left(h, d->node) + local_x;
}

static void col_down(void *ctx, float x, float y, int clicks) {
	( void ) y;
	FluxColItemState *d = ( FluxColItemState * ) ctx;
	d->press_part       = ( uint8_t ) part_at(d, x);
	d->press_x          = x;
	d->press_width      = d->width;
	if (d->press_part == FLUX_COL_PART_SPLITTER) {
		if (clicks == 2) route(d, XTK_EVENT_FIT, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_NONE});
		return;
	}
	FluxColHeaderState *h  = item_header(d);
	FluxNodeRec        *nd = flux_store_find(d->store, d->node);
	flux_tilt_press(&d->tilt, d->button, x + FLUX_COL_CELL_OVERLAP, y);
	if (!h) return;
	end_reorder(h, false);
	h->drag    = d->node;
	h->touch   = nd && nd->state.pointer_type == FLUX_POINTER_TOUCH;
	h->press_x = header_x(d, h, x);
}

static void col_move(void *ctx, float x, float y) {
	( void ) y;
	FluxColItemState *d = ( FluxColItemState * ) ctx;
	if (d->press_part == FLUX_COL_PART_SPLITTER) {
		user_resize(d, d->press_width + x - d->press_x);
		return;
	}
	FluxColHeaderState *h = d->press_part == FLUX_COL_PART_BUTTON ? item_header(d) : NULL;
	if (h && h->drag == d->node) move_reorder(h, header_x(d, h, x));
}

static bool col_release(void *ctx) {
	FluxColItemState   *d    = ( FluxColItemState * ) ctx;
	FluxColPart         part = ( FluxColPart ) d->press_part;
	FluxColHeaderState *h    = item_header(d);
	d->press_part            = FLUX_COL_PART_NONE;
	flux_tilt_release(&d->tilt);
	if (part == FLUX_COL_PART_SPLITTER) return true;
	if (!h || !h->reordering || h->drag != d->node) {
		if (h) h->drag = XENT_NODE_INVALID;
		d->press_part = ( uint8_t ) part;
		return false;
	}
	commit_reorder(h);
	return true;
}

static void col_click(void *ctx) {
	FluxColItemState *d    = ( FluxColItemState * ) ctx;
	FluxColPart       part = d->press_part ? ( FluxColPart ) d->press_part : ( FluxColPart ) d->focus_part;
	d->press_part          = FLUX_COL_PART_NONE;
	if (part == FLUX_COL_PART_BUTTON && d->sortable)
		route(d, XTK_EVENT_INVOKE, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_NONE});
}

bool flux_colitem_uiainvoke(FluxStore *store, XentNodeId node) {
	FluxColItemState *d = item_data(store, node);
	if (!d || !d->sortable) return false;
	route(d, XTK_EVENT_INVOKE, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_NONE});
	return true;
}

unsigned flux_colitem_uialive(FluxStore *store, XentNodeId node) {
	FluxColItemState *d = item_data(store, node);
	return d && d->sortable ? ~0u : ~( unsigned ) FLUX_UIA_P_INVOKE;
}

static void col_cancel(void *ctx) {
	FluxColItemState   *d = ( FluxColItemState * ) ctx;
	FluxColHeaderState *h = item_header(d);
	d->press_part         = FLUX_COL_PART_NONE;
	flux_tilt_release(&d->tilt);
	if (h && h->drag == d->node) end_reorder(h, false);
}

static bool col_key_reorder(FluxColItemState const *d, FluxColHeaderState const *h, FluxKey key) {
	if (!h || d->focus_part != FLUX_COL_PART_BUTTON || !flux_key_held(FLUX_KEY_ALT)) return false;
	if (key != FLUX_KEY_LEFT && key != FLUX_KEY_RIGHT) return false;
	int dir = (key == FLUX_KEY_LEFT ? -1 : 1) * (xent_resolved_dir(d->ctx, d->node) == XENT_DIRECTION_RTL ? -1 : 1);
	XentNodeId track = header_track(h);
	int        idx = -1, count = 0;
	for (XentNodeId c = xent_node_first(h->ctx, track); c != XENT_NODE_INVALID; c = xent_node_next(h->ctx, c), count++)
		if (c == d->node) idx = count;
	int to = idx + dir;
	if (idx >= 0 && to >= 0 && to < count)
		route(d, XTK_EVENT_REORDER, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = to});
	return true;
}

static bool col_key(void *ctx, FluxKey key, bool down) {
	FluxColItemState   *d = ( FluxColItemState * ) ctx;
	FluxColHeaderState *h = item_header(d);
	if (!down) return false;
	if (key == FLUX_KEY_ESCAPE && h && h->reordering) {
		end_reorder(h, false);
		return true;
	}
	if (col_key_reorder(d, h, key)) return true;
	bool activate = key == FLUX_KEY_ENTER || key == FLUX_KEY_SPACE;
	if (activate) return d->focus_part == FLUX_COL_PART_SPLITTER || !d->sortable;
	if (d->focus_part != FLUX_COL_PART_SPLITTER || (key != FLUX_KEY_LEFT && key != FLUX_KEY_RIGHT)) return false;
	float step = flux_key_held(FLUX_KEY_CONTROL) ? 5.0f : 1.0f;
	user_resize(d, d->width + (key == FLUX_KEY_LEFT ? -step : step));
	return true;
}

static bool col_tab(void *ctx, bool shift, bool entering) {
	FluxColItemState *d     = ( FluxColItemState * ) ctx;
	FluxColPart       split = d->resizable ? FLUX_COL_PART_SPLITTER : FLUX_COL_PART_BUTTON;
	if (entering) {
		d->focus_part = ( uint8_t ) (shift ? split : FLUX_COL_PART_BUTTON);
		return true;
	}
	if (!shift && d->focus_part == FLUX_COL_PART_BUTTON && d->resizable) {
		d->focus_part = FLUX_COL_PART_SPLITTER;
		return true;
	}
	if (shift && d->focus_part == FLUX_COL_PART_SPLITTER) {
		d->focus_part = FLUX_COL_PART_BUTTON;
		return true;
	}
	return false;
}

static void col_focus(void *ctx) {
	FluxColItemState *d = ( FluxColItemState * ) ctx;
	if (!d->focus_part) d->focus_part = FLUX_COL_PART_BUTTON;
}

static void col_blur(void *ctx) { (( FluxColItemState * ) ctx)->focus_part = FLUX_COL_PART_NONE; }

static void colitem_destroy(void *data) {
	FluxColItemState *d = ( FluxColItemState * ) data;
	if (!d) return;
	flux_tilt_stop(&d->tilt);
	flux_str_free(d->text);
	free(d);
}

static void colheader_destroy(void *data) {
	flux_anim_unregister(data);
	free(data);
}

static void wire_item(FluxNodeRec *nd, FluxColItemState *d) {
	nd->behavior = (FluxNodeBehavior) {
	  .on_pointer_down     = col_down,
	  .on_pointer_down_ctx = d,
	  .on_pointer_move     = col_move,
	  .on_pointer_move_ctx = d,
	  .on_release          = col_release,
	  .on_release_ctx      = d,
	  .on_click            = col_click,
	  .on_click_ctx        = d,
	  .on_cancel           = col_cancel,
	  .on_cancel_ctx       = d,
	  .on_key              = col_key,
	  .on_key_ctx          = d,
	  .on_tab              = col_tab,
	  .on_tab_ctx          = d,
	  .on_focus            = col_focus,
	  .on_focus_ctx        = d,
	  .on_blur             = col_blur,
	  .on_blur_ctx         = d,
	};
}

XentNodeId flux_colitem_init(XentCtx *ctx, FluxStore *store, FluxWindow *window) {
	XentNodeId        node = flux_factory_createnode(ctx, store, XENT_NODE_INVALID, FLUX_CONTROL_COLITEM);
	FluxNodeRec      *nd   = node == XENT_NODE_INVALID ? NULL : flux_store_find(store, node);
	FluxColItemState *d    = nd ? ( FluxColItemState * ) calloc(1, sizeof(*d)) : NULL;
	if (!d) return node == XENT_NODE_INVALID ? node : flux_factory_failnode(ctx, store, node);
	*d = (FluxColItemState) {
	  .ctx       = ctx,
	  .store     = store,
	  .node      = node,
	  .pad       = {FLUX_COL_PAD_H, 0.0f, FLUX_COL_PAD_H, 0.0f},
	  .min_width = 50.0f,
	  .max_width = 800.0f,
	  .sortable  = true,
	  .resizable = true,
	  .tilt      = {.store = store, .window = window}
    };
	nd->component_data         = d;
	nd->destroy_component_data = colitem_destroy;
	wire_item(nd, d);
	xent_setproto(ctx, node, XENT_PROTOCOL_FLEX);
	xent_setflexdir(ctx, node, XENT_FLEX_ROW);
	xent_setitems(ctx, node, XENT_FLEX_ALIGN_STRETCH);
	xent_setfit(ctx, node, false, true);
	d->button           = flux_factory_createnode(ctx, store, node, FLUX_CONTROL_COLBUTTON);
	FluxNodeRec *button = flux_store_find(store, d->button);
	if (!button) return flux_factory_failnode(ctx, store, node);
	button->component_data = d;
	xent_setproto(ctx, d->button, XENT_PROTOCOL_FLEX);
	xent_setflexdir(ctx, d->button, XENT_FLEX_COLUMN);
	xent_setitems(ctx, d->button, XENT_FLEX_ALIGN_STRETCH);
	xent_setjustify(ctx, d->button, XENT_FLEX_JUSTIFY_CENTER);
	xent_setgrow(ctx, d->button, 1.0f);
	xent_setbasis(ctx, d->button, 0.0f);
	xent_setfit(ctx, d->button, false, true);
	xent_setp(ctx, d->button, d->pad);
	apply_width(d, 200.0f);
	xent_setshrink(ctx, node, 0.0f);
	xent_sem_setrole(ctx, node, XENT_SEM_ROLE_BUTTON);
	xent_setfocusable(ctx, node, true);
	return node;
}

XentNodeId flux_colitem_content(FluxStore *store, XentNodeId node) {
	FluxColItemState *d = item_data(store, node);
	return d && d->button != XENT_NODE_INVALID ? d->button : node;
}

static FluxUiaHooks const col_uia_hidden = {.role = FLUX_UIA_HIDDEN};

XentNodeId                flux_colheader_init(XentCtx *ctx, FluxStore *store, FluxWindow *window) {
	XentNodeId          node = flux_factory_createnode(ctx, store, XENT_NODE_INVALID, FLUX_CONTROL_COLHEADER);
	FluxNodeRec        *nd   = node == XENT_NODE_INVALID ? NULL : flux_store_find(store, node);
	FluxColHeaderState *h    = nd ? ( FluxColHeaderState * ) calloc(1, sizeof(*h)) : NULL;
	if (!h) return node == XENT_NODE_INVALID ? node : flux_factory_failnode(ctx, store, node);
	XentNodeId   track = flux_factory_createnode(ctx, store, node, FLUX_CONTROL_CONTAINER);
	FluxNodeRec *tnd   = track == XENT_NODE_INVALID ? NULL : flux_store_find(store, track);
	if (!tnd) {
		free(h);
		return flux_factory_failnode(ctx, store, node);
	}
	*h = (FluxColHeaderState) {
	  .ctx    = ctx,
	  .store  = store,
	  .node   = node,
	  .track  = track,
	  .window = window,
	  .drag   = XENT_NODE_INVALID,
	  .target = -1};
	nd->component_data         = h;
	nd->destroy_component_data = colheader_destroy;
	nd->clips_children         = true;
	tnd->uia                   = &col_uia_hidden;
	xent_setproto(ctx, node, XENT_PROTOCOL_FLEX);
	xent_setflexdir(ctx, node, XENT_FLEX_ROW);
	xent_setitems(ctx, node, XENT_FLEX_ALIGN_STRETCH);
	xent_setminsize(ctx, node, (XentSize) {0.0f, FLUX_COL_HEADER_H});
	xent_setfit(ctx, node, false, true);
	xent_setproto(ctx, track, XENT_PROTOCOL_FLEX);
	xent_setflexdir(ctx, track, XENT_FLEX_ROW);
	xent_setitems(ctx, track, XENT_FLEX_ALIGN_STRETCH);
	xent_setfit(ctx, track, true, true);
	xent_setshrink(ctx, track, 0.0f);
	return node;
}

XentNodeId flux_colheader_content(FluxStore *store, XentNodeId node) {
	FluxColHeaderState *h = header_data(store, node);
	return h && h->track != XENT_NODE_INVALID ? h->track : node;
}

void flux_colheader_retarget(XentCtx *ctx, FluxStore *store, XentNodeId node) {
	FluxColHeaderState *h = header_data(store, node);
	if (!h) return;
	h->ctx  = ctx;
	h->node = node;
}

bool flux_colheader_sync(XentCtx *ctx, FluxNodeRec *nd) {
	FluxColHeaderState *h  = nd ? ( FluxColHeaderState * ) nd->component_data : NULL;
	XentRect            vr = {0}, tr = {0};
	if (!h || !xent_layout_rect(ctx, h->node, &vr) || !xent_layout_rect(ctx, header_track(h), &tr)) return false;
	float max_x     = fmaxf(0.0f, tr.w - vr.w);
	float clamped   = fminf(fmaxf(h->scroll_x, 0.0f), max_x);
	bool  moved     = h->user_moved || clamped != h->reported_x || max_x != h->reported_max_x;
	h->scroll_x     = clamped;
	h->max_scroll_x = max_x;
	h->user_moved   = false;
	apply_track_scroll(h);
	return moved;
}

void flux_colheader_report(FluxStore *store, XentNodeId node) {
	FluxColHeaderState *h    = header_data(store, node);
	XtkHost            *host = flux_store_host(store);
	if (!h || !host) return;
	h->reported_x     = h->scroll_x;
	h->reported_max_x = h->max_scroll_x;
	XtkEvent event    = {
	   .id             = XTK_EVENT_SCROLL,
	   .target         = ( XtkCtrl ) node,
	   .source         = ( XtkCtrl ) node,
	   .current_target = ( XtkCtrl ) node,
	   .phase          = XTK_EVENT_PHASE_TARGET,
	   .cause          = XTK_EVENT_CAUSE_USER,
	   .payload        = {
		 .kind     = XTK_EVENT_PAYLOAD_SCROLL,
		 .u.scroll = {h->scroll_x, 0.0f, h->max_scroll_x, 0.0f},
      },
	};
	flux_host_route(host, &event);
}

void flux_colheader_reportmoved(FluxStore *store, XentNodeId node) {
	FluxColHeaderState *h = header_data(store, node);
	if (!h || !h->user_moved) return;
	h->user_moved = false;
	flux_colheader_report(store, node);
}

bool flux_colheader_wheel(FluxStore *store, XentNodeId node, float *remaining_x) {
	FluxColHeaderState *h = header_data(store, node);
	if (!h || !remaining_x || *remaining_x == 0.0f || h->max_scroll_x <= 0.0f) return false;
	float sign = xent_resolved_dir(h->ctx, h->node) == XENT_DIRECTION_RTL ? -1.0f : 1.0f;
	float req  = *remaining_x * sign;
	float next = fminf(fmaxf(h->scroll_x + req, 0.0f), h->max_scroll_x);
	float used = next - h->scroll_x;
	if (used == 0.0f) return false;
	h->scroll_x    = next;
	h->user_moved  = true;
	*remaining_x  -= used * sign;
	apply_track_scroll(h);
	repaint(h);
	return *remaining_x == 0.0f;
}

void flux_colheader_setscrollx(FluxStore *store, XentNodeId node, float x) {
	FluxColHeaderState *h = header_data(store, node);
	if (!h || isnan(x) || isinf(x)) return;
	float next = fmaxf(0.0f, x);
	if (h->max_scroll_x > 0.0f) next = fminf(next, h->max_scroll_x);
	if (next == h->reported_x && next == h->scroll_x) return;
	h->scroll_x   = next;
	h->reported_x = next;
	apply_track_scroll(h);
}

void flux_colitem_retarget(XentCtx *ctx, FluxStore *store, XentNodeId node) {
	FluxColItemState *d = item_data(store, node);
	if (!d) return;
	d->ctx  = ctx;
	d->node = node;
}

void flux_colitem_settext(FluxStore *store, XentNodeId node, char const *text) {
	FluxColItemState *d = item_data(store, node);
	if (!d) return;
	flux_str_replace(&d->text, text);
	xent_sem_setlabel(d->ctx, node, text ? text : "");
}

void flux_colitem_setwidth(FluxStore *store, XentNodeId node, float width) {
	FluxColItemState *d = item_data(store, node);
	if (d) apply_width(d, clamp_width(d, width));
}

void flux_colitem_setmin(FluxStore *store, XentNodeId node, float width) {
	FluxColItemState *d = item_data(store, node);
	if (d) d->min_width = width;
}

void flux_colitem_setmax(FluxStore *store, XentNodeId node, float width) {
	FluxColItemState *d = item_data(store, node);
	if (d) d->max_width = width;
}

void flux_colitem_setalign(FluxStore *store, XentNodeId node, uint32_t align) {
	FluxColItemState *d = item_data(store, node);
	if (d) d->align = ( uint8_t ) align;
}

void flux_colitem_setsort(FluxStore *store, XentNodeId node, uint32_t sort) {
	FluxColItemState *d = item_data(store, node);
	if (d) d->sort = ( uint8_t ) sort;
}

void flux_colitem_setsortable(FluxStore *store, XentNodeId node, bool sortable) {
	FluxColItemState *d = item_data(store, node);
	if (d) d->sortable = sortable;
}

void flux_colitem_setresizable(FluxStore *store, XentNodeId node, bool resizable) {
	FluxColItemState *d = item_data(store, node);
	if (!d) return;
	d->resizable = resizable;
	if (!resizable && d->focus_part == FLUX_COL_PART_SPLITTER) d->focus_part = FLUX_COL_PART_BUTTON;
}

void flux_colitem_setpad(FluxStore *store, XentNodeId node, XentInsets pad) {
	FluxColItemState *d = item_data(store, node);
	if (!d) return;
	d->pad = pad;
	xent_setp(d->ctx, d->button, pad);
}

int flux_colitem_cursor(FluxStore *store, XentNodeId node) {
	FluxColItemState *d  = item_data(store, node);
	FluxNodeRec      *nd = flux_store_find(store, node);
	if (!d || !nd) return FLUX_CURSOR_ARROW;
	bool over = nd->hover_local_x >= 0.0f && part_at(d, nd->hover_local_x) == FLUX_COL_PART_SPLITTER;
	return over || d->press_part == FLUX_COL_PART_SPLITTER ? FLUX_CURSOR_SIZEWE : FLUX_CURSOR_ARROW;
}

static FluxColItemSnap snap_item(FluxColItemState const *d) {
	return (FluxColItemSnap) {
	  .label       = d->text,
	  .pad         = d->pad,
	  .align       = d->align,
	  .sort        = d->sort,
	  .sortable    = d->sortable,
	  .resizable   = d->resizable,
	  .has_content = d->button != XENT_NODE_INVALID && xent_node_first(d->ctx, d->button) != XENT_NODE_INVALID,
	  .press_part  = d->press_part,
	  .focus_part  = d->focus_part,
	};
}

void flux_snap_colitem(FluxSnapCtx const *ctx) {
	ctx->snap->u.col_item = snap_item(( FluxColItemState const * ) ctx->data);
}

void flux_snap_colbutton(FluxSnapCtx const *ctx) {
	FluxColItemState const *d     = ( FluxColItemState const * ) ctx->data;
	FluxNodeRec const      *nd    = flux_store_find(d->store, d->node);
	float                   split = d->resizable ? d->width - FLUX_COL_SPLITTER_W : d->width;
	ctx->snap->u.col_item         = snap_item(d);
	if (!nd) return;
	ctx->snap->u.col_item.hover   = nd->state.hovered && nd->hover_local_x >= 0.0f && nd->hover_local_x < split;
	ctx->snap->u.col_item.pressed = nd->state.pressed && d->press_part == FLUX_COL_PART_BUTTON;
}

void flux_snap_colheader(FluxSnapCtx const *ctx) {
	FluxColHeaderState const *h = ( FluxColHeaderState const * ) ctx->data;
	FluxColItemState const   *d = h->reordering ? item_data(h->store, h->drag) : NULL;
	if (!d) return;
	ctx->snap->u.col_header = (FluxColHeaderSnap) {
	  .ghost = true, .ghost_x = h->ghost_x - h->scroll_x, .ghost_w = h->ghost_w, .item = snap_item(d)};
	ctx->snap->u.col_header.item.press_part = FLUX_COL_PART_BUTTON;
	ctx->snap->u.col_header.item.pressed    = true;
}
