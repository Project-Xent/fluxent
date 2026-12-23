#include "controls/flux_control_uia.h"
#include "controls/behavior/flux_expander_internal.h"
#include "store/flux_node_rec.h"
#include "controls/factory/flux_factory.h"
#include "controls/draw/flux_control_draw.h"
#include "runtime/flux_anim_driver.h"

#include "controls/factory/flux_init_basic.h"
#include "a11y/flux_uia_app.h"
#include "a11y/flux_uia_ids.h"
#include "controls/factory/flux_init_container.h"
#include "controls/flux_module.h"
#include "controls/state/flux_settings_state.h"
#include "host/flux_prop_apply.h"
#include "fluxent/flux_host.h"
#include "fluxent/flux_theme.h"
#include "fluxent/flux_window.h"
#include "render/flux_anim.h"
#include <xtk/xtk_catalog.h>

#include <math.h>
#include <stdlib.h>
#include <windows.h>

#define EXP_MIN_WIDTH       96.0f
#define EXP_EXPAND_MS       333.0f
#define EXP_COLLAPSE_MS     167.0f
#define SETTINGS_CHEVRON    40.0f
#define SETTINGS_MIN_WIDTH  148.0f
#define SETTINGS_MIN_HEIGHT 68.0f

static FluxExpanderState *expander_data(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd) return NULL;
	if (nd->component_type != FLUX_CONTROL_EXPANDER
	    && nd->component_type != FLUX_CONTROL_EXPANDER_HEADER
	    && nd->component_type != FLUX_CONTROL_SETTINGS_EXPANDER)
		return NULL;
	return ( FluxExpanderState * ) nd->component_data;
}

XentNodeId flux_expander_focusheader(FluxStore *store, XentNodeId id) {
	FluxExpanderState *d = expander_data(store, id);
	return d ? d->header : XENT_NODE_INVALID;
}

static void expander_repaint(FluxExpanderState *d) {
	if (d->window) flux_window_redraw(d->window);
}

static float expander_clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void  expander_set_translate(FluxExpanderState *d, float dy) {
	FluxNodeRec *nd = flux_store_find(d->store, d->content);
	if (nd) nd->render_translate_y = dy;
}

static float expander_content_extent(FluxExpanderState const *d) {
	XentRect rect = {0};
	if (xent_layout_rect(d->ctx, d->content, &rect) && rect.h > 0.0f) return rect.h;
	if (isfinite(d->content_height) && d->content_height > 0.0f) return d->content_height;
	return FLUX_EXPANDER_MIN_HEIGHT;
}

static float expander_slide_dy(FluxExpanderState const *d) {
	float sign = d->direction == XTK_EXPAND_UP ? 1.0f : -1.0f;
	return sign * (1.0f - d->shown) * expander_content_extent(d);
}

static void expander_route_event(FluxExpanderState *d, XtkEventId id, XtkEventCause cause) {
	XtkHost *host = flux_store_host(d->store);
	if (!host) return;
	XtkEvent event = {
	  .id             = id,
	  .target         = ( XtkCtrl ) d->root,
	  .source         = ( XtkCtrl ) d->root,
	  .current_target = ( XtkCtrl ) d->root,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = cause,
	};
	flux_host_route(host, &event);
}

static void expander_anim_remove(FluxExpanderState *d) { flux_anim_unregister(d); }

static void expander_anim_finish(FluxExpanderState *d) {
	bool was_expanding = d->anim_expanding;
	d->anim_active     = false;
	d->anim_started    = false;
	d->shown           = d->anim_to;
	expander_set_translate(d, 0.0f);
	if (!was_expanding) xent_setcollapsed(d->ctx, d->content, true);
}

static bool expander_step(void *ctx, unsigned long now) {
	FluxExpanderState *d = ( FluxExpanderState * ) ctx;
	if (!d->anim_started) {
		d->anim_start   = now;
		d->anim_started = true;
	}
	float duration = d->anim_expanding ? EXP_EXPAND_MS : EXP_COLLAPSE_MS;
	float elapsed  = ( float ) (( unsigned long ) now - d->anim_start);
	float t        = expander_clamp01(elapsed / duration);
	float eased
	  = d->anim_expanding ? flux_cubic_bezier(t, 0.0f, 0.0f, 0.0f, 1.0f) : flux_cubic_bezier(t, 1.0f, 1.0f, 0.0f, 1.0f);
	d->shown = d->anim_from + (d->anim_to - d->anim_from) * eased;
	expander_set_translate(d, expander_slide_dy(d));
	expander_repaint(d);
	if (elapsed >= duration) {
		expander_anim_finish(d);
		return false;
	}
	return true;
}

static void expander_anim_start(FluxExpanderState *d, bool expanding) {
	if (!flux_animations_enabled() || !d->window) {
		expander_anim_remove(d);
		d->anim_active  = false;
		d->anim_started = false;
		d->shown        = expanding ? 1.0f : 0.0f;
		expander_set_translate(d, 0.0f);
		xent_setcollapsed(d->ctx, d->content, !expanding);
		expander_repaint(d);
		return;
	}
	xent_setcollapsed(d->ctx, d->content, false);
	d->anim_active    = true;
	d->anim_expanding = expanding;
	d->anim_started   = false;
	d->anim_from      = expanding ? 0.0f : 1.0f;
	d->anim_to        = expanding ? 1.0f : 0.0f;
	d->shown          = d->anim_from;
	expander_set_translate(d, expander_slide_dy(d));
	expander_repaint(d);
	flux_anim_register(d, expander_step);
}

static void expander_report(FluxExpanderState *d, bool expanded) {
	XtkHost *host = flux_store_host(d->store);
	if (host) {
		XtkEvent event = {
		  .id             = XTK_EVENT_TOGGLE,
		  .target         = ( XtkCtrl ) d->root,
		  .source         = ( XtkCtrl ) d->root,
		  .current_target = ( XtkCtrl ) d->root,
		  .phase          = XTK_EVENT_PHASE_TARGET,
		  .cause          = XTK_EVENT_CAUSE_USER,
		  .payload        = {.kind = XTK_EVENT_PAYLOAD_BOOL, .u.b = expanded},
		};
		flux_host_route(host, &event);
	}
	if (d->on_toggle) d->on_toggle(d->on_toggle_ctx, expanded);
}

static void expander_apply_expanded(FluxExpanderState *d, bool expanded, bool report) {
	if (d->expanded == expanded) return;
	FluxStore    *store = d->store;
	XentNodeId    root  = d->root;
	XtkEventCause cause = report ? XTK_EVENT_CAUSE_USER : XTK_EVENT_CAUSE_PROGRAM;
	d->expanded         = expanded;
	xent_sem_setexpanded(d->ctx, root, expanded);
	if (expanded) expander_route_event(d, XTK_EVENT_EXPANDING, cause);
	d = expander_data(store, root);
	if (!d || d->expanded != expanded) return;
	expander_anim_start(d, expanded);
	if (!expanded) expander_route_event(d, XTK_EVENT_COLLAPSED, cause);
	d = expander_data(store, root);
	if (d && report) expander_report(d, expanded);
}

static void expander_toggle(void *ctx) {
	FluxExpanderState *d = ( FluxExpanderState * ) ctx;
	if (d) expander_apply_expanded(d, !d->expanded, true);
}

static void expander_destroy(void *component_data) {
	FluxExpanderState *d = ( FluxExpanderState * ) component_data;
	expander_anim_remove(d);
	if (d && d->settings) flux_settings_release(d->settings);
	if (d) free(d->settings);
	free(component_data);
}

static void expander_setup_root(FluxExpanderState *d) {
	xent_setproto(d->ctx, d->root, XENT_PROTOCOL_FLEX);
	xent_setflexdir(d->ctx, d->root, XENT_FLEX_COLUMN);
	xent_setitems(d->ctx, d->root, XENT_FLEX_ALIGN_STRETCH);
	xent_setfit(d->ctx, d->root, false, true);
	xent_setminsize(d->ctx, d->root, (XentSize) {EXP_MIN_WIDTH, FLUX_EXPANDER_MIN_HEIGHT});
	xent_setw(d->ctx, d->root, d->width);
}

static void expander_setup_header(FluxExpanderState *d) {
	XentCtx *ctx = d->ctx;
	xent_setproto(ctx, d->header, XENT_PROTOCOL_FLEX);
	xent_setflexdir(ctx, d->header, XENT_FLEX_ROW);
	xent_setitems(ctx, d->header, XENT_FLEX_ALIGN_CENTER);
	xent_setsize(ctx, d->header, (XentSize) {NAN, FLUX_EXPANDER_MIN_HEIGHT});
	xent_setp(ctx, d->header, (XentInsets) {FLUX_EXPANDER_HEADER_PAD, 0.0f, FLUX_EXPANDER_CHEVRON_ZONE, 0.0f});
	xent_setfocusable(ctx, d->header, true);
}

static void expander_setup_content(FluxExpanderState *d) {
	XentCtx *ctx = d->ctx;
	xent_setproto(ctx, d->content, XENT_PROTOCOL_FLEX);
	xent_setflexdir(ctx, d->content, XENT_FLEX_COLUMN);
	xent_setitems(ctx, d->content, XENT_FLEX_ALIGN_STRETCH);
	xent_setfit(ctx, d->content, false, true);
	xent_setsize(ctx, d->content, (XentSize) {NAN, d->content_height});
	xent_setminsize(ctx, d->content, (XentSize) {0.0f, FLUX_EXPANDER_MIN_HEIGHT});
	xent_setp(
	  ctx, d->content,
	  (XentInsets) {
		FLUX_EXPANDER_CONTENT_PAD, FLUX_EXPANDER_CONTENT_PAD, FLUX_EXPANDER_CONTENT_PAD, FLUX_EXPANDER_CONTENT_PAD}
	);
}

static FluxExpanderState *
expander_make_runtime(FluxExpanderDesc const *info, XentNodeId root, XentNodeId header, XentNodeId content) {
	FluxNodeRec       *root_nd = flux_store_find(info->store, root);
	FluxNodeRec       *hdr_nd  = flux_store_find(info->store, header);
	FluxExpanderState *d       = root_nd ? ( FluxExpanderState * ) calloc(1, sizeof(*d)) : NULL;
	if (!root_nd || !hdr_nd || !d) {
		free(d);
		return NULL;
	}
	d->root                         = root;
	d->header                       = header;
	d->content                      = content;
	d->ctx                          = info->ctx;
	d->store                        = info->store;
	d->window                       = info->window;
	d->width                        = info->width > 0.0f ? info->width : NAN;
	d->content_height               = info->content_height > 0.0f ? info->content_height : NAN;
	d->expanded                     = info->expanded;
	d->on_toggle                    = info->on_toggle;
	d->on_toggle_ctx                = info->userdata;

	root_nd->component_data         = d;
	root_nd->destroy_component_data = expander_destroy;
	hdr_nd->component_data          = d;
	hdr_nd->behavior.on_click       = expander_toggle;
	hdr_nd->behavior.on_click_ctx   = d;
	return d;
}

static void expander_finalize(FluxExpanderState *d, FluxExpanderDesc const *info) {
	FluxNodeRec *content_nd = flux_store_find(info->store, d->content);
	if (content_nd) {
		content_nd->component_data      = d;
		content_nd->render_clip_subtree = true;
	}

	if (info->header) {
		FluxTextDesc ti = {info->ctx, info->store, d->header, info->header, 14.0f};
		d->header_text  = flux_text_init(&ti);
		xent_sem_setlabel(info->ctx, d->header, info->header);
	}
	d->shown = info->expanded ? 1.0f : 0.0f;
	xent_setcollapsed(info->ctx, d->content, !info->expanded);
	xent_sem_setexpanded(info->ctx, d->root, info->expanded);

	if (info->out_content) *info->out_content = d->content;
	if (info->out_header) *info->out_header = d->header;
}

XentNodeId flux_expander_init(FluxExpanderDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId root = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_EXPANDER);
	if (root == XENT_NODE_INVALID) return XENT_NODE_INVALID;
	XentNodeId header  = flux_factory_createnode(info->ctx, info->store, root, FLUX_CONTROL_EXPANDER_HEADER);
	XentNodeId content = flux_factory_createnode(info->ctx, info->store, root, FLUX_CONTROL_EXPANDER_CONTENT);
	if (header == XENT_NODE_INVALID || content == XENT_NODE_INVALID) return root;

	FluxExpanderState *d = expander_make_runtime(info, root, header, content);
	if (!d) return root;

	expander_setup_root(d);
	expander_setup_header(d);
	expander_setup_content(d);
	expander_finalize(d, info);
	return root;
}

static int  settings_header_toggled(FluxStore *store, XentNodeId node) { return flux_expander_uiaexpand(store, node); }

static void settings_header_toggle(FluxStore *store, XentNodeId node) { flux_expander_uiatoggle(store, node); }

static void settings_header_name(FluxStore *store, XentNodeId node, char *out, size_t size) {
	FluxExpanderState *d = expander_data(store, node);
	if (size) out [0] = '\0';
	if (d) flux_settings_uianame(store, d->root, out, size);
}

static FluxUiaHooks const uia_settings_header = {
  .role         = FLUX_UIA_BUTTON,
  .patterns     = FLUX_UIA_P_TOGGLE,
  .toggle_state = settings_header_toggled,
  .toggle       = settings_header_toggle,
  .name         = settings_header_name,
  .klass        = L"ToggleButton"};

static bool settings_hosts(FluxExpanderState *d) {
	for (int i = 0; i < 3; i++) {
		XentNodeId host = flux_factory_createnode(d->ctx, d->store, d->content, FLUX_CONTROL_CONTAINER);
		if (host == XENT_NODE_INVALID) return false;
		d->hosts [i] = host;
		xent_setproto(d->ctx, host, XENT_PROTOCOL_FLEX);
		xent_setflexdir(d->ctx, host, XENT_FLEX_COLUMN);
		xent_setitems(d->ctx, host, XENT_FLEX_ALIGN_STRETCH);
		xent_setfit(d->ctx, host, false, true);
		xent_setshrink(d->ctx, host, 0.0f);
	}
	return true;
}

XentNodeId flux_settingsexpander_init(FluxSettingsCardDesc const *info) {
	XentCtx   *ctx  = info->ctx;
	XentNodeId root = flux_factory_createnode(ctx, info->store, info->parent, FLUX_CONTROL_SETTINGS_EXPANDER);
	if (root == XENT_NODE_INVALID) return root;
	XentNodeId         header  = flux_factory_createnode(ctx, info->store, root, FLUX_CONTROL_EXPANDER_HEADER);
	XentNodeId         content = flux_factory_createnode(ctx, info->store, root, FLUX_CONTROL_EXPANDER_CONTENT);
	FluxExpanderDesc   desc    = {.ctx = ctx, .store = info->store, .window = info->window};
	FluxExpanderState *d       = expander_make_runtime(&desc, root, header, content);
	FluxSettingsBody  *body    = d ? ( FluxSettingsBody * ) calloc(1, sizeof(*body)) : NULL;
	if (!body) return flux_factory_failnode(ctx, info->store, root);
	d->settings     = body;
	body->ctx       = ctx;
	body->store     = info->store;
	body->input     = info->input;
	body->window    = info->window;
	body->owner     = header;
	body->clickable = true;
	body->trailing  = SETTINGS_CHEVRON;
	expander_setup_root(d);
	expander_setup_header(d);
	expander_setup_content(d);
	if (!flux_settings_init(body) || !settings_hosts(d)) return flux_factory_failnode(ctx, info->store, root);
	expander_finalize(d, &desc);
	xent_setminsize(ctx, root, (XentSize) {SETTINGS_MIN_WIDTH, SETTINGS_MIN_HEIGHT});
	xent_setshrink(ctx, root, 0.0f);
	xent_setfit(ctx, header, false, true);
	xent_seth(ctx, header, NAN);
	xent_setfit(ctx, header, false, true);
	xent_setminsize(ctx, header, (XentSize) {0.0f, SETTINGS_MIN_HEIGHT});
	xent_setshrink(ctx, header, 0.0f);
	xent_setp(ctx, header, (XentInsets) {16.0f, 16.0f, SETTINGS_CHEVRON + 4.0f, 16.0f});
	xent_setminsize(ctx, content, (XentSize) {0.0f, 16.0f});
	xent_setp(ctx, content, (XentInsets) {1.0f, 0.0f, 1.0f, 1.0f});
	xent_setm(ctx, d->hosts [0], (XentInsets) {0.0f, -2.0f, 0.0f, 0.0f});
	FluxNodeRec *nd = flux_store_find(info->store, header);
	if (nd) nd->uia = &uia_settings_header;
	FluxNodeRec *cn = flux_store_find(info->store, content);
	if (cn) cn->clips_children = true;
	flux_uia_settext(info->store, header, FLUX_A11Y_ID, "ExpanderToggleButton");
	return root;
}

uint32_t flux_settingsexpander_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd) {
	XentRect           rect = {0};
	FluxExpanderState *d    = expander_data(store, node);
	( void ) nd;
	if (!d || !d->settings || !xent_layout_rect(ctx, d->header, &rect)) return 0u;
	return flux_settings_sync(d->settings, rect.w) ? FLUX_FRAME_REDRAW : 0u;
}

static FluxExpanderState *settings_owner(FluxStore *store, XentNodeId items) {
	XentCtx           *ctx  = flux_store_ctx(store);
	XentNodeId         body = items != XENT_NODE_INVALID ? xent_node_parent(ctx, items) : XENT_NODE_INVALID;
	FluxExpanderState *d    = body != XENT_NODE_INVALID ? expander_data(store, xent_node_parent(ctx, body)) : NULL;
	return d && d->settings && d->hosts [1] == items ? d : NULL;
}

bool flux_expander_isitems(FluxStore *store, XentNodeId node) { return settings_owner(store, node) != NULL; }

bool flux_expander_bareedge(FluxStore *store, XentNodeId items, bool last) {
	FluxExpanderState *d = settings_owner(store, items);
	return d && xent_node_first(d->ctx, d->hosts [last ? 2 : 0]) == XENT_NODE_INVALID;
}

XentNodeId flux_expander_itemshost(FluxStore *store, XentNodeId node, uint32_t slot) {
	FluxExpanderState *d = expander_data(store, node);
	if (!d || !d->settings) return XENT_NODE_INVALID;
	if (slot == XTK_SETTINGS_SLOT_ITEMS_HEADER) return d->hosts [0];
	return d->hosts [slot == XTK_SETTINGS_SLOT_ITEMS_FOOTER ? 2 : 1];
}

XentNodeId flux_expbody_node(FluxStore *store, XentNodeId id) {
	FluxExpanderState *d = expander_data(store, id);
	return d ? d->content : XENT_NODE_INVALID;
}

void flux_prop_expanderexpanded(FluxStore *store, XentNodeId id, XentCtx *ctx, bool expanded) {
	( void ) ctx;
	FluxExpanderState *d = expander_data(store, id);
	if (d) expander_apply_expanded(d, expanded, false);
}

void flux_prop_expanderheader(FluxStore *store, XentNodeId id, char const *header) {
	FluxExpanderState *d = expander_data(store, id);
	if (!d) return;
	if (d->header_text == XENT_NODE_INVALID) {
		FluxTextDesc desc = {d->ctx, d->store, d->header, header, 14.0f};
		d->header_text    = flux_text_init(&desc);
	}
	else flux_prop_textcontent(store, d->header_text, header);
	xent_sem_setlabel(d->ctx, d->header, header);
}

void flux_prop_expanderwidth(FluxStore *store, XentNodeId id, float width) {
	FluxExpanderState *d = expander_data(store, id);
	if (!d) return;
	d->width = width > 0.0f ? width : NAN;
	xent_setw(d->ctx, d->root, d->width);
}

void flux_prop_expandercontentheight(FluxStore *store, XentNodeId id, float height) {
	FluxExpanderState *d = expander_data(store, id);
	if (!d) return;
	d->content_height = height > 0.0f ? height : NAN;
	xent_seth(d->ctx, d->content, d->content_height);
}

void flux_prop_expanderdirection(FluxStore *store, XentNodeId id, uint32_t direction) {
	FluxExpanderState *d = expander_data(store, id);
	uint8_t            v = direction == XTK_EXPAND_UP ? XTK_EXPAND_UP : XTK_EXPAND_DOWN;
	if (!d || d->direction == v) return;
	d->direction = v;
	if (v == XTK_EXPAND_UP) xent_node_move(d->ctx, d->root, d->content, d->header);
	else xent_node_move(d->ctx, d->root, d->header, d->content);
	expander_repaint(d);
}

int flux_expander_uiaexpand(FluxStore *store, XentNodeId node) {
	FluxExpanderState *d = expander_data(store, node);
	return d && d->expanded ? 1 : 0;
}

void     flux_expander_uiatoggle(FluxStore *store, XentNodeId node) { expander_toggle(expander_data(store, node)); }

uint32_t flux_expander_collect(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd) {
	( void ) ctx;
	( void ) nd;
	FluxExpanderState *d = expander_data(store, node);
	if (!d) return 0;
	float dy = d->anim_active ? expander_slide_dy(d) : 0.0f;
	expander_set_translate(d, dy);
	return 0;
}
