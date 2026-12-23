#include "a11y/flux_uia_ids.h"
#include "controls/flux_control_uia.h"
#include "controls/flux_module.h"
#include "controls/behavior/flux_list_internal.h"
#include "controls/factory/flux_factory.h"
#include "store/flux_node_rec.h"
#include "controls/factory/flux_init_container.h"
#include "controls/factory/flux_init_items.h"
#include "fluxent/flux_host.h"
#include "fluxent/flux_input.h"
#include "input/flux_input_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <xtk/xtk_catalog.h>

static FluxListViewState *list_data(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || !nd->component_data) return NULL;
	if (nd->component_type != FLUX_CONTROL_LIST
	    && nd->component_type != FLUX_CONTROL_LIST_BOX
	    && nd->component_type != FLUX_CONTROL_GRID_VIEW
	    && nd->component_type != FLUX_CONTROL_ITEMS_REPEATER
	    && nd->component_type != FLUX_CONTROL_ITEMS_VIEW)
		return NULL;
	return ( FluxListViewState * ) nd->component_data;
}

static FluxListItemState *item_data(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || !nd->component_data) return NULL;
	if (nd->component_type != FLUX_CONTROL_LIST_ITEM && nd->component_type != FLUX_CONTROL_GROUP_HEADER) return NULL;
	return ( FluxListItemState * ) nd->component_data;
}

static float list_cache_default(XtkListKind kind) {
	return kind == XTK_LIST_KIND_REPEATER || kind == XTK_LIST_KIND_ITEMS ? XTK_ITEMS_CACHE_LENGTH_DEFAULT : NAN;
}

static FluxControlType list_type_for_kind(XtkListKind kind) {
	switch (kind) {
	case XTK_LIST_KIND_LIST_BOX : return FLUX_CONTROL_LIST_BOX;
	case XTK_LIST_KIND_GRID     : return FLUX_CONTROL_GRID_VIEW;
	case XTK_LIST_KIND_REPEATER : return FLUX_CONTROL_ITEMS_REPEATER;
	default                     : return FLUX_CONTROL_LIST;
	}
}

static bool multi_mode(FluxListViewState const *ld) {
	return ld->sel_mode == XTK_LIST_SELECT_MULTIPLE || ld->sel_mode == XTK_LIST_SELECT_EXTENDED;
}

static void list_report_ranges(FluxListViewState *ld, XtkHost *host, int lead) {
	XtkSelRange single = {.first = lead, .last = lead};
	static_assert(
	  sizeof(FluxListSelRange) == sizeof(XtkSelRange)
	    && offsetof(FluxListSelRange, first) == offsetof(XtkSelRange, first)
	    && offsetof(FluxListSelRange, last) == offsetof(XtkSelRange, last),
	  "FluxListSelRange layout must match XtkSelRange"
	);
	XtkSelRange const *data  = NULL;
	uint32_t           count = 0u;
	if (multi_mode(ld)) {
		data  = ( XtkSelRange const * ) ( void const * ) ld->ranges;
		count = ( uint32_t ) ld->range_count;
	}
	else if (ld->sel_mode == XTK_LIST_SELECT_SINGLE && lead >= 0) {
		data  = &single;
		count = 1u;
	}
	XtkEvent rev = {
	  .id             = XTK_EVENT_SELECT_RANGES,
	  .target         = ( XtkCtrl ) ld->root,
	  .source         = ( XtkCtrl ) ld->root,
	  .current_target = ( XtkCtrl ) ld->root,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = XTK_EVENT_CAUSE_USER,
	  .payload        = {.kind = XTK_EVENT_PAYLOAD_RANGES, .u.ranges = {.data = data, .count = count, .lead = lead}},
	};
	flux_host_route(host, &rev);
}

void flux_list_report(FluxListViewState *ld, int lead) {
	void     (*notify)(void *, int) = ld->on_select;
	void    *notify_ctx             = ld->on_select_ctx;
	XtkHost *host                   = flux_store_host(ld->store);
	if (host) {
		XtkEvent event = {
		  .id             = XTK_EVENT_SELECT,
		  .target         = ( XtkCtrl ) ld->root,
		  .source         = ( XtkCtrl ) ld->root,
		  .current_target = ( XtkCtrl ) ld->root,
		  .phase          = XTK_EVENT_PHASE_TARGET,
		  .cause          = XTK_EVENT_CAUSE_USER,
		  .payload        = {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = lead},
		};
		flux_host_route(host, &event);
		list_report_ranges(ld, host, lead);
	}
	if (notify) notify(notify_ctx, lead);
}

static void list_invoke(FluxListViewState *ld, int index) {
	if (!(ld->item_invoked_enabled && ld->sel_mode == XTK_LIST_SELECT_NONE)) return;
	void     (*notify)(void *, int) = ld->on_invoke;
	void    *notify_ctx             = ld->on_invoke_ctx;
	XtkHost *host                   = flux_store_host(ld->store);
	if (host) {
		XtkEvent event = {
		  .id             = XTK_EVENT_INVOKE,
		  .target         = ( XtkCtrl ) ld->root,
		  .source         = ( XtkCtrl ) ld->root,
		  .current_target = ( XtkCtrl ) ld->root,
		  .phase          = XTK_EVENT_PHASE_TARGET,
		  .cause          = XTK_EVENT_CAUSE_USER,
		  .payload        = {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = index},
		};
		flux_host_route(host, &event);
	}
	if (notify) notify(notify_ctx, index);
}

static void list_select_one(FluxListViewState *ld, int index) {
	ld->selected = index;
	for (XentNodeId c = flux_list_nextrow(ld, XENT_NODE_INVALID); c != XENT_NODE_INVALID; c = flux_list_nextrow(ld, c))
	{
		FluxListItemState const *it = item_data(ld->store, c);
		if (it) fluxlistitem_set_state(ld->store, c, it->index >= 0 && it->index == index, false);
	}
	flux_list_report(ld, index);
}

static void sel_single(FluxListViewState *ld, int index) {
	if (ld->sel_mode == XTK_LIST_SELECT_SINGLE) {
		list_select_one(ld, index);
		return;
	}
	flux_ranges_clear(ld);
	flux_ranges_add(ld, index, index);
	ld->anchor     = index;
	ld->anchor_set = true;
	flux_list_report(ld, index);
}

static void sel_toggle(FluxListViewState *ld, int index) {
	if (ld->sel_mode == XTK_LIST_SELECT_SINGLE) {
		list_select_one(ld, ld->selected == index ? -1 : index);
		return;
	}
	if (flux_ranges_contains(ld, index)) flux_ranges_remove(ld, index);
	else flux_ranges_add(ld, index, index);
	ld->anchor     = index;
	ld->anchor_set = true;
	flux_list_report(ld, index);
}

static void sel_range(FluxListViewState *ld, int index, bool clear_old) {
	if (!multi_mode(ld)) {
		sel_single(ld, index);
		return;
	}
	int anchor = ld->anchor_set ? ld->anchor : (ld->range_count ? ld->ranges [0].first : 0);
	if (!ld->anchor_set) {
		ld->anchor     = anchor;
		ld->anchor_set = true;
	}
	int  lo     = anchor < index ? anchor : index;
	int  hi     = anchor < index ? index : anchor;
	bool remove = ld->sel_mode == XTK_LIST_SELECT_MULTIPLE && !flux_ranges_contains(ld, anchor);
	if (clear_old) flux_ranges_clear(ld);
	if (remove) flux_ranges_cut(ld, lo, hi);
	else flux_ranges_add(ld, lo, hi);
	flux_list_report(ld, index);
}

static void sel_all_toggle(FluxListViewState *ld) {
	if (!multi_mode(ld) || ld->count <= 0) return;
	bool all = ld->range_count == 1 && ld->ranges [0].first == 0 && ld->ranges [0].last == ld->count - 1;
	flux_ranges_clear(ld);
	if (!all) flux_ranges_add(ld, 0, ld->count - 1);
	flux_list_report(ld, all ? -1 : ld->count - 1);
}

static bool key_down(FluxKey key) { return flux_key_held(key); }

static void list_gesture_primary(FluxListViewState *ld, int index) {
	bool shift = key_down(FLUX_KEY_SHIFT);
	switch (ld->sel_mode) {
	case XTK_LIST_SELECT_NONE     : flux_list_report(ld, index); break;
	case XTK_LIST_SELECT_SINGLE   : sel_single(ld, index); break;
	case XTK_LIST_SELECT_MULTIPLE : shift ? sel_range(ld, index, false) : sel_toggle(ld, index); break;
	case XTK_LIST_SELECT_EXTENDED : shift ? sel_range(ld, index, true) : sel_single(ld, index); break;
	}
}

static void list_gesture_secondary(FluxListViewState *ld, int index) {
	bool shift = key_down(FLUX_KEY_SHIFT);
	switch (ld->sel_mode) {
	case XTK_LIST_SELECT_NONE     : flux_list_report(ld, index); break;
	case XTK_LIST_SELECT_SINGLE   : sel_toggle(ld, index); break;
	case XTK_LIST_SELECT_MULTIPLE : shift ? sel_range(ld, index, false) : sel_toggle(ld, index); break;
	case XTK_LIST_SELECT_EXTENDED : shift ? sel_range(ld, index, false) : sel_toggle(ld, index); break;
	}
}

static bool list_viewport_metrics(FluxListViewState const *ld, float *offset, float *extent) {
	FluxNodeRec *snd  = flux_store_find(ld->store, ld->scroll);
	XentRect     rect = {0};
	if (!snd || !snd->component_data || !xent_layout_rect(ld->ctx, ld->scroll, &rect) || rect.h <= 0.0f) return false;
	*offset = (( FluxScrollState * ) snd->component_data)->scroll_y;
	*extent = rect.h;
	return true;
}

static void list_scroll_row(FluxListViewState *ld, int row) {
	float offset = 0.0f, extent = 0.0f;
	if (!list_viewport_metrics(ld, &offset, &extent)) return;
	int   line  = flux_list_lineof(ld, row);
	float y     = flux_list_rowy(ld, line);
	float h     = flux_list_rowh(ld, line);
	float new_y = offset;
	if (y < offset) new_y = y;
	else if (y + h > offset + extent) new_y = y + h - extent;
	if (new_y != offset) flux_prop_scrolloffset(ld->store, ld->scroll, 0.0f, new_y);
}

void flux_list_scrollto(FluxStore *store, XentNodeId list, int index) {
	FluxListViewState *ld = list_data(store, list);
	if (ld && index >= 0 && index < ld->count) list_scroll_row(ld, flux_list_rowofitem(ld, index));
}

static XentNodeId list_find_row_node(FluxListViewState const *ld, int row) {
	for (XentNodeId c = flux_list_nextrow(ld, XENT_NODE_INVALID); c != XENT_NODE_INVALID; c = flux_list_nextrow(ld, c))
	{
		FluxListItemState const *it = item_data(ld->store, c);
		if (it && it->row == row) return c;
	}
	return XENT_NODE_INVALID;
}

static void list_focus_row(FluxListViewState *ld, int row) {
	list_scroll_row(ld, row);
	XentNodeId node = list_find_row_node(ld, row);
	if (node != XENT_NODE_INVALID) {
		if (ld->input) flux_input_setfocus(ld->input, node, false);
		ld->pending_focus = -1;
	}
	else ld->pending_focus = row;
}

static XentNodeId list_tab_unit(XentCtx const *ctx, XentNodeId host, XentNodeId node) {
	while (node != XENT_NODE_INVALID) {
		XentNodeId parent = xent_node_parent(ctx, node);
		if (parent == host) return node;
		node = parent;
	}
	return XENT_NODE_INVALID;
}

XentNodeId flux_list_tabwithin(XentCtx const *ctx, XentNodeId host, XentNodeId header, XentNodeId from, XentNodeId to) {
	XentNodeId a = list_tab_unit(ctx, host, from), b = list_tab_unit(ctx, host, to);
	bool       rows = a != XENT_NODE_INVALID && b != XENT_NODE_INVALID && a != header && b != header;
	return rows && a != b ? XENT_NODE_INVALID : to;
}

static XentNodeId list_tab_entry(void *ctx, XentNodeId group) {
	FluxListViewState *ld = ( FluxListViewState * ) ctx;
	( void ) group;
	if (ld->count <= 0) return XENT_NODE_INVALID;
	int item = ld->focused < 0 ? 0 : ld->focused;
	if (item >= ld->count) item = ld->count - 1;
	ld->follow = item;
	return list_find_row_node(ld, flux_list_rowofitem(ld, item));
}

static XentNodeId list_tab_within(void *ctx, XentNodeId from, XentNodeId to) {
	FluxListViewState *ld   = ( FluxListViewState * ) ctx;
	XentNodeId         unit = list_tab_unit(ld->ctx, ld->host, from);
	XentNodeId         next = list_tab_unit(ld->ctx, ld->host, to);
	if (unit != ld->header || unit == next || unit == XENT_NODE_INVALID)
		return flux_list_tabwithin(ld->ctx, ld->host, ld->header, from, to);
	XentNodeId row = list_tab_entry(ld, ld->root);
	return row != XENT_NODE_INVALID && input_focus_available(ld->ctx, row) ? row : to;
}

void flux_list_bindtab(FluxListViewState *ld) {
	FluxNodeRec *nd = flux_store_find(ld->store, ld->root);
	if (!nd || ld->kind == XTK_LIST_KIND_REPEATER) return;
	nd->behavior.tab_entry     = list_tab_entry;
	nd->behavior.tab_within    = list_tab_within;
	nd->behavior.tab_entry_ctx = ld;
}

bool flux_list_unsettled(struct FluxNodeRec const *nd) {
	FluxListViewState const *ld = ( FluxListViewState const * ) nd->component_data;
	return ld && ld->follow >= 0;
}

static void list_follow_now(FluxListViewState *ld, int item) {
	int          row     = flux_list_rowofitem(ld, item);
	XentNodeId   focused = ld->input ? flux_input_focus(ld->input) : XENT_NODE_INVALID;
	FluxNodeRec *nd      = focused != XENT_NODE_INVALID ? flux_store_find(ld->store, focused) : NULL;
	if (!nd || !input_within(ld->ctx, focused, ld->host)) {
		list_scroll_row(ld, row);
		return;
	}
	bool suppress = !nd->state.focused || nd->state.suppress_focus;
	list_scroll_row(ld, row);
	XentNodeId node   = list_find_row_node(ld, row);
	ld->pending_focus = node == XENT_NODE_INVALID ? row : -1;
	if (node != XENT_NODE_INVALID && node != focused) flux_input_setfocus(ld->input, node, suppress);
}

void flux_list_settle(FluxStore *store, XentNodeId list) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return;
	int item   = ld->follow;
	ld->follow = -1;
	if (item >= 0 && item < ld->count) list_follow_now(ld, item);
	FluxNodeRec *nd = list_data(store, list) ? flux_store_find(store, list) : NULL;
	if (nd && flux_list_windowstale(flux_store_ctx(store), nd)) flux_list_notifystale(store, list);
}

static void list_follow(FluxListViewState *ld, int old, int now) {
	float offset = 0.0f, extent = 0.0f;
	if (now < 0 || ld->sel_mode == XTK_LIST_SELECT_NONE) return;
	if (ld->kind == XTK_LIST_KIND_ITEMS || ld->kind == XTK_LIST_KIND_REPEATER) return;
	if (old >= 0 && (ld->sel_mode != XTK_LIST_SELECT_SINGLE || old == now)) return;
	ld->focused = now;
	if (list_viewport_metrics(ld, &offset, &extent)) ld->follow = now;
}

static int list_page_rows(FluxListViewState const *ld) {
	float extent = 0.0f, offset = 0.0f;
	int   rows = list_viewport_metrics(ld, &offset, &extent) ? ( int ) (extent / flux_list_pitch(ld)) : 8;
	return rows > 1 ? rows : 1;
}

static int list_nav_line(FluxListViewState const *ld, int from, int delta) {
	int line  = flux_list_lineof(ld, from) + delta;
	int lines = flux_list_lines(ld);
	if (line > lines - 1) line = lines - 1;
	if (line < 0) line = 0;
	int first = flux_list_linefirst(ld, line), last = flux_list_linelast(ld, line);
	int at = first + flux_list_colof(ld, from);
	return at < last ? at : last;
}

typedef enum ListNavUnit
{
	LIST_NAV_NONE,
	LIST_NAV_CELL,
	LIST_NAV_LINE,
	LIST_NAV_PAGE,
	LIST_NAV_EDGE,
} ListNavUnit;

typedef struct ListNavMove {
	ListNavUnit unit;
	int         direction;
} ListNavMove;

static ListNavMove const list_nav_moves [FLUX_KEY_COUNT] = {
  [FLUX_KEY_LEFT]      = {LIST_NAV_CELL, -1},
  [FLUX_KEY_RIGHT]     = {LIST_NAV_CELL, 1 },
  [FLUX_KEY_UP]        = {LIST_NAV_LINE, -1},
  [FLUX_KEY_DOWN]      = {LIST_NAV_LINE, 1 },
  [FLUX_KEY_PAGE_UP]   = {LIST_NAV_PAGE, -1},
  [FLUX_KEY_PAGE_DOWN] = {LIST_NAV_PAGE, 1 },
  [FLUX_KEY_HOME]      = {LIST_NAV_EDGE, -1},
  [FLUX_KEY_END]       = {LIST_NAV_EDGE, 1 },
};

static int list_nav_target(FluxListViewState const *ld, int from, ListNavMove move) {
	switch (move.unit) {
	case LIST_NAV_CELL : return ld->cols > 1 ? from + move.direction : from;
	case LIST_NAV_LINE : return list_nav_line(ld, from, move.direction);
	case LIST_NAV_PAGE : return list_nav_line(ld, from, move.direction * list_page_rows(ld));
	case LIST_NAV_EDGE : return flux_list_rowofitem(ld, move.direction < 0 ? 0 : ld->count - 1);
	default            : return from;
	}
}

static void list_nav_select(FluxListViewState *ld, int index) {
	bool ctrl  = key_down(FLUX_KEY_CONTROL);
	bool shift = key_down(FLUX_KEY_SHIFT);

	if (ld->sel_mode == XTK_LIST_SELECT_EXTENDED && shift) {
		sel_range(ld, index, !ctrl);
		return;
	}
	if (ld->sel_mode == XTK_LIST_SELECT_MULTIPLE) {
		ld->anchor     = index;
		ld->anchor_set = true;
		if (shift) sel_range(ld, index, false);
		return;
	}
	if (ctrl) return;
	if (ld->sel_mode == XTK_LIST_SELECT_SINGLE && ld->single_follows_focus) sel_single(ld, index);
	if (ld->sel_mode == XTK_LIST_SELECT_EXTENDED) sel_single(ld, index);
}

static bool list_key_navigate(FluxListViewState *ld, FluxListItemState const *it, ListNavMove move) {
	int last   = ld->count + ld->ngroup - 1;
	int target = list_nav_target(ld, it->row, move);
	if (target > last) target = last;
	if (target < 0) target = 0;
	if (target == it->row && move.unit != LIST_NAV_EDGE) return true;
	FluxStore *store = ld->store;
	XentNodeId root  = ld->root;
	int        item  = flux_list_itemofrow(ld, target);
	if (item >= 0) list_nav_select(ld, item);
	ld = list_data(store, root);
	if (ld) list_focus_row(ld, target);
	return true;
}

static void list_invoke_if_live(FluxStore *store, XentNodeId root, int index) {
	FluxListViewState *ld = list_data(store, root);
	if (ld) list_invoke(ld, index);
}

static bool list_item_activate(FluxListViewState *ld, FluxListItemState const *it, bool secondary) {
	if (it->header) return false;
	FluxStore *store = ld->store;
	XentNodeId root  = ld->root;
	int        index = it->index;
	if (secondary) list_gesture_secondary(ld, index);
	else list_gesture_primary(ld, index);
	list_invoke_if_live(store, root, index);
	return true;
}

static bool list_item_select_all(FluxListViewState *ld) {
	if (!key_down(FLUX_KEY_CONTROL) || key_down(FLUX_KEY_SHIFT) || !multi_mode(ld)) return false;
	sel_all_toggle(ld);
	return true;
}

static bool list_item_on_key(void *ctx, FluxKey key, bool down) {
	if (!down || ( unsigned ) key >= FLUX_KEY_COUNT) return false;
	FluxListItemState *it = ( FluxListItemState * ) ctx;
	FluxListViewState *ld = it->owner;
	if (!ld || ld->kind == XTK_LIST_KIND_REPEATER || ld->count <= 0) return false;
	ListNavMove move = list_nav_moves [key];
	if (move.unit != LIST_NAV_NONE) return list_key_navigate(ld, it, move);
	switch (key) {
	case FLUX_KEY_SPACE : return list_item_activate(ld, it, key_down(FLUX_KEY_CONTROL));
	case FLUX_KEY_ENTER : return list_item_activate(ld, it, false);
	case FLUX_KEY_A     : return list_item_select_all(ld);
	default             : return false;
	}
}

static void list_item_on_click(void *ctx) {
	FluxListItemState *it = ( FluxListItemState * ) ctx;
	FluxListViewState *ld = it->owner;
	if (!ld || ld->kind == XTK_LIST_KIND_REPEATER || it->header) return;
	FluxStore *store = ld->store;
	XentNodeId root  = ld->root;
	int        index = it->index;
	ld->focused      = index;
	if (key_down(FLUX_KEY_CONTROL)) list_gesture_secondary(ld, index);
	else list_gesture_primary(ld, index);
	list_invoke_if_live(store, root, index);
}

static void list_item_on_focus(void *ctx) {
	FluxListItemState const *it = ( FluxListItemState const * ) ctx;
	if (it->owner && !it->header && it->index >= 0) it->owner->focused = it->index;
}

static void list_view_data_destroy(void *component_data) {
	FluxListViewState *ld = ( FluxListViewState * ) component_data;
	if (!ld) return;
	FluxNodeRec     *snd = flux_store_find(ld->store, ld->scroll);
	FluxScrollState *sd  = snd ? ( FluxScrollState * ) snd->component_data : NULL;
	if (sd && sd->on_offset_changed_ctx == ld) {
		sd->on_offset_changed     = NULL;
		sd->on_offset_changed_ctx = NULL;
	}
	flux_list_release(ld);
	free(ld);
}

void flux_list_release(FluxListViewState *ld) {
	free(ld->ranges);
	free(ld->item_sizes.slots);
	free(ld->header_sizes.slots);
	free(ld->groups);
	free(ld->band_prev);
	free(ld->names);
	free(ld->name_at);
}

XentNodeId flux_list_init(FluxListViewDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	FluxControlType type = list_type_for_kind(info->kind);
	XentNodeId      root = flux_factory_createnode(info->ctx, info->store, info->parent, type);
	if (root == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec       *nd = flux_store_find(info->store, root);
	FluxListViewState *ld = nd ? ( FluxListViewState * ) calloc(1, sizeof(FluxListViewState)) : NULL;
	if (!nd || !ld) {
		free(ld);
		return flux_factory_failnode(info->ctx, info->store, root);
	}

	xent_setproto(info->ctx, root, XENT_PROTOCOL_FLEX);
	xent_setflexdir(info->ctx, root, XENT_FLEX_COLUMN);
	xent_setitems(info->ctx, root, XENT_FLEX_ALIGN_STRETCH);

	XentNodeId       scroll = flux_scroll_init(&(FluxContainerDesc) {info->ctx, info->store, root});
	FluxScrollState *sd
	  = scroll != XENT_NODE_INVALID ? ( FluxScrollState * ) flux_store_find(info->store, scroll)->component_data : NULL;
	if (sd) sd->reports = 1;
	XentNodeId host = scroll != XENT_NODE_INVALID
	                  ? flux_factory_createnode(info->ctx, info->store, scroll, FLUX_CONTROL_CONTAINER)
	                  : XENT_NODE_INVALID;
	if (host == XENT_NODE_INVALID) {
		free(ld);
		return flux_factory_failnode(info->ctx, info->store, root);
	}

	xent_setgrow(info->ctx, scroll, 1.0f);
	xent_setbasis(info->ctx, scroll, 0.0f);
	xent_setproto(info->ctx, host, XENT_PROTOCOL_ABSOLUTE);
	xent_setwpct(info->ctx, host, 1.0f);
	xent_seth(info->ctx, host, 0.0f);
	xent_setshrink(info->ctx, host, 0.0f);

	ld->ctx                    = info->ctx;
	ld->store                  = info->store;
	ld->input                  = info->input;
	ld->root                   = root;
	ld->scroll                 = scroll;
	ld->host                   = host;
	ld->header                 = XENT_NODE_INVALID;
	ld->kind                   = info->kind;
	ld->cache_length           = list_cache_default(info->kind);
	ld->cols                   = 1;
	ld->selected               = -1;
	ld->realized_last          = -1;
	ld->focused                = -1;
	ld->pending_focus          = -1;
	ld->follow                 = -1;
	ld->single_follows_focus   = true;
	ld->on_select              = info->on_select;
	ld->on_select_ctx          = info->userdata;

	nd->component_data         = ld;
	nd->destroy_component_data = list_view_data_destroy;
	flux_list_bindtab(ld);
	if (info->realize_events) flux_list_emitrealize(ld);

	xent_sem_setrole(info->ctx, root, XENT_SEM_ROLE_CONTAINER);
	return root;
}

static FluxListViewState *list_item_owner(XentCtx *ctx, FluxStore *store, XentNodeId parent) {
	XentNodeId scroll = xent_node_parent(ctx, parent);
	XentNodeId root   = scroll != XENT_NODE_INVALID ? xent_node_parent(ctx, scroll) : XENT_NODE_INVALID;
	return root != XENT_NODE_INVALID ? list_data(store, root) : NULL;
}

static void list_item_wire_interactive(XentCtx *ctx, XentNodeId node, FluxNodeRec *nd, FluxListItemState *it) {
	if (it->owner && it->owner->kind == XTK_LIST_KIND_REPEATER) return;
	nd->behavior.on_click     = list_item_on_click;
	nd->behavior.on_click_ctx = it;
	nd->behavior.on_key       = list_item_on_key;
	nd->behavior.on_key_ctx   = it;
	nd->behavior.on_focus     = list_item_on_focus;
	nd->behavior.on_focus_ctx = it;
	xent_setfocusable(ctx, node, true);
	xent_sem_setrole(ctx, node, XENT_SEM_ROLE_BUTTON);
}

static void list_item_apply_chrome(XentCtx *ctx, XentNodeId node, FluxListViewState const *owner) {
	xent_setproto(ctx, node, XENT_PROTOCOL_FLEX);
	xent_setflexdir(ctx, node, XENT_FLEX_COLUMN);
	xent_setjustify(ctx, node, XENT_FLEX_JUSTIFY_CENTER);
	if (owner && owner->kind == XTK_LIST_KIND_GRID) {
		xent_setitems(ctx, node, XENT_FLEX_ALIGN_CENTER);
		xent_setp(ctx, node, (XentInsets) {0.0f, 0.0f, 4.0f, 4.0f});
	}
	else if (owner && owner->kind == XTK_LIST_KIND_LIST_BOX) {
		xent_setitems(ctx, node, XENT_FLEX_ALIGN_STRETCH);
		xent_setp(ctx, node, (XentInsets) {12.0f, 9.0f, 12.0f, 12.0f});
	}
	else {
		xent_setitems(ctx, node, XENT_FLEX_ALIGN_STRETCH);
		xent_setp(ctx, node, (XentInsets) {16.0f, 0.0f, 12.0f, 0.0f});
	}
	if (!owner || owner->item_width <= 0.0f) xent_setwpct(ctx, node, 1.0f);
}

XentNodeId flux_listitem_init(FluxListItemDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_LIST_ITEM);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec       *nd = flux_store_find(info->store, node);
	FluxListItemState *it = nd ? ( FluxListItemState * ) calloc(1, sizeof(FluxListItemState)) : NULL;
	if (!nd || !it) {
		free(it);
		return flux_factory_failnode(info->ctx, info->store, node);
	}

	it->owner                  = list_item_owner(info->ctx, info->store, info->parent);
	it->index                  = -1;
	nd->component_data         = it;
	nd->destroy_component_data = free;
	list_item_wire_interactive(info->ctx, node, nd, it);
	list_item_apply_chrome(info->ctx, node, it->owner);
	return node;
}

XentNodeId flux_groupheader_init(FluxListItemDesc const *info) {
	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_GROUP_HEADER);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;
	FluxNodeRec       *nd = flux_store_find(info->store, node);
	FluxListItemState *it = nd ? ( FluxListItemState * ) calloc(1, sizeof(*it)) : NULL;
	if (!it) return flux_factory_failnode(info->ctx, info->store, node);
	*it                = (FluxListItemState) {.index = -1, .row = -1, .group = -1, .header = true, .extent = -1.0f};
	nd->component_data = it;
	nd->destroy_component_data = free;
	nd->behavior.on_key        = list_item_on_key;
	nd->behavior.on_key_ctx    = it;
	xent_setproto(info->ctx, node, XENT_PROTOCOL_FLEX);
	xent_setflexdir(info->ctx, node, XENT_FLEX_COLUMN);
	xent_setitems(info->ctx, node, XENT_FLEX_ALIGN_START);
	xent_setp(info->ctx, node, (XentInsets) {12.0f, 8.0f, 12.0f, 13.0f});
	xent_setwpct(info->ctx, node, 1.0f);
	xent_setminsize(info->ctx, node, (XentSize) {0.0f, 48.0f});
	xent_setfontsize(info->ctx, node, 20.0f);
	xent_setfocusable(info->ctx, node, true);
	xent_sem_setrole(info->ctx, node, XENT_SEM_ROLE_CONTAINER);
	return node;
}

XentNodeId flux_list_contentnode(FluxStore *store, XentNodeId list) {
	FluxListViewState *ld = list_data(store, list);
	return ld ? ld->host : XENT_NODE_INVALID;
}

FluxScrollState *flux_list_scroll(FluxListViewState const *ld) {
	FluxNodeRec *snd = flux_store_find(ld->store, ld->scroll);
	return snd ? ( FluxScrollState * ) snd->component_data : NULL;
}

static int list_autocolumns(FluxListViewState const *ld, float cross) {
	if (ld->columns > 0) return ld->columns;
	if (ld->item_width <= 0.0f || cross <= 0.0f) return 1;
	int cols = ( int ) floorf((cross + ld->gap) / (ld->item_width + ld->gap));
	return cols > 0 ? cols : 1;
}

static int list_columns(FluxListViewState const *ld) {
	XentRect rect = {0};
	float    w    = xent_layout_rect(ld->ctx, ld->scroll, &rect) ? rect.w : 0.0f;
	return list_autocolumns(ld, w);
}

static void list_apply_host_extent(FluxListViewState *ld) {
	FluxScrollState *sd = flux_list_scroll(ld);
	if (!sd) return;
	sd->content_manual = 1;
	sd->virtualized    = 1;
	sd->content_w      = ld->header_w;
	sd->content_h      = flux_list_extent(ld);
}

static void list_place_header(FluxListViewState const *ld, FluxScrollState const *sd) {
	if (ld->header == XENT_NODE_INVALID) return;
	xent_setpos(ld->ctx, ld->header, (XentPoint) {-(sd ? sd->origin_x : 0.0f), -(sd ? sd->origin_y : 0.0f)});
}

void flux_list_setextent(
  FluxStore *store, XentNodeId list, int count, float item_height, float item_width, int columns
) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return;
	if (count < 0) count = 0;
	if (item_height < 0.0f) item_height = 0.0f;
	if (item_height == 0.0f && (item_width > 0.0f || columns > 1)) item_height = 40.0f;
	if (ld->count == count && ld->item_height == item_height && ld->item_width == item_width && ld->columns == columns)
		return;
	ld->count       = count;
	ld->item_height = item_height;
	ld->item_width  = item_width;
	ld->columns     = columns;
	list_apply_host_extent(ld);
}

void flux_list_setgap(FluxStore *store, XentNodeId list, float gap) {
	FluxListViewState *ld   = list_data(store, list);
	float              next = isfinite(gap) && gap > 0.0f ? gap : 0.0f;
	if (!ld || ld->gap == next) return;
	ld->gap = next;
	list_apply_host_extent(ld);
}

bool flux_list_groups(FluxStore *store, XentNodeId list, void const *sizes, int count) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld || !flux_list_setgroups(ld, sizes, count)) return false;
	ld->pinned = false;
	list_apply_host_extent(ld);
	return true;
}

static void list_names_clear(FluxListViewState *ld) {
	free(ld->names);
	free(ld->name_at);
	ld->names   = NULL;
	ld->name_at = NULL;
	ld->nname   = 0;
}

static int list_names_count(char const *data, uint32_t len) {
	int n = 0;
	for (uint32_t i = 0; i < len; i++) n += data [i] == '\0';
	return n;
}

bool flux_list_names(FluxStore *store, XentNodeId list, void const *data, uint32_t len) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return false;
	list_names_clear(ld);
	if (!data || len == 0) return true;
	if ((( char const * ) data) [len - 1] != '\0') return false;
	int n       = list_names_count(data, len);
	ld->names   = ( char * ) malloc(len);
	ld->name_at = ( uint32_t * ) malloc(sizeof(uint32_t) * ( size_t ) n);
	if (!ld->names || !ld->name_at) {
		list_names_clear(ld);
		return false;
	}
	memcpy(ld->names, data, len);
	uint32_t at = 0u;
	for (int i = 0; i < n; i++) {
		ld->name_at [i]  = at;
		at              += ( uint32_t ) strlen(ld->names + at) + 1u;
	}
	ld->nname = n;
	return true;
}

void flux_list_setmode(FluxStore *store, XentNodeId list, XtkListSelMode mode) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld || ld->sel_mode == mode) return;
	ld->sel_mode   = mode;
	ld->anchor_set = false;
	flux_ranges_clear(ld);
}

void flux_list_setselected(FluxStore *store, XentNodeId list, int selected) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return;
	int old      = ld->selected;
	ld->selected = selected;
	list_follow(ld, old, selected);
}

bool flux_list_selected(FluxStore *store, XentNodeId list, int index) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return false;
	if (ld->sel_mode == XTK_LIST_SELECT_SINGLE) return index == ld->selected;
	return flux_ranges_contains(ld, index);
}

static bool list_row_selected(FluxListViewState const *ld, int index);

bool        flux_list_setselranges(FluxStore *store, XentNodeId list, void const *data, uint32_t len) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld || (len % ( uint32_t ) sizeof(XtkSelRange)) != 0u || (len > 0u && !data)) return false;
	uint32_t           count  = len / ( uint32_t ) sizeof(XtkSelRange);
	XtkSelRange const *ranges = ( XtkSelRange const * ) data;
	bool               same   = count == ( uint32_t ) ld->range_count;
	for (uint32_t i = 0u; same && i < count; i++)
		same = ranges [i].first == ld->ranges [i].first && ranges [i].last == ld->ranges [i].last;
	int old = ld->range_count > 0 ? ld->ranges [0].first : -1;
	flux_ranges_clear(ld);
	for (uint32_t i = 0u; i < count; i++) {
		int32_t a = ranges [i].first;
		int32_t b = ranges [i].last;
		if (b < 0 || b < a) continue;
		if (a < 0) a = 0;
		flux_ranges_add(ld, a, b);
	}
	ld->selected   = ld->range_count > 0 ? ld->ranges [0].first : -1;
	ld->anchor_set = ld->range_count > 0;
	if (ld->anchor_set) ld->anchor = ld->selected;
	if (!same) list_follow(ld, old, ld->selected);
	bool multi = ld->sel_mode == XTK_LIST_SELECT_MULTIPLE;
	for (XentNodeId c = flux_list_nextrow(ld, XENT_NODE_INVALID); c != XENT_NODE_INVALID; c = flux_list_nextrow(ld, c))
	{
		FluxListItemState const *it = item_data(ld->store, c);
		if (it) fluxlistitem_set_state(ld->store, c, it->index >= 0 && list_row_selected(ld, it->index), multi);
	}
	return true;
}

XtkSelRange const *flux_list_selranges(FluxStore *store, XentNodeId list, uint32_t *out_count) {
	if (out_count) *out_count = 0u;
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return NULL;
	if (ld->sel_mode == XTK_LIST_SELECT_SINGLE) {
		if (ld->selected < 0) return NULL;
		ld->single_range = (FluxListSelRange) {ld->selected, ld->selected};
		if (out_count) *out_count = 1u;
		return ( XtkSelRange const * ) ( void const * ) &ld->single_range;
	}
	if (!multi_mode(ld) || ld->range_count <= 0) return NULL;
	if (out_count) *out_count = ( uint32_t ) ld->range_count;
	return ( XtkSelRange const * ) ( void const * ) ld->ranges;
}

FluxListItemState *flux_list_item(FluxListViewState const *ld, XentNodeId node) { return item_data(ld->store, node); }

XentNodeId         flux_list_nextrow(FluxListViewState const *ld, XentNodeId child) {
	child = child == XENT_NODE_INVALID ? xent_node_first(ld->ctx, ld->host) : xent_node_next(ld->ctx, child);
	if (child != XENT_NODE_INVALID && child == ld->header) child = xent_node_next(ld->ctx, child);
	return child;
}

static bool list_row_selected(FluxListViewState const *ld, int index) {
	if (ld->sel_mode == XTK_LIST_SELECT_SINGLE) return index == ld->selected;
	return flux_list_selected(ld->store, ld->root, index);
}

static XentNodeId list_place_detached(FluxListViewState *ld) {
	XentNodeId child    = flux_list_nextrow(ld, XENT_NODE_INVALID);
	int        detached = flux_list_detached(ld);
	if (detached < 0 || child == XENT_NODE_INVALID) return child;
	fluxlistitem_set_place(ld->store, child, detached, -1, 0.0f, flux_list_rowy(ld, flux_list_lineof(ld, detached)));
	return flux_list_nextrow(ld, child);
}

static float list_row_y(FluxListViewState const *ld, FluxFlowCursor *at, XentNodeId child, int row) {
	int   line = flux_list_lineof(ld, row);
	float size = flux_list_sizefor(ld, item_data(ld->store, child), row);
	flux_flow_advance(at, line, size);
	return flux_list_measured(ld) ? at->y : ld->header_h + ( float ) line * flux_list_pitch(ld);
}

static float list_place_children(FluxListViewState *ld) {
	bool           multi = ld->sel_mode == XTK_LIST_SELECT_MULTIPLE && !ld->no_check;
	FluxFlowCursor at    = {-1, ld->block_top, 0.0f, ld->gap};
	int            row   = ld->realized_first;
	for (XentNodeId child = list_place_detached(ld); child != XENT_NODE_INVALID && row <= ld->realized_last;
	  child               = flux_list_nextrow(ld, child), row++)
	{
		int   index = flux_list_itemofrow(ld, row);
		float x = ld->cols > 1 && index >= 0 ? ( float ) flux_list_colof(ld, row) * (ld->item_width + ld->gap) : 0.0f;
		float y = list_row_y(ld, &at, child, row);
		fluxlistitem_set_place(ld->store, child, row, index, x, y);
		fluxlistitem_set_state(ld->store, child, index >= 0 && list_row_selected(ld, index), multi);
	}
	return at.y + at.h;
}

static void list_uniform_block(FluxListViewState *ld) {
	int first     = flux_list_lineof(ld, ld->realized_first);
	int lines     = ld->realized_last >= ld->realized_first ? flux_list_lineof(ld, ld->realized_last) - first + 1 : 0;
	ld->block_top = ld->header_h + ( float ) first * flux_list_pitch(ld);
	ld->block_bottom = ld->block_top + ( float ) lines * flux_list_pitch(ld) - (lines > 0 ? ld->gap : 0.0f);
}

void flux_list_layoutblock(FluxListViewState *ld) {
	FluxScrollState *sd     = flux_list_scroll(ld);
	bool             filled = ld->realized_last >= ld->realized_first;
	float            origin = flux_list_lineof(ld, ld->realized_first) > 0 ? ld->block_top : 0.0f;
	if (sd) sd->origin_y = origin;
	list_place_header(ld, sd);
	float end = list_place_children(ld);
	if (flux_list_measured(ld)) ld->block_bottom = filled ? end : ld->block_top;
	xent_seth(ld->ctx, ld->host, (filled ? ld->block_bottom : ld->header_h) - origin);
	list_apply_host_extent(ld);
}

void flux_list_setrealized(FluxStore *store, XentNodeId list, int first, int last, int cols) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return;
	flux_list_flowseed(ld, first, last);
	ld->realized_first = first;
	ld->realized_last  = last;
	ld->stale_fired    = false;
	if (cols > 0 && cols != ld->cols) {
		ld->cols = cols;
		flux_list_relines(ld);
	}
	if (!flux_list_measured(ld)) list_uniform_block(ld);
	flux_list_layoutblock(ld);
}

void flux_list_stagefirst(FluxStore *store, XentNodeId list, int first) {
	FluxListViewState *ld = list_data(store, list);
	if (ld) ld->realized_first = first > 0 ? first : 0;
}

void flux_list_applypending(FluxStore *store, XentNodeId list) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld || ld->host == XENT_NODE_INVALID) return;
	int n = xent_node_nchild(ld->ctx, ld->host) - (ld->header != XENT_NODE_INVALID);
	if (flux_list_grouped(ld) && n > 0 && flux_list_itemofrow(ld, ld->realized_first) >= 0) n--;
	flux_list_setrealized(store, list, ld->realized_first, ld->realized_first + n - 1, list_columns(ld));
}

static void list_scroll_changed(void *ctx) {
	FluxListViewState *ld = ( FluxListViewState * ) ctx;
	FluxNodeRec       *nd = flux_store_find(ld->store, ld->root);
	if (nd && flux_list_windowstale(ld->ctx, nd)) flux_list_notifystale(ld->store, ld->root);
}

static void list_watch_scroll(FluxListViewState *ld) {
	FluxScrollState *sd = flux_list_scroll(ld);
	if (!sd) return;
	sd->on_offset_changed     = list_scroll_changed;
	sd->on_offset_changed_ctx = ld;
}

void flux_list_emitrealize(FluxListViewState *ld) {
	ld->realize_events = true;
	list_watch_scroll(ld);
}

void flux_list_onstale(FluxStore *store, XentNodeId list, void (*on_stale)(void *), void *ctx) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return;
	ld->on_stale     = on_stale;
	ld->on_stale_ctx = ctx;
	list_watch_scroll(ld);
}

bool flux_list_viewport(FluxStore *store, XentNodeId list, float *offset, float *extent, float *cross) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return false;
	XentRect rect = {0};
	if (!list_viewport_metrics(ld, offset, extent)) return false;
	*cross = xent_layout_rect(ld->ctx, ld->scroll, &rect) ? rect.w : 0.0f;
	return true;
}

bool flux_list_windowstale(XentCtx *ctx, struct FluxNodeRec *nd) {
	FluxListViewState *ld = ( FluxListViewState * ) nd->component_data;
	( void ) ctx;
	if (!ld || !(ld->realize_events || ld->on_stale) || ld->stale_fired || ld->count + ld->ngroup <= 0) return false;

	float offset = 0.0f, extent = 0.0f, cross = 0.0f;
	if (!flux_list_viewport(ld->store, ld->root, &offset, &extent, &cross) || extent <= 0.0f) return false;
	if (list_autocolumns(ld, cross) != ld->cols) return true;

	int visible_first = flux_list_linefirst(ld, flux_list_rowat(ld, offset));
	int visible_last  = flux_list_linelast(ld, flux_list_rowat(ld, offset + extent - 0.5f));
	return visible_first < ld->realized_first || visible_last > ld->realized_last;
}

static XtkEventPayload list_window(FluxListViewState const *ld) {
	float offset = 0.0f, extent = 0.0f, cross = 0.0f;
	if (!flux_list_viewport(ld->store, ld->root, &offset, &extent, &cross) || extent <= 0.0f) {
		offset = 0.0f;
		extent = 600.0f;
	}
	int lines = flux_list_lines(ld);
	int first;
	int last;
	if (!isnan(ld->cache_length)) {
		float extra = extent * ld->cache_length * 0.5f;
		float lo    = offset > extra ? offset - extra : 0.0f;
		first       = flux_list_rowat(ld, lo);
		last        = flux_list_rowat(ld, offset + extent + extra - 0.5f);
	}
	else {
		first = flux_list_rowat(ld, offset) - 4;
		last  = flux_list_rowat(ld, offset + extent) + 4;
	}
	if (first < 0) first = 0;
	if (last > lines - 1) last = lines - 1;
	return (XtkEventPayload) {
	  .kind     = XTK_EVENT_PAYLOAD_WINDOW,
	  .u.window = {flux_list_linefirst(ld, first), flux_list_linelast(ld, last), ld->cols > 0 ? ld->cols : 1},
	};
}

static void list_sync_cols(FluxListViewState *ld) {
	float offset = 0.0f, extent = 0.0f, cross = 0.0f;
	if (!flux_list_viewport(ld->store, ld->root, &offset, &extent, &cross)) return;
	int cols = list_autocolumns(ld, cross);
	if (cols == ld->cols) return;
	ld->cols = cols;
	flux_list_relines(ld);
	if (!flux_list_measured(ld)) list_uniform_block(ld);
	flux_list_layoutblock(ld);
}

void flux_list_notifystale(FluxStore *store, XentNodeId list) {
	FluxListViewState *ld   = list_data(store, list);
	XtkHost           *host = flux_store_host(store);
	if (!ld || ld->stale_fired) return;
	list_sync_cols(ld);
	if (ld->on_stale) {
		ld->stale_fired = true;
		ld->on_stale(ld->on_stale_ctx);
		return;
	}
	if (!host || !ld->realize_events) return;
	ld->stale_fired = true;
	XtkEvent event  = {
	  .id             = XTK_EVENT_REALIZE,
	  .target         = ( XtkCtrl ) list,
	  .source         = ( XtkCtrl ) list,
	  .current_target = ( XtkCtrl ) list,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = XTK_EVENT_CAUSE_PROGRAM,
	  .payload        = list_window(ld),
	};
	flux_host_route(host, &event);
}

void fluxlistitem_bind_owner(FluxStore *store, XentNodeId item) {
	FluxListItemState *it = item_data(store, item);
	if (!it || it->owner) return;
	XentCtx   *ctx    = flux_store_ctx(store);
	XentNodeId parent = xent_node_parent(ctx, item);
	it->owner         = parent != XENT_NODE_INVALID ? list_item_owner(ctx, store, parent) : NULL;
}

static void list_item_set_slot_size(FluxListItemState const *it, XentNodeId item) {
	FluxListViewState *owner = it->owner;
	if (!owner) return;
	if (it->header) {
		xent_seth(owner->ctx, item, NAN);
		xent_setfit(owner->ctx, item, false, true);
		return;
	}
	bool fit = flux_list_measured(owner) && owner->item_height <= 0.0f;
	xent_setfit(owner->ctx, item, false, fit);
	if (fit) {
		xent_seth(owner->ctx, item, NAN);
		xent_setminsize(owner->ctx, item, (XentSize) {0.0f, owner->kind == XTK_LIST_KIND_LIST ? 40.0f : 0.0f});
		return;
	}
	xent_seth(owner->ctx, item, owner->item_height);
	if (owner->item_width > 0.0f) xent_setw(owner->ctx, item, owner->item_width);
}

static void list_item_complete_focus(FluxListItemState *it, XentNodeId item) {
	FluxListViewState *owner = it->owner;
	if (!owner || owner->pending_focus != it->row) return;
	owner->pending_focus = -1;
	if (owner->input) flux_input_setfocus(owner->input, item, false);
}

void fluxlistitem_set_place(FluxStore *store, XentNodeId item, int row, int index, float x, float y) {
	FluxListItemState *it = item_data(store, item);
	if (!it) return;
	fluxlistitem_bind_owner(store, item);
	list_item_set_slot_size(it, item);
	if (it->row != row) it->extent = -1.0f;
	it->row             = row;
	it->index           = it->header ? -1 : index;
	it->group           = it->owner ? flux_list_groupofrow(it->owner, row) : -1;
	it->line            = it->owner ? flux_list_lineof(it->owner, row) : row;
	it->col             = it->owner ? flux_list_colof(it->owner, row) : 0;
	it->logical_x       = x;
	it->logical_y       = y;
	FluxScrollState *sd = it->owner ? flux_list_scroll(it->owner) : NULL;
	xent_setpos(
	  flux_store_ctx(store), item, (XentPoint) {x - (sd ? sd->origin_x : 0.0f), y - (sd ? sd->origin_y : 0.0f)}
	);
	list_item_complete_focus(it, item);
}

void fluxlistitem_set_state(FluxStore *store, XentNodeId item, bool selected, bool multi) {
	FluxListItemState *it = item_data(store, item);
	if (!it || it->header) return;
	it->selected = selected;
	if (it->multi != multi) {
		it->multi = multi;
		if (it->owner && it->owner->kind == XTK_LIST_KIND_LIST) {
			XentInsets pad
			  = multi ? (XentInsets) {16.0f + 28.0f, 0.0f, 12.0f, 0.0f} : (XentInsets) {16.0f, 0.0f, 12.0f, 0.0f};
			xent_setp(flux_store_ctx(store), item, pad);
		}
	}
}

XentNodeId flux_list_slot(FluxStore *store, XentNodeId list, XentNodeId child) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return XENT_NODE_INVALID;
	FluxControlType type = flux_node_type(store, child);
	if (type != FLUX_CONTROL_LIST_ITEM
	    && type != FLUX_CONTROL_GROUP_HEADER
	    && type != FLUX_CONTROL_MENU_FLYOUT
	    && ld->header != child)
	{
		ld->header   = child;
		ld->header_h = 0.0f;
		ld->header_w = 0.0f;
	}
	return ld->host;
}

static bool list_header_live(FluxListViewState *ld) {
	if (ld->header == XENT_NODE_INVALID) return false;
	if (xent_node_parent(ld->ctx, ld->header) == ld->host) return true;
	ld->header = XENT_NODE_INVALID;
	return false;
}

static void list_header_measure(FluxListViewState *ld, float *h, float *w) {
	XentRect hr = {0}, sr = {0};
	*h          = 0.0f;
	*w          = ld->content_w;
	bool has_sr = xent_layout_rect(ld->ctx, ld->scroll, &sr);
	if (list_header_live(ld) && xent_layout_rect(ld->ctx, ld->header, &hr)) {
		*h = hr.h;
		*w = fmaxf(*w, hr.w);
	}
	if (*w > 0.0f && has_sr) *w = fmaxf(*w, sr.w);
}

void flux_list_setcontentw(FluxStore *store, XentNodeId list, float content_w) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return;
	float next = isfinite(content_w) && content_w > 0.0f ? content_w : 0.0f;
	if (ld->content_w == next) return;
	ld->content_w = next;
	float h = 0.0f, w = 0.0f;
	list_header_measure(ld, &h, &w);
	ld->header_h = h;
	ld->header_w = w;
	if (w > 0.0f) xent_setw(ld->ctx, ld->host, w);
	else xent_setwpct(ld->ctx, ld->host, 1.0f);
	list_apply_host_extent(ld);
}

void flux_list_setscroll(FluxStore *store, XentNodeId list, float x, float y) {
	FluxListViewState *ld = list_data(store, list);
	if (ld && ld->scroll != XENT_NODE_INVALID) flux_scroll_request(store, ld->scroll, x, y);
}

void flux_list_setmulticheck(FluxStore *store, XentNodeId list, bool enabled) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld || ld->no_check == !enabled) return;
	ld->no_check = !enabled;
	flux_list_layoutblock(ld);
}

void flux_list_setfollowfocus(FluxStore *store, XentNodeId list, bool enabled) {
	FluxListViewState *ld = list_data(store, list);
	if (ld) ld->single_follows_focus = enabled;
}

void flux_list_setcachelen(FluxStore *store, XentNodeId list, float length) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return;
	if (isnan(length)) ld->cache_length = list_cache_default(ld->kind);
	else if (isfinite(length) && length >= 0.0f) ld->cache_length = length;
}

bool flux_list_synclayout(struct FluxNodeRec *nd) {
	FluxListViewState *ld = ( FluxListViewState * ) nd->component_data;
	float              h = 0.0f, w = 0.0f;
	if (!ld) return false;
	list_header_measure(ld, &h, &w);
	if (h == ld->header_h && w == ld->header_w) return flux_list_flowsync(ld);
	ld->header_h = h;
	ld->header_w = w;
	if (w > 0.0f) xent_setw(ld->ctx, ld->host, w);
	else xent_setwpct(ld->ctx, ld->host, 1.0f);
	flux_list_setrealized(ld->store, ld->root, ld->realized_first, ld->realized_last, ld->cols);
	flux_list_flowsync(ld);
	return true;
}

bool flux_list_uiaselected(FluxStore *store, XentNodeId node) {
	FluxListItemState const *it = item_data(store, node);
	return it && it->owner && !it->header && it->index >= 0 && list_row_selected(it->owner, it->index);
}

static void list_uia_add(FluxListViewState *ld, int index, bool add) {
	if (add == flux_ranges_contains(ld, index)) return;
	if (add) flux_ranges_add(ld, index, index);
	else flux_ranges_remove(ld, index);
	flux_list_report(ld, index);
}

static bool list_uia_select_at(FluxListViewState *ld, int index, int op) {
	if (index < 0 || index >= ld->count || ld->sel_mode == XTK_LIST_SELECT_NONE) return false;
	bool       add   = op != FLUX_UIA_SEL_REMOVE;
	bool       range = multi_mode(ld) && op != FLUX_UIA_SEL_SELECT;
	FluxStore *store = ld->store;
	XentNodeId root  = ld->root;
	int        old   = multi_mode(ld) ? (ld->range_count > 0 ? ld->ranges [0].first : -1) : ld->selected;
	if (range) list_uia_add(ld, index, add);
	if (!range && add) sel_single(ld, index);
	if (!range && !add && ld->selected == index) list_select_one(ld, -1);
	ld = add ? list_data(store, root) : NULL;
	if (ld) list_follow(ld, old, index);
	return true;
}

bool flux_list_uiaselect(FluxStore *store, XentNodeId node, int op) {
	FluxListItemState const *it = item_data(store, node);
	return it && it->owner && !it->header && list_uia_select_at(it->owner, it->index, op);
}

int flux_list_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns) {
	FluxListViewState *ld = list_data(store, node);
	( void ) sub;
	*patterns = FLUX_UIA_P_VIRTUAL | FLUX_UIA_P_SCROLL_ITEM;
	if (ld && ld->sel_mode != XTK_LIST_SELECT_NONE) *patterns |= FLUX_UIA_P_SELECTION_ITEM;
	return FLUX_UIA_LISTITEM;
}

bool flux_list_uiarect(FluxStore *store, XentNodeId node, int sub, XentRect *rect) {
	( void ) store;
	( void ) node;
	( void ) sub;
	*rect = (XentRect) {0};
	return true;
}

bool flux_list_uiasubselected(FluxStore *store, XentNodeId node, int sub) {
	FluxListViewState *ld = list_data(store, node);
	return ld && sub >= 0 && sub < ld->count && list_row_selected(ld, sub);
}

bool flux_list_uiasubselect(FluxStore *store, XentNodeId node, int sub, int op) {
	FluxListViewState *ld = list_data(store, node);
	return ld && list_uia_select_at(ld, sub, op);
}

static char const *list_name_at(FluxListViewState const *ld, int index) {
	return ld && index >= 0 && index < ld->nname ? ld->names + ld->name_at [index] : "";
}

void flux_uia_namecopy(char const *src, char *out, size_t size) {
	if (!out || size == 0) return;
	size_t n = strlen(src);
	if (n >= size) {
		n = size - 1;
		while (n > 0 && (( unsigned char ) src [n] & 0xc0u) == 0x80u) n--;
	}
	memcpy(out, src, n);
	out [n] = '\0';
}

void flux_list_uianame(FluxStore *store, XentNodeId node, int sub, char *out, size_t size) {
	flux_uia_namecopy(list_name_at(list_data(store, node), sub), out, size);
}

static void list_name_append(char *out, size_t size, char const *piece) {
	if (!piece || !piece [0] || !out || size == 0) return;
	size_t used = strlen(out);
	if (used >= size - 1) return;
	if (used > 0 && used >= size - 2) return;
	if (used > 0) out [used++] = ' ';
	size_t room = size - used - 1;
	size_t n    = strlen(piece);
	if (n > room) n = room;
	while (n > 0 && (( unsigned char ) piece [n] & 0xc0u) == 0x80u) n--;
	memcpy(out + used, piece, n);
	out [used + n] = '\0';
}

static void list_name_from_text(XentCtx *ctx, FluxStore *store, XentNodeId node, char *out, size_t size) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->component_type != FLUX_CONTROL_TEXT) return;
	char const *label = xent_node_text(ctx, node);
	if (!label || !label [0]) label = xent_sem_label(ctx, node);
	list_name_append(out, size, label);
}

static void list_name_from_tree(XentCtx *ctx, FluxStore *store, XentNodeId node, char *out, size_t size, int depth) {
	if (!ctx || depth > 8 || !out || strlen(out) + 1 >= size) return;
	for (XentNodeId c = xent_node_first(ctx, node); c != XENT_NODE_INVALID; c = xent_node_next(ctx, c)) {
		list_name_from_text(ctx, store, c, out, size);
		list_name_from_tree(ctx, store, c, out, size, depth + 1);
	}
}

void flux_listitem_uianame(FluxStore *store, XentNodeId node, char *out, size_t size) {
	if (!out || size == 0) return;
	out [0]                     = '\0';
	FluxListItemState const *it = item_data(store, node);
	if (!it) return;
	if (!it->header) {
		char const *named = list_name_at(it->owner, it->index);
		if (named && named [0]) {
			flux_uia_namecopy(named, out, size);
			return;
		}
	}
	XentCtx *ctx = it->owner ? it->owner->ctx : flux_store_ctx(store);
	list_name_from_tree(ctx, store, node, out, size, 0);
}

static FluxUiaHooks const list_uia_hidden = {.role = FLUX_UIA_HIDDEN};

static void               list_uia_hide(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (nd) nd->uia = &list_uia_hidden;
}

void flux_list_uiaflatten(FluxStore *store, XentNodeId list) {
	FluxListViewState *ld = list_data(store, list);
	if (!ld) return;
	list_uia_hide(store, ld->scroll);
	list_uia_hide(store, ld->host);
}

XentNodeId flux_list_uiascroller(FluxStore *store, XentNodeId node) {
	FluxListViewState *ld = list_data(store, node);
	return ld ? ld->scroll : XENT_NODE_INVALID;
}

static void list_setinfo_at(FluxListViewState const *ld, int index, int *pos, int *size, int *level) {
	if (!flux_list_grouped(ld)) {
		*pos  = index + 1;
		*size = ld->count;
		return;
	}
	int g  = flux_list_groupofrow(ld, flux_list_rowofitem(ld, index));
	*pos   = index - ld->group_item [g] + 1;
	*size  = ld->groups [g];
	*level = 2;
}

bool flux_listitem_uiasetinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level) {
	FluxListItemState const *it = item_data(store, node);
	FluxListViewState const *ld = it ? it->owner : NULL;
	if (!ld || flux_node_type(store, ld->root) == FLUX_CONTROL_ITEMS_VIEW) return false;
	if (!it->header) {
		list_setinfo_at(ld, it->index, pos, size, level);
		return true;
	}
	*pos   = flux_list_groupofrow(ld, it->row) + 1;
	*size  = ld->ngroup;
	*level = 1;
	return true;
}

unsigned flux_list_uialive(FluxStore *store, XentNodeId node) {
	FluxListViewState *ld = list_data(store, node);
	bool none = ld && ld->sel_mode == XTK_LIST_SELECT_NONE && flux_node_type(store, node) != FLUX_CONTROL_LIST_BOX;
	return none ? ~( unsigned ) FLUX_UIA_P_SELECTION : ~0u;
}

static bool list_item_invokable(FluxListViewState const *ld) {
	return ld->item_invoked_enabled && ld->sel_mode == XTK_LIST_SELECT_NONE;
}

unsigned flux_listitem_uialive(FluxStore *store, XentNodeId node) {
	FluxListItemState const *it    = item_data(store, node);
	FluxListViewState const *ld    = it ? it->owner : NULL;
	FluxControlType          owner = ld ? flux_node_type(store, ld->root) : FLUX_CONTROL_LIST;
	unsigned                 live  = ~( unsigned ) FLUX_UIA_P_INVOKE;
	if (!ld) return live;
	if (owner != FLUX_CONTROL_LIST_BOX && list_item_invokable(ld)) live |= FLUX_UIA_P_INVOKE;
	if (owner == FLUX_CONTROL_ITEMS_VIEW) live &= ~( unsigned ) FLUX_UIA_P_VIRTUAL;
	if (owner != FLUX_CONTROL_LIST_BOX && ld->sel_mode == XTK_LIST_SELECT_NONE)
		live &= ~( unsigned ) FLUX_UIA_P_SELECTION_ITEM;
	if (owner == FLUX_CONTROL_ITEMS_VIEW) live &= ~( unsigned ) FLUX_UIA_P_SCROLL_ITEM;
	return live;
}

bool flux_listitem_uiainvoke(FluxStore *store, XentNodeId node) {
	FluxListItemState const *it = item_data(store, node);
	if (!it || !it->owner || !list_item_invokable(it->owner)) return false;
	list_invoke(it->owner, it->index);
	return true;
}

int flux_list_uiacount(FluxStore *store, XentNodeId node) {
	FluxListViewState *ld = list_data(store, node);
	return ld ? ld->count : 0;
}

int flux_list_uiaindex(FluxStore *store, XentNodeId node, XentNodeId child) {
	FluxListViewState       *ld = list_data(store, node);
	FluxListItemState const *it = item_data(store, child);
	return ld && it && it->owner == ld && !it->header ? it->index : -1;
}

XentNodeId flux_list_uiarealized(FluxStore *store, XentNodeId node, int sub) {
	FluxListViewState *ld = list_data(store, node);
	if (!ld || sub < ld->realized_first || sub > ld->realized_last) return XENT_NODE_INVALID;
	for (XentNodeId c = flux_list_nextrow(ld, XENT_NODE_INVALID); c != XENT_NODE_INVALID; c = flux_list_nextrow(ld, c))
	{
		FluxListItemState const *it = item_data(store, c);
		if (it && !it->header && it->index == sub) return c;
	}
	return XENT_NODE_INVALID;
}

unsigned flux_list_uiamode(FluxStore *store, XentNodeId node) {
	FluxListViewState *ld = list_data(store, node);
	return ld && multi_mode(ld) ? FLUX_UIA_SEL_MULTIPLE : 0u;
}
