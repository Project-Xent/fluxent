#include "controls/flux_control_uia.h"
#include "controls/behavior/flux_cmdbar.h"
#include "controls/behavior/flux_host_menu.h"
#include "a11y/flux_uia_app.h"

#include "bridge/flux_internal.h"
#include "controls/behavior/flux_flyout_binding.h"
#include "controls/state/flux_menu_bar_state.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_init_nav.h"
#include "fluxent/flux_flyout.h"
#include "fluxent/flux_host.h"
#include "fluxent/flux_menu.h"
#include "popup/flux_popup_tree.h"
#include "render/flux_icon.h"
#include "runtime/flux_str.h"
#include "store/flux_node_rec.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

typedef struct FluxHostMenuFlyState {
	XentCtx    *ctx;
	FluxStore  *store;
	FluxWindow *window;
	FluxTheme  *theme;
	FluxText   *text;
	XentNodeId  overlay_parent;
	XentNodeId  scrim;
	XentNodeId  node;
	XentNodeId  parent;
	char const *title;
	FluxMenu   *menu;
	uint32_t    placement;
	bool        has_placement;
	uint32_t    show_mode;
	uint32_t    overlay_mode;
	bool        open_anim;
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
	char const        *group_name;
	char const        *accel;
	FluxMenu          *sub;
	uint32_t           kind;
	bool               checked;
	bool               enabled;
} FluxHostMenuItemState;

typedef struct FluxHostFlyoutState {
	XentCtx    *ctx;
	FluxStore  *store;
	FluxWindow *window;
	FluxInput  *input;
	XentNodeId  overlay_parent;
	XentNodeId  scrim;
	XentNodeId  node;
	XentNodeId  parent;
	XentNodeId  card;
	FluxPopup  *popup;
	char const *target_id;
	uint32_t    placement;
	uint32_t    show_mode;
	uint32_t    overlay_mode;
	float       offset_x;
	float       offset_y;
	bool        open_anim;
	bool        enabled;
	bool        dismissing;
	bool        hiding;
	void        (*prev_click)(void *ctx);
	void       *prev_click_ctx;
} FluxHostFlyoutState;

typedef struct FluxHostTooltipState {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  node;
	XentNodeId  bound_target;
	char const *text;
	char const *target_id;
	uint32_t    placement;
	float       offset_x;
	float       offset_y;
	bool        enabled;
} FluxHostTooltipState;

static FluxHostMenuFlyState  *menu_fly_data(FluxStore *store, XentNodeId node);
static FluxHostMenuItemState *menu_item_data(FluxStore *store, XentNodeId node);
static FluxHostFlyoutState   *host_flyout_data(FluxStore *store, XentNodeId node);
static FluxHostTooltipState  *host_tooltip_data(FluxStore *store, XentNodeId node);

static uint32_t               overlay_route(FluxStore *store, XentNodeId node, XtkEventId id, XtkEventPayload payload) {
	XtkHost *host = flux_store_host(store);
	if (!host) return 0u;
	XtkEvent ev = {
	  .id             = id,
	  .target         = ( XtkCtrl ) node,
	  .source         = ( XtkCtrl ) node,
	  .current_target = ( XtkCtrl ) node,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = XTK_EVENT_CAUSE_USER,
	  .payload        = payload,
	};
	return flux_host_route(host, &ev);
}

static bool overlay_stage_route(FluxStore *store, XentNodeId node, int stage) {
	static XtkEventId const kStage [4] = {XTK_EVENT_OPENING, XTK_EVENT_OPENED, XTK_EVENT_CLOSING, XTK_EVENT_CLOSED};
	uint32_t                flags      = overlay_route(store, node, kStage [stage], (XtkEventPayload) {0});
	return stage != 2 || (flags & XTK_EVENT_PREVENT_DEFAULT) == 0u;
}

static void overlay_repaint_window(FluxWindow *window) {
	HWND h = window ? flux_window_hwnd(window) : NULL;
	if (h) InvalidateRect(h, NULL, FALSE);
}

static XentNodeId
overlay_scrim_ensure(XentCtx *ctx, FluxStore *store, XentNodeId overlay_parent, XentNodeId *scrim_slot) {
	if (*scrim_slot != XENT_NODE_INVALID || overlay_parent == XENT_NODE_INVALID) return *scrim_slot;
	XentNodeId s = flux_factory_createnode(ctx, store, overlay_parent, FLUX_CONTROL_CONTAINER);
	if (s == XENT_NODE_INVALID) return XENT_NODE_INVALID;
	FluxNodeRec *nd = flux_store_find(store, s);
	if (nd) nd->visuals.dialog_surface = FLUX_DIALOG_SURFACE_LIGHT_DISMISS;
	xent_setpos(ctx, s, (XentPoint) {0.0f, 0.0f});
	xent_setsizepct(ctx, s, (XentSize) {1.0f, 1.0f});
	xent_setcollapsed(ctx, s, true);
	*scrim_slot = s;
	return s;
}

static void overlay_scrim_show(
  XentCtx *ctx, FluxStore *store, FluxWindow *window, XentNodeId overlay_parent, XentNodeId *scrim_slot, bool visible
) {
	if (!visible) {
		if (*scrim_slot != XENT_NODE_INVALID) {
			xent_setcollapsed(ctx, *scrim_slot, true);
			overlay_repaint_window(window);
		}
		return;
	}
	XentNodeId s = overlay_scrim_ensure(ctx, store, overlay_parent, scrim_slot);
	if (s == XENT_NODE_INVALID) return;
	xent_setcollapsed(ctx, s, false);
	xent_node_move(ctx, overlay_parent, s, XENT_NODE_INVALID);
	overlay_repaint_window(window);
}

static XentNodeId find_a11y_id_in(XentCtx *ctx, FluxStore *store, XentNodeId cur, char const *id) {
	char const *cur_id = flux_uia_apptext(store, cur, FLUX_A11Y_ID);
	if (cur_id && strcmp(cur_id, id) == 0) return cur;
	for (XentNodeId c = xent_node_first(ctx, cur); c != XENT_NODE_INVALID; c = xent_node_next(ctx, c)) {
		XentNodeId hit = find_a11y_id_in(ctx, store, c, id);
		if (hit != XENT_NODE_INVALID) return hit;
	}
	return XENT_NODE_INVALID;
}

static XentNodeId resolve_target_by_id(XentCtx *ctx, FluxStore *store, XentNodeId from, char const *id) {
	if (!ctx || !id || !id [0]) return XENT_NODE_INVALID;
	XentNodeId root = from;
	while (xent_node_parent(ctx, root) != XENT_NODE_INVALID) root = xent_node_parent(ctx, root);
	return find_a11y_id_in(ctx, store, root, id);
}

static bool menu_fly_lifecycle(void *ctx, int stage) {
	FluxHostMenuFlyState *fly = ( FluxHostMenuFlyState * ) ctx;
	if (!fly) return true;
	FluxStore *store = fly->store;
	XentNodeId node  = fly->node;
	if (stage == 0 || stage == 3)
		overlay_scrim_show(
		  fly->ctx, fly->store, fly->window, fly->overlay_parent, &fly->scrim,
		  stage == 0 && fly->overlay_mode == XTK_LIGHT_DISMISS_ON
		);
	bool allowed = overlay_stage_route(store, node, stage);
	if (stage == 1 || stage == 3)
		overlay_route(
		  store, node, XTK_EVENT_OPEN, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_BOOL, .u.b = stage == 1}
		);
	return allowed;
}

static void menu_fly_apply_config(FluxHostMenuFlyState *fly) {
	if (!fly || !fly->menu) return;
	flux_menu_setplacement(fly->menu, flux_placement_fromxtk(fly->placement), fly->has_placement);
	flux_menu_setshowmode(fly->menu, fly->show_mode);
	flux_menu_setanim(fly->menu, fly->open_anim ? FLUX_POPUP_ANIM_MENU : FLUX_POPUP_ANIM_NONE);
}

static FluxMenu *menu_fly_ensure(FluxHostMenuFlyState *fly) {
	if (fly->menu) return fly->menu;
	fly->menu = flux_menu_create(fly->window);
	if (!fly->menu) return NULL;
	flux_menu_setthememanager(fly->menu, fly->theme);
	flux_menu_settext(fly->menu, fly->text);
	flux_menu_onlifecycle(fly->menu, menu_fly_lifecycle, fly);
	menu_fly_apply_config(fly);
	return fly->menu;
}

static bool menu_fly_eager(FluxHostMenuFlyState const *fly, XentNodeId parent) {
	FluxNodeRec const *nd = flux_store_find(fly->store, parent);
	if (!nd) return false;
	return nd->component_type == FLUX_CONTROL_DROPDOWN_BUTTON
	    || nd->component_type == FLUX_CONTROL_SPLIT_BUTTON
	    || nd->component_type == FLUX_CONTROL_TOGGLE_SPLIT_BUTTON
	    || nd->component_type == FLUX_CONTROL_MENU_BAR
	    || nd->component_type == FLUX_CONTROL_APPBARBUTTON;
}

static void menu_uncheck_radio_group(FluxHostMenuItemState const *item, XentNodeId owner) {
	XentCtx    *ctx = flux_store_ctx(item->store);
	char const *g   = item->group_name ? item->group_name : "";
	for (XentNodeId c = xent_node_first(ctx, owner); c != XENT_NODE_INVALID; c = xent_node_next(ctx, c)) {
		FluxHostMenuItemState *other = c != item->node ? menu_item_data(item->store, c) : NULL;
		if (!other) continue;
		menu_uncheck_radio_group(item, c);
		if (other->kind != XTK_MENU_ITEM_RADIO || !other->checked) continue;
		if (strcmp(other->group_name ? other->group_name : "", g) != 0) continue;
		other->checked = false;
		overlay_route(
		  other->store, other->node, XTK_EVENT_CHANGE_BOOL,
		  (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_BOOL, .u.b = false}
		);
	}
}

static void menu_item_invoke(void *ctx) {
	FluxHostMenuItemState *item = ( FluxHostMenuItemState * ) ctx;
	if (!item) return;
	if (item->kind == XTK_MENU_ITEM_TOGGLE) {
		item->checked = !item->checked;
		overlay_route(
		  item->store, item->node, XTK_EVENT_CHANGE_BOOL,
		  (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_BOOL, .u.b = item->checked}
		);
	}
	else if (item->kind == XTK_MENU_ITEM_RADIO && !item->checked) {
		menu_uncheck_radio_group(item, flux_host_menuowner(item->store, item->parent));
		item->checked = true;
		overlay_route(
		  item->store, item->node, XTK_EVENT_CHANGE_BOOL,
		  (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_BOOL, .u.b = true}
		);
	}
	XtkHost *host = flux_store_host(item->store);
	if (host) flux_input_routeactivation(host, item->store, item->node, XTK_EVENT_CAUSE_USER);
	if (item->parent == XENT_NODE_INVALID) return;
	FluxHostMenuFlyState *fly = menu_fly_data(item->store, flux_host_menuowner(item->store, item->parent));
	if (fly
	    && fly->parent != XENT_NODE_INVALID
	    && flux_node_type(item->store, fly->parent) == FLUX_CONTROL_APPBARBUTTON)
		flux_appbar_onmenuinvoked(item->store, fly->parent);
}

static void menu_fill(FluxHostMenuFlyState *fly, FluxMenu *menu, XentNodeId owner);

static void menu_fly_show(FluxHostMenuFlyState *fly, FluxMenuInputKind input) {
	if (!fly || !menu_fly_ensure(fly) || flux_menu_visible(fly->menu)) return;
	menu_fill(fly, fly->menu, fly->node);
	XentNodeId anchor_node = fly->parent != XENT_NODE_INVALID ? fly->parent : fly->node;
	FluxRect   anchor      = flux_binding_screenanchor(fly->window, fly->ctx, fly->store, anchor_node);
	flux_menu_setrtl(fly->menu, xent_resolved_dir(fly->ctx, anchor_node) == XENT_DIRECTION_RTL);
	flux_menu_bind(fly->menu, fly->store, anchor_node);
	flux_menu_showinput(fly->menu, anchor, flux_menu_placement(fly->menu, FLUX_PLACEMENT_BOTTOM), input);
}

static void menu_fly_click(void *ctx) { menu_fly_show(( FluxHostMenuFlyState * ) ctx, FLUX_MENU_INPUT_MOUSE); }

static bool menu_fly_key(void *ctx, FluxKey key, bool down) {
	if (!down || (key != FLUX_KEY_ENTER && key != FLUX_KEY_SPACE && key != FLUX_KEY_DOWN)) return false;
	FluxHostMenuFlyState *fly = ( FluxHostMenuFlyState * ) ctx;
	FluxNodeRec const    *nd  = flux_store_find(fly->store, fly->parent);
	if (nd && nd->click_mode == 2) return false;
	menu_fly_show(fly, FLUX_MENU_INPUT_KEYBOARD);
	return true;
}

static void menu_fly_context(void *ctx, float x, float y) {
	FluxHostMenuFlyState *fly = ( FluxHostMenuFlyState * ) ctx;
	if (!fly || !menu_fly_ensure(fly) || flux_menu_visible(fly->menu)) return;
	menu_fill(fly, fly->menu, fly->node);
	bool          kbd    = isnan(x) || isnan(y);
	FluxRect      anchor = kbd ? flux_binding_screenanchor(fly->window, fly->ctx, fly->store, fly->parent)
	                           : flux_binding_screenpoint(fly->window, fly->ctx, fly->store, fly->parent, x, y);
	FluxPlacement def_pl = kbd ? FLUX_PLACEMENT_BOTTOM : FLUX_PLACEMENT_BOTTOM_EDGE_LEFT;
	FluxPlacement place  = kbd ? flux_menu_placement(fly->menu, def_pl) : def_pl;
	flux_menu_setrtl(fly->menu, xent_resolved_dir(fly->ctx, fly->parent) == XENT_DIRECTION_RTL);
	flux_menu_bind(fly->menu, fly->store, fly->parent);
	flux_menu_showinput(fly->menu, anchor, place, kbd ? FLUX_MENU_INPUT_KEYBOARD : FLUX_MENU_INPUT_MOUSE);
}

static void menu_fly_unbind(FluxHostMenuFlyState *fly, XentNodeId parent) {
	FluxNodeRec *nd = flux_store_find(fly->store, parent);
	if (!nd) return;
	if (nd->component_type == FLUX_CONTROL_APPBARBUTTON) {
		flux_appbar_bindflyout(fly->store, parent, fly->node, false);
		return;
	}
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
	else if (nd->component_type == FLUX_CONTROL_MENU_BAR) flux_menubar_dropmenu(fly->store, parent, fly->menu);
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
	if (nd->component_type == FLUX_CONTROL_APPBARBUTTON) {
		flux_appbar_bindflyout(fly->store, parent, fly->node, true);
		return;
	}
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
	if (fly->scrim != XENT_NODE_INVALID) xent_node_destroy(fly->ctx, fly->scrim);
	flux_str_free(fly->title);
	free(fly);
}

static void menu_item_destroy(void *component_data) {
	FluxHostMenuItemState *item = ( FluxHostMenuItemState * ) component_data;
	if (!item) return;
	if (item->parent != XENT_NODE_INVALID)
		flux_host_menusyncfly(item->store, flux_host_menuowner(item->store, item->parent));
	if (item->sub) flux_menu_destroy(item->sub);
	flux_str_free(item->label);
	flux_str_free(item->icon);
	flux_str_free(item->group_name);
	flux_str_free(item->accel);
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

XentNodeId flux_host_menuowner(FluxStore *store, XentNodeId node) {
	XentCtx *ctx = flux_store_ctx(store);
	while (ctx && menu_item_data(store, node)) {
		XentNodeId up = xent_node_parent(ctx, node);
		if (up == XENT_NODE_INVALID) break;
		node = up;
	}
	return node;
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
	fly->ctx                   = ctx;
	fly->store                 = store;
	fly->window                = env ? env->window : NULL;
	fly->theme                 = env ? env->theme : NULL;
	fly->text                  = env ? env->text : NULL;
	fly->overlay_parent        = env ? env->overlay : XENT_NODE_INVALID;
	fly->scrim                 = XENT_NODE_INVALID;
	fly->node                  = node;
	fly->parent                = XENT_NODE_INVALID;
	fly->placement             = XTK_FLYOUT_PLACE_AUTO;
	fly->open_anim             = true;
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

void flux_host_menuflysetplacement(FluxStore *store, XentNodeId node, uint32_t placement) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	if (!fly) return;
	fly->placement     = placement;
	fly->has_placement = placement != XTK_FLYOUT_PLACE_AUTO;
	menu_fly_apply_config(fly);
}

void flux_host_menuflysetshowmode(FluxStore *store, XentNodeId node, uint32_t mode) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	if (!fly) return;
	fly->show_mode = mode;
	menu_fly_apply_config(fly);
}

void flux_host_menuflysetoverlay(FluxStore *store, XentNodeId node, uint32_t mode) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	if (fly) fly->overlay_mode = mode;
}

void flux_host_menuflysetopenanim(FluxStore *store, XentNodeId node, bool enabled) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	if (!fly) return;
	fly->open_anim = enabled;
	menu_fly_apply_config(fly);
}

void flux_host_menuflysetopen(FluxStore *store, XentNodeId node, bool open) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	if (!fly) return;
	if (!open) {
		if (fly->menu && flux_menu_visible(fly->menu)) flux_menu_dismiss(fly->menu);
		return;
	}
	flux_host_menusyncfly(store, node);
	menu_fly_show(fly, FLUX_MENU_INPUT_MOUSE);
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

void flux_host_menuitemsetkind(FluxStore *store, XentNodeId node, uint32_t kind) {
	FluxHostMenuItemState *item = menu_item_data(store, node);
	if (item) item->kind = kind;
}

void flux_host_menuitemsetchecked(FluxStore *store, XentNodeId node, bool checked) {
	FluxHostMenuItemState *item = menu_item_data(store, node);
	if (item) item->checked = checked;
}

void flux_host_menuitemsetgroup(FluxStore *store, XentNodeId node, char const *group) {
	FluxHostMenuItemState *item = menu_item_data(store, node);
	if (item) flux_str_replace(&item->group_name, group);
}

void flux_host_menuitemsetaccel(FluxStore *store, XentNodeId node, char const *accel) {
	FluxHostMenuItemState *item = menu_item_data(store, node);
	if (item) flux_str_replace(&item->accel, accel);
}

static FluxMenuItemType menu_item_type_of(FluxHostMenuItemState const *item, FluxMenu const *sub) {
	if (sub) return FLUX_MENU_ITEM_SUBMENU;
	if (item->kind == XTK_MENU_ITEM_TOGGLE) return FLUX_MENU_ITEM_TOGGLE;
	if (item->kind == XTK_MENU_ITEM_RADIO) return FLUX_MENU_ITEM_RADIO;
	return FLUX_MENU_ITEM_NORMAL;
}

static FluxMenu *menu_item_submenu(FluxHostMenuFlyState *fly, FluxHostMenuItemState *item, XentNodeId child) {
	if (xent_node_first(fly->ctx, child) == XENT_NODE_INVALID) return NULL;
	if (!item->sub) {
		item->sub = flux_menu_create(fly->window);
		if (!item->sub) return NULL;
		flux_menu_setthememanager(item->sub, fly->theme);
		flux_menu_settext(item->sub, fly->text);
	}
	menu_fill(fly, item->sub, child);
	return item->sub;
}

static bool menu_item_is_separator(FluxHostMenuItemState const *item) {
	return !item->label || (!item->label [0] && (!item->icon || !item->icon [0]));
}

static void menu_append(FluxHostMenuFlyState *fly, FluxMenu *menu, FluxHostMenuItemState *item, XentNodeId child) {
	if (menu_item_is_separator(item)) {
		flux_menu_addsep(menu);
		return;
	}
	FluxMenu   *sub        = menu_item_submenu(fly, item, child);
	char        glyph [8]  = {0};
	char const *accel_ov   = item->accel && item->accel [0] ? item->accel : NULL;
	char const *a11y_accel = flux_uia_apptext(fly->store, child, FLUX_A11Y_ACCELERATOR);
	if (item->icon) flux_icon_toutf8(flux_icon_lookup(item->icon), glyph, sizeof(glyph));
	flux_menu_additem(
	  menu, &(FluxMenuItemDef) {
			  .type             = menu_item_type_of(item, sub),
			  .label            = item->label,
			  .icon_glyph       = glyph [0] ? glyph : NULL,
			  .accelerator_text = accel_ov ? accel_ov : a11y_accel,
			  .radio_group      = item->group_name,
			  .access_key       = flux_uia_apptext(fly->store, child, FLUX_A11Y_ACCESS_KEY),
			  .enabled          = item->enabled,
			  .checked          = item->checked,
			  .on_click         = menu_item_invoke,
			  .on_click_ctx     = item,
			  .submenu          = sub,
			}
	);
}

static void menu_fill(FluxHostMenuFlyState *fly, FluxMenu *menu, XentNodeId owner) {
	flux_menu_beginitems(menu);
	for (XentNodeId child = xent_node_first(fly->ctx, owner); child != XENT_NODE_INVALID;
	  child               = xent_node_next(fly->ctx, child))
	{
		FluxHostMenuItemState *item = menu_item_data(fly->store, child);
		if (!item) continue;
		item->parent = owner;
		menu_append(fly, menu, item, child);
	}
	flux_menu_enditems(menu);
}

static void menu_fly_fill(FluxHostMenuFlyState *fly) {
	if (fly->menu) menu_fill(fly, fly->menu, fly->node);
}

void flux_host_menusyncfly(FluxStore *store, XentNodeId node) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	if (!fly || !xent_node_valid(fly->ctx, node)) return;
	XentNodeId parent = flux_host_menuflyparent(store, node);
	if (parent != fly->parent) {
		menu_fly_unbind(fly, fly->parent);
		fly->parent = parent;
	}
	if (menu_fly_eager(fly, parent)) menu_fly_ensure(fly);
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
		if (fly) flux_menubar_addmenuref(store, node, fly->title ? fly->title : "", menu_fly_ensure(fly), child);
	}
}

static FluxHostMenuFlyState *dropdown_fly(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	return nd && nd->behavior.on_click == menu_fly_click ? ( FluxHostMenuFlyState * ) nd->behavior.on_click_ctx : NULL;
}

int flux_dropdown_uiaexpand(FluxStore *store, XentNodeId node) {
	FluxHostMenuFlyState *fly = dropdown_fly(store, node);
	if (!fly || !menu_fly_ensure(fly)) return 3;
	return flux_menu_visible(fly->menu) ? 1 : 0;
}

void flux_dropdown_uiatoggle(FluxStore *store, XentNodeId node) {
	FluxHostMenuFlyState *fly = dropdown_fly(store, node);
	if (!fly || !menu_fly_ensure(fly)) return;
	if (flux_menu_visible(fly->menu)) flux_menu_dismiss(fly->menu);
	else menu_fly_show(fly, FLUX_MENU_INPUT_KEYBOARD);
}

static void host_flyout_apply_config(FluxHostFlyoutState *fly) {
	if (!fly || !fly->popup) return;
	flux_popup_setanim(fly->popup, fly->open_anim ? FLUX_POPUP_ANIM_FLYOUT : FLUX_POPUP_ANIM_NONE);
	flux_popup_setoffset(fly->popup, fly->offset_x, fly->offset_y);
	flux_popup_setmoveawaydismiss(fly->popup, fly->show_mode == XTK_FLYOUT_SHOW_TRANSIENT_DISMISS_ON_MOVE_AWAY);
	FluxNodeRec *card_nd = flux_store_find(fly->store, fly->card);
	if (card_nd)
		card_nd->focus_passive = fly->show_mode == XTK_FLYOUT_SHOW_TRANSIENT
		                      || fly->show_mode == XTK_FLYOUT_SHOW_TRANSIENT_DISMISS_ON_MOVE_AWAY;
}

static void host_flyout_measure(FluxHostFlyoutState *fly) {
	xent_setsize(fly->ctx, fly->card, (XentSize) {NAN, NAN});
	xent_layout(fly->ctx, fly->card, 456.0f, 600.0f);
	XentRect box = {0};
	xent_layout_rect(fly->ctx, fly->card, &box);
	float w = box.w > 96.0f ? box.w : 200.0f;
	float h = box.h > 40.0f ? box.h : 80.0f;
	xent_setsize(fly->ctx, fly->card, (XentSize) {w, h});
	xent_layout(fly->ctx, fly->card, w, h);
	flux_popup_setsize(fly->popup, w, h);
}

static XentNodeId host_flyout_target(FluxHostFlyoutState const *fly) {
	XentNodeId by_id = resolve_target_by_id(fly->ctx, fly->store, fly->node, fly->target_id);
	if (by_id != XENT_NODE_INVALID) return by_id;
	return fly->parent != XENT_NODE_INVALID ? fly->parent : fly->node;
}

static void host_flyout_open(FluxHostFlyoutState *fly) {
	if (!fly || !fly->enabled || !fly->popup || flux_popup_visible(fly->popup)) return;
	host_flyout_apply_config(fly);
	host_flyout_measure(fly);
	XentNodeId target = host_flyout_target(fly);
	FluxRect   anchor = flux_binding_screenanchor(fly->window, fly->ctx, fly->store, target);
	overlay_stage_route(fly->store, fly->node, 0);
	overlay_scrim_show(
	  fly->ctx, fly->store, fly->window, fly->overlay_parent, &fly->scrim, fly->overlay_mode == XTK_LIGHT_DISMISS_ON
	);
	flux_popup_setrtl(fly->popup, xent_resolved_dir(fly->ctx, target) == XENT_DIRECTION_RTL);
	if (fly->input) flux_popup_sethost(fly->popup, fly->input, target);
	flux_popup_show(fly->popup, anchor, flux_placement_fromxtk(fly->placement));
	bool transient
	  = fly->show_mode == XTK_FLYOUT_SHOW_TRANSIENT || fly->show_mode == XTK_FLYOUT_SHOW_TRANSIENT_DISMISS_ON_MOVE_AWAY;
	if (!transient && fly->input) flux_input_focuswithin(fly->input, fly->card, true);
	overlay_stage_route(fly->store, fly->node, 1);
	overlay_route(
	  fly->store, fly->node, XTK_EVENT_OPEN, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_BOOL, .u.b = true}
	);
}

static void host_flyout_close(FluxHostFlyoutState *fly) {
	if (!fly || fly->dismissing || !fly->popup || !flux_popup_visible(fly->popup)) return;
	FluxStore *store = fly->store;
	XentNodeId node  = fly->node;
	fly->dismissing  = true;
	bool allowed     = overlay_stage_route(store, node, 2);
	if (host_flyout_data(store, node) != fly) return;
	if (allowed) {
		fly->hiding = true;
		flux_popup_dismiss(fly->popup);
		fly->hiding = false;
		overlay_scrim_show(fly->ctx, store, fly->window, fly->overlay_parent, &fly->scrim, false);
	}
	fly->dismissing = false;
	if (!allowed) return;
	overlay_stage_route(store, node, 3);
	overlay_route(store, node, XTK_EVENT_OPEN, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_BOOL, .u.b = false});
}

static bool host_flyout_closing(void *ctx) {
	FluxHostFlyoutState *fly = ( FluxHostFlyoutState * ) ctx;
	if (fly->hiding) return true;
	host_flyout_close(fly);
	return false;
}

static void host_flyout_parent_click(void *ctx) {
	FluxHostFlyoutState *fly = ( FluxHostFlyoutState * ) ctx;
	if (!fly) return;
	if (fly->prev_click) fly->prev_click(fly->prev_click_ctx);
	if (flux_popup_visible(fly->popup)) host_flyout_close(fly);
	else host_flyout_open(fly);
}

static void host_flyout_unbind(FluxHostFlyoutState *fly, XentNodeId parent) {
	FluxNodeRec *nd = flux_store_find(fly->store, parent);
	if (!nd) return;
	if (nd->component_type == FLUX_CONTROL_APPBARBUTTON) {
		flux_appbar_bindflyout(fly->store, parent, fly->node, false);
		return;
	}
	if (nd->behavior.on_click != host_flyout_parent_click || nd->behavior.on_click_ctx != fly) return;
	nd->behavior.on_click     = fly->prev_click;
	nd->behavior.on_click_ctx = fly->prev_click_ctx;
	fly->prev_click           = NULL;
	fly->prev_click_ctx       = NULL;
}

static void host_flyout_bind(FluxHostFlyoutState *fly, XentNodeId parent) {
	FluxNodeRec *nd = flux_store_find(fly->store, parent);
	if (!nd) return;
	if (nd->component_type == FLUX_CONTROL_APPBARBUTTON) {
		flux_appbar_bindflyout(fly->store, parent, fly->node, true);
		return;
	}
	bool attachable = nd->component_type == FLUX_CONTROL_BUTTON
	               || nd->component_type == FLUX_CONTROL_DROPDOWN_BUTTON
	               || nd->component_type == FLUX_CONTROL_TOGGLE_BUTTON;
	if (!attachable || nd->behavior.on_click == host_flyout_parent_click) return;
	fly->prev_click           = nd->behavior.on_click;
	fly->prev_click_ctx       = nd->behavior.on_click_ctx;
	nd->behavior.on_click     = host_flyout_parent_click;
	nd->behavior.on_click_ctx = fly;
}

static void host_flyout_destroy(void *component_data) {
	FluxHostFlyoutState *fly = ( FluxHostFlyoutState * ) component_data;
	if (!fly) return;
	host_flyout_unbind(fly, fly->parent);
	if (fly->popup) flux_popup_destroy(fly->popup);
	if (fly->card != XENT_NODE_INVALID) xent_node_destroy(fly->ctx, fly->card);
	if (fly->scrim != XENT_NODE_INVALID) xent_node_destroy(fly->ctx, fly->scrim);
	flux_str_free(fly->target_id);
	free(fly);
}

static FluxHostFlyoutState *host_flyout_data(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->destroy_component_data != host_flyout_destroy) return NULL;
	return ( FluxHostFlyoutState * ) nd->component_data;
}

static bool host_flyout_init_popup(FluxHostFlyoutState *fly) {
	fly->card = flux_factory_createnode(fly->ctx, fly->store, XENT_NODE_INVALID, FLUX_CONTROL_FLYOUT);
	if (fly->card == XENT_NODE_INVALID) return false;
	xent_setproto(fly->ctx, fly->card, XENT_PROTOCOL_FLEX);
	xent_setflexdir(fly->ctx, fly->card, XENT_FLEX_COLUMN);
	xent_setitems(fly->ctx, fly->card, XENT_FLEX_ALIGN_START);
	xent_setfit(fly->ctx, fly->card, true, true);
	xent_setgap(fly->ctx, fly->card, 8.0f);
	xent_setp(
	  fly->ctx, fly->card,
	  (XentInsets) {FLUX_FLYOUT_PAD_LEFT, FLUX_FLYOUT_PAD_TOP, FLUX_FLYOUT_PAD_RIGHT, FLUX_FLYOUT_PAD_BOTTOM}
	);
	xent_setminsize(fly->ctx, fly->card, (XentSize) {96.0f, 40.0f});
	xent_setmaxsize(fly->ctx, fly->card, (XentSize) {456.0f, 600.0f});
	fly->popup = flux_popup_create(fly->window);
	if (!fly->popup) return false;
	flux_popup_setshadow(fly->popup, true, FLUX_FLYOUT_CORNER_RADIUS);
	flux_popup_setdismissoutside(fly->popup, true);
	flux_popup_onclosing(fly->popup, host_flyout_closing, fly);
	return flux_popup_setcontent(fly->popup, fly->ctx, fly->store, fly->card);
}

bool flux_host_flyoutbuild(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env) {
	FluxNodeRec         *nd  = flux_store_find(store, node);
	FluxHostFlyoutState *fly = nd ? ( FluxHostFlyoutState * ) calloc(1, sizeof(*fly)) : NULL;
	if (!nd || !fly) {
		free(fly);
		return false;
	}
	fly->ctx            = ctx;
	fly->store          = store;
	fly->window         = env ? env->window : NULL;
	fly->input          = env ? env->input : NULL;
	fly->overlay_parent = env ? env->overlay : XENT_NODE_INVALID;
	fly->scrim          = XENT_NODE_INVALID;
	fly->node           = node;
	fly->parent         = XENT_NODE_INVALID;
	fly->card           = XENT_NODE_INVALID;
	fly->placement      = XTK_FLYOUT_PLACE_TOP;
	fly->open_anim      = true;
	fly->enabled        = true;
	if (fly->window && !host_flyout_init_popup(fly)) {
		host_flyout_destroy(fly);
		return false;
	}
	host_flyout_apply_config(fly);
	nd->component_data         = fly;
	nd->destroy_component_data = host_flyout_destroy;
	xent_setsize(ctx, node, (XentSize) {0.0f, 0.0f});
	xent_setcollapsed(ctx, node, true);
	return true;
}

XentNodeId flux_host_flyoutcontent(FluxStore *store, XentNodeId node) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	return fly ? fly->card : XENT_NODE_INVALID;
}

void flux_host_flyoutsync(FluxStore *store, XentNodeId node) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (!fly || !xent_node_valid(fly->ctx, node)) return;
	XentNodeId parent = xent_node_parent(fly->ctx, node);
	if (parent != fly->parent) {
		host_flyout_unbind(fly, fly->parent);
		fly->parent = parent;
	}
	host_flyout_bind(fly, parent);
	if (fly->popup && flux_popup_visible(fly->popup)) host_flyout_measure(fly);
}

void flux_host_flyoutsetopen(FluxStore *store, XentNodeId node, bool open) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (!fly) return;
	if (open) {
		flux_host_flyoutsync(store, node);
		host_flyout_open(fly);
	}
	else host_flyout_close(fly);
}

void flux_host_flyoutsetenabled(FluxStore *store, XentNodeId node, bool enabled) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (fly) fly->enabled = enabled;
}

void flux_host_flyoutsetplacement(FluxStore *store, XentNodeId node, uint32_t placement) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (fly) fly->placement = placement;
}

void flux_host_flyoutsetshowmode(FluxStore *store, XentNodeId node, uint32_t mode) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (!fly) return;
	fly->show_mode = mode;
	host_flyout_apply_config(fly);
}

void flux_host_flyoutsetoverlay(FluxStore *store, XentNodeId node, uint32_t mode) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (fly) fly->overlay_mode = mode;
}

void flux_host_flyoutsetopenanim(FluxStore *store, XentNodeId node, bool enabled) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (!fly) return;
	fly->open_anim = enabled;
	host_flyout_apply_config(fly);
}

void flux_host_flyoutsetoffset(FluxStore *store, XentNodeId node, float x, float y) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (!fly) return;
	if (!isnan(x)) fly->offset_x = x;
	if (!isnan(y)) fly->offset_y = y;
	host_flyout_apply_config(fly);
}

void flux_host_flyoutsettargetid(FluxStore *store, XentNodeId node, char const *target_id) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (fly) flux_str_replace(&fly->target_id, target_id);
}

static void host_tooltip_unbind(FluxHostTooltipState *tip) {
	if (tip->bound_target == XENT_NODE_INVALID) return;
	FluxNodeRec *nd = flux_store_find(tip->store, tip->bound_target);
	if (nd && nd->tooltip_ctrl == tip) nd->tooltip_ctrl = NULL;
	tip->bound_target = XENT_NODE_INVALID;
}

static void host_tooltip_destroy(void *component_data) {
	FluxHostTooltipState *tip = ( FluxHostTooltipState * ) component_data;
	if (!tip) return;
	host_tooltip_unbind(tip);
	flux_str_free(tip->text);
	flux_str_free(tip->target_id);
	free(tip);
}

static FluxHostTooltipState *host_tooltip_data(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->destroy_component_data != host_tooltip_destroy) return NULL;
	return ( FluxHostTooltipState * ) nd->component_data;
}

bool flux_host_tooltipbuild(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env) {
	( void ) env;
	FluxNodeRec          *nd  = flux_store_find(store, node);
	FluxHostTooltipState *tip = nd ? ( FluxHostTooltipState * ) calloc(1, sizeof(*tip)) : NULL;
	if (!nd || !tip) {
		free(tip);
		return false;
	}
	tip->ctx                   = ctx;
	tip->store                 = store;
	tip->node                  = node;
	tip->bound_target          = XENT_NODE_INVALID;
	tip->placement             = XTK_FLYOUT_PLACE_TOP;
	tip->enabled               = true;
	nd->component_data         = tip;
	nd->destroy_component_data = host_tooltip_destroy;
	xent_setsize(ctx, node, (XentSize) {0.0f, 0.0f});
	xent_setcollapsed(ctx, node, true);
	return true;
}

void flux_host_tooltipsync(FluxStore *store, XentNodeId node) {
	FluxHostTooltipState *tip = host_tooltip_data(store, node);
	if (!tip || !xent_node_valid(tip->ctx, node)) return;
	XentNodeId target = xent_node_parent(tip->ctx, node);
	host_tooltip_unbind(tip);
	FluxNodeRec *nd = target != XENT_NODE_INVALID ? flux_store_find(store, target) : NULL;
	if (!nd) return;
	nd->tooltip_ctrl  = tip;
	tip->bound_target = target;
}

void flux_host_tooltipsettext(FluxStore *store, XentNodeId node, char const *text) {
	FluxHostTooltipState *tip = host_tooltip_data(store, node);
	if (tip) flux_str_replace(&tip->text, text);
}

void flux_host_tooltipsetenabled(FluxStore *store, XentNodeId node, bool enabled) {
	FluxHostTooltipState *tip = host_tooltip_data(store, node);
	if (tip) tip->enabled = enabled;
}

void flux_host_tooltipsetplacement(FluxStore *store, XentNodeId node, uint32_t placement) {
	FluxHostTooltipState *tip = host_tooltip_data(store, node);
	if (tip) tip->placement = placement;
}

void flux_host_tooltipsetoffset(FluxStore *store, XentNodeId node, float x, float y) {
	FluxHostTooltipState *tip = host_tooltip_data(store, node);
	if (!tip) return;
	if (!isnan(x)) tip->offset_x = x;
	if (!isnan(y)) tip->offset_y = y;
}

void flux_host_tooltipsettargetid(FluxStore *store, XentNodeId node, char const *target_id) {
	FluxHostTooltipState *tip = host_tooltip_data(store, node);
	if (tip) flux_str_replace(&tip->target_id, target_id);
}

static void host_tooltip_on_event(void *ctx, XentNodeId owner, bool opened) {
	FluxStore            *store = ( FluxStore * ) ctx;
	FluxNodeRec const    *nd    = flux_store_find(store, owner);
	FluxHostTooltipState *tip   = nd ? ( FluxHostTooltipState * ) nd->tooltip_ctrl : NULL;
	if (!tip || !xent_node_valid(tip->ctx, tip->node)) return;
	overlay_route(store, tip->node, opened ? XTK_EVENT_OPENED : XTK_EVENT_CLOSED, (XtkEventPayload) {0});
}

static char const *node_tooltip_text(FluxNodeRec const *nd, bool keyboard) {
	if (!nd) return NULL;
	if (nd->behavior.tooltip_at && !keyboard)
		return nd->behavior.tooltip_at(nd->behavior.tooltip_at_ctx, nd->hover_local_x, nd->hover_local_y);
	return nd->tooltip_text;
}

static bool tooltip_describe(FluxStore *store, XentNodeId node, FluxTooltipRequest *out, XentNodeId *target) {
	FluxNodeRec const          *nd  = flux_store_find(store, node);
	FluxHostTooltipState const *tip = nd ? ( FluxHostTooltipState const * ) nd->tooltip_ctrl : NULL;
	*target                         = node;
	out->owner                      = node;
	out->placement                  = FLUX_PLACEMENT_TOP;
	if (!tip) {
		out->text = node_tooltip_text(nd, out->keyboard);
		return out->text && out->text [0];
	}
	out->text        = tip->enabled ? tip->text : NULL;
	out->placement   = flux_placement_fromxtk(tip->placement);
	out->offset_x    = tip->offset_x;
	out->offset_y    = tip->offset_y;
	out->event       = host_tooltip_on_event;
	out->event_ctx   = store;
	XentNodeId by_id = resolve_target_by_id(tip->ctx, store, tip->node, tip->target_id);
	if (by_id != XENT_NODE_INVALID) *target = by_id;
	return true;
}

bool flux_host_tooltiprequest(FluxTooltip *tt, FluxWindow *window, FluxStore *store, XentNodeId node, bool keyboard) {
	XentCtx           *ctx     = flux_store_ctx(store);
	FluxTooltipRequest request = {.keyboard = keyboard};
	XentNodeId         target  = XENT_NODE_INVALID;
	while (node != XENT_NODE_INVALID && !tooltip_describe(store, node, &request, &target))
		node = xent_node_parent(ctx, node);
	if (node == XENT_NODE_INVALID || !request.text || !request.text [0]) return false;
	request.rtl         = xent_resolved_dir(ctx, node) == XENT_DIRECTION_RTL;
	request.owner_rect  = flux_binding_screenanchor(window, ctx, store, node);
	request.target_rect = flux_binding_screenanchor(window, ctx, store, target);
	flux_tooltip_request(tt, &request);
	return true;
}

static FluxRect hwnd_screen_anchor(HWND hwnd, FluxWindow *win, XentCtx *ctx, FluxStore *store, XentNodeId node) {
	if (!hwnd) return flux_binding_screenanchor(win, ctx, store, node);
	XentRect lr = {0};
	if (!ctx || node == XENT_NODE_INVALID || !xent_layout_rect(ctx, node, &lr)) return (FluxRect) {0};
	UINT  dpi   = GetDpiForWindow(hwnd);
	float scale = dpi > 0 ? ( float ) dpi / FLUX_DPI_BASE : 1.0f;
	POINT pt    = {( LONG ) (lr.x * scale), ( LONG ) (lr.y * scale)};
	ClientToScreen(hwnd, &pt);
	return (FluxRect) {( float ) pt.x, ( float ) pt.y, lr.w * scale, lr.h * scale};
}

bool flux_host_menuflyvisible(FluxStore *store, XentNodeId node) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	return fly && fly->menu && flux_menu_visible(fly->menu);
}

void flux_host_menuflydismiss(FluxStore *store, XentNodeId node) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	if (fly && fly->menu && flux_menu_visible(fly->menu)) flux_menu_dismiss(fly->menu);
}

void flux_host_menuflyshowat(
  FluxStore *store, XentNodeId node, HWND anchor_hwnd, XentNodeId anchor_node, FluxPlacement def_place, bool keyboard
) {
	FluxHostMenuFlyState *fly = menu_fly_data(store, node);
	if (!fly || !menu_fly_ensure(fly) || flux_menu_visible(fly->menu)) return;
	menu_fill(fly, fly->menu, fly->node);
	XentNodeId target = anchor_node != XENT_NODE_INVALID ? anchor_node : (fly->parent ? fly->parent : fly->node);
	FluxRect   anchor = hwnd_screen_anchor(anchor_hwnd, fly->window, fly->ctx, fly->store, target);
	flux_menu_setrtl(fly->menu, xent_resolved_dir(fly->ctx, target) == XENT_DIRECTION_RTL);
	flux_menu_bind(fly->menu, fly->store, fly->parent != XENT_NODE_INVALID ? fly->parent : target);
	flux_menu_showinput(
	  fly->menu, anchor, flux_menu_placement(fly->menu, def_place),
	  keyboard ? FLUX_MENU_INPUT_KEYBOARD : FLUX_MENU_INPUT_MOUSE
	);
}

bool flux_host_flyoutvisible(FluxStore *store, XentNodeId node) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	return fly && fly->popup && flux_popup_visible(fly->popup);
}

void flux_host_flyoutdismiss(FluxStore *store, XentNodeId node) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (fly) host_flyout_close(fly);
}

void flux_host_flyoutshowat(FluxStore *store, XentNodeId node, HWND anchor_hwnd, XentNodeId anchor_node) {
	FluxHostFlyoutState *fly = host_flyout_data(store, node);
	if (!fly || !fly->enabled || !fly->popup || flux_popup_visible(fly->popup)) return;
	host_flyout_apply_config(fly);
	host_flyout_measure(fly);
	XentNodeId by_id  = resolve_target_by_id(fly->ctx, fly->store, fly->node, fly->target_id);
	XentNodeId target = by_id != XENT_NODE_INVALID       ? by_id
	                  : anchor_node != XENT_NODE_INVALID ? anchor_node
	                                                     : host_flyout_target(fly);
	HWND       hwnd   = by_id != XENT_NODE_INVALID ? NULL : anchor_hwnd;
	FluxRect   anchor = hwnd_screen_anchor(hwnd, fly->window, fly->ctx, fly->store, target);
	overlay_stage_route(fly->store, fly->node, 0);
	overlay_scrim_show(
	  fly->ctx, fly->store, fly->window, fly->overlay_parent, &fly->scrim, fly->overlay_mode == XTK_LIGHT_DISMISS_ON
	);
	flux_popup_setrtl(fly->popup, xent_resolved_dir(fly->ctx, target) == XENT_DIRECTION_RTL);
	if (fly->input) flux_popup_sethost(fly->popup, fly->input, fly->parent != XENT_NODE_INVALID ? fly->parent : target);
	flux_popup_show(fly->popup, anchor, flux_placement_fromxtk(fly->placement));
	bool transient
	  = fly->show_mode == XTK_FLYOUT_SHOW_TRANSIENT || fly->show_mode == XTK_FLYOUT_SHOW_TRANSIENT_DISMISS_ON_MOVE_AWAY;
	if (!transient && fly->input) flux_input_focuswithin(fly->input, fly->card, true);
	overlay_stage_route(fly->store, fly->node, 1);
	overlay_route(
	  fly->store, fly->node, XTK_EVENT_OPEN, (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_BOOL, .u.b = true}
	);
}
