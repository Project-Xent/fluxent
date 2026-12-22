#include "controls/behavior/flux_repeat_timer.h"
#include "controls/factory/flux_factory.h"
#include "bridge/flux_internal.h"
#include "store/flux_node_rec.h"
#include "controls/draw/flux_control_draw.h"
#include "runtime/flux_str.h"

#include "render/flux_engine.h"
#include "controls/factory/flux_init_basic.h"
#include "fluxent/flux_window.h"

#include <math.h>
#include <stdlib.h>
#include <windows.h>

typedef struct FluxRepeatButtonInputState {
	FluxRepeatButtonState base;
	XentNodeId            node;
	FluxRepeatTimer       timer;
	FluxWindow           *window;
	XentCtx              *ctx;
	FluxStore            *store;
	bool                  pointer_inside;
	bool                  repeat_active;
	bool                  key_down;
} FluxRepeatButtonInputState;

static void repeat_notify(FluxRepeatButtonInputState *rb) {
	XtkHost *host = flux_store_host(rb->store);
	if (rb->base.on_click) rb->base.on_click(rb->base.on_click_ctx);
	else if (host) flux_input_routeinvoke(host, rb->node, XTK_EVENT_CAUSE_USER);
}

static void repeat_tick(void *ctx) {
	FluxRepeatButtonInputState *rb = ( FluxRepeatButtonInputState * ) ctx;
	if (rb->repeat_active) repeat_notify(rb);
}

static void repeat_start_timer(FluxRepeatButtonInputState *rb) {
	flux_repeat_timerstart(&rb->timer, rb->base.repeat_delay_ms, rb->base.repeat_interval_ms, repeat_tick, rb);
}

static void repeat_stop_timer(FluxRepeatButtonInputState *rb) {
	if (!rb) return;
	flux_repeat_timerstop(&rb->timer);
	rb->pointer_inside = false;
	rb->repeat_active  = false;
}

static void repeat_on_pointer_down(void *ctx, float x, float y, int click_count) {
	( void ) x;
	( void ) y;
	( void ) click_count;
	FluxRepeatButtonInputState *rb = ( FluxRepeatButtonInputState * ) ctx;
	if (!rb) return;
	FluxNodeRec *nd = flux_store_find(rb->store, rb->node);
	if (nd && nd->click_mode == 2) return;

	rb->pointer_inside = true;
	rb->repeat_active  = true;
	repeat_start_timer(rb);
	repeat_notify(rb);
}

static void repeat_on_hover_changed(void *ctx, bool hovered) {
	FluxRepeatButtonInputState *rb = ( FluxRepeatButtonInputState * ) ctx;
	if (!rb) return;
	FluxNodeRec *nd = flux_store_find(rb->store, rb->node);
	if (!nd || nd->click_mode != 2) return;
	if (!hovered) {
		repeat_stop_timer(rb);
		return;
	}
	if (rb->repeat_active) return;
	rb->pointer_inside = true;
	rb->repeat_active  = true;
	repeat_start_timer(rb);
	repeat_notify(rb);
}

static void repeat_on_pointer_move(void *ctx, float local_x, float local_y) {
	FluxRepeatButtonInputState *rb = ( FluxRepeatButtonInputState * ) ctx;
	if (!rb || !rb->ctx) return;

	XentRect rect = {0};
	xent_layout_rect(rb->ctx, rb->node, &rect);
	bool inside = local_x >= 0.0f && local_x < rect.w && local_y >= 0.0f && local_y < rect.h;
	if (!inside) {
		if (rb->pointer_inside) flux_repeat_timerstop(&rb->timer);
		rb->pointer_inside = false;
		return;
	}

	if (rb->pointer_inside) return;

	rb->pointer_inside = true;
	if (!rb->repeat_active || flux_repeat_timerrunning(&rb->timer)) return;

	repeat_start_timer(rb);
}

static void repeat_set_key(FluxRepeatButtonInputState *rb, bool down) {
	FluxNodeRec *nd = flux_store_find(rb->store, rb->node);
	if (nd && rb->key_down != down) nd->state.pressed = down;
	rb->key_down = down;
}

static void repeat_on_blur(void *ctx) {
	FluxRepeatButtonInputState *rb = ( FluxRepeatButtonInputState * ) ctx;
	repeat_stop_timer(rb);
	repeat_set_key(rb, false);
}

static void repeat_on_pointer_up(void *ctx) { repeat_stop_timer(( FluxRepeatButtonInputState * ) ctx); }

static bool repeat_on_key(void *ctx, FluxKey key, bool down) {
	FluxRepeatButtonInputState *rb = ( FluxRepeatButtonInputState * ) ctx;
	if (!rb || (key != FLUX_KEY_SPACE && key != FLUX_KEY_ENTER)) return false;
	FluxNodeRec const *nd = flux_store_find(rb->store, rb->node);
	if (!nd || nd->click_mode == 2) return false;
	if (!down) {
		if (key == FLUX_KEY_SPACE) repeat_stop_timer(rb);
		repeat_set_key(rb, false);
		return true;
	}
	if (rb->repeat_active || rb->key_down) return true;
	repeat_set_key(rb, true);
	if (key == FLUX_KEY_SPACE) {
		rb->repeat_active = true;
		repeat_start_timer(rb);
	}
	repeat_notify(rb);
	return true;
}

static void repeat_destroy(void *component_data) {
	FluxRepeatButtonInputState *rb = ( FluxRepeatButtonInputState * ) component_data;
	if (!rb) return;
	repeat_stop_timer(rb);
	flux_str_free(rb->base.label);
	flux_str_free(rb->base.icon_name);
	free(rb);
}

XentNodeId flux_repeat_init(FluxButtonDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_REPEAT_BUTTON);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec                *nd = flux_store_find(info->store, node);
	FluxRepeatButtonInputState *rb = nd ? ( FluxRepeatButtonInputState * ) calloc(1, sizeof(*rb)) : NULL;
	if (!nd || !rb) {
		free(rb);
		return node;
	}

	rb->base.label                    = flux_str_dup(info->label);
	rb->base.font_size                = 14.0f;
	rb->base.style                    = FLUX_BUTTON_STANDARD;
	rb->base.repeat_delay_ms          = XTK_REPEAT_DELAY_DEFAULT;
	rb->base.repeat_interval_ms       = XTK_REPEAT_INTERVAL_DEFAULT;
	rb->base.on_click                 = info->on_click;
	rb->base.on_click_ctx             = info->userdata;
	rb->node                          = node;
	rb->ctx                           = info->ctx;
	rb->store                         = info->store;

	nd->component_data                = &rb->base;
	nd->destroy_component_data        = repeat_destroy;
	nd->behavior.on_click             = repeat_on_pointer_up;
	nd->behavior.on_click_ctx         = rb;
	nd->behavior.on_pointer_down      = repeat_on_pointer_down;
	nd->behavior.on_pointer_down_ctx  = rb;
	nd->behavior.on_pointer_move      = repeat_on_pointer_move;
	nd->behavior.on_pointer_move_ctx  = rb;
	nd->behavior.on_hover_changed     = repeat_on_hover_changed;
	nd->behavior.on_hover_changed_ctx = rb;
	nd->behavior.on_cancel            = repeat_on_pointer_up;
	nd->behavior.on_cancel_ctx        = rb;
	nd->behavior.on_blur              = repeat_on_blur;
	nd->behavior.on_blur_ctx          = rb;
	nd->behavior.on_key               = repeat_on_key;
	nd->behavior.on_key_ctx           = rb;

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

void flux_repeat_retarget(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->component_type != FLUX_CONTROL_REPEAT_BUTTON || !nd->component_data) return;
	FluxRepeatButtonInputState *rb = ( FluxRepeatButtonInputState * ) nd->component_data;
	rb->node                       = node;
	rb->store                      = store;
}
