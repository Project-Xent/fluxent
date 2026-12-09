#include "controls/flux_control_uia.h"
#include "controls/behavior/flux_host_menu.h"
#include "a11y/flux_uia_app.h"

#include "bridge/flux_internal.h"
#include "controls/behavior/flux_flyout_binding.h"
#include "controls/state/flux_menu_bar_state.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_init_nav.h"
#include "fluxent/flux_menu.h"
#include "render/flux_icon.h"
#include "runtime/flux_str.h"
#include "store/flux_node_rec.h"

#include <math.h>
#include <stdlib.h>
#include <windows.h>

typedef struct FluxHostMenuFlyState {
	XentCtx    *ctx;
	FluxStore  *store;
	FluxWindow *window;
	FluxTheme  *theme;
	FluxText   *text;
	XentNodeId  node;
	XentNodeId  parent;
	char const *title;
	FluxMenu   *menu;
	void        (*prev_ctx_menu)(void *ctx, float x, float y);
	void       *prev_ctx_menu_ctx;
} FluxHostMenuFlyState;

typedef struct FluxHostMenuItemState {
	FluxMenuItemVisual visual;
	FluxStore         *store;
	XentNodeId         node;
	XentNodeId         parent;
	char const        *label;
	char const        *icon;
	bool               enabled;
} FluxHostMenuItemState;

static FluxHostMenuFlyState  *menu_fly_data(FluxStore *store, XentNodeId node);
static FluxHostMenuItemState *menu_item_data(FluxStore *store, XentNodeId node);

static void                   menu_item_invoke(void *ctx) {
	FluxHostMenuItemState *item = ( FluxHostMenuItemState * ) ctx;
	XtkHost               *host = item ? flux_store_host(item->store) : NULL;
	if (host) flux_input_routeactivation(host, item->store, item->node, XTK_EVENT_CAUSE_USER);
}

static void menu_fly_show(FluxHostMenuFlyState *fly, FluxMenuInputKind input) {
	if (!fly || !fly->menu || flux_menu_visible(fly->menu)) return;
	FluxRect anchor = flux_binding_screenanchor(fly->window, fly->ctx, fly->store, fly->parent);
	flux_menu_setrtl(fly->menu, xent_resolved_dir(fly->ctx, fly->parent) == XENT_DIRECTION_RTL);
	flux_menu_bind(fly->menu, fly->store, fly->parent);
	flux_menu_showinput(fly->menu, anchor, FLUX_PLACEMENT_BOTTOM, input);
}

static void menu_fly_click(void *ctx) { menu_fly_show(( FluxHostMenuFlyState * ) ctx, FLUX_MENU_INPUT_MOUSE); }

static bool menu_fly_key(void *ctx, FluxKey key, bool down) {
	if (!down || (key != FLUX_KEY_ENTER && key != FLUX_KEY_SPACE && key != FLUX_KEY_DOWN)) return false;
	menu_fly_show(( FluxHostMenuFlyState * ) ctx, FLUX_MENU_INPUT_KEYBOARD);
	return true;
}

static void menu_fly_context(void *ctx, float x, float y) {
	FluxHostMenuFlyState *fly = ( FluxHostMenuFlyState * ) ctx;
	if (!fly || !fly->menu || flux_menu_visible(fly->menu)) return;
	bool          kbd    = isnan(x) || isnan(y);
	FluxRect      anchor = kbd ? flux_binding_screenanchor(fly->window, fly->ctx, fly->store, fly->parent)
	                           : flux_binding_screenpoint(fly->window, fly->ctx, fly->store, fly->parent, x, y);
	FluxPlacement place  = kbd ? FLUX_PLACEMENT_BOTTOM : FLUX_PLACEMENT_BOTTOM_EDGE_LEFT;
	flux_menu_setrtl(fly->menu, xent_resolved_dir(fly->ctx, fly->parent) == XENT_DIRECTION_RTL);
	flux_menu_bind(fly->menu, fly->store, fly->parent);
	flux_menu_showinput(fly->menu, anchor, place, kbd ? FLUX_MENU_INPUT_KEYBOARD : FLUX_MENU_INPUT_MOUSE);
}

static void menu_fly_unbind(FluxHostMenuFlyState *fly, XentNodeId parent) {
	FluxNodeRec *nd = flux_store_find(fly->store, parent);
	if (!nd) return;
	if (nd->component_type == FLUX_CONTROL_DROPDOWN_BUTTON) {
		if (nd->behavior.on_click_ctx == fly) {
			nd->behavior.on_click     = NULL;
			nd->behavior.on_click_ctx = NULL;
		}
		if (nd->behavior.on_key_ctx == fly) {
			nd->behavior.on_key     = NULL;
			nd->behavior.on_key_ctx = NULL;
		}
		return;
	}
	if (nd->component_type == FLUX_CONTROL_SPLIT_BUTTON || nd->component_type == FLUX_CONTROL_TOGGLE_SPLIT_BUTTON)
		flux_split_clearmenu(fly->store, parent, fly->menu);
	else if (nd->component_type == FLUX_CONTROL_MENU_BAR) flux_host_menusyncbar(fly->store, parent);
	else if (nd->behavior.on_context_menu_ctx == fly) {
		nd->behavior.on_context_menu     = fly->prev_ctx_menu;
		nd->behavior.on_context_menu_ctx = fly->prev_ctx_menu_ctx;
		fly->prev_ctx_menu               = NULL;
		fly->prev_ctx_menu_ctx           = NULL;
	}
}

static void menu_fly_bind(FluxHostMenuFlyState *fly, XentNodeId parent) {
	FluxNodeRec *nd = flux_store_find(fly->store, parent);
	if (!nd) return;
	if (nd->component_type == FLUX_CONTROL_DROPDOWN_BUTTON) {
		nd->behavior.on_click     = menu_fly_click;
		nd->behavior.on_click_ctx = fly;
		nd->behavior.on_key       = menu_fly_key;
		nd->behavior.on_key_ctx   = fly;
		return;
	}
	if (nd->component_type == FLUX_CONTROL_SPLIT_BUTTON || nd->component_type == FLUX_CONTROL_TOGGLE_SPLIT_BUTTON) {
		flux_prop_splitmenuex(&(FluxCtxFlyoutBind) {
		  .store  = fly->store,
		  .id     = parent,
		  .menu   = fly->menu,
		  .xctx   = fly->ctx,
		  .window = fly->window,
		});
		return;
	}
	if (nd->component_type == FLUX_CONTROL_MENU_BAR) return;
	if (nd->behavior.on_context_menu != menu_fly_context) {
		fly->prev_ctx_menu     = nd->behavior.on_context_menu;
		fly->prev_ctx_menu_ctx = nd->behavior.on_context_menu_ctx;
	}
	nd->behavior.on_context_menu     = menu_fly_context;
	nd->behavior.on_context_menu_ctx = fly;
}

static void menu_fly_destroy(void *component_data) {
	FluxHostMenuFlyState *fly = ( FluxHostMenuFlyState * ) component_data;
	if (!fly) return;
	menu_fly_unbind(fly, fly->parent);
	if (fly->menu) flux_menu_destroy(fly->menu);
	flux_str_free(fly->title);
	free(fly);
}

static void menu_item_destroy(void *component_data) {
	FluxHostMenuItemState *item = ( FluxHostMenuItemState * ) component_data;
	if (!item) return;
	if (item->parent != XENT_NODE_INVALID) flux_host_menusyncfly(item->store, item->parent);
	flux_str_free(item->label);
	flux_str_free(item->icon);
	free(item);
}

static FluxHostMenuFlyState *menu_fly_data(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->destroy_component_data != menu_fly_destroy) return NULL;
	return ( FluxHostMenuFlyState * ) nd->component_data;
}

static FluxHostMenuItemState *menu_item_data(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->destroy_component_data != menu_item_destroy) return NULL;
	return ( FluxHostMenuItemState * ) nd->component_data;
}

XentNodeId flux_host_menuflyparent(FluxStore *store, XentNodeId node) {
	XentCtx *ctx = flux_store_ctx(store);
	if (!ctx || !xent_node_valid(ctx, node)) return XENT_NODE_INVALID;
	XentNodeId parent = xent_node_parent(ctx, node);
	if (parent == XENT_NODE_INVALID) return parent;
	XentNodeId owner = xent_node_parent(ctx, parent);
	if (owner != XENT_NODE_INVALID && flux_menubar_contentnode(store, owner) == parent) return owner;
	return parent;
}

bool flux_host_menuflybuild(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env) {
	FluxNodeRec          *nd  = flux_store_find(store, node);
	FluxHostMenuFlyState *fly = nd ? ( FluxHostMenuFlyState * ) calloc(1, sizeof(*fly)) : NULL;
	if (!nd || !fly) {
		free(fly);
		return false;
	}
	fly->ctx    = ctx;
	fly->store  = store;
	fly->window = env ? env->window : NULL;
	fly->theme  = env ? env->theme : NULL;
	fly->text   = env ? env->text : NULL;
	fly->node   = node;
	fly->parent = XENT_NODE_INVALID;
	fly->menu   = flux_menu_create(fly->window);
	if (fly->menu) {
		flux_menu_setthememanager(fly->menu, fly->theme);
		flux_menu_settext(fly->menu, fly->text);
	}
	nd->component_data         = fly;
	nd->destroy_component_data = menu_fly_destroy;
	xent_setsize(ctx, node, (XentSize) {0.0f, 0.0f});
	xent_setcollapsed(ctx, node, true);
	return true;
}

bool flux_host_menuitembuild(XentCtx *ctx, FluxStore *store, XentNodeId node) {
	FluxNodeRec           *nd   = flux_store_find(store, node);
	FluxHostMenuItemState *item = nd ? ( FluxHostMenuItemState * ) calloc(1, sizeof(*item)) : NULL;
	if (!nd || !item) {
		free(item);
		return false;
	}
	item->store                = store;
	item->node                 = node;
	item->parent               = XENT_NODE_INVALID;
	item->enabled              = true;
	nd->component_data         = item;
	nd->destroy_component_data = menu_item_destroy;
	xent_setsize(ctx, node, (XentSize) {0.0f, 0.0f});
	xent_setcollapsed(ctx, node, true);
	return true;
}

void flux_host_menuflysettext(FluxStore *store, XentNodeId node, char const *text) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	if (fly) flux_str_replace(&fly->title, text);
}

void flux_host_menuitemsettext(FluxStore *store, XentNodeId node, char const *text) {
	FluxHostMenuItemState *item = menu_item_data(store, node);
	if (item) flux_str_replace(&item->label, text);
}

void flux_host_menuitemseticon(FluxStore *store, XentNodeId node, char const *icon) {
	FluxHostMenuItemState *item = menu_item_data(store, node);
	if (item) flux_str_replace(&item->icon, icon);
}

void flux_host_menuitemsetenabled(FluxStore *store, XentNodeId node, bool enabled) {
	FluxHostMenuItemState *item = menu_item_data(store, node);
	if (item) item->enabled = enabled;
}

static void menu_fly_append(FluxHostMenuFlyState *fly, FluxHostMenuItemState *item, XentNodeId child) {
	item->parent = fly->node;
	if (!item->label) {
		flux_menu_addsep(fly->menu);
		return;
	}
	char glyph [8] = {0};
	if (item->icon) flux_icon_toutf8(flux_icon_lookup(item->icon), glyph, sizeof(glyph));
	flux_menu_additem(
	  fly->menu, &(FluxMenuItemDef) {
				   .type         = FLUX_MENU_ITEM_NORMAL,
				   .label        = item->label,
				   .icon_glyph   = glyph [0] ? glyph : NULL,
				   .access_key   = flux_uia_apptext(fly->store, child, FLUX_A11Y_ACCESS_KEY),
				   .enabled      = item->enabled,
				   .on_click     = menu_item_invoke,
				   .on_click_ctx = item,
				 }
	);
}

static void menu_fly_fill(FluxHostMenuFlyState *fly) {
	if (!fly->menu) return;
	flux_menu_clear(fly->menu);
	for (XentNodeId child = xent_node_first(fly->ctx, fly->node); child != XENT_NODE_INVALID;
	  child               = xent_node_next(fly->ctx, child))
	{
		FluxHostMenuItemState *item = menu_item_data(fly->store, child);
		if (item) menu_fly_append(fly, item, child);
	}
}

void flux_host_menusyncfly(FluxStore *store, XentNodeId node) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	if (!fly || !xent_node_valid(fly->ctx, node)) return;
	XentNodeId parent = flux_host_menuflyparent(store, node);
	if (parent != fly->parent) {
		menu_fly_unbind(fly, fly->parent);
		fly->parent = parent;
	}
	menu_fly_fill(fly);
	menu_fly_bind(fly, parent);
}

void flux_host_menusyncbar(FluxStore *store, XentNodeId node) {
	XentCtx *ctx = flux_store_ctx(store);
	if (!ctx || !xent_node_valid(ctx, node)) return;
	flux_menubar_clearmenus(store, node);
	XentNodeId content = flux_menubar_contentnode(store, node);
	for (XentNodeId child = xent_node_first(ctx, content); child != XENT_NODE_INVALID;
	  child               = xent_node_next(ctx, child))
	{
		FluxHostMenuFlyState *fly = menu_fly_data(store, child);
		if (fly) flux_menubar_addmenuref(store, node, fly->title ? fly->title : "", fly->menu, child);
	}
}

static FluxHostMenuFlyState *dropdown_fly(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	return nd && nd->behavior.on_click == menu_fly_click ? ( FluxHostMenuFlyState * ) nd->behavior.on_click_ctx : NULL;
}

int flux_dropdown_uiaexpand(FluxStore *store, XentNodeId node) {
	FluxHostMenuFlyState *fly = dropdown_fly(store, node);
	if (!fly || !fly->menu) return 3;
	return flux_menu_visible(fly->menu) ? 1 : 0;
}

void flux_dropdown_uiatoggle(FluxStore *store, XentNodeId node) {
	FluxHostMenuFlyState *fly = dropdown_fly(store, node);
	if (!fly || !fly->menu) return;
	if (flux_menu_visible(fly->menu)) flux_menu_dismiss(fly->menu);
	else menu_fly_show(fly, FLUX_MENU_INPUT_KEYBOARD);
}
