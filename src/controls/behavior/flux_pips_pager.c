#include "controls/behavior/flux_flip_internal.h"
#include "a11y/flux_uia_ids.h"
#include "controls/behavior/flux_uia_part.h"
#include "controls/flux_module.h"
#include "store/flux_node_rec.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_init_nav.h"
#include "fluxent/flux_host.h"
#include <xtk/xtk_catalog.h>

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

static int pips_visible(FluxPipsPagerState const *pd) {
	int v = pd->max_visible < pd->count ? pd->max_visible : pd->count;
	return v > 0 ? v : 0;
}

static bool  pips_nav_shown(FluxPipsPagerState const *pd) { return pd->nav_vis != XTK_PIPS_NAV_COLLAPSED; }

static float pips_strip_offset(FluxPipsPagerState const *pd) { return pips_nav_shown(pd) ? PIP_NAV : 0.0f; }

static void  pips_center_window(FluxPipsPagerState *pd) {
	int visible = pips_visible(pd);
	if (visible <= 0) {
		pd->window_start = 0;
		return;
	}
	int start = pd->selected - visible / 2;
	if (start > pd->count - visible) start = pd->count - visible;
	if (start < 0) start = 0;
	pd->window_start = start;
}

static void pips_apply_size(FluxPipsPagerState *pd) {
	float main  = ( float ) pips_visible(pd) * PIP_CROSS + (pips_nav_shown(pd) ? 2.0f * PIP_NAV : 0.0f);
	float cross = PIP_MAIN;
	xent_setsize(pd->ctx, pd->node, pd->vertical ? (XentSize) {cross, main} : (XentSize) {main, cross});
}

static int pips_hit(FluxPipsPagerState const *pd, float x, float y) {
	float along = pd->vertical ? y : x;
	float cross = pd->vertical ? x : y;
	if (cross < 0.0f || cross > PIP_MAIN) return -1;

	if (pips_nav_shown(pd)) {
		if (along < PIP_NAV) return -2;
		float end = pips_strip_offset(pd) + ( float ) pips_visible(pd) * PIP_CROSS;
		if (along >= end && along < end + PIP_NAV) return -3;
	}

	float in_strip = along - pips_strip_offset(pd);
	int   slot     = ( int ) floorf(in_strip / PIP_CROSS);
	if (in_strip < 0.0f || slot < 0 || slot >= pips_visible(pd)) return -1;
	return pd->window_start + slot;
}

static void pips_parts_sync(FluxPipsPagerState *pd);

static void pips_select(FluxPipsPagerState *pd, int index) {
	if (index < 0) index = 0;
	if (index > pd->count - 1) index = pd->count - 1;
	if (index < 0 || index == pd->selected) return;
	flux_uia_noteprop(pd->store, pd->node, FLUX_UIA_PROP_SELECTION, pd->selected, index);
	pd->selected = index;
	pips_center_window(pd);
	pips_parts_sync(pd);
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

static void pips_pointer_down(void *ctx, float x, float y, int clicks) {
	( void ) clicks;
	FluxPipsPagerState *pd  = ( FluxPipsPagerState * ) ctx;
	int                 hit = pips_hit(pd, x, y);
	pd->pressed_pip         = hit >= 0 ? hit : -1;
	pd->pressed_nav         = hit == -2 ? 1 : hit == -3 ? 2 : 0;
}

static void pips_activate_nav(FluxPipsPagerState *pd, int part, int hit) {
	if (hit == -2 && part == 1) {
		flux_uia_note(pd->store, pd->prev, -1, FLUX_UIA_EVT_INVOKED);
		pips_select(pd, pd->selected - 1);
		return;
	}
	if (hit != -3 || part != 2) return;
	flux_uia_note(pd->store, pd->next, -1, FLUX_UIA_EVT_INVOKED);
	pips_select(pd, pd->selected + 1);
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
		if (hit - pd->window_start < pd->npips)
			flux_uia_note(pd->store, pd->pips [hit - pd->window_start], -1, FLUX_UIA_EVT_INVOKED);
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

static bool pips_key(void *ctx, FluxKey key, bool down) {
	if (!down) return false;
	FluxPipsPagerState *pd   = ( FluxPipsPagerState * ) ctx;
	FluxKey             prev = pd->vertical ? FLUX_KEY_UP : FLUX_KEY_LEFT;
	FluxKey             next = pd->vertical ? FLUX_KEY_DOWN : FLUX_KEY_RIGHT;
	if (key == prev) {
		pips_select(pd, pd->selected - 1);
		return true;
	}
	if (key == next) {
		pips_select(pd, pd->selected + 1);
		return true;
	}
	if (key == FLUX_KEY_HOME) {
		pips_select(pd, 0);
		return true;
	}
	if (key == FLUX_KEY_END) {
		pips_select(pd, pd->count - 1);
		return true;
	}
	return false;
}

static FluxPipsPagerState *pips_of_part(FluxStore *store, XentNodeId part, int *index) {
	XentNodeId owner = flux_uia_partowner(store, part, index);
	return owner != XENT_NODE_INVALID ? pips_data(store, owner) : NULL;
}

static bool pips_uia_go(FluxStore *store, XentNodeId part) {
	int                 index = 0;
	FluxPipsPagerState *pd    = pips_of_part(store, part, &index);
	if (!pd) return false;
	if (index == -2) pips_select(pd, pd->selected - 1);
	else if (index == -3) pips_select(pd, pd->selected + 1);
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
	}
	pd->npips = want;
}

static void pips_parts_sync(FluxPipsPagerState *pd) {
	int       visible = pips_visible(pd);
	float     strip   = ( float ) visible * PIP_CROSS;
	float     start   = pips_strip_offset(pd);
	bool      nav     = pips_nav_shown(pd);
	XentPoint zero    = {0.0f, 0.0f};
	if (!pd->group) return;
	pips_parts_count(pd, visible);
	flux_uia_partplace(pd->ctx, pd->prev, nav ? pips_local(pd, 0.0f, PIP_NAV) : (XentRect) {0}, zero);
	flux_uia_partplace(pd->ctx, pd->next, nav ? pips_local(pd, start + strip, PIP_NAV) : (XentRect) {0}, zero);
	flux_uia_partplace(pd->ctx, pd->pane, pips_local(pd, start, strip), zero);
	flux_uia_partplace(pd->ctx, pd->group, pips_local(pd, 0.0f, strip), zero);
	for (int i = 0; i < pd->npips; i++) {
		FluxNodeRec *nd = flux_store_find(pd->store, pd->pips [i]);
		if (nd) nd->uia_part = pd->window_start + i;
		flux_uia_partplace(pd->ctx, pd->pips [i], pips_local(pd, ( float ) i * PIP_CROSS, PIP_CROSS), zero);
	}
	flux_uia_partlabel(pd->ctx, pd->prev, NULL, pd->selected > 0);
	flux_uia_partlabel(pd->ctx, pd->next, NULL, pd->selected < pd->count - 1);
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
	nd->behavior.on_key              = pips_key;
	nd->behavior.on_key_ctx          = pd;

	xent_setfocusable(info->ctx, node, true);
	xent_sem_setrole(info->ctx, node, XENT_SEM_ROLE_CONTAINER);
	pips_apply_size(pd);
	pips_parts_make(pd);
	return node;
}

void flux_pips_configure(FluxStore *store, XentNodeId pips, int count, int selected, int max_visible, int nav_vis) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (!pd) return;
	if (count < 0) count = 0;
	if (max_visible <= 0) max_visible = 5;
	if (selected > count - 1) selected = count - 1;
	if (selected < 0) selected = count > 0 ? 0 : -1;
	if (selected != pd->selected) flux_uia_noteprop(store, pips, FLUX_UIA_PROP_SELECTION, pd->selected, selected);

	pd->count       = count;
	pd->selected    = selected;
	pd->max_visible = max_visible;
	pd->nav_vis     = ( uint8_t ) nav_vis;
	pips_center_window(pd);
	pips_apply_size(pd);
	pips_parts_sync(pd);
}

void flux_pips_setvertical(FluxStore *store, XentNodeId pips, bool vertical) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (!pd || pd->vertical == vertical) return;
	pd->vertical = vertical;
	pips_apply_size(pd);
	pips_parts_sync(pd);
}

void flux_pips_setcount(FluxStore *store, XentNodeId pips, int count) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (pd) flux_pips_configure(store, pips, count, pd->selected, pd->max_visible, pd->nav_vis);
}

void flux_pips_setselected(FluxStore *store, XentNodeId pips, int selected) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (pd) flux_pips_configure(store, pips, pd->count, selected, pd->max_visible, pd->nav_vis);
}

void flux_pips_setmaxvisible(FluxStore *store, XentNodeId pips, int max_visible) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (pd) flux_pips_configure(store, pips, pd->count, pd->selected, max_visible, pd->nav_vis);
}

void flux_pips_setnavvisibility(FluxStore *store, XentNodeId pips, int nav_vis) {
	FluxPipsPagerState *pd = pips_data(store, pips);
	if (pd) flux_pips_configure(store, pips, pd->count, pd->selected, pd->max_visible, nav_vis);
}
