#include "flux_input_internal.h"
#include "controls/behavior/flux_colheader.h"
#include "controls/behavior/flux_refresh_internal.h"
#include "store/flux_node_rec.h"
#include "controls/flux_module.h"

#include "controls/factory/flux_init_container.h"

#include <assert.h>
#include <windows.h>

#define FLUX_TOUCH_PAN_THRESHOLD 10.0f

typedef struct InputScrollHit {
	XentNodeId        node;
	FluxScrollState  *data;
	FluxRect          bounds;
	FluxScrollBarGeom geom;
} InputScrollHit;

typedef struct InputScrollAxis {
	int             axis;
	bool            has_bar;
	FluxRect const *bar;
	FluxRect const *dec_btn;
	FluxRect const *inc_btn;
	FluxRect const *track;
	FluxRect const *thumb;
	float          *scroll;
	uint8_t        *dec_pressed;
	uint8_t        *inc_pressed;
	float           pointer;
	float           page_delta;
	float           max_scroll;
} InputScrollAxis;

typedef struct InputScrollDelta {
	FluxScrollState *data;
	FluxRect const  *bounds;
	float           *scroll;
	float            delta;
	uint8_t         *pressed;
} InputScrollDelta;

static double now_seconds(void) {
	LARGE_INTEGER f, c;
	if (!QueryPerformanceFrequency(&f) || !QueryPerformanceCounter(&c)) return 0.0;
	return ( double ) c.QuadPart / ( double ) f.QuadPart;
}

static float input_clampf(float value, float min_value, float max_value) {
	if (value < min_value) return min_value;
	if (value > max_value) return max_value;
	return value;
}

static FluxScrollState *input_scroll_data(FluxInput const *input, XentNodeId node) {
	return flux_module_pan(input->store, node);
}

static void input_scroll_changed(FluxScrollState *sd, float old_x, float old_y) {
	if (sd->scroll_x == old_x && sd->scroll_y == old_y) return;
	sd->user_moved     = 1;
	sd->settle_pending = 1;
	flux_scroll_offsetchanged(sd);
}

XentNodeId input_scrollable_ancestor(FluxInput *input, XentNodeId node) {
	for (; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node)) {
		FluxScrollState *sd   = input_scroll_data(input, node);
		XentRect         rect = {0};
		if (!sd || (sd->h_locked && sd->v_locked) || !xent_layout_rect(input->ctx, node, &rect)) continue;
		if ((!sd->v_locked && sd->content_h > rect.h) || (!sd->h_locked && sd->content_w > rect.w)) return node;
	}
	return XENT_NODE_INVALID;
}

static XentNodeId input_nearest_scroll_node(FluxInput *input, XentNodeId node) {
	while (node != XENT_NODE_INVALID) {
		if (flux_node_type(input->store, node) == FLUX_CONTROL_SCROLL) return node;
		node = xent_node_parent(input->ctx, node);
	}
	return XENT_NODE_INVALID;
}

static void input_apply_parent_scroll_offset(FluxInput const *input, XentNodeId parent, float *ox, float *oy) {
	if (flux_node_type(input->store, parent) != FLUX_CONTROL_SCROLL) return;

	FluxScrollState *sd = input_scroll_data(input, parent);
	if (!sd) return;

	*ox -= flux_scroll_offx(sd);
	*oy -= flux_scroll_offy(sd);
}

FluxPoint input_local(XentCtx const *ctx, XentNodeId node, FluxRect const *bounds, float px, float py) {
	float x = px - bounds->x;
	if (xent_resolved_dir(ctx, node) == XENT_DIRECTION_RTL) x = bounds->w - x;
	return (FluxPoint) {x, py - bounds->y};
}

FluxPoint input_hit_point(XentCtx const *ctx, FluxHitResult const *hit) {
	float x = hit->local.x;
	if (xent_resolved_dir(ctx, hit->node) == XENT_DIRECTION_RTL) x = hit->bounds.w - x;
	return (FluxPoint) {hit->bounds.x + x, hit->bounds.y + hit->local.y};
}

void input_node_abs_rect(FluxInput const *input, XentNodeId node, FluxRect *out) {
	XentRect lr = {0};
	xent_layout_rect(input->ctx, node, &lr);
	float      ox = lr.x, oy = lr.y;
	XentNodeId p = xent_node_parent(input->ctx, node);

	while (p != XENT_NODE_INVALID) {
		input_apply_parent_scroll_offset(input, p, &ox, &oy);
		p = xent_node_parent(input->ctx, p);
	}

	out->x = ox;
	out->y = oy;
	out->w = lr.w;
	out->h = lr.h;
}

bool flux_input_pointerinside(FluxInput const *input, XentNodeId node) {
	if (!input || !input->pointer_valid || node == XENT_NODE_INVALID) return false;
	if (!xent_node_valid(input->ctx, node)) return false;
	FluxRect bounds = {0};
	input_node_abs_rect(input, node, &bounds);
	return flux_rect_contains(&bounds, input->pointer.x, input->pointer.y);
}

static void scroll_clamp(FluxScrollState *sd, FluxRect const *b) {
	float max_x = sd->content_w - b->w;
	if (max_x < 0.0f) max_x = 0.0f;
	float max_y = sd->content_h - b->h;
	if (max_y < 0.0f) max_y = 0.0f;
	if (sd->scroll_x < 0.0f) sd->scroll_x = 0.0f;
	if (sd->scroll_x > max_x) sd->scroll_x = max_x;
	if (sd->scroll_y < 0.0f) sd->scroll_y = 0.0f;
	if (sd->scroll_y > max_y) sd->scroll_y = max_y;
}

static bool input_scroll_overlay_hit(FluxInput *input, XentNodeId node, float px, float py, InputScrollHit *out) {
	if (flux_node_type(input->store, node) != FLUX_CONTROL_SCROLL) return false;

	FluxScrollState *sd = input_scroll_data(input, node);
	if (!sd) return false;

	FluxRect bounds;
	input_node_abs_rect(input, node, &bounds);

	FluxScrollBarGeom   geom;
	FluxScrollGeomInput geom_input = {&bounds, sd->content_w, sd->content_h, sd->scroll_x, sd->scroll_y, 1.0f};
	flux_scroll_geomcompute(&geom, &geom_input);

	bool in_v = !sd->v_locked
	         && geom.has_v
	         && sd->content_h > bounds.h
	         && sd->v_vis != FLUX_SCROLL_NEVER
	         && flux_rect_contains(&geom.v_bar, px, py);
	bool in_h = !sd->h_locked
	         && geom.has_h
	         && sd->content_w > bounds.w
	         && sd->h_vis != FLUX_SCROLL_NEVER
	         && flux_rect_contains(&geom.h_bar, px, py);
	if (!in_v && !in_h) return false;

	*out = (InputScrollHit) {.node = node, .data = sd, .bounds = bounds, .geom = geom};
	return true;
}

static bool
input_find_scroll_at_pointer(FluxInput *input, XentNodeId hit_node, float px, float py, InputScrollHit *out) {
	XentNodeId node = hit_node;
	while (node != XENT_NODE_INVALID) {
		if (input_scroll_overlay_hit(input, node, px, py, out)) return true;
		node = xent_node_parent(input->ctx, node);
	}
	return false;
}

static bool input_scroll_drag_active(FluxInput const *input) {
	return input->scroll_drag.axis != 0 && input->scroll_drag.node != XENT_NODE_INVALID;
}

static void input_scroll_drag_reset(FluxInput *input) {
	input->scroll_drag.node = XENT_NODE_INVALID;
	input->scroll_drag.axis = 0;
}

FluxScrollPhase flux_input_scrollphase(FluxInput const *input) {
	if (input->touch.active) return FLUX_SCROLL_TOUCH_PAN;
	if (input->touch.target != XENT_NODE_INVALID) return FLUX_SCROLL_TOUCH_PENDING;
	if (input_scroll_drag_active(input)) return FLUX_SCROLL_THUMB_DRAG;
	return FLUX_SCROLL_IDLE;
}

bool input_update_scroll_drag(FluxInput *input, float px, float py) {
	if (!input_scroll_drag_active(input)) return false;

	FluxScrollState *sd = input_scroll_data(input, input->scroll_drag.node);
	if (!sd) return true;

	float travel = input->scroll_drag.track_len - input->scroll_drag.thumb_len;
	if (travel <= 0.5f || input->scroll_drag.max_scroll <= 0.0f) return true;

	float pointer = input->scroll_drag.axis == 1 ? py : px;
	float delta   = pointer - input->scroll_drag.pointer_start;
	float pct     = delta / travel;
	float target  = input->scroll_drag.scroll_start + pct * input->scroll_drag.max_scroll;
	target        = input_clampf(target, 0.0f, input->scroll_drag.max_scroll);

	float old_x   = sd->scroll_x;
	float old_y   = sd->scroll_y;
	if (input->scroll_drag.axis == 1) sd->scroll_y = target;
	else sd->scroll_x = target;
	sd->last_activity_time = now_seconds();
	input_scroll_changed(sd, old_x, old_y);
	return true;
}

static void input_clear_pressed_for_pan(FluxInput *input) {
	if (input->pressed == XENT_NODE_INVALID) return;

	XentNodeId   pressed           = input->pressed;
	FluxNodeRec *pnd               = flux_store_find(input->store, pressed);
	void         (*cancel)(void *) = pnd ? pnd->behavior.on_cancel : NULL;
	void        *cancel_ctx        = pnd ? pnd->behavior.on_cancel_ctx : NULL;
	if (pnd) {
		pnd->state.pressed = 0;
		input_clear_node_hover(pnd);
	}

	if (input->hovered == pressed) input->hovered = XENT_NODE_INVALID;
	input->pressed = XENT_NODE_INVALID;
	if (cancel) cancel(cancel_ctx);
}

static bool input_should_promote_touch_pan(FluxInput *input, float px, float py) {
	if (input->touch.active) return false;

	float tdx = px - input->touch.start_x;
	float tdy = py - input->touch.start_y;
	return tdx * tdx + tdy * tdy >= FLUX_TOUCH_PAN_THRESHOLD * FLUX_TOUCH_PAN_THRESHOLD;
}

static void input_promote_touch_pan(FluxInput *input, float px, float py) {
	if (!input_should_promote_touch_pan(input, px, py)) return;

	input_clear_pressed_for_pan(input);
	input->touch.active        = true;
	input->touch.just_promoted = true;
	FluxScrollState *sd        = input_scroll_data(input, input->touch.target);
	if (sd) sd->interacting |= FLUX_SCROLL_INT_TOUCH;
}

static XentNodeId input_refresh_root_for_scroll(FluxInput *input, XentNodeId scroll) {
	for (XentNodeId p = xent_node_parent(input->ctx, scroll); p != XENT_NODE_INVALID;
	  p               = xent_node_parent(input->ctx, p))
		if (flux_node_type(input->store, p) == FLUX_CONTROL_REFRESH) return p;
	return XENT_NODE_INVALID;
}

static bool input_refresh_pull(FluxInput *input, XentNodeId refresh, float x, float y, float max_x, float max_y) {
	FluxInputHooks const *h = flux_module_input(input->store, refresh);
	return h && h->pull && h->pull(input->store, refresh, x, y, max_x, max_y);
}

static void input_refresh_end(FluxInput *input, XentNodeId refresh, bool cancel) {
	FluxInputHooks const *h  = flux_module_input(input->store, refresh);
	FluxNodeFn            fn = h ? (cancel ? h->cancel : h->release) : NULL;
	if (fn) fn(input->store, refresh);
}

static void
input_scroll_limits(FluxInput *input, XentNodeId scroll, FluxScrollState const *sd, float *max_x, float *max_y) {
	XentRect rect = {0};
	xent_layout_rect(input->ctx, scroll, &rect);
	*max_x = sd->h_locked ? 0.0f : sd->content_w - rect.w;
	*max_y = sd->v_locked ? 0.0f : sd->content_h - rect.h;
	if (*max_x < 0.0f) *max_x = 0.0f;
	if (*max_y < 0.0f) *max_y = 0.0f;
}

static FluxRefreshCtrl *input_refresh_data(FluxInput *input, XentNodeId refresh) {
	FluxNodeRec *nd = flux_store_find(input->store, refresh);
	return nd ? ( FluxRefreshCtrl * ) nd->component_data : NULL;
}

static bool input_scroll_at_pull_edge(
  FluxInput *input, XentNodeId scroll, FluxScrollState const *sd, FluxRefreshCtrl const *refresh
) {
	float max_x = 0.0f, max_y = 0.0f;
	input_scroll_limits(input, scroll, sd, &max_x, &max_y);
	float const t = FLUX_REFRESH_OFFSET_THRESH;
	switch (refresh->direction) {
	case FLUX_PULL_TOP_TO_BOTTOM : return sd->scroll_y < t;
	case FLUX_PULL_BOTTOM_TO_TOP : return sd->scroll_y > max_y - t;
	case FLUX_PULL_LEFT_TO_RIGHT : return sd->scroll_x < t;
	case FLUX_PULL_RIGHT_TO_LEFT : return sd->scroll_x > max_x - t;
	default                      : return false;
	}
}

static void input_refresh_pull_reset(FluxInput *input) {
	input->refresh_pull = (FluxRefreshPull) {
	  .refresh = XENT_NODE_INVALID,
	  .scroll  = XENT_NODE_INVALID,
	};
}

bool input_setup_refresh_pull(FluxInput *input, FluxHitResult const *hit, float px, float py) {
	input_refresh_pull_reset(input);
	if (input->pointer_type != FLUX_POINTER_MOUSE || hit->node == XENT_NODE_INVALID) return false;

	XentNodeId scroll  = input_nearest_scroll_node(input, hit->node);
	XentNodeId refresh = input_refresh_root_for_scroll(input, scroll);
	if (scroll == XENT_NODE_INVALID || refresh == XENT_NODE_INVALID) return false;

	FluxScrollState *sd = input_scroll_data(input, scroll);
	FluxRefreshCtrl *rd = input_refresh_data(input, refresh);
	if (!sd || !rd || !input_scroll_at_pull_edge(input, scroll, sd, rd)) return false;

	input->refresh_pull = (FluxRefreshPull) {
	  .refresh   = refresh,
	  .scroll    = scroll,
	  .start_x   = px,
	  .start_y   = py,
	  .origin_sx = sd->scroll_x,
	  .origin_sy = sd->scroll_y,
	};
	return true;
}

static bool input_refresh_pull_threshold(FluxRefreshPull const *pull, float px, float py) {
	float dx = px - pull->start_x;
	float dy = py - pull->start_y;
	return dx * dx + dy * dy >= FLUX_TOUCH_PAN_THRESHOLD * FLUX_TOUCH_PAN_THRESHOLD;
}

bool input_drive_refresh_pull(FluxInput *input, float px, float py) {
	FluxRefreshPull *pull = &input->refresh_pull;
	if (pull->refresh == XENT_NODE_INVALID || pull->scroll == XENT_NODE_INVALID) return false;
	if (!pull->active && !input_refresh_pull_threshold(pull, px, py)) return false;

	FluxScrollState *sd = input_scroll_data(input, pull->scroll);
	if (!sd) return pull->active;
	float max_x = 0.0f, max_y = 0.0f;
	input_scroll_limits(input, pull->scroll, sd, &max_x, &max_y);
	float new_sx = pull->origin_sx - (sd->rtl ? pull->start_x - px : px - pull->start_x);
	float new_sy = pull->origin_sy - (py - pull->start_y);
	bool  active = input_refresh_pull(input, pull->refresh, new_sx, new_sy, max_x, max_y);
	if (!pull->active && !active) return false;
	if (!pull->active) {
		input_clear_pressed_for_pan(input);
		pull->active = true;
	}
	float old_x = sd->scroll_x;
	float old_y = sd->scroll_y;
	if (!sd->h_locked) sd->scroll_x = input_clampf(new_sx, 0.0f, max_x);
	if (!sd->v_locked) sd->scroll_y = input_clampf(new_sy, 0.0f, max_y);
	sd->last_activity_time = now_seconds();
	input_scroll_changed(sd, old_x, old_y);
	return true;
}

bool input_finish_refresh_pull(FluxInput *input) {
	bool active = input->refresh_pull.active;
	if (active) input_refresh_end(input, input->refresh_pull.refresh, false);
	input_refresh_pull_reset(input);
	return active;
}

void input_cancel_refresh_pull(FluxInput *input) {
	if (input->refresh_pull.active) input_refresh_end(input, input->refresh_pull.refresh, true);
	input_refresh_pull_reset(input);
}

bool input_drive_touch_pan(FluxInput *input, float px, float py) {
	if (input->pointer_type != FLUX_POINTER_TOUCH || input->touch.target == XENT_NODE_INVALID) return false;

	input_promote_touch_pan(input, px, py);
	if (!input->touch.active) return input->pressed == input->touch.target;

	FluxScrollState *sd = input_scroll_data(input, input->touch.target);
	if (!sd) return true;

	float max_x = 0.0f, max_y = 0.0f;
	input_scroll_limits(input, input->touch.target, sd, &max_x, &max_y);

	float      new_sx  = input->touch.origin_sx - (sd->rtl ? input->touch.start_x - px : px - input->touch.start_x);
	float      new_sy  = input->touch.origin_sy - (py - input->touch.start_y);

	XentNodeId refresh = input_refresh_root_for_scroll(input, input->touch.target);
	if (refresh != XENT_NODE_INVALID) input_refresh_pull(input, refresh, new_sx, new_sy, max_x, max_y);

	float old_x = sd->scroll_x;
	float old_y = sd->scroll_y;
	if (!sd->h_locked) sd->scroll_x = input_clampf(new_sx, 0.0f, max_x);
	if (!sd->v_locked) sd->scroll_y = input_clampf(new_sy, 0.0f, max_y);
	sd->last_activity_time = now_seconds();
	input_scroll_changed(sd, old_x, old_y);
	return true;
}

static bool input_press_scroll_delta(FluxInput *input, InputScrollDelta const *event) {
	float old_x     = event->data->scroll_x;
	float old_y     = event->data->scroll_y;
	*event->scroll += event->delta;
	if (event->pressed) *event->pressed = 1;
	event->data->last_activity_time = now_seconds();
	scroll_clamp(event->data, event->bounds);
	input->pressed = XENT_NODE_INVALID;
	input_scroll_changed(event->data, old_x, old_y);
	return true;
}

static bool input_start_scroll_drag(FluxInput *input, InputScrollHit const *hit, InputScrollAxis const *axis) {
	assert(flux_input_scrollphase(input) != FLUX_SCROLL_TOUCH_PAN);
	input->scroll_drag.node           = hit->node;
	input->scroll_drag.axis           = axis->axis;
	input->scroll_drag.pointer_start  = axis->pointer;
	input->scroll_drag.scroll_start   = *axis->scroll;
	input->scroll_drag.track_len      = axis->axis == 1 ? axis->track->h : axis->track->w;
	input->scroll_drag.thumb_len      = axis->axis == 1 ? axis->thumb->h : axis->thumb->w;
	input->scroll_drag.max_scroll     = axis->max_scroll < 0.0f ? 0.0f : axis->max_scroll;
	hit->data->drag_axis              = ( uint8_t ) axis->axis;
	hit->data->interacting           |= FLUX_SCROLL_INT_DRAG;
	hit->data->last_activity_time     = now_seconds();
	input->pressed                    = XENT_NODE_INVALID;
	return true;
}

static InputScrollAxis input_vertical_scroll_axis(InputScrollHit const *hit, float py) {
	return (InputScrollAxis) {
	  .axis        = 1,
	  .has_bar     = hit->geom.has_v,
	  .bar         = &hit->geom.v_bar,
	  .dec_btn     = &hit->geom.v_up_btn,
	  .inc_btn     = &hit->geom.v_dn_btn,
	  .track       = &hit->geom.v_track,
	  .thumb       = &hit->geom.v_thumb,
	  .scroll      = &hit->data->scroll_y,
	  .dec_pressed = &hit->data->v_up_pressed,
	  .inc_pressed = &hit->data->v_dn_pressed,
	  .pointer     = py,
	  .page_delta  = hit->bounds.h,
	  .max_scroll  = hit->data->content_h - hit->bounds.h,
	};
}

static InputScrollAxis input_horizontal_scroll_axis(InputScrollHit const *hit, float px) {
	return (InputScrollAxis) {
	  .axis        = 2,
	  .has_bar     = hit->geom.has_h,
	  .bar         = &hit->geom.h_bar,
	  .dec_btn     = &hit->geom.h_lf_btn,
	  .inc_btn     = &hit->geom.h_rg_btn,
	  .track       = &hit->geom.h_track,
	  .thumb       = &hit->geom.h_thumb,
	  .scroll      = &hit->data->scroll_x,
	  .dec_pressed = &hit->data->h_lf_pressed,
	  .inc_pressed = &hit->data->h_rg_pressed,
	  .pointer     = px,
	  .page_delta  = hit->bounds.w,
	  .max_scroll  = hit->data->content_w - hit->bounds.w,
	};
}

static bool input_press_scrollbar_axis(FluxInput *input, InputScrollHit const *hit, float px, float py, int axis_id) {
	InputScrollAxis axis   = axis_id == 1 ? input_vertical_scroll_axis(hit, py) : input_horizontal_scroll_axis(hit, px);
	bool            locked = axis_id == 1 ? hit->data->v_locked != 0 : hit->data->h_locked != 0;
	if (!axis.has_bar || locked || axis.max_scroll <= 0.0f || !flux_rect_contains(axis.bar, px, py)) return false;
	if (flux_rect_contains(axis.dec_btn, px, py))
		return input_press_scroll_delta(
		  input,
		  &(InputScrollDelta) {hit->data, &hit->bounds, axis.scroll, -FLUX_SCROLLBAR_SMALL_CHANGE, axis.dec_pressed}
		);
	if (flux_rect_contains(axis.inc_btn, px, py))
		return input_press_scroll_delta(
		  input,
		  &(InputScrollDelta) {hit->data, &hit->bounds, axis.scroll, FLUX_SCROLLBAR_SMALL_CHANGE, axis.inc_pressed}
		);
	if (flux_rect_contains(axis.thumb, px, py)) return input_start_scroll_drag(input, hit, &axis);
	if (!flux_rect_contains(axis.track, px, py)) return false;

	float thumb_start = axis.axis == 1 ? axis.thumb->y : axis.thumb->x;
	float delta       = axis.pointer < thumb_start ? -axis.page_delta : axis.page_delta;
	return input_press_scroll_delta(input, &(InputScrollDelta) {hit->data, &hit->bounds, axis.scroll, delta, NULL});
}

bool input_press_scroll_overlay(FluxInput *input, FluxHitResult const *hit, float px, float py) {
	if (input->pointer_type == FLUX_POINTER_TOUCH || hit->node == XENT_NODE_INVALID) return false;

	InputScrollHit scroll_hit;
	if (!input_find_scroll_at_pointer(input, hit->node, px, py, &scroll_hit)) return false;

	if (input_press_scrollbar_axis(input, &scroll_hit, px, py, 1)) return true;
	return input_press_scrollbar_axis(input, &scroll_hit, px, py, 2);
}

static bool input_touch_pan_blocked_by_control(FluxControlType ct) {
	return ct == FLUX_CONTROL_SLIDER
	    || ct == FLUX_CONTROL_SWITCH
	    || ct == FLUX_CONTROL_TEXT_INPUT
	    || ct == FLUX_CONTROL_PASSWORD_BOX
	    || ct == FLUX_CONTROL_NUMBER_BOX;
}

static bool input_assign_touch_pan_target(FluxInput *input, XentNodeId node) {
	FluxScrollState *sd = input_scroll_data(input, node);
	if (!sd || (sd->h_locked && sd->v_locked)) return false;

	input->touch.target    = node;
	input->touch.origin_sx = sd->scroll_x;
	input->touch.origin_sy = sd->scroll_y;
	return true;
}

bool input_setup_touch_pan(FluxInput *input, FluxHitResult const *hit, float px, float py) {
	input->touch.target  = XENT_NODE_INVALID;
	input->touch.active  = false;
	input->touch.start_x = px;
	input->touch.start_y = py;

	if (input->pointer_type != FLUX_POINTER_TOUCH || hit->node == XENT_NODE_INVALID) return false;

	XentNodeId node = hit->node;
	while (node != XENT_NODE_INVALID) {
		FluxControlType ct = flux_node_type(input->store, node);
		if (ct == FLUX_CONTROL_TEXT_INPUT && input_scrollable_ancestor(input, node) == node)
			return input_assign_touch_pan_target(input, node);
		if (input_touch_pan_blocked_by_control(ct)) return false;
		if (ct == FLUX_CONTROL_SCROLL && input_assign_touch_pan_target(input, node)) return true;
		node = xent_node_parent(input->ctx, node);
	}
	return false;
}

bool input_finish_scroll_drag(FluxInput *input) {
	if (!input_scroll_drag_active(input)) return false;

	FluxScrollState *sd = input_scroll_data(input, input->scroll_drag.node);
	if (sd) {
		sd->drag_axis           = 0;
		sd->interacting        &= ( uint8_t ) ~FLUX_SCROLL_INT_DRAG;
		sd->last_activity_time  = now_seconds();
	}

	input_scroll_drag_reset(input);
	return true;
}

bool input_release_scroll_buttons(FluxInput *input) {
	if (input->scroll_hover_target == XENT_NODE_INVALID) return false;

	FluxScrollState *sd = input_scroll_data(input, input->scroll_hover_target);
	if (!sd) return false;
	if (!sd->v_up_pressed && !sd->v_dn_pressed && !sd->h_lf_pressed && !sd->h_rg_pressed) return false;

	sd->v_up_pressed       = 0;
	sd->v_dn_pressed       = 0;
	sd->h_lf_pressed       = 0;
	sd->h_rg_pressed       = 0;
	sd->last_activity_time = now_seconds();
	return true;
}

bool input_finish_touch_pan(FluxInput *input) {
	if (!input->touch.active) return false;

	if (input->touch.target != XENT_NODE_INVALID) {
		FluxScrollState *sd = input_scroll_data(input, input->touch.target);
		if (sd) sd->interacting &= ( uint8_t ) ~FLUX_SCROLL_INT_TOUCH;
		XentNodeId refresh = input_refresh_root_for_scroll(input, input->touch.target);
		if (refresh != XENT_NODE_INVALID) input_refresh_end(input, refresh, false);
	}

	input->touch.active = false;
	input->touch.target = XENT_NODE_INVALID;
	input->pressed      = XENT_NODE_INVALID;
	if (input->pointer_type == FLUX_POINTER_TOUCH) input_clear_hovered(input);
	return true;
}

static void input_dispatch_number_box_wheel(FluxNodeRec *nd, float delta_y) {
	if (!nd->behavior.on_key) return;
	if (delta_y > 0.0f) nd->behavior.on_key(nd->behavior.on_key_ctx, FLUX_KEY_UP, true);
	if (delta_y < 0.0f) nd->behavior.on_key(nd->behavior.on_key_ctx, FLUX_KEY_DOWN, true);
}

bool input_handle_number_box_wheel(FluxInput *input, XentNodeId node, float delta_y) {
	if (flux_node_type(input->store, node) != FLUX_CONTROL_NUMBER_BOX) return false;

	FluxNodeRec *nd = flux_store_find(input->store, node);
	if (!nd || !nd->state.focused) return false;
	input_dispatch_number_box_wheel(nd, delta_y);
	return true;
}

bool input_handle_module_wheel(FluxInput *input, XentNodeId node, float delta_y, float *remaining_y) {
	FluxInputHooks const *h = flux_module_input(input->store, node);
	return h && h->wheel && h->wheel(input->store, node, delta_y, remaining_y);
}

static float input_scroll_axis_max(float content, float viewport) {
	float max_scroll = content - viewport;
	return max_scroll > 0.0f ? max_scroll : 0.0f;
}

static bool input_consume_scroll_axis(float *scroll, float *remaining, float max_scroll) {
	if (*remaining == 0.0f || max_scroll <= 0.0f) return false;

	float next      = input_clampf(*scroll + *remaining, 0.0f, max_scroll);
	float consumed  = next - *scroll;
	*scroll         = next;
	*remaining     -= consumed;
	return consumed != 0.0f;
}

static void input_scroll_owner_wheel(FluxInput *input, XentNodeId node, float *remaining_y) {
	XentNodeId            parent = xent_node_parent(input->ctx, node);
	FluxInputHooks const *owner  = flux_module_input(input->store, parent);
	if (owner
	    && owner->scroll_wheel
	    && owner->scroll_wheel(input->store, parent, *remaining_y / FLUX_SCROLLBAR_SMALL_CHANGE))
		*remaining_y = 0.0f;
}

static void input_scroll_apply(FluxInput *input, FluxScrollState *sd, FluxPoint next, bool moved, bool smooth) {
	if (smooth) {
		if (!moved) return;
		sd->user_moved         = 1;
		sd->pin_end            = 0;
		sd->settle_pending     = 1;
		sd->last_activity_time = now_seconds();
		flux_scroll_wheelanimate(sd, input->window, next.x, next.y);
		return;
	}
	float old_x      = sd->scroll_x;
	float old_y      = sd->scroll_y;
	sd->scroll_x     = next.x;
	sd->scroll_y     = next.y;
	sd->wheel_active = 0;
	if (!moved) return;
	sd->last_activity_time = now_seconds();
	input_scroll_changed(sd, old_x, old_y);
}

bool input_route_scroll_node(FluxInput *input, XentNodeId node, float *remaining_x, float *remaining_y, bool smooth) {
	FluxControlType type = flux_node_type(input->store, node);
	if (type == FLUX_CONTROL_COLHEADER) return flux_colheader_wheel(input->store, node, remaining_x);
	if (type != FLUX_CONTROL_SCROLL) return false;
	input_scroll_owner_wheel(input, node, remaining_y);

	FluxScrollState *sd = input_scroll_data(input, node);
	if (!sd) return false;

	XentRect rect = {0};
	xent_layout_rect(input->ctx, node, &rect);

	bool      retarget  = smooth && sd->wheel_active;
	FluxPoint next      = {retarget ? sd->wheel_target_x : sd->scroll_x, retarget ? sd->wheel_target_y : sd->scroll_y};
	float     sign      = sd->rtl ? -1.0f : 1.0f;
	float     max_x     = sd->h_locked ? 0.0f : input_scroll_axis_max(sd->content_w, rect.w);
	float     max_y     = sd->v_locked ? 0.0f : input_scroll_axis_max(sd->content_h, rect.h);
	*remaining_x       *= sign;
	bool moved          = input_consume_scroll_axis(&next.x, remaining_x, max_x);
	*remaining_x       *= sign;
	moved               = input_consume_scroll_axis(&next.y, remaining_y, max_y) || moved;
	input_scroll_apply(input, sd, next, moved, smooth);
	return *remaining_x == 0.0f && *remaining_y == 0.0f;
}

static bool input_scroll_key(FluxInput *input, XentNodeId node, FluxKey key) {
	if (flux_node_type(input->store, node) != FLUX_CONTROL_SCROLL) return false;
	FluxScrollState *sd   = input_scroll_data(input, node);
	XentRect         rect = {0};
	if (!sd || !xent_layout_rect(input->ctx, node, &rect)) return false;

	bool      page  = key == FLUX_KEY_PAGE_UP || key == FLUX_KEY_PAGE_DOWN;
	float     sign  = key == FLUX_KEY_PAGE_UP || key == FLUX_KEY_HOME ? -1.0f : 1.0f;
	float     max_x = input_scroll_axis_max(sd->content_w, rect.w);
	float     max_y = sd->v_locked ? 0.0f : input_scroll_axis_max(sd->content_h, rect.h);
	float     dx    = sign * max_x;
	float     dy    = sign * (page ? rect.h : max_y);
	FluxPoint next
	  = {sd->wheel_active ? sd->wheel_target_x : sd->scroll_x, sd->wheel_active ? sd->wheel_target_y : sd->scroll_y};

	bool moved = input_consume_scroll_axis(&next.y, &dy, max_y);
	if (!moved && !page && sd->v_locked && !sd->h_locked) moved = input_consume_scroll_axis(&next.x, &dx, max_x);
	input_scroll_apply(input, sd, next, moved, true);
	return moved;
}

bool flux_input_scrollkey(FluxInput *input, FluxKey key) {
	if (!input) return false;
	if (key != FLUX_KEY_PAGE_UP && key != FLUX_KEY_PAGE_DOWN && key != FLUX_KEY_HOME && key != FLUX_KEY_END)
		return false;
	for (XentNodeId node = input->focused; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node))
		if (input_scroll_key(input, node, key)) return true;
	return false;
}

bool flux_input_accelerator(FluxInput *input, FluxKey key) {
	if (!input || !flux_key_held(FLUX_KEY_CONTROL) || flux_key_held(FLUX_KEY_ALT) || flux_key_held(FLUX_KEY_META))
		return false;
	for (XentNodeId node = input->focused; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node)) {
		FluxInputHooks const *h = flux_module_input(input->store, node);
		if (h && h->accelerator && h->accelerator(input->store, node, key)) return true;
	}
	return false;
}

static void input_clear_scroll_hover_node(FluxInput *input, XentNodeId node) {
	if (node == XENT_NODE_INVALID) return;

	FluxScrollState *sd = input_scroll_data(input, node);
	if (!sd) return;

	sd->mouse_over = 0;
}

static void input_set_scroll_hover_node(FluxInput *input, XentNodeId node, float px, float py) {
	FluxScrollState *sd = input_scroll_data(input, node);
	if (!sd) return;

	FluxRect bounds;
	input_node_abs_rect(input, node, &bounds);
	sd->mouse_over    = 1;
	FluxPoint local   = input_local(input->ctx, node, &bounds, px, py);
	sd->mouse_local_x = local.x;
	sd->mouse_local_y = local.y;
}

void flux_scroll_updatehover(FluxInput *input, XentNodeId hit_node, float px, float py) {
	XentNodeId target = input_nearest_scroll_node(input, hit_node);

	if (input->scroll_hover_target != target) input_clear_scroll_hover_node(input, input->scroll_hover_target);
	input->scroll_hover_target = target;
	if (target != XENT_NODE_INVALID) input_set_scroll_hover_node(input, target, px, py);
}
