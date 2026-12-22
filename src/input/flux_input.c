#include "flux_input_internal.h"
#include "flux_dmanip_sync.h"
#include "bridge/flux_internal.h"
#include "controls/textbox/tb_metrics.h"

#include <fluxent/flux_node_store.h>
#include "store/flux_node_rec.h"
#include "render/flux_lift.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <windows.h>

typedef struct InputHitQuery {
	XentCtx   *ctx;
	FluxStore *store;
	XentNodeId root;
	XentNodeId node;
	FluxPoint  point;
	FluxPoint  scroll;
} InputHitQuery;

typedef struct InputScrollEvent {
	FluxInput *input;
	XentNodeId root;
	FluxPoint  point;
	FluxPoint  wheel;
} InputScrollEvent;

typedef struct HitChildList {
	XentNodeId *items;
	uint32_t    count;
	uint32_t    cap;
} HitChildList;

static FluxPoint hit_test_node_offset(InputHitQuery const *query, FluxNodeRec const *nd) {
	FluxPoint offset = query->scroll;
	if (!nd) return offset;
	offset.x -= nd->render_translate_x + nd->motion_translate_x;
	offset.y -= nd->render_translate_y + nd->motion_translate_y;
	return offset;
}

static FluxPoint hit_test_child_scroll_offset(InputHitQuery const *query, FluxNodeRec *nd, FluxPoint offset) {
	if (!nd || flux_node_type(query->store, query->node) != FLUX_CONTROL_SCROLL) return offset;

	FluxScrollState *sd = ( FluxScrollState * ) nd->component_data;
	if (!sd) return offset;

	offset.x += flux_scroll_offx(sd);
	offset.y += flux_scroll_offy(sd);
	return offset;
}

static bool hit_rect_contains(XentRect const *rect, FluxPoint point, FluxPoint scroll) {
	float ax = rect->x - scroll.x;
	float ay = rect->y - scroll.y;
	return point.x >= ax && point.x < ax + rect->w && point.y >= ay && point.y < ay + rect->h;
}

static bool hit_child_list_append(HitChildList *children, XentNodeId child) {
	if (children->count == children->cap) {
		uint32_t    cap   = children->cap ? children->cap * 2u : 16u;
		XentNodeId *items = ( XentNodeId * ) realloc(children->items, sizeof(*items) * cap);
		if (!items) return false;
		children->items = items;
		children->cap   = cap;
	}

	children->items [children->count++] = child;
	return true;
}

static HitChildList hit_collect_children(XentCtx *ctx, XentNodeId node) {
	HitChildList children = {0};
	XentNodeId   child    = xent_node_first(ctx, node);
	for (; child != XENT_NODE_INVALID; child = xent_node_next(ctx, child))
		if (!xent_collapsed(ctx, child) && !hit_child_list_append(&children, child)) break;
	return children;
}

static FluxHitResult hit_test_recursive(InputHitQuery const *query);

static bool          hit_node_interactive(XentCtx *ctx, XentNodeId node, FluxNodeRec const *nd) {
	if (xent_focusable(ctx, node)) return true;
	if (!nd) return false;
	FluxNodeBehavior const *b = &nd->behavior;
	return b->on_click
	    || b->on_pointer_down
	    || b->on_middle_click
	    || b->on_hover_changed
	    || nd->tooltip_text
	    || nd->drop_operation
	    || nd->drag_text
	    || nd->drag_files;
}

static FluxHitResult hit_test_lifted(InputHitQuery const *query, XentNodeId layer) {
	for (uint32_t i = flux_store_nlifted(query->store); i > 0; i--) {
		InputHitQuery lifted = *query;
		lifted.node          = flux_store_lifted(query->store, i - 1u);
		FluxLiftPlace place  = {0};
		if (!flux_lift_place(query->ctx, query->store, lifted.node, &place) || place.layer != layer) continue;
		lifted.scroll   = (FluxPoint) {-place.dx, -place.dy};
		FluxHitResult r = hit_test_recursive(&lifted);
		if (r.node != XENT_NODE_INVALID) return r;
	}
	return (FluxHitResult) {0};
}

static FluxHitResult hit_test_child(InputHitQuery const *query, XentNodeId child, FluxPoint child_scroll) {
	bool layer = query->node == query->root;
	if (!layer && flux_node_lifted(query->store, child)) return (FluxHitResult) {0};
	FluxHitResult r = layer ? hit_test_lifted(query, child) : (FluxHitResult) {0};
	if (r.node != XENT_NODE_INVALID) return r;
	InputHitQuery child_query = *query;
	child_query.node          = child;
	child_query.scroll        = child_scroll;
	return hit_test_recursive(&child_query);
}

static FluxHitResult
hit_test_children(InputHitQuery const *query, HitChildList const *children, FluxPoint child_scroll) {
	for (uint32_t i = children->count; i > 0; i--) {
		FluxHitResult r = hit_test_child(query, children->items [i - 1u], child_scroll);
		if (r.node != XENT_NODE_INVALID) return r;
	}
	return (FluxHitResult) {0};
}

static FluxHitResult hit_test_recursive(InputHitQuery const *query) {
	XentRect rect = {0};
	xent_layout_rect(query->ctx, query->node, &rect);

	FluxNodeRec *nd          = flux_store_find(query->store, query->node);
	FluxPoint    node_offset = hit_test_node_offset(query, nd);
	bool         inside      = hit_rect_contains(&rect, query->point, node_offset);
	if (!inside && !flux_node_lifted(query->store, query->node)) return (FluxHitResult) {0};
	if (nd && query->point.y < rect.y - node_offset.y + nd->clip_top) return (FluxHitResult) {0};

	FluxPoint     child_scroll = hit_test_child_scroll_offset(query, nd, node_offset);
	HitChildList  children     = hit_collect_children(query->ctx, query->node);
	FluxHitResult child_hit    = hit_test_children(query, &children, child_scroll);
	free(children.items);
	if (child_hit.node != XENT_NODE_INVALID || !inside) return child_hit;

	if (children.count == 0 && !hit_node_interactive(query->ctx, query->node, nd)) return (FluxHitResult) {0};

	FluxRect bounds = {rect.x - node_offset.x, rect.y - node_offset.y, rect.w, rect.h};
	return (FluxHitResult) {
	  .node   = query->node,
	  .data   = nd,
	  .bounds = bounds,
	  .local  = input_local(query->ctx, query->node, &bounds, query->point.x, query->point.y),
	};
}

static FluxHitResult input_hit_test_root(FluxInput *input, XentNodeId root, float px, float py) {
	InputHitQuery query = {
	  .ctx    = input->ctx,
	  .store  = input->store,
	  .root   = root,
	  .node   = root,
	  .point  = {px,   py  },
	  .scroll = {0.0f, 0.0f},
	};
	return hit_test_recursive(&query);
}

static bool input_node_interactive(FluxInput *input, XentNodeId node, FluxNodeRec const *nd) {
	return hit_node_interactive(input->ctx, node, nd);
}

bool input_hit_interactive(FluxInput *input, XentNodeId node) {
	return hit_node_interactive(input->ctx, node, flux_store_find(input->store, node));
}

static FluxHitResult input_rebase_hit(FluxInput *input, FluxHitResult const *hit, XentNodeId node, FluxNodeRec *nd) {
	XentRect from = {0}, to = {0};
	xent_layout_rect(input->ctx, hit->node, &from);
	xent_layout_rect(input->ctx, node, &to);
	FluxRect  bounds = {hit->bounds.x + to.x - from.x, hit->bounds.y + to.y - from.y, to.w, to.h};
	FluxPoint p      = input_hit_point(input->ctx, hit);
	return (FluxHitResult) {
	  .node = node, .data = nd, .bounds = bounds, .local = input_local(input->ctx, node, &bounds, p.x, p.y)};
}

static FluxHitResult input_resolve_chrome(FluxInput *input, FluxHitResult const *hit) {
	FluxPoint p = input_hit_point(input->ctx, hit);
	for (XentNodeId node = xent_node_parent(input->ctx, hit->node); node != XENT_NODE_INVALID;
	  node               = xent_node_parent(input->ctx, node))
	{
		FluxNodeRec *nd = flux_store_find(input->store, node);
		if (!nd || !nd->behavior.chrome_hit) continue;
		FluxRect b = {0};
		input_node_abs_rect(input, node, &b);
		FluxPoint local = input_local(input->ctx, node, &b, p.x, p.y);
		if (!nd->behavior.chrome_hit(nd->behavior.chrome_hit_ctx, local.x, local.y)) continue;
		return (FluxHitResult) {.node = node, .data = nd, .bounds = b, .local = local};
	}
	return (FluxHitResult) {0};
}

static FluxHitResult input_resolve_interactive(FluxInput *input, FluxHitResult const *hit) {
	FluxHitResult chrome = input_resolve_chrome(input, hit);
	if (chrome.node != XENT_NODE_INVALID) return chrome;

	for (XentNodeId node = hit->node; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node)) {
		FluxNodeRec *nd = flux_store_find(input->store, node);
		if (!input_node_interactive(input, node, nd)) continue;
		return node == hit->node ? *hit : input_rebase_hit(input, hit, node, nd);
	}
	return (FluxHitResult) {0};
}

static InputScrollEvent
input_scroll_event_from_pointer(FluxInput *input, XentNodeId root, FluxPointerEvent const *event) {
	return (InputScrollEvent) {
	  .input = input,
	  .root  = root,
	  .point = {event->x,        event->y       },
	  .wheel = {event->wheel_dx, event->wheel_dy},
	};
}

void input_clear_node_hover(FluxNodeRec *nd) {
	if (!nd) return;
	bool was          = nd->state.hovered;
	nd->state.hovered = 0;
	nd->hover_local_x = -1.0f;
	nd->hover_local_y = -1.0f;
	if (nd->click_mode == 2) nd->state.pressed = 0;
	if (was && nd->behavior.on_hover_changed) nd->behavior.on_hover_changed(nd->behavior.on_hover_changed_ctx, false);
}

void input_clear_hovered(FluxInput *input) {
	if (input->hovered == XENT_NODE_INVALID) return;

	XentNodeId   old_id = input->hovered;
	FluxNodeRec *old    = flux_store_find(input->store, old_id);
	input->hovered      = XENT_NODE_INVALID;
	input_clear_node_hover(old);
}

static void input_activate_node(FluxInput *input, XentNodeId node, FluxNodeRec *nd);

static void input_update_hover_from_hit(FluxInput *input, FluxHitResult const *hit) {
	XentNodeId hovered = hit->node;
	if (input->pointer_type == FLUX_POINTER_TOUCH && input->pressed == XENT_NODE_INVALID) hovered = XENT_NODE_INVALID;

	bool entered = hovered != input->hovered;
	if (entered) input_clear_hovered(input);
	FluxNodeRec *nd = hovered == XENT_NODE_INVALID ? NULL : flux_store_find(input->store, hovered);
	if (!nd) return;
	nd->state.hovered      = 1;
	nd->state.pointer_type = ( uint8_t ) input->pointer_type;
	nd->hover_local_x      = hit->local.x;
	nd->hover_local_y      = hit->local.y;
	input->hovered         = hovered;
	if (!entered) return;
	if (nd->behavior.on_hover_changed) nd->behavior.on_hover_changed(nd->behavior.on_hover_changed_ctx, true);
	if (nd->click_mode != 2 || !xent_sem_enabled(input->ctx, hovered)) return;
	nd->state.pressed = 1;
	if (flux_node_type(input->store, hovered) != FLUX_CONTROL_REPEAT_BUTTON) input_activate_node(input, hovered, nd);
}

static void input_forward_pressed_move(FluxInput *input, float px, float py) {
	if (input->pressed == XENT_NODE_INVALID) return;

	FluxNodeRec *nd = flux_store_find(input->store, input->pressed);
	if (!nd || !nd->behavior.on_pointer_move) return;

	FluxPoint local = input_local(input->ctx, input->pressed, &input->pressed_bounds, px, py);
	nd->behavior.on_pointer_move(nd->behavior.on_pointer_move_ctx, local.x, local.y);
}

static void input_update_click_count(FluxInput *input, FluxHitResult const *hit, float px, float py) {
	ULONGLONG now_ms   = GetTickCount64();
	DWORD     dbl_time = GetDoubleClickTime();
	float     dx       = px - input->last_click_x;
	float     dy       = py - input->last_click_y;
	float     dist2    = dx * dx + dy * dy;
	float     dbl_cx   = ( float ) GetSystemMetrics(SM_CXDOUBLECLK);
	float     dbl_cy   = ( float ) GetSystemMetrics(SM_CYDOUBLECLK);
	float     max_dist = (dbl_cx * dbl_cx + dbl_cy * dbl_cy) * 0.25f;

	if (hit->node == input->last_click_node && now_ms - input->last_click_time < dbl_time && dist2 <= max_dist) {
		input->click_count++;
		if (input->click_count > 3) input->click_count = 3;
	}
	else { input->click_count = 1; }

	input->last_click_time = now_ms;
	input->last_click_x    = px;
	input->last_click_y    = py;
	input->last_click_node = hit->node;
}

static void input_set_touch_press_hover(FluxInput *input, FluxHitResult const *hit) {
	if (input->pointer_type != FLUX_POINTER_TOUCH) return;

	if (input->hovered != hit->node) input_clear_hovered(input);
	hit->data->state.hovered = 1;
	hit->data->hover_local_x = hit->local.x;
	hit->data->hover_local_y = hit->local.y;
	input->hovered           = hit->node;
}

static void input_press_hit(FluxInput *input, FluxHitResult const *hit) {
	if (hit->node == XENT_NODE_INVALID) return;
	FluxNodeRec *nd = flux_store_find(input->store, hit->node);
	if (!nd) return;

	if (!xent_sem_enabled(input->ctx, hit->node)) return;

	nd->state.pressed      = 1;
	nd->state.pointer_type = ( uint8_t ) input->pointer_type;
	input->pressed         = hit->node;
	input->pressed_bounds  = hit->bounds;

	FluxHitResult current  = *hit;
	current.data           = nd;
	input_set_touch_press_hover(input, &current);

	if (nd->behavior.on_pointer_move)
		nd->behavior.on_pointer_move(nd->behavior.on_pointer_move_ctx, hit->local.x, hit->local.y);
	if (input->pressed != hit->node) return;
	nd = flux_store_find(input->store, hit->node);
	if (nd && nd->behavior.on_pointer_down)
		nd->behavior.on_pointer_down(nd->behavior.on_pointer_down_ctx, hit->local.x, hit->local.y, input->click_count);
	nd = flux_store_find(input->store, hit->node);
	if (nd
	    && nd->click_mode == 1
	    && flux_node_type(input->store, hit->node) != FLUX_CONTROL_REPEAT_BUTTON
	    && xent_sem_enabled(input->ctx, hit->node))
	{
		input->press_activated = true;
		input_activate_node(input, hit->node, nd);
	}
}

static bool input_press_number_box_spin(FluxInput *input, FluxHitResult const *hit) {
	if (flux_node_type(input->store, hit->node) != FLUX_CONTROL_NUMBER_BOX) return false;
	if (!xent_sem_expanded(input->ctx, hit->node)) return false;
	if (!nb_inline_spin_at(hit->local.x, hit->local.y, hit->bounds.w, hit->bounds.h)) return false;
	input_press_hit(input, hit);
	return true;
}

void input_blur_focused(FluxInput *input) {
	if (input->focused == XENT_NODE_INVALID) return;

	XentNodeId   old_id = input->focused;
	FluxNodeRec *old    = flux_store_find(input->store, old_id);
	flux_uia_markdirty(input->store, old_id, FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN | FLUX_UIA_DIRTY_FOCUS);
	input->focused = XENT_NODE_INVALID;
	if (!old) return;

	old->state.focused        = 0;
	old->state.suppress_focus = 0;
	if (input->key_pressed == old_id) {
		old->state.pressed = 0;
		input->key_pressed = XENT_NODE_INVALID;
	}
	if (old->behavior.on_blur) old->behavior.on_blur(old->behavior.on_blur_ctx);
}

static void input_focus_node(FluxInput *input, XentNodeId node) {
	if (node == XENT_NODE_INVALID) return;
	FluxNodeRec *nd = flux_store_find(input->store, node);
	if (!nd) return;

	FluxControlType ct = flux_node_type(input->store, node);
	if (ct == FLUX_CONTROL_TEXT_INPUT) {
		nd->state.focused        = 1;
		nd->state.suppress_focus = 0;
	}
	input->focused = node;
	if (nd->behavior.on_focus) nd->behavior.on_focus(nd->behavior.on_focus_ctx);
	nd = input->focused == node ? flux_store_find(input->store, node) : NULL;
	if (nd && !nd->state.focused) {
		nd->state.focused        = 1;
		nd->state.suppress_focus = 1;
	}
	flux_uia_markdirty(input->store, node, FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN | FLUX_UIA_DIRTY_FOCUS);
}

static bool input_focus_passive(FluxInput const *input, XentNodeId node) {
	FluxNodeRec const *target = flux_store_find(input->store, node);
	if (target && target->tab_stop < 0) return true;
	for (; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node)) {
		FluxNodeRec const *nd = flux_store_find(input->store, node);
		if (nd && nd->focus_passive) return true;
	}
	return false;
}

static void input_update_focus_from_hit(FluxInput *input, XentNodeId node) {
	if (node == input->focused || input_focus_passive(input, node)) return;

	input_blur_focused(input);
	input_focus_node(input, node);
}

static void input_cancel_pressed(FluxInput *input) {
	if (input->pressed == XENT_NODE_INVALID) return;

	XentNodeId   node      = input->pressed;
	FluxNodeRec *nd        = flux_store_find(input->store, node);
	input->pressed         = XENT_NODE_INVALID;
	input->press_activated = false;
	if (!nd) return;
	nd->state.pressed = 0;
	if (input->hovered == node) {
		input->hovered    = XENT_NODE_INVALID;
		nd->state.hovered = 0;
		nd->hover_local_x = -1.0f;
		nd->hover_local_y = -1.0f;
	}
	if (nd->behavior.on_cancel) nd->behavior.on_cancel(nd->behavior.on_cancel_ctx);
}

static void input_activate_node(FluxInput *input, XentNodeId node, FluxNodeRec *nd) {
	XtkHost *host = flux_store_host(input->store);
	if (host) {
		flux_input_routeactivation(host, input->store, node, XTK_EVENT_CAUSE_USER);
		return;
	}
	if (nd->behavior.on_click) nd->behavior.on_click(nd->behavior.on_click_ctx);
}

static void
input_release_pressed_node(FluxInput *input, XentNodeId node, FluxNodeRec *nd, XentNodeId root, float px, float py) {
	if (!nd) return;

	nd->state.pressed = 0;
	if (flux_node_type(input->store, node) == FLUX_CONTROL_PASSWORD_BOX) xent_sem_setchecked(input->ctx, node, 0);

	if (nd->behavior.on_release && nd->behavior.on_release(nd->behavior.on_release_ctx)) return;
	if (input->press_activated || nd->click_mode == 2) {
		input->press_activated = false;
		return;
	}
	FluxHitResult hit    = input_hit_test_root(input, root, px, py);
	FluxHitResult target = input_resolve_interactive(input, &hit);
	if (input_within(input->ctx, target.node, node)) {
		input_activate_node(input, node, nd);
		return;
	}

	if (nd->behavior.on_cancel) nd->behavior.on_cancel(nd->behavior.on_cancel_ctx);
}

static void input_release_pressed(FluxInput *input, XentNodeId root, float px, float py) {
	if (input->pressed == XENT_NODE_INVALID) return;

	XentNodeId   node      = input->pressed;
	FluxNodeRec *nd        = flux_store_find(input->store, node);
	input->pressed         = XENT_NODE_INVALID;
	input->press_activated = false;
	input_release_pressed_node(input, node, nd, root, px, py);
}

static void input_clear_touch_hover(FluxInput *input) {
	if (input->pointer_type != FLUX_POINTER_TOUCH) return;
	input_clear_hovered(input);
}

static FluxPoint input_context_local_point(FluxInput *input, FluxHitResult const *hit, XentNodeId node) {
	if (node == hit->node) return hit->local;

	XentRect hit_layout  = {0};
	XentRect node_layout = {0};
	xent_layout_rect(input->ctx, hit->node, &hit_layout);
	xent_layout_rect(input->ctx, node, &node_layout);
	FluxRect bounds = {
	  hit->bounds.x + node_layout.x - hit_layout.x, hit->bounds.y + node_layout.y - hit_layout.y, node_layout.w,
	  node_layout.h};
	FluxPoint p = input_hit_point(input->ctx, hit);
	return input_local(input->ctx, node, &bounds, p.x, p.y);
}

static bool input_dispatch_context_menu_node(FluxInput *input, FluxHitResult const *hit, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(input->store, node);
	if (!nd || !nd->behavior.on_context_menu) return false;

	FluxPoint local = input_context_local_point(input, hit, node);
	nd->behavior.on_context_menu(nd->behavior.on_context_menu_ctx, local.x, local.y);
	return true;
}

FluxInput *flux_input_create(XentCtx *ctx, FluxStore *store) {
	if (!ctx || !store) return NULL;
	FluxInput *input = ( FluxInput * ) calloc(1, sizeof(*input));
	if (!input) return NULL;
	input->ctx                  = ctx;
	input->store                = store;
	input->hovered              = XENT_NODE_INVALID;
	input->pressed              = XENT_NODE_INVALID;
	input->key_pressed          = XENT_NODE_INVALID;
	input->focused              = XENT_NODE_INVALID;
	input->click_count          = 0;
	input->last_click_node      = XENT_NODE_INVALID;
	input->touch.target         = XENT_NODE_INVALID;
	input->refresh_pull.refresh = XENT_NODE_INVALID;
	input_xy_reset(input);
	input->xy_saved            = input->xy;
	input->refresh_pull.scroll = XENT_NODE_INVALID;
	input->scroll_drag.node    = XENT_NODE_INVALID;
	input->scroll_drag.axis    = 0;
	input->scroll_hover_target = XENT_NODE_INVALID;
	return input;
}

struct FluxDismissLayer {
	XentNodeId        owner;
	XentNodeId        inside;
	XentNodeId        target;
	void              (*dismiss)(FluxStore *store, XentNodeId owner);
	FluxDismissLayer *next;
};

static void input_remove_dismiss_layer(FluxInput *input, XentNodeId node) {
	FluxDismissLayer **link = &input->dismiss_layers;
	while (*link) {
		FluxDismissLayer *layer = *link;
		if (layer->owner == node || layer->inside == node || layer->target == node) {
			*link = layer->next;
			free(layer);
			continue;
		}
		link = &layer->next;
	}
}

static bool input_add_dismiss_layer(FluxInput *input, FluxDismissLayer const *desc) {
	if (!input || desc->owner == XENT_NODE_INVALID) return false;
	input_remove_dismiss_layer(input, desc->owner);
	if (desc->target == XENT_NODE_INVALID && !desc->dismiss) return true;
	FluxDismissLayer *layer = malloc(sizeof(*layer));
	if (!layer) return false;
	*layer                = *desc;
	layer->next           = input->dismiss_layers;
	input->dismiss_layers = layer;
	return true;
}

void flux_input_setdismisslayer(FluxInput *input, XentNodeId owner, XentNodeId target) {
	input_add_dismiss_layer(input, &(FluxDismissLayer) {.owner = owner, .inside = owner, .target = target});
}

bool flux_input_setdismissaction(
  FluxInput *input, XentNodeId owner, XentNodeId inside, void (*dismiss)(FluxStore *store, XentNodeId owner)
) {
	return input_add_dismiss_layer(input, &(FluxDismissLayer) {.owner = owner, .inside = inside, .dismiss = dismiss});
}

void flux_input_destroy(FluxInput *input) {
	if (!input) return;
	while (input->dismiss_layers) input_remove_dismiss_layer(input, input->dismiss_layers->owner);
	free(input);
}

FluxHitResult flux_input_hittest(FluxInput *input, XentNodeId root, float px, float py) {
	if (!input || root == XENT_NODE_INVALID) return (FluxHitResult) {0};
	return input_hit_test_root(input, root, px, py);
}

static void fi_pointer_move(FluxInput *input, XentNodeId root, float px, float py);
static void fi_pointer_down(FluxInput *input, XentNodeId root, float px, float py);
static void fi_pointer_up(FluxInput *input, XentNodeId root, float px, float py);
static void fi_context_menu(FluxInput *input, XentNodeId root, float px, float py);
static void fi_touch_hold(FluxInput *input, XentNodeId root, float px, float py);
static void fi_scroll(InputScrollEvent const *event);

static void fi_pointer_leave(FluxInput *input) {
	input->pointer_valid = false;
	if (input->pressed == XENT_NODE_INVALID) input_clear_hovered(input);
}

static void fi_cancel(FluxInput *input) {
	if (!input) return;
	input->dismiss_touch = false;

	input_finish_scroll_drag(input);
	input_cancel_refresh_pull(input);
	flux_input_clearpan(input);
	input_cancel_pressed(input);
}

static void input_dispatch_middle_button(FluxInput *input, XentNodeId root, FluxPointerEvent const *ev) {
	if (ev->kind != FLUX_POINTER_UP) return;
	FluxHitResult raw = input_hit_test_root(input, root, ev->x, ev->y);
	FluxHitResult hit = input_resolve_interactive(input, &raw);
	if (!hit.data || !hit.data->behavior.on_middle_click) return;
	if (!xent_sem_enabled(input->ctx, hit.node)) return;
	hit.data->behavior.on_middle_click(hit.data->behavior.on_middle_click_ctx);
}

static void input_dispatch_button(FluxInput *input, XentNodeId root, FluxPointerEvent const *ev) {
	if (ev->changed_button == FLUX_POINTER_BUTTON_MIDDLE) {
		input_dispatch_middle_button(input, root, ev);
		return;
	}
	if (ev->changed_button != FLUX_POINTER_BUTTON_LEFT) return;
	if (ev->kind == FLUX_POINTER_DOWN) fi_pointer_down(input, root, ev->x, ev->y);
	if (ev->kind == FLUX_POINTER_UP) fi_pointer_up(input, root, ev->x, ev->y);
}

static void input_dispatch_wheel(FluxInput *input, XentNodeId root, FluxPointerEvent const *ev) {
	InputScrollEvent scroll = input_scroll_event_from_pointer(input, root, ev);
	fi_scroll(&scroll);
}

static bool hover_tracks_pointer(FluxNodeRec const *nd) {
	static bool const kHoverTrack [XTK_CTRL_TYPE_COUNT] = {
	  [FLUX_CONTROL_SLIDER]              = true,
	  [FLUX_CONTROL_TEXT_INPUT]          = true,
	  [FLUX_CONTROL_SCROLL]              = true,
	  [FLUX_CONTROL_PASSWORD_BOX]        = true,
	  [FLUX_CONTROL_NUMBER_BOX]          = true,
	  [FLUX_CONTROL_SPLIT_BUTTON]        = true,
	  [FLUX_CONTROL_COMBO_BOX]           = true,
	  [FLUX_CONTROL_INFO_BAR]            = true,
	  [FLUX_CONTROL_FLIP_VIEW]           = true,
	  [FLUX_CONTROL_PIPS_PAGER]          = true,
	  [FLUX_CONTROL_AUTO_SUGGEST]        = true,
	  [FLUX_CONTROL_TOGGLE_SPLIT_BUTTON] = true,
	  [FLUX_CONTROL_RATING]              = true,
	  [FLUX_CONTROL_BREADCRUMB_BAR]      = true,
	  [FLUX_CONTROL_TREE_ITEM]           = true,
	  [FLUX_CONTROL_PAGER]               = true,
	  [FLUX_CONTROL_TITLE_BAR]           = true,
	  [FLUX_CONTROL_SCROLL_BAR]          = true,
	  [FLUX_CONTROL_LOOPING_SELECTOR]    = true,
	  [FLUX_CONTROL_CALENDAR_VIEW]       = true,
	  [FLUX_CONTROL_COLOR_PICKER]        = true,
	  [FLUX_CONTROL_COLOR_SPECTRUM]      = true,
	  [FLUX_CONTROL_COLOR_SLIDER]        = true,
	};
	if (!nd) return false;
	if (nd->behavior.on_pointer_move || nd->behavior.tooltip_at) return true;
	return ( unsigned ) nd->component_type < XTK_CTRL_TYPE_COUNT && kHoverTrack [nd->component_type];
}

static bool input_scroll_strip_hot(FluxInput const *input, XentNodeId node) {
	if (node == XENT_NODE_INVALID) return false;
	FluxNodeRec     *nd = flux_store_find(input->store, node);
	FluxScrollState *sd
	  = nd && nd->component_type == FLUX_CONTROL_SCROLL ? ( FluxScrollState * ) nd->component_data : NULL;
	if (!sd || !sd->mouse_over) return false;
	XentRect rect = {0};
	if (!xent_layout_rect(input->ctx, node, &rect)) return false;
	return sd->mouse_local_x >= rect.w - 24.0f || sd->mouse_local_y >= rect.h - 24.0f;
}

static void input_mark_chain(FluxInput *input, XentNodeId node, uint8_t flags) {
	for (int depth = 0; depth < 3 && node != XENT_NODE_INVALID; depth++) {
		flux_uia_markdirty(input->store, node, flags);
		node = xent_node_parent(input->ctx, node);
	}
}

static void input_mark_uia_dirty(FluxInput *input, XentNodeId old_pressed) {
	uint8_t flags = FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN;
	input_mark_chain(input, old_pressed, flags);
	input_mark_chain(input, input->pressed, flags);
	flux_uia_markdirty(input->store, input->hovered, flags);
	flux_uia_markdirty(input->store, input->focused, flags);
	flux_uia_markdirty(input->store, input->scroll_drag.node, flags);
}

static bool input_move_dirty(FluxInput *input, XentNodeId old_hover, XentNodeId old_scroll, bool was_strip_hot) {
	if (input->scroll_drag.axis != 0 || input->pressed != XENT_NODE_INVALID) return true;
	if (input->touch.active || input->refresh_pull.active) return true;
	if (input->hovered != old_hover || input->scroll_hover_target != old_scroll) return true;
	if (was_strip_hot || input_scroll_strip_hot(input, input->scroll_hover_target)) return true;
	FluxNodeRec const *nd = input->hovered != XENT_NODE_INVALID ? flux_store_find(input->store, input->hovered) : NULL;
	return hover_tracks_pointer(nd);
}

static bool input_move_marks_uia(FluxInput const *input) {
	return input->pressed != XENT_NODE_INVALID || input->scroll_drag.axis != 0 || input->touch.active;
}

bool flux_input_dispatchdirty(FluxInput *input, XentNodeId root, FluxPointerEvent const *ev) {
	if (!input || !ev || root == XENT_NODE_INVALID) return false;

	input->pointer_type      = ev->device;
	input->pointer_id        = ev->pointer_id;
	input->pointer           = (FluxPoint) {ev->x, ev->y};
	input->pointer_valid     = ev->device == FLUX_POINTER_MOUSE;

	XentNodeId old_hover     = input->hovered;
	XentNodeId old_scroll    = input->scroll_hover_target;
	XentNodeId old_pressed   = input->pressed;
	bool       was_strip_hot = ev->kind == FLUX_POINTER_MOVE && input_scroll_strip_hot(input, old_scroll);

	switch (ev->kind) {
	case FLUX_POINTER_DOWN :
		input_dispatch_button(input, root, ev);
		input_mark_uia_dirty(input, old_pressed);
		return true;
	case FLUX_POINTER_UP :
		input_dispatch_button(input, root, ev);
		input_mark_uia_dirty(input, old_pressed);
		return true;
	case FLUX_POINTER_MOVE :
		fi_pointer_move(input, root, ev->x, ev->y);
		if (input_move_marks_uia(input)) input_mark_uia_dirty(input, old_pressed);
		return input_move_dirty(input, old_hover, old_scroll, was_strip_hot);
	case FLUX_POINTER_WHEEL :
		input_dispatch_wheel(input, root, ev);
		input_mark_uia_dirty(input, old_pressed);
		return true;
	case FLUX_POINTER_HOLD :
		fi_touch_hold(input, root, ev->x, ev->y);
		input_mark_uia_dirty(input, old_pressed);
		return true;
	case FLUX_POINTER_CONTEXT_MENU :
		fi_context_menu(input, root, ev->x, ev->y);
		input_mark_uia_dirty(input, old_pressed);
		return true;
	case FLUX_POINTER_CANCEL :
		fi_cancel(input);
		input_mark_uia_dirty(input, old_pressed);
		return true;
	case FLUX_POINTER_LEAVE :
		fi_pointer_leave(input);
		return old_hover != XENT_NODE_INVALID || old_scroll != XENT_NODE_INVALID || old_pressed != XENT_NODE_INVALID;
	case FLUX_POINTER_HITTEST : return false;
	}
	return false;
}

void flux_input_dispatch(FluxInput *input, XentNodeId root, FluxPointerEvent const *ev) {
	( void ) flux_input_dispatchdirty(input, root, ev);
}

static XentNodeId input_drag_source(FluxInput const *input, XentNodeId node) {
	for (; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node)) {
		FluxNodeRec const *nd = flux_store_find(input->store, node);
		if (nd && (nd->drag_text || nd->drag_files)) return node;
	}
	return XENT_NODE_INVALID;
}

static bool input_past_drag_threshold(FluxInput const *input, float px, float py) {
	float dx = fabsf(px - input->press_point.x);
	float dy = fabsf(py - input->press_point.y);
	return dx > ( float ) GetSystemMetricsForDpi(SM_CXDRAG, USER_DEFAULT_SCREEN_DPI)
	    || dy > ( float ) GetSystemMetricsForDpi(SM_CYDRAG, USER_DEFAULT_SCREEN_DPI);
}

static bool input_try_drag(FluxInput *input, float px, float py) {
	if (!input->drag_start || input->pressed == XENT_NODE_INVALID || input->pointer_type == FLUX_POINTER_TOUCH)
		return false;
	if (!input_past_drag_threshold(input, px, py)) return false;
	XentNodeId source = input_drag_source(input, input->pressed);
	if (source == XENT_NODE_INVALID) return false;
	input_cancel_pressed(input);
	input->drag_start(input->drag_ctx, source);
	return true;
}

void flux_input_ondragstart(FluxInput *input, void (*fn)(void *ctx, XentNodeId source), void *ctx) {
	if (!input) return;
	input->drag_start = fn;
	input->drag_ctx   = ctx;
}

static void fi_pointer_move(FluxInput *input, XentNodeId root, float px, float py) {
	if (!input || root == XENT_NODE_INVALID) return;

	if (input_update_scroll_drag(input, px, py)) return;

	FluxHitResult hit = input_hit_test_root(input, root, px, py);

	flux_scroll_updatehover(input, hit.node, px, py);
	if (input_drive_refresh_pull(input, px, py)) return;
	if (input_drive_touch_pan(input, px, py)) return;
	if (input_try_drag(input, px, py)) return;

	FluxHitResult target = input_resolve_interactive(input, &hit);
	input_update_hover_from_hit(input, &target);
	input_forward_pressed_move(input, px, py);
}

static bool input_dismiss_scope_visible(FluxInput const *input, XentNodeId owner, XentNodeId root) {
	if (input->modal_root != XENT_NODE_INVALID && !input_within(input->ctx, owner, input->modal_root)) return false;
	for (XentNodeId node = owner; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node)) {
		if (xent_collapsed(input->ctx, node)) return false;
		if (node == root) return true;
	}
	return false;
}

static FluxDismissLayer const *input_outer_dismiss_layer(FluxInput *input, XentNodeId root, XentNodeId hit) {
	for (FluxDismissLayer *layer = input->dismiss_layers; layer; layer = layer->next) {
		if (!input_dismiss_scope_visible(input, layer->owner, root)) continue;
		return input_within(input->ctx, hit, layer->inside) ? NULL : layer;
	}
	return NULL;
}

static void input_dismiss_outside(FluxInput *input, FluxDismissLayer layer) {
	input_cancel_pressed(input);
	input_clear_hovered(input);
	input->dismiss_touch = input->pointer_type == FLUX_POINTER_TOUCH;
	if (layer.dismiss) {
		layer.dismiss(input->store, layer.owner);
		return;
	}
	FluxNodeRec *nd = flux_store_find(input->store, layer.target);
	if (nd && nd->behavior.on_click) nd->behavior.on_click(nd->behavior.on_click_ctx);
}

static void fi_pointer_down(FluxInput *input, XentNodeId root, float px, float py) {
	if (!input || root == XENT_NODE_INVALID) return;

	FluxHitResult hit               = input_hit_test_root(input, root, px, py);
	input->dismiss_touch            = false;
	FluxDismissLayer const *dismiss = input_outer_dismiss_layer(input, root, hit.node);
	if (dismiss) {
		input_dismiss_outside(input, *dismiss);
		return;
	}
	input->press_point = (FluxPoint) {px, py};

	if (input_press_scroll_overlay(input, &hit, px, py)) return;
	if (input_press_number_box_spin(input, &hit)) return;
	input_setup_touch_pan(input, &hit, px, py);
	input_setup_refresh_pull(input, &hit, px, py);

	FluxHitResult target = input_resolve_interactive(input, &hit);
	if (target.data && target.data->click_mode == 2) return;
	if (input->pointer_type != FLUX_POINTER_TOUCH) input_update_hover_from_hit(input, &target);
	input_update_click_count(input, &target, px, py);
	input_press_hit(input, &target);
	input_update_focus_from_hit(input, target.node);
}

static void fi_pointer_up(FluxInput *input, XentNodeId root, float px, float py) {
	if (!input || root == XENT_NODE_INVALID) return;
	input->dismiss_touch = false;

	if (input_finish_scroll_drag(input)) return;
	if (input_release_scroll_buttons(input)) return;
	if (input_finish_refresh_pull(input)) return;
	if (input_finish_touch_pan(input)) return;

	input->touch.target = XENT_NODE_INVALID;
	input_release_pressed(input, root, px, py);
	input_clear_touch_hover(input);
}

static void input_drop_scroll_refs(FluxInput *input, XentNodeId node) {
	if (input->scroll_drag.node == node) input->scroll_drag = (FluxScrollDrag) {.node = XENT_NODE_INVALID};
	if (input->touch.target == node) flux_input_clearpan(input);
	if (input->refresh_pull.refresh == node || input->refresh_pull.scroll == node) input_cancel_refresh_pull(input);
}

static void input_drop_dismiss_scope(FluxInput *input, XentNodeId node) {
	input_remove_dismiss_layer(input, node);
	if (input->modal_root != node) return;
	input->modal_root       = XENT_NODE_INVALID;
	input->modal_escape     = NULL;
	input->modal_escape_ctx = NULL;
}

void flux_input_dropnode(FluxInput *input, XentNodeId node) {
	if (!input || node == XENT_NODE_INVALID) return;

	flux_dmanip_vprelease(input->store, node);

	if (input->hovered == node) input->hovered = XENT_NODE_INVALID;
	if (input->pressed == node) input->pressed = XENT_NODE_INVALID;
	if (input->key_pressed == node) input->key_pressed = XENT_NODE_INVALID;
	if (input->focused == node) {
		input_xy_reset(input);
		input->focused = XENT_NODE_INVALID;
	}
	if (input->last_click_node == node) input->last_click_node = XENT_NODE_INVALID;
	if (input->scroll_hover_target == node) input->scroll_hover_target = XENT_NODE_INVALID;
	input_drop_scroll_refs(input, node);
	input_drop_dismiss_scope(input, node);
}

FluxPointerType flux_input_pointertype(FluxInput const *input) {
	return input ? input->pointer_type : FLUX_POINTER_MOUSE;
}

uint32_t   flux_input_pointerid(FluxInput const *input) { return input ? input->pointer_id : 0; }

XentNodeId flux_input_focus(FluxInput const *input) { return input ? input->focused : XENT_NODE_INVALID; }

XentNodeId flux_input_hover(FluxInput const *input) { return input ? input->hovered : XENT_NODE_INVALID; }

XentNodeId flux_input_pressed(FluxInput const *input) { return input ? input->pressed : XENT_NODE_INVALID; }

XentNodeId flux_input_scrollat(FluxInput *input, XentNodeId root, float x, float y) {
	if (!input || root == XENT_NODE_INVALID) return XENT_NODE_INVALID;
	FluxHitResult hit = input_hit_test_root(input, root, x, y);
	return input_scrollable_ancestor(input, hit.node);
}

XentNodeId flux_input_pantarget(FluxInput const *input) { return input ? input->touch.target : XENT_NODE_INVALID; }

void       flux_input_clearpan(FluxInput *input) {
	if (!input) return;
	input->touch.target        = XENT_NODE_INVALID;
	input->touch.active        = false;
	input->touch.just_promoted = false;
}

bool flux_input_takepan(FluxInput *input) {
	if (!input) return false;
	bool v                     = input->touch.just_promoted;
	input->touch.just_promoted = false;
	return v;
}

static bool input_dismiss_focused_pane(FluxInput *input) {
	for (FluxDismissLayer *layer = input->dismiss_layers; layer; layer = layer->next) {
		if (!layer->dismiss || !input_within(input->ctx, input->focused, layer->owner)) continue;
		layer->dismiss(input->store, layer->owner);
		return true;
	}
	return false;
}

bool flux_input_keydown(FluxInput *input, FluxKey key) {
	if (!input || input->focused == XENT_NODE_INVALID) return false;
	XentNodeId   focused = input->focused;
	FluxNodeRec *nd      = flux_store_find(input->store, focused);
	bool         handled = nd && nd->behavior.on_key && nd->behavior.on_key(nd->behavior.on_key_ctx, key, true);
	if (!handled && key == FLUX_KEY_ESCAPE) handled = input_dismiss_focused_pane(input);
	flux_uia_markdirty(input->store, focused, FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN);
	return handled;
}

void flux_input_keyup(FluxInput *input, FluxKey key) {
	if (!input || input->focused == XENT_NODE_INVALID) return;
	FluxNodeRec *nd = flux_store_find(input->store, input->focused);
	if (nd && nd->behavior.on_key) nd->behavior.on_key(nd->behavior.on_key_ctx, key, false);
}

void flux_input_char(FluxInput *input, wchar_t ch) {
	if (!input || input->focused == XENT_NODE_INVALID) return;
	FluxNodeRec *nd = flux_store_find(input->store, input->focused);
	if (nd && nd->behavior.on_char) nd->behavior.on_char(nd->behavior.on_char_ctx, ch);
	flux_uia_markdirty(input->store, input->focused, FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN);
}

int  flux_input_clicks(FluxInput const *input) { return input ? input->click_count : 1; }

void flux_input_ime(FluxInput *input, wchar_t const *text, uint32_t length, uint32_t cursor) {
	if (!input || input->focused == XENT_NODE_INVALID) return;
	FluxNodeRec *nd = flux_store_find(input->store, input->focused);
	if (nd && nd->behavior.on_ime_composition)
		nd->behavior.on_ime_composition(nd->behavior.on_ime_composition_ctx, text, length, cursor);
	flux_uia_markdirty(input->store, input->focused, FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN);
}

void flux_input_imeend(FluxInput *input) {
	if (!input || input->focused == XENT_NODE_INVALID) return;
	FluxNodeRec *nd = flux_store_find(input->store, input->focused);
	if (nd && nd->behavior.on_ime_composition)
		nd->behavior.on_ime_composition(nd->behavior.on_ime_composition_ctx, NULL, 0, 0);
	flux_uia_markdirty(input->store, input->focused, FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN);
}

static bool context_menu_item_child(FluxInput *input, XentNodeId item) {
	for (XentNodeId c = xent_node_first(input->ctx, item); c != XENT_NODE_INVALID; c = xent_node_next(input->ctx, c)) {
		if (xent_collapsed(input->ctx, c)) continue;
		FluxNodeRec *cnd = flux_store_find(input->store, c);
		if (cnd && cnd->behavior.on_context_menu) {
			cnd->behavior.on_context_menu(cnd->behavior.on_context_menu_ctx, NAN, NAN);
			return true;
		}
	}
	return false;
}

static bool context_menu_keyboard_dispatch(FluxInput *input, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(input->store, node);
	if (nd && nd->behavior.on_context_menu) {
		nd->behavior.on_context_menu(nd->behavior.on_context_menu_ctx, NAN, NAN);
		return true;
	}
	if (nd && (nd->component_type == FLUX_CONTROL_LIST_ITEM || nd->component_type == FLUX_CONTROL_TREE_ITEM))
		return context_menu_item_child(input, node);
	return false;
}

static void fi_context_menu_keyboard(FluxInput *input, XentNodeId root) {
	XentNodeId start = input->focused != XENT_NODE_INVALID ? input->focused : root;
	for (XentNodeId node = start; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node))
		if (context_menu_keyboard_dispatch(input, node)) return;
}

static void fi_context_menu(FluxInput *input, XentNodeId root, float px, float py) {
	if (!input || root == XENT_NODE_INVALID) return;
	if (isnan(px) || isnan(py)) {
		fi_context_menu_keyboard(input, root);
		return;
	}
	FluxHitResult hit = input_hit_test_root(input, root, px, py);
	for (XentNodeId node = hit.node; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node))
		if (input_dispatch_context_menu_node(input, &hit, node)) return;
}

static bool input_has_context_menu(FluxInput *input, XentNodeId root, float px, float py) {
	FluxHitResult hit = input_hit_test_root(input, root, px, py);
	for (XentNodeId node = hit.node; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node)) {
		FluxNodeRec *nd = flux_store_find(input->store, node);
		if (nd && nd->behavior.on_context_menu) return true;
	}
	return false;
}

static void fi_touch_hold(FluxInput *input, XentNodeId root, float px, float py) {
	if (!input || root == XENT_NODE_INVALID) return;
	if (input->dismiss_touch) return;
	if (!input_has_context_menu(input, root, px, py)) return;
	input_cancel_pressed(input);
	fi_context_menu(input, root, px, py);
}

void flux_input_setwindow(FluxInput *input, struct FluxWindow *window) {
	if (input) input->window = window;
}

static void fi_scroll(InputScrollEvent const *event) {
	if (!event || !event->input || event->root == XENT_NODE_INVALID) return;

	FluxInput    *input = event->input;
	FluxHitResult hit   = input_hit_test_root(input, event->root, event->point.x, event->point.y);
	if (hit.node == XENT_NODE_INVALID) return;

	bool       smooth      = event->wheel.x == truncf(event->wheel.x) && event->wheel.y == truncf(event->wheel.y);
	float      remaining_x = event->wheel.x * FLUX_SCROLLBAR_SMALL_CHANGE;
	float      remaining_y = -event->wheel.y * FLUX_SCROLLBAR_SMALL_CHANGE;
	XentNodeId node        = hit.node;

	while (node != XENT_NODE_INVALID) {
		if (input_handle_number_box_wheel(input, node, event->wheel.y)) return;
		if (input_handle_module_wheel(input, node, event->wheel.y, &remaining_y)) return;
		if (input_route_scroll_node(input, node, &remaining_x, &remaining_y, smooth)) return;
		node = xent_node_parent(input->ctx, node);
	}
}
