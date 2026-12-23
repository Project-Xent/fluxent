#include "controls/flux_control_uia.h"
#include "a11y/flux_uia_ids.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_init_nav.h"
#include "controls/flux_module.h"
#include "controls/state/flux_segmented_state.h"
#include "fluxent/flux_host.h"
#include "fluxent/flux_input.h"
#include "fluxent/flux_window.h"
#include "runtime/flux_str.h"
#include "store/flux_node_rec.h"
#include <xtk/xtk_catalog.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

#define SEG_FONT         14.0f
#define SEG_TEXT_TOP_MAX 48.0f
#define SEG_DISABLED     0.55f

static FluxSegmentedState *seg_data(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	return nd && nd->component_type == FLUX_CONTROL_SEGMENTED ? ( FluxSegmentedState * ) nd->component_data : NULL;
}

static FluxSegmentedItemState *seg_item(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	return nd && nd->component_type == FLUX_CONTROL_SEGMENTED_ITEM ? ( FluxSegmentedItemState * ) nd->component_data
	                                                               : NULL;
}

static bool seg_multi(FluxSegmentedState const *d) {
	return d->sel_mode == XTK_LIST_SELECT_MULTIPLE || d->sel_mode == XTK_LIST_SELECT_EXTENDED;
}

static uint32_t seg_ranges(FluxSegmentedState *d) {
	uint32_t n = 0u;
	for (int i = 0; i < d->count; i++) {
		if (!d->items [i]->selected) continue;
		if (n > 0u && d->ranges [n - 1u].last == i - 1) d->ranges [n - 1u].last = i;
		else d->ranges [n++] = (XtkSelRange) {i, i};
	}
	return n;
}

static void seg_repaint(FluxSegmentedState const *d) {
	if (d->window) flux_window_redraw(d->window);
}

static void seg_report(FluxSegmentedState *d, int lead) {
	XtkHost *host = flux_store_host(d->store);
	if (!host) return;
	FluxStore *store = d->store;
	XentNodeId root  = d->root;
	XtkEvent   event = {
	  .id             = XTK_EVENT_SELECT,
	  .target         = ( XtkCtrl ) root,
	  .source         = ( XtkCtrl ) root,
	  .current_target = ( XtkCtrl ) root,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = XTK_EVENT_CAUSE_USER,
	  .payload        = {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = lead},
	};
	flux_host_route(host, &event);
	d = seg_data(store, root);
	if (!d) return;
	uint32_t count = seg_ranges(d);
	event.id       = XTK_EVENT_SELECT_RANGES;
	event.payload  = (XtkEventPayload) {
	  .kind = XTK_EVENT_PAYLOAD_RANGES, .u.ranges = {.data = d->ranges, .count = count, .lead = lead}
    };
	flux_host_route(host, &event);
}

static bool seg_set(FluxSegmentedState *d, int index, bool selected) {
	if (index < 0 || index >= d->count || d->items [index]->selected == selected) return false;
	d->items [index]->selected = selected;
	return true;
}

static bool seg_only(FluxSegmentedState *d, int first, int last) {
	bool changed = false;
	for (int i = 0; i < d->count; i++) changed |= seg_set(d, i, i >= first && i <= last);
	return changed;
}

static int seg_first(FluxSegmentedState const *d) {
	for (int i = 0; i < d->count; i++)
		if (d->items [i]->selected) return i;
	return -1;
}

static bool seg_key(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

static bool seg_gesture(FluxSegmentedState *d, int index, bool ctrl, bool shift) {
	bool on = d->items [index]->selected;
	if (d->sel_mode == XTK_LIST_SELECT_NONE) return false;
	if (shift && seg_multi(d) && d->anchor >= 0) {
		int first = d->anchor < index ? d->anchor : index, last = d->anchor < index ? index : d->anchor;
		if (d->sel_mode == XTK_LIST_SELECT_EXTENDED && !ctrl) return seg_only(d, first, last);
		bool changed = false;
		for (int i = first; i <= last; i++) changed |= seg_set(d, i, true);
		return changed;
	}
	d->anchor = index;
	if (d->sel_mode == XTK_LIST_SELECT_MULTIPLE || (d->sel_mode == XTK_LIST_SELECT_EXTENDED && ctrl))
		return seg_set(d, index, !on);
	if (d->sel_mode == XTK_LIST_SELECT_SINGLE && ctrl && on) return seg_only(d, -1, -1);
	return seg_only(d, index, index);
}

static void seg_changed(FluxSegmentedState *d, int index) {
	seg_repaint(d);
	seg_report(d, seg_multi(d) ? index : seg_first(d));
}

static void seg_click(void *ctx) {
	FluxSegmentedItemState *it = ( FluxSegmentedItemState * ) ctx;
	FluxSegmentedState     *d  = it->owner;
	if (it->disabled || d->disabled) return;
	d->focused = it->index;
	if (seg_gesture(d, it->index, seg_key(VK_CONTROL), seg_key(VK_SHIFT))) seg_changed(d, it->index);
}

static void seg_focused(void *ctx) {
	FluxSegmentedItemState *it = ( FluxSegmentedItemState * ) ctx;
	it->owner->focused         = it->index;
}

static bool seg_item_key(void *ctx, FluxKey key, bool down) {
	FluxSegmentedItemState *it = ( FluxSegmentedItemState * ) ctx;
	FluxSegmentedState     *d  = it->owner;
	if (!down) return false;
	if (key == FLUX_KEY_ENTER || key == FLUX_KEY_SPACE) {
		seg_click(it);
		return true;
	}
	bool rtl  = xent_resolved_dir(d->ctx, d->root) == XENT_DIRECTION_RTL;
	int  step = 0;
	if (key == FLUX_KEY_LEFT) step = rtl ? 1 : -1;
	else if (key == FLUX_KEY_RIGHT) step = rtl ? -1 : 1;
	else if (key == FLUX_KEY_UP) step = -1;
	else if (key == FLUX_KEY_DOWN) step = 1;
	int to = it->index + step;
	if (step == 0 || to < 0 || to >= d->count) return false;
	if (!d->items [to]->disabled && d->input) flux_input_setfocus(d->input, d->items [to]->node, false);
	return true;
}

static XentNodeId seg_tab_entry(void *ctx, XentNodeId group) {
	FluxSegmentedState *d = ( FluxSegmentedState * ) ctx;
	( void ) group;
	int at = d->focused >= 0 ? d->focused : seg_first(d);
	if (at >= 0 && at < d->count && !d->items [at]->disabled) return d->items [at]->node;
	for (int i = 0; i < d->count; i++)
		if (!d->items [i]->disabled) return d->items [i]->node;
	return XENT_NODE_INVALID;
}

static void seg_item_destroy(void *component_data) {
	FluxSegmentedItemState *it = ( FluxSegmentedItemState * ) component_data;
	if (!it) return;
	flux_str_free(it->text);
	flux_str_free(it->icon);
	free(it);
}

static void seg_destroy(void *component_data) {
	FluxSegmentedState *d = ( FluxSegmentedState * ) component_data;
	if (!d) return;
	free(d->items);
	free(d->ranges);
	free(d);
}

static XentSize seg_natural(FluxSegmentedItemState const *it) {
	bool  text = it->text && it->text [0], icon = it->icon && it->icon [0];
	float iw = icon ? 16.0f : 0.0f, tw = text ? it->text_w : 0.0f, th = text ? it->text_h : 0.0f;
	switch (it->owner->style) {
	case XTK_SEGMENTED_PIVOT : {
		float h = (icon ? iw + 22.0f : 0.0f) + (text ? th + 19.0f : 0.0f) + (icon && text ? 8.0f : 0.0f);
		return (XentSize) {24.0f + fmaxf(iw, tw), h};
	}
	case XTK_SEGMENTED_BUTTON : return (XentSize) {22.0f + iw + 8.0f + tw, 22.0f + fmaxf(iw, th)};
	default                   : break;
	}
	if (flux_segmented_layout(it) == FLUX_SEGMENTED_ICON_TOP)
		return (XentSize) {16.0f + fmaxf(20.0f, fminf(tw, SEG_TEXT_TOP_MAX)), 2.0f + 16.0f + 20.0f + 1.0f + th};
	float h = fmaxf(icon ? iw + 14.0f : 0.0f, text ? th + 11.0f : 0.0f);
	return (XentSize) {24.0f + iw + (icon && text ? 8.0f : 0.0f) + tw, 2.0f + h};
}

static void seg_relayout(FluxSegmentedState *d) {
	bool     equal = d->style == XTK_SEGMENTED_DEFAULT;
	XentSize most  = {0};
	for (int i = 0; i < d->count; i++) {
		XentSize size = seg_natural(d->items [i]);
		most.w        = fmaxf(most.w, size.w);
		most.h        = fmaxf(most.h, size.h);
	}
	xent_setflexdir(d->ctx, d->root, d->vertical ? XENT_FLEX_COLUMN : XENT_FLEX_ROW);
	xent_setgap(d->ctx, d->root, d->style == XTK_SEGMENTED_BUTTON ? 2.0f : 1.0f);
	for (int i = 0; i < d->count; i++) {
		FluxSegmentedItemState const *it   = d->items [i];
		XentSize                      size = equal ? most : seg_natural(it);
		xent_setminsize(d->ctx, it->node, size);
		xent_setbasis(d->ctx, it->node, d->vertical ? size.h : size.w);
		xent_setgrow(d->ctx, it->node, equal ? 1.0f : 0.0f);
		FluxNodeRec *nd = flux_store_find(d->store, it->node);
		if (nd) nd->render_opacity = it->disabled || d->disabled ? SEG_DISABLED : 1.0f;
		xent_sem_setenabled(d->ctx, it->node, !it->disabled && !d->disabled);
	}
	seg_repaint(d);
}

static FluxSegmentedItemState *seg_item_create(FluxSegmentedState *d, XtkSegmentedItem const *desc, int index) {
	XentNodeId              node = flux_factory_createnode(d->ctx, d->store, d->root, FLUX_CONTROL_SEGMENTED_ITEM);
	FluxNodeRec            *nd   = node != XENT_NODE_INVALID ? flux_store_find(d->store, node) : NULL;
	FluxSegmentedItemState *it   = nd ? ( FluxSegmentedItemState * ) calloc(1, sizeof(*it)) : NULL;
	if (!it) {
		if (node != XENT_NODE_INVALID) flux_tree_drop(d->store, node);
		return NULL;
	}
	it->owner                  = d;
	it->node                   = node;
	it->index                  = index;
	it->text                   = flux_str_dup(desc->text);
	it->icon                   = flux_str_dup(desc->icon);
	it->disabled               = desc->disabled;
	nd->component_data         = it;
	nd->destroy_component_data = seg_item_destroy;
	nd->tooltip_text           = desc->tip && desc->tip [0] ? flux_str_dup(desc->tip) : NULL;
	nd->behavior.on_click      = seg_click;
	nd->behavior.on_click_ctx  = it;
	nd->behavior.on_key        = seg_item_key;
	nd->behavior.on_key_ctx    = it;
	nd->behavior.on_focus      = seg_focused;
	nd->behavior.on_focus_ctx  = it;

	XentTextMeasureReq req
	  = {.text = it->text, .font_size = SEG_FONT, .font_weight = 400u, .width_mode = XENT_MEASURE_UNDEFINED};
	XentTextMetrics metrics = {0};
	if (it->text && it->text [0] && xent_text_measure(d->ctx, &req, &metrics)) {
		it->text_w = ceilf(metrics.width);
		it->text_h = ceilf(metrics.height);
	}
	xent_setfocusable(d->ctx, node, true);
	xent_sem_setrole(d->ctx, node, XENT_SEM_ROLE_BUTTON);
	xent_setfit(d->ctx, node, true, true);
	xent_setshrink(d->ctx, node, 0.0f);
	return it;
}

static void seg_items_drop(FluxSegmentedState *d, FluxSegmentedItemState **items, int count) {
	for (int i = 0; i < count; i++) flux_tree_drop(d->store, items [i]->node);
	free(items);
}

XentNodeId flux_segmented_init(FluxSegmentedDesc const *info) {
	XentNodeId          root = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_SEGMENTED);
	FluxNodeRec        *nd   = root != XENT_NODE_INVALID ? flux_store_find(info->store, root) : NULL;
	FluxSegmentedState *d    = nd ? ( FluxSegmentedState * ) calloc(1, sizeof(*d)) : NULL;
	if (!d) return root == XENT_NODE_INVALID ? root : flux_factory_failnode(info->ctx, info->store, root);
	d->ctx                     = info->ctx;
	d->store                   = info->store;
	d->input                   = info->input;
	d->window                  = info->window;
	d->root                    = root;
	d->focused                 = -1;
	d->anchor                  = -1;
	nd->component_data         = d;
	nd->destroy_component_data = seg_destroy;
	nd->behavior.tab_entry     = seg_tab_entry;
	nd->behavior.tab_entry_ctx = d;
	xent_setproto(d->ctx, root, XENT_PROTOCOL_FLEX);
	xent_setitems(d->ctx, root, XENT_FLEX_ALIGN_STRETCH);
	xent_setfit(d->ctx, root, true, true);
	xent_setself(d->ctx, root, XENT_FLEX_ALIGN_START);
	xent_sem_setrole(d->ctx, root, XENT_SEM_ROLE_CONTAINER);
	seg_relayout(d);
	return root;
}

void flux_segmented_retarget(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (nd && nd->component_data) (( FluxSegmentedState * ) nd->component_data)->root = node;
}

void flux_segmented_setitems(
  FluxStore *store, XentNodeId node, XtkSegmentedItem const *items, int count, int selected
) {
	FluxSegmentedState *d = seg_data(store, node);
	if (!d || count < 0) return;
	size_t                   slots  = count > 0 ? ( size_t ) count : 1u;
	FluxSegmentedItemState **next   = ( FluxSegmentedItemState ** ) calloc(slots, sizeof(*next));
	XtkSelRange             *ranges = ( XtkSelRange * ) calloc(slots, sizeof(*ranges));
	int                      made   = 0;
	while (next && ranges && made < count && (next [made] = seg_item_create(d, &items [made], made))) made++;
	if (!next || !ranges || made < count) {
		if (next) seg_items_drop(d, next, made);
		free(ranges);
		return;
	}
	if (seg_multi(d))
		for (int i = 0; i < count && i < d->count; i++) next [i]->selected = d->items [i]->selected;
	seg_items_drop(d, d->items, d->count);
	free(d->ranges);
	d->items  = next;
	d->ranges = ranges;
	d->count  = count;
	if (d->focused >= count) d->focused = -1;
	if (d->anchor >= count) d->anchor = -1;
	if (!seg_multi(d)) seg_set(d, selected, true);
	seg_relayout(d);
}

void flux_segmented_setselected(FluxStore *store, XentNodeId node, int index) {
	FluxSegmentedState *d = seg_data(store, node);
	if (!d || (seg_multi(d) && index >= 0 && index < d->count && d->items [index]->selected)) return;
	if (seg_only(d, index, index)) seg_repaint(d);
}

bool flux_segmented_setselranges(FluxStore *store, XentNodeId node, void const *data, uint32_t len) {
	FluxSegmentedState *d = seg_data(store, node);
	if (!d || len % ( uint32_t ) sizeof(XtkSelRange) != 0u || (len > 0u && !data)) return false;
	uint32_t count = len / ( uint32_t ) sizeof(XtkSelRange);
	for (int i = 0; i < d->count; i++)
		d->items [i]->selected = xtk_selranges_has(( XtkSelRange const * ) data, count, i);
	seg_repaint(d);
	return true;
}

XtkSelRange const *flux_segmented_selranges(FluxStore *store, XentNodeId node, uint32_t *out_count) {
	FluxSegmentedState *d = seg_data(store, node);
	*out_count            = d ? seg_ranges(d) : 0u;
	return *out_count ? d->ranges : NULL;
}

void flux_segmented_setselmode(FluxStore *store, XentNodeId node, XtkListSelMode mode) {
	FluxSegmentedState *d = seg_data(store, node);
	if (!d || d->sel_mode == mode) return;
	d->sel_mode = mode;
	int first   = mode == XTK_LIST_SELECT_NONE ? -1 : seg_first(d);
	if (!seg_multi(d)) seg_only(d, first, first);
	seg_repaint(d);
}

void flux_segmented_setstyle(FluxStore *store, XentNodeId node, XtkSegmentedStyle style) {
	FluxSegmentedState *d = seg_data(store, node);
	if (!d) return;
	d->style = style;
	seg_relayout(d);
}

void flux_segmented_setvertical(FluxStore *store, XentNodeId node, bool vertical) {
	FluxSegmentedState *d = seg_data(store, node);
	if (!d) return;
	d->vertical = vertical;
	seg_relayout(d);
}

void flux_segmented_setenabled(FluxStore *store, XentNodeId node, bool enabled) {
	FluxSegmentedState *d = seg_data(store, node);
	if (!d) return;
	d->disabled = !enabled;
	xent_sem_setenabled(d->ctx, node, enabled);
	seg_relayout(d);
}

void flux_segmented_uianame(FluxStore *store, XentNodeId node, char *out, size_t size) {
	FluxSegmentedItemState const *it   = seg_item(store, node);
	FluxNodeRec const            *nd   = flux_store_find(store, node);
	char const                   *text = it && it->text && it->text [0] ? it->text : nd ? nd->tooltip_text : NULL;
	snprintf(out, size, "%s", text ? text : "");
}

bool flux_segmented_uiaselected(FluxStore *store, XentNodeId node) {
	FluxSegmentedItemState const *it = seg_item(store, node);
	return it && it->selected;
}

bool flux_segmented_uiaselect(FluxStore *store, XentNodeId node, int op) {
	FluxSegmentedItemState *it = seg_item(store, node);
	if (!it || it->owner->sel_mode == XTK_LIST_SELECT_NONE) return false;
	FluxSegmentedState *d       = it->owner;
	bool                changed = false;
	if (op == FLUX_UIA_SEL_REMOVE) changed = seg_set(d, it->index, false);
	else if (op == FLUX_UIA_SEL_ADD && seg_multi(d)) changed = seg_set(d, it->index, true);
	else changed = seg_only(d, it->index, it->index);
	if (changed) seg_changed(d, it->index);
	return true;
}

unsigned flux_segmented_uiamode(FluxStore *store, XentNodeId node) {
	FluxSegmentedState *d = seg_data(store, node);
	return d && seg_multi(d) ? FLUX_UIA_SEL_MULTIPLE : 0u;
}
