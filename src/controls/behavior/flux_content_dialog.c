#include "controls/flux_module.h"
#include "a11y/flux_uia_ids.h"
#include "controls/factory/flux_factory.h"
#include "store/flux_node_rec.h"
#include "controls/draw/flux_control_draw.h"
#include "runtime/flux_anim_driver.h"
#include "render/flux_fluent.h"

#include "controls/factory/flux_init_basic.h"
#include "controls/factory/flux_init_popup.h"
#include "fluxent/flux_input.h"
#include "fluxent/flux_host.h"
#include "fluxent/flux_window.h"
#include "input/flux_input_internal.h"
#include "runtime/flux_str.h"
#include <xtk/xtk_catalog.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define DLG_MIN_W       320.0f
#define DLG_MAX_W       548.0f
#define DLG_MIN_H       184.0f
#define DLG_MAX_H       756.0f
#define DLG_CORNER      8.0f
#define DLG_PADDING     24.0f
#define DLG_BTN_SPACING 8.0f
#define DLG_TITLE_GAP   12.0f
#define DLG_TITLE_SIZE  20.0f
#define DLG_TITLE_LINES 2u

typedef struct FluxDialogRuntime FluxDialogRuntime;

typedef struct FluxDialogButton {
	FluxDialogRuntime *runtime;
	FluxDialogResult   result;
	XentNodeId         node;
} FluxDialogButton;

struct FluxDialogRuntime {
	XentNodeId       root;
	XentNodeId       layer;
	XentNodeId       card;
	XentNodeId       content_region;
	XentNodeId       content;
	XentNodeId       overlay_parent;
	XentNodeId       default_focus;
	XentNodeId       return_focus;
	XtkDialogButton  default_button;
	XentCtx         *ctx;
	FluxStore       *store;
	FluxInput       *input;
	FluxWindow      *window;
	void             (*on_result)(void *ctx, FluxDialogResult result);
	void            *on_result_ctx;
	FluxDialogButton buttons [3];
	char const      *title;
	char const      *primary;
	char const      *secondary;
	char const      *close;
	float            width;
	float            content_height;
	float            layer_width;
	bool             primary_enabled;
	bool             secondary_enabled;
	bool             full_size;
	bool             closable;
	bool             defer_close;
	bool             closing;
	bool             close_pending;
	FluxDialogResult pending_result;
	XtkEventCause    pending_cause;
	bool             open;
	DWORD            anim_start;
};

#define DLG_ANIM_MS 250.0f
#define DLG_FADE_MS 83.0f

static FluxDialogRuntime *dialog_runtime(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_CONTENT_DIALOG) return NULL;
	return ( FluxDialogRuntime * ) nd->component_data;
}

static void dialog_repaint(FluxDialogRuntime *rt) {
	HWND h = flux_window_hwnd(rt->window);
	if (h) InvalidateRect(h, NULL, FALSE);
}

static float dialog_clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void  dialog_set_card_transform(FluxDialogRuntime *rt, float scale, float opacity) {
	FluxNodeRec *card  = flux_store_find(rt->store, rt->card);
	FluxNodeRec *layer = flux_store_find(rt->store, rt->layer);
	if (card) card->render_scale = scale;
	if (layer) layer->render_opacity = opacity;
}

static void dialog_anim_remove(FluxDialogRuntime *rt) { flux_anim_unregister(rt); }

static void dialog_park(FluxDialogRuntime *rt) {
	if (rt && !rt->open) xent_setcollapsed(rt->ctx, rt->layer, true);
}

static void dialog_ensure_on_overlay(FluxDialogRuntime *rt) {
	if (!rt || rt->overlay_parent == XENT_NODE_INVALID) return;
	xent_setcollapsed(rt->ctx, rt->layer, false);
	if (xent_node_parent(rt->ctx, rt->layer) != rt->overlay_parent)
		xent_node_append(rt->ctx, rt->overlay_parent, rt->layer);
}

static bool dialog_step(void *ctx, unsigned long now) {
	FluxDialogRuntime *rt      = ( FluxDialogRuntime * ) ctx;
	float              elapsed = ( float ) (( unsigned long ) now - rt->anim_start);
	float              t       = dialog_clamp01(elapsed / DLG_ANIM_MS);
	float              ease    = 1.0f - powf(1.0f - t, 3.0f);
	float              fade    = dialog_clamp01(elapsed / DLG_FADE_MS);
	dialog_set_card_transform(rt, 1.05f - 0.05f * ease, fade);
	dialog_repaint(rt);
	if (elapsed >= DLG_ANIM_MS) {
		dialog_set_card_transform(rt, 1.0f, 1.0f);
		return false;
	}
	return true;
}

static void dialog_anim_start(FluxDialogRuntime *rt) {
	dialog_set_card_transform(rt, 1.05f, 0.0f);
	rt->anim_start = flux_anim_now();
	flux_anim_register(rt, dialog_step);
}

static uint32_t dialog_route(FluxDialogRuntime *rt, XtkEventId id, XtkEventPayload payload, XtkEventCause cause) {
	XtkHost *host = flux_store_host(rt->store);
	if (!host) return 0u;
	XtkEvent event = {
	  .id             = id,
	  .target         = ( XtkCtrl ) rt->root,
	  .source         = ( XtkCtrl ) rt->root,
	  .current_target = ( XtkCtrl ) rt->root,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = cause,
	  .payload        = payload,
	};
	return flux_host_route(host, &event);
}

static void dialog_close(FluxDialogRuntime *rt, FluxDialogResult result, XtkEventCause cause) {
	if (!rt->open) return;
	rt->open          = false;
	rt->close_pending = false;
	dialog_anim_remove(rt);
	dialog_set_card_transform(rt, 1.0f, 1.0f);
	flux_input_setmodal(rt->input, XENT_NODE_INVALID, NULL, NULL);
	XentNodeId target = input_focus_available(rt->ctx, rt->return_focus) ? rt->return_focus : XENT_NODE_INVALID;
	flux_input_setfocus(rt->input, target, true);
	dialog_park(rt);
	dialog_repaint(rt);
	( void ) dialog_route(
	  rt, XTK_EVENT_CLOSE, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = result}, cause
	);
	if (rt->on_result) rt->on_result(rt->on_result_ctx, result);
}

static void dialog_request_close(FluxDialogRuntime *rt, FluxDialogResult result, XtkEventCause cause) {
	if (!rt || !rt->open || rt->closing || rt->close_pending) return;
	FluxStore *store = rt->store;
	XentNodeId root  = rt->root;
	rt->closing      = true;
	uint32_t flags
	  = dialog_route(rt, XTK_EVENT_CLOSING, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = result}, cause);
	rt = dialog_runtime(store, root);
	if (!rt) return;
	rt->closing = false;
	if (!rt->open) return;
	if ((flags & XTK_EVENT_PREVENT_DEFAULT) != 0u) return;
	bool program = cause == XTK_EVENT_CAUSE_PROGRAM;
	if (rt->defer_close && !program) {
		rt->close_pending  = true;
		rt->pending_result = result;
		rt->pending_cause  = cause;
	}
	else if (rt->closable || program) dialog_close(rt, result, cause);
}

static void dialog_escape(void *ctx) {
	dialog_request_close(( FluxDialogRuntime * ) ctx, FLUX_DIALOG_NONE, XTK_EVENT_CAUSE_USER);
}

static void dialog_button_click(void *ctx) {
	FluxDialogButton *b = ( FluxDialogButton * ) ctx;
	if (b && b->runtime) dialog_request_close(b->runtime, b->result, XTK_EVENT_CAUSE_USER);
}

static XentNodeId dialog_default_node(FluxDialogRuntime const *rt) {
	if (rt->default_button < XTK_DIALOG_BUTTON_PRIMARY || rt->default_button > XTK_DIALOG_BUTTON_CLOSE)
		return XENT_NODE_INVALID;
	return rt->buttons [rt->default_button - XTK_DIALOG_BUTTON_PRIMARY].node;
}

static bool dialog_enter(void *ctx) {
	FluxDialogRuntime *rt   = ctx;
	XentNodeId         node = dialog_default_node(rt);
	if (node == XENT_NODE_INVALID || !xent_sem_enabled(rt->ctx, node)) return false;
	dialog_button_click(&rt->buttons [rt->default_button - XTK_DIALOG_BUTTON_PRIMARY]);
	return true;
}

static void dialog_set_modal(FluxDialogRuntime *rt) {
	flux_input_setmodal(rt->input, rt->card, dialog_escape, rt);
	flux_input_setmodalenter(rt->input, dialog_enter);
}

void flux_dialog_setdefaultbutton(FluxStore *store, XentNodeId dialog, XtkDialogButton button) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	if (!rt || rt->default_button == button) return;
	XentNodeId old     = dialog_default_node(rt);
	rt->default_button = button;
	XentNodeId next    = dialog_default_node(rt);
	if (old != XENT_NODE_INVALID) flux_prop_buttonstyle(store, old, FLUX_BUTTON_STANDARD);
	if (next != XENT_NODE_INVALID) flux_prop_buttonstyle(store, next, FLUX_BUTTON_ACCENT);
	dialog_repaint(rt);
}

static void dialog_destroy(void *component_data) {
	FluxDialogRuntime *rt = ( FluxDialogRuntime * ) component_data;
	dialog_anim_remove(rt);
	flux_str_free(rt->title);
	flux_str_free(rt->primary);
	flux_str_free(rt->secondary);
	flux_str_free(rt->close);
	free(rt);
}

static void dialog_uia_close(FluxStore *store, XentNodeId layer) {
	FluxNodeRec *nd = flux_store_find(store, layer);
	if (nd && nd->component_data)
		dialog_request_close(
		  ( FluxDialogRuntime * ) nd->component_data, FLUX_DIALOG_NONE, XTK_EVENT_CAUSE_ACCESSIBILITY
		);
}

static void dialog_uia_name(FluxStore *store, XentNodeId layer, char *out, size_t size) {
	FluxNodeRec             *nd = flux_store_find(store, layer);
	FluxDialogRuntime const *rt = nd ? ( FluxDialogRuntime const * ) nd->component_data : NULL;
	if (rt && rt->title) snprintf(out, size, "%s", rt->title);
}

static FluxUiaHooks const dialog_layer_uia = {
  .role     = FLUX_UIA_WINDOW,
  .patterns = FLUX_UIA_P_WINDOW,
  .close    = dialog_uia_close,
  .name     = dialog_uia_name,
  .modal    = true,
  .dialog   = true};

static XentNodeId dialog_make_layer(FluxContentDialogDesc const *info) {
	XentNodeId layer = flux_factory_createnode(info->ctx, info->store, info->overlay_parent, FLUX_CONTROL_CONTAINER);
	if (layer == XENT_NODE_INVALID) return XENT_NODE_INVALID;
	flux_prop_nodebackground(info->store, layer, flux_color_rgba(0, 0, 0, 0x4d));
	xent_setpos(info->ctx, layer, (XentPoint) {0.0f, 0.0f});
	xent_setsizepct(info->ctx, layer, (XentSize) {1.0f, 1.0f});
	xent_setproto(info->ctx, layer, XENT_PROTOCOL_FLEX);
	xent_setflexdir(info->ctx, layer, XENT_FLEX_COLUMN);
	xent_setitems(info->ctx, layer, XENT_FLEX_ALIGN_CENTER);
	xent_setjustify(info->ctx, layer, XENT_FLEX_JUSTIFY_CENTER);
	return layer;
}

static XentNodeId dialog_make_card(XentCtx *ctx, FluxStore *store, XentNodeId root) {
	XentNodeId   card = flux_factory_createnode(ctx, store, root, FLUX_CONTROL_CARD);
	FluxNodeRec *nd   = flux_store_find(store, card);
	if (nd) nd->visuals.dialog_surface = FLUX_DIALOG_SURFACE_CARD;
	flux_prop_radius(store, card, DLG_CORNER);
	xent_setmaxsize(ctx, card, (XentSize) {DLG_MAX_W, DLG_MAX_H});
	xent_setproto(ctx, card, XENT_PROTOCOL_FLEX);
	xent_setflexdir(ctx, card, XENT_FLEX_COLUMN);
	xent_setitems(ctx, card, XENT_FLEX_ALIGN_STRETCH);
	xent_setshrink(ctx, card, 1.0f);
	return card;
}

static XentNodeId dialog_make_padded_region(
  XentCtx *ctx, FluxStore *store, XentNodeId card, FluxControlType type, XentFlexDirection dir, float gap
) {
	XentNodeId region = flux_factory_createnode(ctx, store, card, type);
	xent_setproto(ctx, region, XENT_PROTOCOL_FLEX);
	xent_setflexdir(ctx, region, dir);
	xent_setgap(ctx, region, gap);
	xent_setp(ctx, region, (XentInsets) {DLG_PADDING, DLG_PADDING, DLG_PADDING, DLG_PADDING});
	return region;
}

static void dialog_share_row(XentCtx *ctx, XentNodeId node) {
	xent_setgrow(ctx, node, 1.0f);
	xent_setbasis(ctx, node, 0.0f);
}

static void dialog_add_button(
  FluxDialogRuntime *rt, XentNodeId command_area, char const *label, FluxDialogResult result, int slot
) {
	rt->buttons [slot].node = XENT_NODE_INVALID;
	if (!label || !label [0]) return;
	rt->buttons [slot].runtime = rt;
	rt->buttons [slot].result  = result;

	FluxButtonDesc bi          = {rt->ctx, rt->store, command_area, label, dialog_button_click, &rt->buttons [slot]};
	XentNodeId     n           = flux_button_init(&bi);
	if (n == XENT_NODE_INVALID) return;
	rt->buttons [slot].node = n;
	if (n == dialog_default_node(rt)) flux_prop_buttonstyle(rt->store, n, FLUX_BUTTON_ACCENT);
	bool enabled = slot == 0 ? rt->primary_enabled : (slot == 1 ? rt->secondary_enabled : true);
	if (!enabled) flux_prop_buttonenabled(rt->store, n, false);
	dialog_share_row(rt->ctx, n);
	if (enabled && rt->default_focus == XENT_NODE_INVALID) rt->default_focus = n;
}

static void dialog_build_title(FluxDialogRuntime *rt) {
	if (!rt->title || !rt->title [0]) return;
	FluxTextDesc ti = {rt->ctx, rt->store, rt->content_region, rt->title, DLG_TITLE_SIZE};
	XentNodeId   tn = flux_text_init(&ti);
	flux_prop_textweight(rt->store, tn, FLUX_FONT_SEMI_BOLD);
	flux_prop_textmaxlines(rt->store, tn, DLG_TITLE_LINES);
	xent_setshrink(rt->ctx, tn, 0.0f);
}

static float dialog_label_width(XentCtx *ctx, char const *label) {
	XentTextMeasureReq request = {
	  .text        = label,
	  .font_size   = FLUX_FONT_SIZE_DEFAULT,
	  .font_weight = FLUX_FONT_REGULAR,
	  .max_lines   = 1u,
	  .width_mode  = XENT_MEASURE_UNDEFINED};
	XentTextMetrics metrics = {0};
	return xent_text_measure(ctx, &request, &metrics) ? ceilf(metrics.width) : 0.0f;
}

static int dialog_measure_buttons(FluxDialogRuntime const *rt, float *widest) {
	char const *labels [3] = {rt->primary, rt->secondary, rt->close};
	int         count      = 0;
	*widest                = 0.0f;
	for (int i = 0; i < 3; i++) {
		if (!labels [i] || !labels [i][0]) continue;
		*widest
		  = fmaxf(*widest, dialog_label_width(rt->ctx, labels [i]) + FLUX_BTN_PAD_LEFT + FLUX_BTN_PAD_RIGHT + 1.0f);
		count++;
	}
	return count;
}

static float dialog_min_width(FluxDialogRuntime const *rt) {
	float widest  = 0.0f;
	int   count   = dialog_measure_buttons(rt, &widest);
	int   columns = count == 1 ? 2 : count;
	if (rt->width > 0.0f || columns == 0) return DLG_MIN_W;
	float width = ( float ) columns * widest + ( float ) (columns - 1) * DLG_BTN_SPACING + 2.0f * DLG_PADDING;
	float most  = rt->layer_width > 0.0f ? fminf(rt->layer_width, DLG_MAX_W) : DLG_MAX_W;
	return fmaxf(fminf(width, most), DLG_MIN_W);
}

static void dialog_build_commands(FluxDialogRuntime *rt) {
	float widest = 0.0f;
	int   count  = dialog_measure_buttons(rt, &widest);
	if (count == 0) {
		FluxNodeRec *region = flux_store_find(rt->store, rt->content_region);
		if (region) region->visuals.dialog_surface = FLUX_DIALOG_SURFACE_CARD;
		return;
	}
	XentNodeId area
	  = dialog_make_padded_region(rt->ctx, rt->store, rt->card, FLUX_CONTROL_CONTAINER, XENT_FLEX_ROW, DLG_BTN_SPACING);
	xent_setshrink(rt->ctx, area, 0.0f);
	if (count == 1)
		dialog_share_row(rt->ctx, flux_factory_createnode(rt->ctx, rt->store, area, FLUX_CONTROL_CONTAINER));
	dialog_add_button(rt, area, rt->primary, FLUX_DIALOG_PRIMARY, 0);
	dialog_add_button(rt, area, rt->secondary, FLUX_DIALOG_SECONDARY, 1);
	dialog_add_button(rt, area, rt->close, FLUX_DIALOG_NONE, 2);
}

static void dialog_init_runtime(FluxDialogRuntime *rt, XentNodeId root, FluxContentDialogDesc const *info) {
	rt->root              = root;
	rt->overlay_parent    = info->overlay_parent;
	rt->ctx               = info->ctx;
	rt->store             = info->store;
	rt->input             = info->input;
	rt->window            = info->window;
	rt->on_result         = info->on_result;
	rt->on_result_ctx     = info->userdata;
	rt->default_focus     = XENT_NODE_INVALID;
	rt->title             = flux_str_dup(info->title);
	rt->primary           = flux_str_dup(info->primary_text);
	rt->secondary         = flux_str_dup(info->secondary_text);
	rt->close             = flux_str_dup(info->close_text);
	rt->width             = info->width;
	rt->content_height    = info->content_height;
	rt->primary_enabled   = true;
	rt->secondary_enabled = true;
	rt->closable          = true;
}

static void               dialog_build_card(FluxDialogRuntime *rt);

static FluxDialogRuntime *dialog_create_runtime(FluxContentDialogDesc const *info, XentNodeId root) {
	XentNodeId layer = dialog_make_layer(info);
	if (layer == XENT_NODE_INVALID) return NULL;
	FluxDialogRuntime *rt = calloc(1, sizeof(*rt));
	if (!rt) {
		xent_node_destroy(info->ctx, layer);
		return NULL;
	}
	dialog_init_runtime(rt, root, info);
	rt->layer                        = layer;
	FluxNodeRec *layer_nd            = flux_store_find(info->store, layer);
	layer_nd->component_data         = rt;
	layer_nd->uia                    = &dialog_layer_uia;
	layer_nd->visuals.dialog_surface = FLUX_DIALOG_SURFACE_SMOKE;
	return rt;
}

XentNodeId flux_dialog_init(FluxContentDialogDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;
	XentNodeId root = flux_factory_createnode(info->ctx, info->store, XENT_NODE_INVALID, FLUX_CONTROL_CONTENT_DIALOG);
	if (root == XENT_NODE_INVALID) return XENT_NODE_INVALID;
	FluxNodeRec *nd = flux_store_find(info->store, root);
	if (!nd) return root;
	FluxDialogRuntime *rt = dialog_create_runtime(info, root);
	if (!rt) return root;
	xent_setcollapsed(info->ctx, root, true);

	rt->content = flux_factory_createnode(info->ctx, info->store, rt->layer, FLUX_CONTROL_CONTAINER);
	xent_setproto(info->ctx, rt->content, XENT_PROTOCOL_FLEX);
	xent_setflexdir(info->ctx, rt->content, XENT_FLEX_COLUMN);
	xent_setitems(info->ctx, rt->content, XENT_FLEX_ALIGN_STRETCH);
	xent_setgrow(info->ctx, rt->content, 1.0f);
	xent_setshrink(info->ctx, rt->content, 1.0f);
	xent_setscroller(info->ctx, rt->content, true);
	dialog_build_card(rt);

	nd->component_data         = rt;
	nd->destroy_component_data = dialog_destroy;

	if (info->out_content) *info->out_content = rt->content;
	dialog_park(rt);
	return root;
}

static void dialog_sync_sizing(FluxDialogRuntime *rt) {
	if (rt->card == XENT_NODE_INVALID) return;
	bool fixed = rt->content_height > 0.0f && !rt->full_size;
	xent_setminsize(rt->ctx, rt->card, (XentSize) {dialog_min_width(rt), DLG_MIN_H});
	float width = rt->width > 0.0f ? rt->width : NAN;
	if (rt->layer_width > 0.0f && width > rt->layer_width) width = rt->layer_width;
	xent_setsize(rt->ctx, rt->card, (XentSize) {width, NAN});
	xent_setgrow(rt->ctx, rt->card, rt->full_size ? 1.0f : 0.0f);
	xent_setbasis(rt->ctx, rt->card, rt->full_size ? 0.0f : NAN);
	xent_setsize(rt->ctx, rt->content, (XentSize) {NAN, fixed ? rt->content_height : NAN});
}

void flux_dialog_show(FluxStore *store, XentNodeId dialog) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	if (!rt || rt->open) return;
	rt->return_focus = flux_input_focus(rt->input);

	dialog_ensure_on_overlay(rt);
	xent_node_move(rt->ctx, rt->overlay_parent, rt->layer, XENT_NODE_INVALID);
	dialog_set_modal(rt);
	rt->open = true;
	dialog_anim_start(rt);
	dialog_repaint(rt);
	XentNodeId start = dialog_default_node(rt);
	if (!flux_input_focuswithin(rt->input, rt->content, true)) {
		if (start == XENT_NODE_INVALID || !xent_sem_enabled(rt->ctx, start)) start = rt->default_focus;
		flux_input_setfocus(rt->input, start, true);
	}
	rt = dialog_runtime(store, dialog);
	if (rt && rt->open) ( void ) dialog_route(rt, XTK_EVENT_OPENED, (XtkEventPayload) {0}, XTK_EVENT_CAUSE_PROGRAM);
}

void flux_dialog_hide(FluxStore *store, XentNodeId dialog) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	if (!rt) return;
	if (rt->closing || rt->close_pending) dialog_close(rt, FLUX_DIALOG_NONE, XTK_EVENT_CAUSE_PROGRAM);
	else dialog_request_close(rt, FLUX_DIALOG_NONE, XTK_EVENT_CAUSE_PROGRAM);
}

void flux_dialog_unmount(FluxStore *store, XentNodeId dialog) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	if (!rt) return;
	dialog_close(rt, FLUX_DIALOG_NONE, XTK_EVENT_CAUSE_PROGRAM);
	xent_node_destroy(rt->ctx, rt->layer);
	rt->layer = rt->card = rt->content_region = rt->content = rt->default_focus = XENT_NODE_INVALID;
}

void flux_dialog_retarget(XentCtx *ctx, FluxStore *store, XentNodeId dst) {
	FluxNodeRec *nd = flux_store_find(store, dst);
	if (!nd || !nd->component_data) return;
	FluxDialogRuntime *rt = ( FluxDialogRuntime * ) nd->component_data;
	rt->root              = dst;
	rt->ctx               = ctx;
	rt->store             = store;
}

void flux_dialog_synchost(FluxStore *store, XentNodeId dialog, bool open) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	if (!rt) return;
	if (open)
		if (!rt->open) flux_dialog_show(store, dialog);
		else dialog_ensure_on_overlay(rt);
	else if (rt->open) flux_dialog_hide(store, dialog);
	else dialog_park(rt);
}

static void dialog_build_card(FluxDialogRuntime *rt) {
	rt->card           = dialog_make_card(rt->ctx, rt->store, rt->layer);
	rt->content_region = dialog_make_padded_region(
	  rt->ctx, rt->store, rt->card, FLUX_CONTROL_DIALOG_CONTENT, XENT_FLEX_COLUMN, DLG_TITLE_GAP
	);
	xent_setgrow(rt->ctx, rt->content_region, 1.0f);
	xent_setshrink(rt->ctx, rt->content_region, 1.0f);
	FluxNodeRec *region = flux_store_find(rt->store, rt->content_region);
	if (region) {
		region->clips_children = true;
		region->component_data = rt;
	}
	dialog_build_title(rt);
	xent_node_append(rt->ctx, rt->content_region, rt->content);
	dialog_sync_sizing(rt);
	rt->default_focus = XENT_NODE_INVALID;
	for (int i = 0; i < 3; i++) rt->buttons [i].node = XENT_NODE_INVALID;
	dialog_build_commands(rt);
}

void flux_dialog_setbuttonenabled(FluxStore *store, XentNodeId dialog, int slot, bool enabled) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	if (!rt || slot < 0 || slot > 1) return;
	if (slot == 0) rt->primary_enabled = enabled;
	else rt->secondary_enabled = enabled;
	if (rt->buttons [slot].node != XENT_NODE_INVALID) {
		flux_prop_buttonenabled(store, rt->buttons [slot].node, enabled);
		dialog_repaint(rt);
	}
}

void flux_dialog_setfullsize(FluxStore *store, XentNodeId dialog, bool full_size) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	if (!rt || rt->full_size == full_size) return;
	rt->full_size = full_size;
	dialog_sync_sizing(rt);
	dialog_repaint(rt);
}

void flux_dialog_setclosable(FluxStore *store, XentNodeId dialog, bool closable) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	if (rt) rt->closable = closable;
}

void flux_dialog_setdeferclose(FluxStore *store, XentNodeId dialog, bool defer) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	if (!rt) return;
	rt->defer_close = defer;
	if (defer || !rt->close_pending) return;
	rt->close_pending = false;
	if (rt->closable) dialog_close(rt, rt->pending_result, rt->pending_cause);
}

static bool dialog_text_equal(char const *a, char const *b) {
	if (!a || !a [0]) a = NULL;
	if (!b || !b [0]) b = NULL;
	return a == b || (a && b && strcmp(a, b) == 0);
}

void flux_dialog_configure(
  FluxStore *store, XentNodeId dialog, char const *title, char const *primary, char const *secondary, char const *close,
  float width, float content_height
) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	if (!rt) return;
	if (dialog_text_equal(rt->title, title)
	    && dialog_text_equal(rt->primary, primary)
	    && dialog_text_equal(rt->secondary, secondary)
	    && dialog_text_equal(rt->close, close)
	    && rt->width == width
	    && rt->content_height == content_height)
		return;
	flux_str_replace(&rt->title, title);
	flux_str_replace(&rt->primary, primary);
	flux_str_replace(&rt->secondary, secondary);
	flux_str_replace(&rt->close, close);
	rt->width          = width;
	rt->content_height = content_height;
	xent_node_remove(rt->ctx, xent_node_parent(rt->ctx, rt->content), rt->content);
	xent_node_destroy(rt->ctx, rt->card);
	dialog_build_card(rt);
	if (!rt->open) return;
	dialog_ensure_on_overlay(rt);
	dialog_set_modal(rt);
}

static bool dialog_scrolls_itself(FluxStore *store, XentNodeId node) {
	FluxNodeRec const *nd = flux_store_find(store, node);
	if (!nd) return false;
	switch (nd->component_type) {
	case FLUX_CONTROL_SCROLL     :
	case FLUX_CONTROL_LIST       :
	case FLUX_CONTROL_LIST_BOX   :
	case FLUX_CONTROL_GRID_VIEW  :
	case FLUX_CONTROL_ITEMS_VIEW :
	case FLUX_CONTROL_TREE_VIEW  : return true;
	default                      : return false;
	}
}

static bool dialog_content_overflows(XentCtx *ctx, XentNodeId content) {
	XentRect box = {0};
	xent_layout_rect(ctx, content, &box);
	for (XentNodeId n = xent_node_first(ctx, content); n != XENT_NODE_INVALID; n = xent_node_next(ctx, n)) {
		XentRect r = {0};
		xent_layout_rect(ctx, n, &r);
		if (r.y + r.h > box.y + box.h + 0.5f || r.x + r.w > box.x + box.w + 0.5f) return true;
	}
	return false;
}

uint32_t flux_dialog_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd) {
	( void ) node;
	FluxDialogRuntime *rt = ( FluxDialogRuntime * ) nd->component_data;
	if (!rt->open) return 0u;
	XentNodeId only = xent_node_first(ctx, rt->content);
	if (only != XENT_NODE_INVALID && xent_node_next(ctx, only) != XENT_NODE_INVALID) only = XENT_NODE_INVALID;
	xent_setscroller(ctx, rt->content, !dialog_scrolls_itself(store, only));

	XentRect layer = {0};
	xent_layout_rect(ctx, rt->layer, &layer);
	if (rt->layer_width != layer.w) {
		rt->layer_width = layer.w;
		dialog_sync_sizing(rt);
	}

	FluxNodeRec *body = flux_store_find(store, rt->content);
	bool         clip = dialog_content_overflows(ctx, rt->content);
	if (!body || body->clips_children == clip) return 0u;
	body->clips_children = clip;
	return FLUX_FRAME_REDRAW;
}

XentNodeId flux_dialogbody_node(FluxStore *store, XentNodeId dialog) {
	FluxDialogRuntime *rt = dialog_runtime(store, dialog);
	return rt ? rt->content : XENT_NODE_INVALID;
}
