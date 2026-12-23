#include "flux_input_internal.h"
#include "bridge/flux_internal.h"
#include "window/flux_window_internal.h"

#include <fluxent/flux_node_store.h>
#include "store/flux_node_rec.h"
#include <stdlib.h>

static bool input_node_is_visible_focusable(XentCtx *ctx, XentNodeId node) {
	if (!xent_focusable(ctx, node) || !xent_sem_enabled(ctx, node)) return false;

	XentRect rect = {0};
	xent_layout_rect(ctx, node, &rect);
	return rect.w > 0.0f && rect.h > 0.0f;
}

static bool input_node_is_tab_stop(FluxInput const *input, XentNodeId node) {
	FluxNodeRec const *nd = flux_store_find(input->store, node);
	if (nd && nd->tab_stop < 0) return false;
	return input_node_is_visible_focusable(input->ctx, node);
}

static int32_t input_node_tab_index(FluxInput const *input, XentNodeId node) {
	FluxNodeRec const *nd = flux_store_find(input->store, node);
	return (nd && nd->has_tab_index) ? xent_tabindex(input->ctx, node) : INT32_MAX;
}

typedef struct InputTabStop {
	XentNodeId node;
	int32_t    index;
	uint32_t   order;
} InputTabStop;

typedef struct InputTabOrder {
	InputTabStop *stops;
	uint32_t      count;
	uint32_t      capacity;
} InputTabOrder;

typedef struct InputTabChunk {
	InputTabStop *stops;
	uint32_t      count;
	int32_t       index;
	uint32_t      order;
} InputTabChunk;

typedef struct InputTabChunkList {
	InputTabChunk *items;
	uint32_t       count;
	uint32_t       capacity;
} InputTabChunkList;

static bool input_append_stop(InputTabOrder *tabs, InputTabStop stop) {
	if (tabs->count == tabs->capacity) {
		uint32_t cap = tabs->capacity ? tabs->capacity * 2u : 32u;
		if (cap <= tabs->capacity) return false;
		InputTabStop *stops = realloc(tabs->stops, cap * sizeof(*stops));
		if (!stops) return false;
		tabs->stops    = stops;
		tabs->capacity = cap;
	}
	tabs->stops [tabs->count++] = stop;
	return true;
}

static bool input_append_chunk(InputTabChunkList *list, InputTabChunk chunk) {
	if (list->count == list->capacity) {
		uint32_t       cap   = list->capacity ? list->capacity * 2u : 16u;
		InputTabChunk *items = realloc(list->items, cap * sizeof(*items));
		if (!items) return false;
		list->items    = items;
		list->capacity = cap;
	}
	chunk.order                 = list->count;
	list->items [list->count++] = chunk;
	return true;
}

static void input_free_chunks(InputTabChunkList *list) {
	for (uint32_t i = 0; i < list->count; i++) free(list->items [i].stops);
	free(list->items);
}

static int compare_tab_chunk(void const *a, void const *b) {
	InputTabChunk const *left = a, *right = b;
	if (left->index != right->index) return left->index < right->index ? -1 : 1;
	return (left->order > right->order) - (left->order < right->order);
}

static bool input_available(XentCtx const *ctx, XentNodeId node) {
	return !xent_collapsed(ctx, node) && xent_sem_enabled(ctx, node);
}

bool input_focus_available(XentCtx const *ctx, XentNodeId node) {
	if (node == XENT_NODE_INVALID) return false;
	for (; node != XENT_NODE_INVALID; node = xent_node_parent(ctx, node))
		if (!input_available(ctx, node)) return false;
	return true;
}

static XentNodeId input_tab_child(XentCtx const *ctx, XentNodeId node, XentNodeId child, bool reverse) {
	if (child == XENT_NODE_INVALID) return reverse ? xent_node_last(ctx, node) : xent_node_first(ctx, node);
	return reverse ? xent_node_prev(ctx, child) : xent_node_next(ctx, child);
}

static InputTabOrder input_sorted_tab_order(FluxInput *input, XentNodeId root);

static bool          input_push_single_stop(FluxInput *input, XentNodeId node, InputTabChunkList *chunks) {
	if (!input_node_is_tab_stop(input, node)) return true;
	InputTabStop *single = malloc(sizeof(*single));
	if (!single) return false;
	*single = (InputTabStop) {node, input_node_tab_index(input, node), 0u};
	if (input_append_chunk(chunks, (InputTabChunk) {single, 1u, single->index, 0u})) return true;
	free(single);
	return false;
}

static bool input_node_is_scoped(FluxNodeRec const *nd) {
	return nd && (nd->tab_nav != XTK_TAB_NAV_LOCAL || nd->tab_cycle);
}

static bool input_push_scoped_chunk(FluxInput *input, XentNodeId node, InputTabChunkList *chunks) {
	InputTabOrder sub = input_sorted_tab_order(input, node);
	if (!sub.count) {
		free(sub.stops);
		return true;
	}
	if (input_append_chunk(chunks, (InputTabChunk) {sub.stops, sub.count, input_node_tab_index(input, node), 0u}))
		return true;
	free(sub.stops);
	return false;
}

static bool input_collect_chunks(FluxInput *input, XentNodeId node, bool is_root, InputTabChunkList *chunks) {
	if (!input_available(input->ctx, node)) return true;
	FluxNodeRec const *nd = flux_store_find(input->store, node);
	if (nd && nd->tab_inert) return true;
	if (!is_root && input_node_is_scoped(nd)) return input_push_scoped_chunk(input, node, chunks);
	if (!input_push_single_stop(input, node, chunks)) return false;
	bool reverse = nd && nd->tab_reverse_children;
	for (XentNodeId child = input_tab_child(input->ctx, node, XENT_NODE_INVALID, reverse); child != XENT_NODE_INVALID;
	  child               = input_tab_child(input->ctx, node, child, reverse))
	{
		if (!input_collect_chunks(input, child, false, chunks)) return false;
	}
	return true;
}

static bool input_append_chunk_stops(InputTabOrder *out, InputTabChunk const *chunk) {
	for (uint32_t j = 0; j < chunk->count; j++)
		if (!input_append_stop(out, chunk->stops [j])) return false;
	return true;
}

static InputTabOrder input_flatten_chunks(InputTabChunkList const *chunks) {
	InputTabOrder out = {0};
	for (uint32_t i = 0; i < chunks->count; i++) {
		if (!input_append_chunk_stops(&out, &chunks->items [i])) {
			free(out.stops);
			return (InputTabOrder) {0};
		}
	}
	return out;
}

static InputTabOrder input_sorted_tab_order(FluxInput *input, XentNodeId root) {
	InputTabChunkList chunks = {0};
	if (!input_collect_chunks(input, root, true, &chunks)) {
		input_free_chunks(&chunks);
		return (InputTabOrder) {0};
	}
	if (chunks.count > 1) qsort(chunks.items, chunks.count, sizeof(*chunks.items), compare_tab_chunk);
	InputTabOrder tabs = input_flatten_chunks(&chunks);
	input_free_chunks(&chunks);
	return tabs;
}

static int input_find_tab_index(InputTabStop const *stops, uint32_t count, XentNodeId target) {
	for (uint32_t i = 0; i < count; i++)
		if (stops [i].node == target) return ( int ) i;
	return -1;
}

static int input_find_node_index(XentNodeId const *nodes, uint32_t count, XentNodeId target) {
	for (uint32_t i = 0; i < count; i++)
		if (nodes [i] == target) return ( int ) i;
	return -1;
}

static int input_next_tab_index(int current_idx, uint32_t tab_count, bool shift) {
	if (current_idx < 0) return shift ? ( int ) tab_count - 1 : 0;
	if (shift) return (current_idx - 1 + ( int ) tab_count) % ( int ) tab_count;
	return (current_idx + 1) % ( int ) tab_count;
}

static void input_focus_node(FluxInput *input, XentNodeId node, bool suppress_visual) {
	if (node == XENT_NODE_INVALID) return;

	FluxNodeRec *nd = flux_store_find(input->store, node);
	if (!nd) return;

	input->focused           = node;
	nd->state.focused        = 1;
	nd->state.suppress_focus = suppress_visual;
	flux_uia_markdirty(input->store, node, FLUX_UIA_DIRTY_PROPS | FLUX_UIA_DIRTY_PATTERN | FLUX_UIA_DIRTY_FOCUS);
	if (nd->behavior.on_focus) nd->behavior.on_focus(nd->behavior.on_focus_ctx);
}

static void input_move_focus(FluxInput *input, XentNodeId node, bool suppress_visual) {
	input_blur_focused(input);
	input_focus_node(input, node, suppress_visual);
}

static uint32_t
input_collect_focusable_siblings(XentCtx *ctx, XentNodeId parent, XentNodeId *siblings, uint32_t max_count) {
	uint32_t   count = 0;
	XentNodeId child = xent_node_first(ctx, parent);
	while (child != XENT_NODE_INVALID && count < max_count) {
		if (xent_focusable(ctx, child) && xent_sem_enabled(ctx, child) && !xent_collapsed(ctx, child))
			siblings [count++] = child;
		child = xent_node_next(ctx, child);
	}
	return count;
}

static int input_arrow_delta(FluxKey direction) {
	if (direction == FLUX_KEY_LEFT || direction == FLUX_KEY_UP) return -1;
	if (direction == FLUX_KEY_RIGHT || direction == FLUX_KEY_DOWN) return 1;
	return 0;
}

static bool input_tab_hook(FluxInput *input, XentNodeId node, bool shift, bool entering) {
	FluxNodeRec *nd = node == XENT_NODE_INVALID ? NULL : flux_store_find(input->store, node);
	return nd && nd->behavior.on_tab && nd->behavior.on_tab(nd->behavior.on_tab_ctx, shift, entering);
}

bool input_within(XentCtx const *ctx, XentNodeId node, XentNodeId ancestor) {
	for (; node != XENT_NODE_INVALID; node = xent_node_parent(ctx, node))
		if (node == ancestor) return true;
	return false;
}

static XentNodeId input_tab_group(FluxInput *input, XentNodeId root, XentNodeId node) {
	for (; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node)) {
		FluxNodeRec const *nd = flux_store_find(input->store, node);
		if (nd && nd->behavior.tab_entry) return node;
		if (node != root && nd && nd->tab_nav == XTK_TAB_NAV_ONCE) return node;
		if (node == root) break;
	}
	return XENT_NODE_INVALID;
}

static XentNodeId input_tab_within(FluxInput *input, XentNodeId root, XentNodeId to) {
	for (XentNodeId node = to; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node)) {
		FluxNodeRec const *nd = flux_store_find(input->store, node);
		if (nd && nd->behavior.tab_within && input_within(input->ctx, input->focused, node)) {
			XentNodeId land = nd->behavior.tab_within(nd->behavior.tab_entry_ctx, input->focused, to);
			if (land != to) return land;
		}
		if (node == root) break;
	}
	return to;
}

static XentNodeId input_tab_outer(FluxInput *input, XentNodeId root, XentNodeId node) {
	XentNodeId outer = XENT_NODE_INVALID;
	for (XentNodeId at = input_tab_group(input, root, node); at != XENT_NODE_INVALID;) {
		if (input_within(input->ctx, input->focused, at)) break;
		outer = at;
		at    = at == root ? XENT_NODE_INVALID : input_tab_group(input, root, xent_node_parent(input->ctx, at));
	}
	return outer;
}

static bool input_tab_steps(FluxInput *input, XentNodeId group) {
	FluxNodeRec const *nd = group != XENT_NODE_INVALID ? flux_store_find(input->store, group) : NULL;
	return nd && nd->behavior.tab_within;
}

static XentNodeId input_popup_root(FluxInput const *input) {
	for (XentNodeId node = input->focused; node != XENT_NODE_INVALID; node = xent_node_parent(input->ctx, node)) {
		FluxNodeRec const *nd = flux_store_find(input->store, node);
		if (nd && nd->popup) return node;
	}
	return XENT_NODE_INVALID;
}

static XentNodeId input_tab_scope(FluxInput *input, XentNodeId root) {
	XentNodeId popup = input_popup_root(input);
	if (popup != XENT_NODE_INVALID) root = popup;
	else if (input->modal_root != XENT_NODE_INVALID) root = input->modal_root;
	if (!input_within(input->ctx, input->focused, root)) return root;
	for (XentNodeId node = input->focused; node != root; node = xent_node_parent(input->ctx, node)) {
		FluxNodeRec const *nd = flux_store_find(input->store, node);
		if (nd && (nd->tab_cycle || nd->tab_nav == XTK_TAB_NAV_CYCLE)) return node;
	}
	return root;
}

static XentNodeId
input_tab_entry(FluxInput *input, XentNodeId group, XentNodeId candidate, InputTabStop const *stops, uint32_t count) {
	if (group == XENT_NODE_INVALID) return candidate;
	FluxNodeRec const *nd = flux_store_find(input->store, group);
	if (!nd || !nd->behavior.tab_entry) return candidate;
	XentNodeId preferred = nd->behavior.tab_entry(nd->behavior.tab_entry_ctx, group);
	return input_find_tab_index(stops, count, preferred) >= 0 ? preferred : candidate;
}

static XentNodeId
input_next_tab(FluxInput *input, XentNodeId root, InputTabStop const *stops, uint32_t count, bool shift) {
	XentNodeId origin = input_tab_group(input, root, input->focused);
	int        index  = input_find_tab_index(stops, count, input->focused);
	for (uint32_t i = 0; i < count; i++) {
		index                = input_next_tab_index(index, count, shift);
		XentNodeId candidate = stops [index].node;
		if (shift && candidate == origin && input->focused != origin) return candidate;
		XentNodeId land = input_tab_within(input, root, candidate);
		if (land == XENT_NODE_INVALID) continue;
		if (land != candidate) return land;
		XentNodeId outer = input_tab_outer(input, root, candidate);
		if (outer != XENT_NODE_INVALID) return input_tab_entry(input, outer, candidate, stops, count);
		XentNodeId group = input_tab_group(input, root, candidate);
		if (input_tab_steps(input, group)) return candidate;
		if (origin == XENT_NODE_INVALID || group != origin)
			return input_tab_entry(input, group, candidate, stops, count);
	}
	return XENT_NODE_INVALID;
}

void flux_input_tab(FluxInput *input, XentNodeId root, bool shift) {
	if (!input) return;
	if (input_tab_hook(input, input->focused, shift, false)) return;
	root = input_tab_scope(input, root);
	if (root == XENT_NODE_INVALID) return;
	InputTabOrder tabs = input_sorted_tab_order(input, root);
	XentNodeId    next = input_next_tab(input, root, tabs.stops, tabs.count, shift);
	free(tabs.stops);
	if (next == XENT_NODE_INVALID) return;
	input_move_focus(input, next, false);
	input_tab_hook(input, next, shift, true);
}

static bool input_radio_edge(FluxInput *input, InputTabOrder const *tabs, int cur, XentNodeId group, int step) {
	for (int i = cur + step; i >= 0 && i < ( int ) tabs->count; i += step)
		if (input_within(input->ctx, tabs->stops [i].node, group)) return false;
	return true;
}

static int input_radio_first(FluxInput *input, InputTabOrder const *tabs, XentNodeId group, int step) {
	int i = step > 0 ? 0 : ( int ) tabs->count - 1;
	while (!input_within(input->ctx, tabs->stops [i].node, group)) i += step;
	return i;
}

static XentNodeId
input_radio_next(FluxInput *input, InputTabOrder const *tabs, int cur, XentNodeId group, int step, bool cycle) {
	int count = ( int ) tabs->count;
	int i = input_radio_edge(input, tabs, cur, group, step) ? input_radio_first(input, tabs, group, step) : cur + step;
	for (int seen = 0; seen < count; seen++, i += step) {
		if (cycle) i = (i + count) % count;
		if (i < 0 || i >= count || i == cur) break;
		XentNodeId node = tabs->stops [i].node;
		if (input_within(input->ctx, node, group) && flux_radio_samegroup(input->store, input->focused, node))
			return node;
	}
	return XENT_NODE_INVALID;
}

static void input_radio_arrow(FluxInput *input, XentNodeId root, FluxKey direction) {
	XentNodeId    focus = input->focused;
	XentNodeId    scope = input_tab_scope(input, root);
	XentNodeId    group = flux_radio_grouped(input->store, focus) ? scope : xent_node_parent(input->ctx, focus);
	InputTabOrder tabs  = input_sorted_tab_order(input, scope);
	int           cur   = input_find_tab_index(tabs.stops, tabs.count, focus);
	int           step  = input_arrow_delta(direction);
	bool          side  = direction == FLUX_KEY_LEFT || direction == FLUX_KEY_RIGHT;
	if (side && xent_resolved_dir(input->ctx, focus) == XENT_DIRECTION_RTL) step = -step;
	XentNodeId next
	  = cur < 0 || !step ? XENT_NODE_INVALID : input_radio_next(input, &tabs, cur, group, step, scope != root);
	free(tabs.stops);
	if (next != XENT_NODE_INVALID) input_move_focus(input, next, false);
}

void flux_input_arrow(FluxInput *input, XentNodeId root, FluxKey direction) {
	if (!input || root == XENT_NODE_INVALID) return;
	if (input->focused == XENT_NODE_INVALID) return;
	if (flux_node_type(input->store, input->focused) == FLUX_CONTROL_RADIO) {
		input_radio_arrow(input, root, direction);
		return;
	}

	XentNodeId parent = xent_node_parent(input->ctx, input->focused);
	if (parent == XENT_NODE_INVALID) return;

	XentNodeId siblings [128];
	uint32_t   sib_count = input_collect_focusable_siblings(input->ctx, parent, siblings, 128);
	if (sib_count <= 1) return;

	int cur = input_find_node_index(siblings, sib_count, input->focused);
	if (cur < 0) return;

	int delta = input_arrow_delta(direction);
	if (delta == 0) return;

	int        next      = (cur + delta + ( int ) sib_count) % ( int ) sib_count;
	XentNodeId next_node = siblings [next];
	input_move_focus(input, next_node, false);
}

void flux_input_activate(FluxInput *input) {
	if (!input || input->focused == XENT_NODE_INVALID) return;

	XtkHost *host = flux_store_host(input->store);
	if (host) {
		flux_input_routeactivation(host, input->store, input->focused, XTK_EVENT_CAUSE_USER);
		return;
	}

	FluxNodeRec *nd = flux_store_find(input->store, input->focused);
	if (nd && nd->behavior.on_click) nd->behavior.on_click(nd->behavior.on_click_ctx);
}

static bool input_buttonbase(FluxControlType ct, bool *accepts_return) {
	*accepts_return = ct != FLUX_CONTROL_CHECKBOX && ct != FLUX_CONTROL_RADIO && ct != FLUX_CONTROL_SWITCH;
	return ct == FLUX_CONTROL_BUTTON
	    || ct == FLUX_CONTROL_TOGGLE_BUTTON
	    || ct == FLUX_CONTROL_CHECKBOX
	    || ct == FLUX_CONTROL_RADIO
	    || ct == FLUX_CONTROL_SWITCH
	    || ct == FLUX_CONTROL_HYPERLINK
	    || ct == FLUX_CONTROL_APPBARBUTTON
	    || ct == FLUX_CONTROL_APPBARTOGGLE
	    || ct == FLUX_CONTROL_SETTINGS_CARD
	    || ct == FLUX_CONTROL_DROPDOWN_BUTTON;
}

static void input_keypress_end(FluxInput *input) {
	FluxNodeRec *nd = flux_store_find(input->store, input->key_pressed);
	if (nd) nd->state.pressed = 0;
	input->key_pressed = XENT_NODE_INVALID;
}

void flux_input_cancelkeypress(FluxInput *input) {
	if (!input || input->key_pressed == XENT_NODE_INVALID) return;
	input_keypress_end(input);
}

static bool input_checkbox_numpad(FluxInput *input, FluxNodeRec *nd, FluxKey key) {
	FluxCheckboxState *cd = ( FluxCheckboxState * ) nd->component_data;
	if (!cd || cd->is_three_state) return false;
	bool want = key == FLUX_KEY_ADD;
	if ((cd->state == FLUX_CHECK_CHECKED) != want) flux_input_activate(input);
	return true;
}

static bool input_buttonkey_down(FluxInput *input, FluxNodeRec *nd, FluxKey key, bool accepts_return) {
	bool press = key == FLUX_KEY_SPACE || (key == FLUX_KEY_ENTER && accepts_return);
	if (!press) {
		if (input->key_pressed != XENT_NODE_INVALID) input_keypress_end(input);
		return false;
	}
	if (input->key_pressed == XENT_NODE_INVALID && input->pressed == XENT_NODE_INVALID) {
		input->key_pressed   = input->focused;
		input->key_press_key = key;
		nd->state.pressed    = 1;
		if (nd->click_mode == 1) flux_input_activate(input);
	}
	return true;
}

static bool input_buttonkey_up(FluxInput *input, FluxNodeRec *nd, FluxKey key) {
	if (input->key_pressed == XENT_NODE_INVALID || key != input->key_press_key) return false;
	bool click = input->key_pressed == input->focused && nd->state.pressed && nd->click_mode != 1;
	input_keypress_end(input);
	if (click) flux_input_activate(input);
	return true;
}

bool flux_input_keyactivate(FluxInput *input, FluxKey key, bool down) {
	if (!input || (key != FLUX_KEY_SPACE && key != FLUX_KEY_ENTER)) return false;
	FluxNodeRec *nd = flux_store_find(input->store, input->focused);
	if (!nd || !xent_sem_enabled(input->ctx, input->focused)) return true;
	return down ? input_buttonkey_down(input, nd, key, true) : input_buttonkey_up(input, nd, key);
}

bool flux_input_keyrepeated(FluxInput const *input) { return input && input->window && input->window->key_repeated; }

bool flux_input_buttonkey(FluxInput *input, FluxKey key, bool down) {
	if (!input || input->focused == XENT_NODE_INVALID) return false;
	FluxNodeRec *nd = flux_store_find(input->store, input->focused);
	bool         accepts_return;
	if (!nd || !input_buttonbase(nd->component_type, &accepts_return)) return false;
	if (nd->click_mode == 2) return false;
	if (!xent_sem_enabled(input->ctx, input->focused)) return key == FLUX_KEY_SPACE || key == FLUX_KEY_ENTER;
	if (down && nd->component_type == FLUX_CONTROL_CHECKBOX && (key == FLUX_KEY_ADD || key == FLUX_KEY_SUBTRACT))
		return input_checkbox_numpad(input, nd, key);
	if (down) return input_buttonkey_down(input, nd, key, accepts_return);
	return input_buttonkey_up(input, nd, key);
}

void flux_input_escape(FluxInput *input) {
	if (!input) return;

	if (input->modal_root != XENT_NODE_INVALID && input->modal_escape) {
		input->modal_escape(input->modal_escape_ctx);
		return;
	}
	if (flux_node_type(input->store, input->focused) == FLUX_CONTROL_NUMBER_BOX) return;

	input_blur_focused(input);
	input->focused = XENT_NODE_INVALID;
	input_xy_reset(input);
}

void flux_input_setmodal(FluxInput *input, XentNodeId root, void (*on_escape)(void *ctx), void *ctx) {
	if (!input) return;
	if (root != XENT_NODE_INVALID && input->modal_root == XENT_NODE_INVALID) {
		input->xy_saved = input->xy;
		input_xy_reset(input);
	}
	if (root == XENT_NODE_INVALID && input->modal_root != XENT_NODE_INVALID) input->xy = input->xy_saved;
	input->modal_root       = root;
	input->modal_escape     = on_escape;
	input->modal_escape_ctx = ctx;
	input->modal_enter      = NULL;
}

void flux_input_setmodalenter(FluxInput *input, bool (*on_enter)(void *ctx)) {
	if (input) input->modal_enter = on_enter;
}

bool flux_input_modalenter(FluxInput *input) {
	return input->modal_enter && input->modal_enter(input->modal_escape_ctx);
}

void flux_input_setfocus(FluxInput *input, XentNodeId node, bool programmatic) {
	if (!input) return;
	if (input->focused != node) {
		input_move_focus(input, node, programmatic);
		return;
	}
	FluxNodeRec *nd = flux_store_find(input->store, node);
	if (nd) nd->state.suppress_focus = programmatic;
}

bool flux_input_focuswithin(FluxInput *input, XentNodeId node, bool programmatic) {
	if (!input || node == XENT_NODE_INVALID || !xent_node_valid(input->ctx, node)) return false;
	if (input->modal_root != XENT_NODE_INVALID && !input_within(input->ctx, node, input->modal_root)) return false;
	if (!input_focus_available(input->ctx, node)) return false;
	if (input_within(input->ctx, input->focused, node) && input_focus_available(input->ctx, input->focused))
		return true;

	XentNodeId target = node;
	if (!input_node_is_visible_focusable(input->ctx, node)) {
		InputTabOrder tabs = input_sorted_tab_order(input, node);
		target             = tabs.count ? tabs.stops [0].node : XENT_NODE_INVALID;
		free(tabs.stops);
	}
	if (target == XENT_NODE_INVALID) return false;
	flux_input_setfocus(input, target, programmatic);
	return true;
}
