#include "controls/behavior/flux_flip_internal.h"
#include "a11y/flux_uia_ids.h"
#include "controls/behavior/flux_uia_part.h"
#include "controls/flux_module.h"
#include "input/flux_input_internal.h"
#include "store/flux_node_rec.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_init_nav.h"
#include "fluxent/flux_host.h"
#include <xtk/xtk_catalog.h>

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <windows.h>

#define PIP_MAIN  24.0f
#define PIP_CROSS 12.0f
#define PIP_NAV   24.0f

static FluxPipsPagerState *pips_data(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_PIPS_PAGER || !nd->component_data) return NULL;
	return ( FluxPipsPagerState * ) nd->component_data;
}

static int  pips_items(FluxPipsPagerState const *pd) { return pd->count < 0 ? pd->grown : pd->count; }

static void pips_grow(FluxPipsPagerState *pd) {
	int want = pd->selected + 1 > pd->max_visible ? pd->selected + 1 : pd->max_visible;
	if (pd->count >= 0) pd->grown = 0;
	else if (want > pd->grown) pd->grown = want;
	else if (pd->selected == pd->grown - 1) pd->grown++;
}

int flux_pips_visible(FluxPipsPagerState const *pd) {
	return pd->count >= 0 && pd->count < pd->max_visible ? pd->count : pd->max_visible;
}

bool flux_pips_navenabled(FluxPipsPagerState const *pd, bool next) {
	int edge = next ? pd->count - 1 : 0;
	return pd->count != 0 && (pd->selected != edge || (pd->wrap && pd->count > 1));
}

static bool  pips_prev_shown(FluxPipsPagerState const *pd) { return pd->prev_vis != XTK_PIPS_NAV_COLLAPSED; }

static bool  pips_next_shown(FluxPipsPagerState const *pd) { return pd->next_vis != XTK_PIPS_NAV_COLLAPSED; }

static float pips_strip_offset(FluxPipsPagerState const *pd) { return pips_prev_shown(pd) ? PIP_NAV : 0.0f; }

static void  pips_center_window(FluxPipsPagerState *pd) {
	int visible = flux_pips_visible(pd);
	if (visible <= 0) {
		pd->window_start = 0;
		return;
	}
	int start = pd->selected - visible / 2;
	if (start > pips_items(pd) - visible) start = pips_items(pd) - visible;
	if (start < 0) start = 0;
	pd->window_start = start;
}

static void pips_apply_size(FluxPipsPagerState *pd) {
	float nav_w = (pips_prev_shown(pd) ? PIP_NAV : 0.0f) + (pips_next_shown(pd) ? PIP_NAV : 0.0f);
	float main  = ( float ) flux_pips_visible(pd) * PIP_CROSS + nav_w;
	float cross = PIP_MAIN;
	xent_setsize(pd->ctx, pd->node, pd->vertical ? (XentSize) {cross, main} : (XentSize) {main, cross});
}

static int pips_hit(FluxPipsPagerState const *pd, float x, float y) {
	float along = pd->vertical ? y : x;
	float cross = pd->vertical ? x : y;
	if (cross < 0.0f || cross > PIP_MAIN) return -1;

	float start = pips_strip_offset(pd);
	if (pips_prev_shown(pd) && along >= 0.0f && along < start) return -2;
	float end = start + ( float ) flux_pips_visible(pd) * PIP_CROSS;
	if (pips_next_shown(pd) && along >= end && along < end + PIP_NAV) return -3;

	float in_strip = along - start;
	int   slot     = ( int ) floorf(in_strip / PIP_CROSS);
	if (in_strip < 0.0f || slot < 0 || slot >= flux_pips_visible(pd)) return -1;
	return pd->window_start + slot;
}

static void       pips_parts_sync(FluxPipsPagerState *pd);

static XentNodeId pips_node(FluxPipsPagerState const *pd, int index) {
	int slot = index - pd->window_start;
	return slot >= 0 && slot < pd->npips ? pd->pips [slot] : XENT_NODE_INVALID;
}

static FluxPipsFocus pips_focus_part(FluxPipsPagerState const *pd, int *index, bool *suppressed) {
	FluxInput         *input = flux_store_input(pd->store);
	XentNodeId         focus = input ? flux_input_focus(input) : XENT_NODE_INVALID;
	FluxNodeRec const *nd    = focus != XENT_NODE_INVALID ? flux_store_find(pd->store, focus) : NULL;
	if (!nd || nd->popup || nd->uia_owner != pd->node) return FLUX_PIPS_FOCUS_NONE;
	*suppressed = nd->state.suppress_focus;
	*index      = nd->uia_part;
	if (focus == pd->prev) return FLUX_PIPS_FOCUS_PREV;
	return focus == pd->next ? FLUX_PIPS_FOCUS_NEXT : FLUX_PIPS_FOCUS_PIP;
}

FluxPipsFocus flux_pips_focus(FluxPipsPagerState const *pd, int *index) {
	bool          suppressed = false;
	FluxPipsFocus at         = pips_focus_part(pd, index, &suppressed);
	return suppressed ? FLUX_PIPS_FOCUS_NONE : at;
}

static void pips_refocus(FluxPipsPagerState *pd, int index, bool suppressed) {
	XentNodeId node = pips_node(pd, index);
	if (node == XENT_NODE_INVALID) node = pips_node(pd, pd->selected);
	FluxInput *input = flux_store_input(pd->store);
	if (node != XENT_NODE_INVALID && flux_input_focus(input) != node) flux_input_setfocus(input, node, suppressed);
}

static void pips_sync_focused(FluxPipsPagerState *pd) {
	int           index      = -1;
	bool          suppressed = false;
	FluxPipsFocus at         = pips_focus_part(pd, &index, &suppressed);
	pips_parts_sync(pd);
	if (at == FLUX_PIPS_FOCUS_NONE) return;
	if (at == FLUX_PIPS_FOCUS_PIP) pips_refocus(pd, index, suppressed);
	else if (!flux_pips_navenabled(pd, at == FLUX_PIPS_FOCUS_NEXT)) pips_refocus(pd, pd->selected, suppressed);
}

static void pips_select(FluxPipsPagerState *pd, int index) {
	if (pd->count > 0 && index > pd->count - 1) index = pd->count - 1;
	if (index < 0 || pd->count == 0 || index == pd->selected) return;
	flux_uia_noteprop(pd->store, pd->node, FLUX_UIA_PROP_SELECTION, pd->selected, index);
	pd->selected = index;
	pips_grow(pd);
	pips_center_window(pd);
	pips_sync_focused(pd);
	XtkHost *host = flux_store_host(pd->store);
	if (host) {
		XtkEvent event = {
		  .id             = XTK_EVENT_SELECT,
		  .target         = ( XtkCtrl ) pd->node,
		  .source         = ( XtkCtrl ) pd->node,
		  .current_target = ( XtkCtrl ) pd->node,
		  .phase          = XTK_EVENT_PHASE_TARGET,
		  .cause          = XTK_EVENT_CAUSE_USER,
		  .payload        = {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = index},
		};
		flux_host_route(host, &event);
	}
	if (pd->on_select) pd->on_select(pd->on_select_ctx, index);
}

static void pips_step(FluxPipsPagerState *pd, bool next) {
	if (!flux_pips_navenabled(pd, next)) return;
	int last = pd->count - 1;
	if (pd->selected == (next ? last : 0)) pips_select(pd, next ? 0 : last);
	else if (!next || pd->selected < INT_MAX - 1) pips_select(pd, pd->selected + (next ? 1 : -1));
}

static void pips_pointer_down(void *ctx, float x, float y, int clicks) {
	( void ) clicks;
	FluxPipsPagerState *pd  = ( FluxPipsPagerState * ) ctx;
	int                 hit = pips_hit(pd, x, y);
	pd->pressed_pip         = hit >= 0 ? hit : -1;
	pd->pressed_nav         = hit == -2 ? 1 : hit == -3 ? 2 : 0;
}

static void pips_pointer_focus(FluxPipsPagerState *pd, XentNodeId part) {
	FluxInput *input = flux_store_input(pd->store);
	if (input && part != XENT_NODE_INVALID && xent_focusable(pd->ctx, part)) flux_input_setfocus(input, part, true);
}

static void pips_activate_nav(FluxPipsPagerState *pd, int part, int hit) {
	if (hit == -2 && part == 1) {
		flux_uia_note(pd->store, pd->prev, -1, FLUX_UIA_EVT_INVOKED);
		pips_pointer_focus(pd, pd->prev);
		pips_step(pd, false);
		return;
	}
	if (hit != -3 || part != 2) return;
	flux_uia_note(pd->store, pd->next, -1, FLUX_UIA_EVT_INVOKED);
	pips_pointer_focus(pd, pd->next);
	pips_step(pd, true);
}

static void pips_click(void *ctx) {
	FluxPipsPagerState *pd          = ( FluxPipsPagerState * ) ctx;
	FluxNodeRec        *nd          = flux_store_find(pd->store, pd->node);
	int                 hit         = nd ? pips_hit(pd, nd->hover_local_x, nd->hover_local_y) : -1;
	int                 pressed_pip = pd->pressed_pip;
	int                 pressed_nav = pd->pressed_nav;
	pd->pressed_pip                 = -1;
	pd->pressed_nav                 = 0;

	if (hit >= 0 && hit == pressed_pip) {
		XentNodeId part = pips_node(pd, hit);
		if (part != XENT_NODE_INVALID) flux_uia_note(pd->store, part, -1, FLUX_UIA_EVT_INVOKED);
		pips_pointer_focus(pd, part);
		pips_select(pd, hit);
		return;
	}
	pips_activate_nav(pd, pressed_nav, hit);
}

static void pips_cancel(void *ctx) {
	FluxPipsPagerState *pd = ( FluxPipsPagerState * ) ctx;
	pd->pressed_pip        = -1;
	pd->pressed_nav        = 0;
}

static XentNodeId pips_tree_root(FluxPipsPagerState const *pd) {
	XentNodeId node = pd->node;
	for (XentNodeId up = node; up != XENT_NODE_INVALID; up = xent_node_parent(pd->ctx, node = up)) { }
	return node;
}

static bool pips_key(void *ctx, FluxKey key, bool down) {
	FluxPipsPagerState *pd    = ( FluxPipsPagerState * ) ctx;
	FluxInput          *input = flux_store_input(pd->store);
	if (!input) return false;
	if (flux_input_keyactivate(input, key, down)) return true;
	bool side = key == FLUX_KEY_LEFT || key == FLUX_KEY_RIGHT;
	if (!down || (!side && key != FLUX_KEY_UP && key != FLUX_KEY_DOWN)) return false;
	bool back = key == FLUX_KEY_LEFT || key == FLUX_KEY_UP;
	if (side && xent_resolved_dir(pd->ctx, pd->node) == XENT_DIRECTION_RTL) back = !back;
	FluxKey dir = back ? FLUX_KEY_LEFT : FLUX_KEY_RIGHT;
	if (pd->vertical) dir = back ? FLUX_KEY_UP : FLUX_KEY_DOWN;
	flux_input_xyfocus(input, pips_tree_root(pd), dir);
	return true;
}

static XentNodeId pips_tab_entry(void *ctx, XentNodeId group) {
	( void ) group;
	FluxPipsPagerState *pd = ( FluxPipsPagerState * ) ctx;
	return pips_node(pd, pd->selected);
}

static FluxPipsPagerState *pips_of_part(FluxStore *store, XentNodeId part, int *index) {
	XentNodeId owner = flux_uia_partowner(store, part, index);
	return owner != XENT_NODE_INVALID ? pips_data(store, owner) : NULL;
}

static bool pips_uia_go(FluxStore *store, XentNodeId part) {
	int                 index = 0;
	FluxPipsPagerState *pd    = pips_of_part(store, part, &index);
	if (!pd) return false;
	if (index == -2) pips_step(pd, false);
	else if (index == -3) pips_step(pd, true);
	else pips_select(pd, index);
	return true;
}

static void pips_uia_name(FluxStore *store, XentNodeId part, char *out, size_t size) {
	int index = 0;
	( void ) pips_of_part(store, part, &index);
	if (index == -2) snprintf(out, size, "Previous Page");
	else if (index == -3) snprintf(out, size, "Next Page");
	else snprintf(out, size, "Page %d", index + 1);
}

static bool pips_uia_selected(FluxStore *store, XentNodeId part) {
	int                 index = 0;
	FluxPipsPagerState *pd    = pips_of_part(store, part, &index);
	return pd && index >= 0 && index == pd->selected;
}

static bool pips_uia_setinfo(FluxStore *store, XentNodeId part, int *pos, int *size, int *level) {
	( void ) level;
	int                 index = 0;
	FluxPipsPagerState *pd    = pips_of_part(store, part, &index);
	if (!pd || index < 0) return false;
	*pos  = index + 1;
	*size = pd->count;
	return true;
}

static void pips_part_click(void *ctx) {
	FluxPipsPagerState *pd    = ( FluxPipsPagerState * ) ctx;
	XentNodeId          focus = flux_input_focus(flux_store_input(pd->store));
	flux_uia_note(pd->store, focus, -1, FLUX_UIA_EVT_INVOKED);
	pips_uia_go(pd->store, focus);
}

static void pips_part_behavior(FluxPipsPagerState *pd, XentNodeId part) {
	FluxNodeRec *nd = flux_store_find(pd->store, part);
	if (!nd) return;
	nd->behavior.on_key       = pips_key;
	nd->behavior.on_key_ctx   = pd;
	nd->behavior.on_click     = pips_part_click;
	nd->behavior.on_click_ctx = pd;
}

static FluxUiaHooks const pips_uia_nav = {
  .role     = FLUX_UIA_BUTTON,
  .patterns = FLUX_UIA_P_INVOKE,
  .invoked  = true,
  .klass    = L"Button",
  .invoke   = pips_uia_go,
  .name     = pips_uia_name};
static FluxUiaHooks const pips_uia_pip = {
  .role     = FLUX_UIA_BUTTON,
  .patterns = FLUX_UIA_P_INVOKE,
  .invoked  = true,
  .klass    = L"Button",
  .invoke   = pips_uia_go,
  .name     = pips_uia_name,
  .selected = pips_uia_selected,
  .setinfo  = pips_uia_setinfo};
static FluxUiaHooks const pips_uia_pane  = {.role = FLUX_UIA_PANE, .klass = L"ScrollViewer"};
static FluxUiaHooks const pips_uia_group = {.role = FLUX_UIA_GROUP};

static XentRect           pips_local(FluxPipsPagerState const *pd, float along, float length) {
	return pd->vertical ? (XentRect) {0.0f, along, PIP_MAIN, length} : (XentRect) {along, 0.0f, length, PIP_MAIN};
}

static void pips_parts_count(FluxPipsPagerState *pd, int want) {
	if (want == pd->npips) return;
	for (int i = want; i < pd->npips; i++) xent_node_destroy(pd->ctx, pd->pips [i]);
	XentNodeId *grow
	  = want > pd->npips ? ( XentNodeId * ) realloc(pd->pips, sizeof(XentNodeId) * ( size_t ) want) : pd->pips;
	if (!grow && want > 0) return;
	pd->pips = grow;
	for (int i = pd->npips; i < want; i++) {
		pd->pips [i] = flux_uia_part(pd->ctx, pd->store, pd->node, pd->group, i);
		flux_uia_parthooks(pd->store, pd->pips [i], &pips_uia_pip);
		pips_part_behavior(pd, pd->pips [i]);
		xent_setfocusable(pd->ctx, pd->pips [i], true);
	}
	pd->npips = want;
}

static void pips_parts_sync(FluxPipsPagerState *pd) {
	int       visible = flux_pips_visible(pd);
	float     strip   = ( float ) visible * PIP_CROSS;
	float     start   = pips_strip_offset(pd);
	bool      has_p   = pips_prev_shown(pd);
	bool      has_n   = pips_next_shown(pd);
	XentPoint zero    = {0.0f, 0.0f};
	if (!pd->group) return;
	pips_parts_count(pd, visible);
	flux_uia_partplace(pd->ctx, pd->prev, has_p ? pips_local(pd, 0.0f, PIP_NAV) : (XentRect) {0}, zero);
	flux_uia_partplace(pd->ctx, pd->next, has_n ? pips_local(pd, start + strip, PIP_NAV) : (XentRect) {0}, zero);
	flux_uia_partplace(pd->ctx, pd->pane, pips_local(pd, start, strip), zero);
	flux_uia_partplace(pd->ctx, pd->group, pips_local(pd, 0.0f, strip), zero);
	for (int i = 0; i < pd->npips; i++) {
		FluxNodeRec *nd = flux_store_find(pd->store, pd->pips [i]);
		if (nd) nd->uia_part = pd->window_start + i;
		flux_uia_partplace(pd->ctx, pd->pips [i], pips_local(pd, ( float ) i * PIP_CROSS, PIP_CROSS), zero);
	}
	flux_uia_partlabel(pd->ctx, pd->prev, NULL, flux_pips_navenabled(pd, false));
	flux_uia_partlabel(pd->ctx, pd->next, NULL, flux_pips_navenabled(pd, true));
	xent_setfocusable(pd->ctx, pd->prev, has_p && flux_pips_navenabled(pd, false));
	xent_setfocusable(pd->ctx, pd->next, has_n && flux_pips_navenabled(pd, true));
}

static void pips_parts_make(FluxPipsPagerState *pd) {
	pd->prev  = flux_uia_part(pd->ctx, pd->store, pd->node, pd->node, -2);
	pd->pane  = flux_uia_part(pd->ctx, pd->store, pd->node, pd->node, -4);
	pd->group = pd->pane ? flux_uia_part(pd->ctx, pd->store, pd->node, pd->pane, -5) : XENT_NODE_INVALID;
	pd->next  = flux_uia_part(pd->ctx, pd->store, pd->node, pd->node, -3);
	flux_uia_parthooks(pd->store, pd->prev, &pips_uia_nav);
	flux_uia_parthooks(pd->store, pd->next, &pips_uia_nav);
	flux_uia_parthooks(pd->store, pd->pane, &pips_uia_pane);
	flux_uia_parthooks(pd->store, pd->group, &pips_uia_group);
	pips_part_behavior(pd, pd->prev);
	pips_part_behavior(pd, pd->next);
	FluxNodeRec *gd = flux_store_find(pd->store, pd->group);
	if (gd) {
		gd->behavior.tab_entry     = pips_tab_entry;
		gd->behavior.tab_entry_ctx = pd;
	}
	pips_parts_sync(pd);
}

static void pips_destroy(void *data) {
	FluxPipsPagerState *pd = ( FluxPipsPagerState * ) data;
	if (pd) free(pd->pips);
	free(pd);
}

void flux_pips_uianame(FluxStore *store, XentNodeId node, char *out, size_t size) {
	( void ) store;
	( void ) node;
	snprintf(out, size, "Pager");
}

XentNodeId flux_pips_init(FluxPipsPagerDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_PIPS_PAGER);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec        *nd = flux_store_find(info->store, node);
	FluxPipsPagerState *pd = nd ? ( FluxPipsPagerState * ) calloc(1, sizeof(FluxPipsPagerState)) : NULL;
	if (!nd || !pd) {
		free(pd);
		return flux_factory_failnode(info->ctx, info->store, node);
	}

	pd->ctx                          = info->ctx;
	pd->store                        = info->store;
	pd->node                         = node;
	pd->vertical                     = info->vertical;
	pd->max_visible                  = 5;
	pd->pressed_pip                  = -1;
	pd->on_select                    = info->on_select;
	pd->on_select_ctx                = info->userdata;

	nd->component_data               = pd;
	nd->destroy_component_data       = pips_destroy;
	nd->behavior.on_pointer_down     = pips_pointer_down;
	nd->behavior.on_pointer_down_ctx = pd;
	nd->behavior.on_click            = pips_click;
	nd->behavior.on_click_ctx        = pd;
	nd->behavior.on_cancel           = pips_cancel;
	nd->behavior.on_cancel_ctx       = pd;

	xent_sem_setrole(info->ctx, node, XENT_SEM_ROLE_CONTAINER);
	pips_apply_size(pd);
	pips_parts_make(pd);
	return node;
}

static void pips_apply_layout(FluxPipsPagerState *pd) {
	pips_center_window(pd);
	pips_apply_size(pd);
	pips_sync_focused(pd);
}

void flux_pips_configure(FluxStore *store, XentNodeId pips, int count, int selected, int max_visible, int nav_vis) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (!pd) return;
	if (count < 0) count = -1;
	if (max_visible <= 0) max_visible = 5;
	if (count == 0) selected = -1;
	else if (selected < 0) selected = 0;
	else if (count > 0 && selected > count - 1) selected = count - 1;
	if (selected != pd->selected) flux_uia_noteprop(store, pips, FLUX_UIA_PROP_SELECTION, pd->selected, selected);

	pd->count       = count;
	pd->selected    = selected;
	pd->max_visible = max_visible;
	pips_grow(pd);
	pd->prev_vis = ( uint8_t ) nav_vis;
	pd->next_vis = ( uint8_t ) nav_vis;
	pips_apply_layout(pd);
}

void flux_pips_setvertical(FluxStore *store, XentNodeId pips, bool vertical) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (!pd || pd->vertical == vertical) return;
	pd->vertical = vertical;
	pips_apply_layout(pd);
}

void flux_pips_setcount(FluxStore *store, XentNodeId pips, int count) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (!pd) return;
	uint8_t pv = pd->prev_vis, nv = pd->next_vis;
	flux_pips_configure(store, pips, count, pd->selected, pd->max_visible, ( int ) pv);
	if (pv != nv) {
		pd->next_vis = nv;
		pips_apply_layout(pd);
	}
}

void flux_pips_setselected(FluxStore *store, XentNodeId pips, int selected) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (!pd) return;
	uint8_t pv = pd->prev_vis, nv = pd->next_vis;
	flux_pips_configure(store, pips, pd->count, selected, pd->max_visible, ( int ) pv);
	if (pv != nv) {
		pd->next_vis = nv;
		pips_apply_layout(pd);
	}
}

void flux_pips_setmaxvisible(FluxStore *store, XentNodeId pips, int max_visible) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (!pd) return;
	uint8_t pv = pd->prev_vis, nv = pd->next_vis;
	flux_pips_configure(store, pips, pd->count, pd->selected, max_visible, ( int ) pv);
	if (pv != nv) {
		pd->next_vis = nv;
		pips_apply_layout(pd);
	}
}

void flux_pips_setnavvisibility(FluxStore *store, XentNodeId pips, int nav_vis) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (pd) flux_pips_configure(store, pips, pd->count, pd->selected, pd->max_visible, nav_vis);
}

void flux_pips_setprevvisibility(FluxStore *store, XentNodeId pips, int prev_vis) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (!pd || pd->prev_vis == ( uint8_t ) prev_vis) return;
	pd->prev_vis = ( uint8_t ) prev_vis;
	pips_apply_layout(pd);
}

void flux_pips_setnextvisibility(FluxStore *store, XentNodeId pips, int next_vis) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (!pd || pd->next_vis == ( uint8_t ) next_vis) return;
	pd->next_vis = ( uint8_t ) next_vis;
	pips_apply_layout(pd);
}

void flux_pips_setwrap(FluxStore *store, XentNodeId pips, int wrap) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (!pd || pd->wrap == ( uint8_t ) wrap) return;
	pd->wrap = ( uint8_t ) wrap;
	pips_parts_sync(pd);
}
