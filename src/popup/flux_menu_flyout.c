#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include "flux_menu_internal.h"

#define FLUX_MENU_WHEEL_STEP    48.0f
#define FLUX_MENU_SHOW_DELAY_MS 400
#include "controls/flux_control_uia.h"
#include "render/flux_render_snap.h"
#include "popup/flux_popup_tree.h"
#include "a11y/flux_uia_ids.h"
#include "store/flux_node_rec.h"
#include "controls/flux_module.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_init_container.h"
#include "runtime/flux_str.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <windows.h>

static FluxMenu *live_menus;
static uint64_t  next_lifetime = 1;

static void      menu_live_add(FluxMenu *m) {
	m->lifetime = next_lifetime++;
	if (next_lifetime == 0) next_lifetime = 1;
	m->live_next = live_menus;
	live_menus   = m;
}

static void menu_live_remove(FluxMenu *m) {
	FluxMenu **link = &live_menus;
	while (*link && *link != m) link = &(*link)->live_next;
	if (*link) *link = m->live_next;
}

static bool menu_is_live(FluxMenu *m, uint64_t lifetime) {
	for (FluxMenu *it = live_menus; it; it = it->live_next)
		if (it == m) return it->lifetime == lifetime;
	return false;
}

void flux_menu_invalidate(FluxMenu *m) {
	if (!m) return;
	HWND hwnd = flux_popup_hwnd(m->popup);
	if (hwnd) InvalidateRect(hwnd, NULL, FALSE);
}

FluxMenu *flux_menu_root(FluxMenu *m) {
	while (m && m->parent) m = m->parent;
	return m;
}

void flux_menu_refreshleaf(FluxMenu *root) {
	FluxMenu *leaf = root;
	while (leaf && leaf->open_submenu && flux_popup_visible(leaf->open_submenu->popup)) leaf = leaf->open_submenu;
	if (root) flux_window_setmenu(root->owner, leaf);
}

int flux_menu_firstenabled(FluxMenu const *m) {
	for (int i = 0; i < m->item_count; i++)
		if (m->items [i].type != FLUX_MENU_ITEM_SEPARATOR && m->items [i].enabled) return i;
	return -1;
}

int flux_menu_lastenabled(FluxMenu const *m) {
	for (int i = m->item_count - 1; i >= 0; i--)
		if (m->items [i].type != FLUX_MENU_ITEM_SEPARATOR && m->items [i].enabled) return i;
	return -1;
}

int flux_menu_findnext(FluxMenu const *m, int from, int dir) {
	if (m->item_count == 0) return -1;
	int idx = from;
	for (int attempt = 0; attempt < m->item_count; attempt++) {
		idx += dir;
		if (idx < 0) idx = m->item_count - 1;
		if (idx >= m->item_count) idx = 0;
		if (m->items [idx].type != FLUX_MENU_ITEM_SEPARATOR && m->items [idx].enabled) return idx;
	}
	return -1;
}

static void menu_announce(FluxMenu *m, bool open) {
	if (!m || m->announced == open || !m->store) return;
	m->announced = open;
	flux_uia_note(m->store, m->presenter, -1, open ? FLUX_UIA_EVT_MENU_OPENED : FLUX_UIA_EVT_MENU_CLOSED);
}

void flux_menu_focusrow(FluxMenu *m, int index, bool keyboard) {
	if (index < 0) return;
	m->keyboard_index = index;
	if (m->input && index < m->row_count) flux_input_setfocus(m->input, m->rows [index].node, !keyboard);
	flux_menu_invalidate(m);
}

static void menu_restore_focus(FluxMenu *m) {
	XentNodeId focused = flux_input_focus(m->input);
	if (focused == XENT_NODE_INVALID || xent_node_parent(m->ctx, focused) != m->body) return;
	if (m->parent) {
		flux_menu_focusrow(m->parent, m->parent_item_index, !m->return_focus_suppressed);
		return;
	}
	FluxNodeRec *target = flux_store_find(m->store, m->return_focus);
	flux_input_setfocus(m->input, target ? m->return_focus : XENT_NODE_INVALID, m->return_focus_suppressed);
}

static void menu_forget_open(FluxMenu *m) {
	if (m->due_submenu < 0) return;
	KillTimer(flux_popup_hwnd(m->popup), ( UINT_PTR ) &m->due_submenu);
	m->due_submenu = -1;
}

static void menu_forget_close(FluxMenu *m) {
	if (!m->close_due) return;
	KillTimer(flux_popup_hwnd(m->popup), ( UINT_PTR ) &m->close_due);
	m->close_due = false;
}

static void menu_forget_submenu(FluxMenu *m) {
	menu_forget_open(m);
	menu_forget_close(m);
}

bool flux_menu_close(FluxMenu *m, bool fire_cb) {
	if (!m || m->dismissing) return false;
	bool was_open = flux_popup_visible(m->popup) || m->announced;
	m->dismissing = true;
	if (fire_cb && was_open && !m->parent && m->lifecycle_cb) {
		uint64_t lifetime = m->lifetime;
		bool     allowed  = m->lifecycle_cb(m->lifecycle_ctx, XTK_EVENT_CLOSING);
		if (!menu_is_live(m, lifetime)) return true;
		if (!allowed) {
			m->dismissing = false;
			return false;
		}
	}
	flux_menu_cancelactivation(m);
	menu_forget_submenu(m);
	flux_menu_closesub(m);
	menu_restore_focus(m);
	m->hiding = true;
	flux_popup_dismiss(m->popup);
	m->hiding = false;
	menu_announce(m, false);

	m->hovered_index      = -1;
	m->keyboard_index     = -1;
	m->open_submenu_index = -1;

	if (m->parent && m->parent->open_submenu == m) {
		m->parent->open_submenu       = NULL;
		m->parent->open_submenu_index = -1;
		flux_menu_invalidate(m->parent);
	}

	FluxMenu *parent_before = m->parent;
	if (parent_before) flux_menu_refreshleaf(flux_menu_root(parent_before));
	else if (m->owner && flux_window_menu(m->owner) == m) flux_window_setmenu(m->owner, NULL);
	m->parent            = NULL;
	m->parent_item_index = -1;
	m->dismissing        = false;

	if (fire_cb && m->dismiss_cb) m->dismiss_cb(m->dismiss_ctx);
	if (fire_cb && was_open && !parent_before && m->lifecycle_cb) m->lifecycle_cb(m->lifecycle_ctx, XTK_EVENT_CLOSED);
	return true;
}

static void CALLBACK menu_open_proc(HWND hwnd, UINT msg, UINT_PTR id, DWORD now);
static void CALLBACK menu_close_proc(HWND hwnd, UINT msg, UINT_PTR id, DWORD now);

static UINT          menu_show_delay(void) {
	DWORD delay = 0;
	return SystemParametersInfoW(SPI_GETMENUSHOWDELAY, 0, &delay, 0) ? delay : FLUX_MENU_SHOW_DELAY_MS;
}

static void menu_open_later(FluxMenu *m, int idx) {
	menu_forget_open(m);
	if (SetTimer(flux_popup_hwnd(m->popup), ( UINT_PTR ) &m->due_submenu, menu_show_delay(), menu_open_proc))
		m->due_submenu = idx;
}

static void menu_close_later(FluxMenu *m) {
	if (!m->open_submenu || m->close_due) return;
	m->close_due
	  = SetTimer(flux_popup_hwnd(m->popup), ( UINT_PTR ) &m->close_due, menu_show_delay(), menu_close_proc) != 0;
}

static bool menu_under_cursor(FluxMenu const *m) {
	POINT p;
	HWND  hwnd = GetCursorPos(&p) ? WindowFromPoint(p) : NULL;
	for (; hwnd && m; m = m->open_submenu)
		if (flux_popup_hwnd(m->popup) == hwnd) return true;
	return false;
}

static void CALLBACK menu_open_proc(HWND hwnd, UINT msg, UINT_PTR id, DWORD now) {
	( void ) hwnd;
	( void ) msg;
	( void ) now;
	FluxMenu *m   = CONTAINING_RECORD(( int * ) id, FluxMenu, due_submenu);
	int       idx = m->due_submenu;
	menu_forget_open(m);
	flux_menu_opensub(m, idx, false);
}

static void CALLBACK menu_close_proc(HWND hwnd, UINT msg, UINT_PTR id, DWORD now) {
	( void ) hwnd;
	( void ) msg;
	( void ) now;
	FluxMenu *m = CONTAINING_RECORD(( bool * ) id, FluxMenu, close_due);
	menu_forget_close(m);
	if (!menu_under_cursor(m->open_submenu)) flux_menu_closesub(m);
}

void flux_menu_closesub(FluxMenu *m) {
	if (!m || !m->open_submenu) return;
	menu_forget_close(m);
	FluxMenu *child       = m->open_submenu;
	m->open_submenu       = NULL;
	m->open_submenu_index = -1;
	flux_menu_close(child, false);
	flux_menu_invalidate(m);
}

static bool menu_focus_open_submenu(FluxMenu *m, StoredItem *it, bool focus_first) {
	if (m->open_submenu != it->submenu || !flux_popup_visible(it->submenu->popup)) return false;
	if (!focus_first) return true;

	it->submenu->hovered_index = -1;
	flux_menu_focusrow(it->submenu, flux_menu_firstenabled(it->submenu), true);
	flux_menu_refreshleaf(flux_menu_root(m));
	return true;
}

static void menu_inherit_child_context(FluxMenu *parent, FluxMenu *child, int idx) {
	child->parent            = parent;
	child->parent_item_index = idx;
	child->theme             = parent->theme;
	child->text              = parent->text;
	child->pad_top           = parent->pad_top > 0.0f ? parent->pad_top : FLUX_MENU_ITEM_PAD_TOP_NARROW;
	child->pad_bot           = parent->pad_bot > 0.0f ? parent->pad_bot : FLUX_MENU_ITEM_PAD_BOT_NARROW;
	child->scroll_y          = 0.0f;
}

static bool menu_nodes_build(FluxMenu *m, FluxStore *store);
static void menu_rows_sync(FluxMenu *m);

static void menu_body_layout(FluxMenu *m, float width, float height, float inset) {
	XentPoint origin = {inset, inset + FLUX_MENU_PRESENTER_PAD_TOP};
	if (m->viewport == XENT_NODE_INVALID) {
		xent_setpos(m->ctx, m->body, origin);
		xent_setsize(m->ctx, m->body, (XentSize) {width, height});
		return;
	}
	xent_setpos(m->ctx, m->viewport, origin);
	xent_setsize(m->ctx, m->viewport, (XentSize) {width, height});
	xent_setpos(m->ctx, m->body, (XentPoint) {0.0f, 0.0f});
	xent_setsize(m->ctx, m->body, (XentSize) {width, height + m->scroll_max});
}

static void menu_rows_layout(FluxMenu *m) {
	if (!m->presenter) return;
	float inset  = flux_menu_bodyinset(m);
	float cw     = m->total_w - 2.0f * inset;
	float ch     = flux_menu_viewheight(m);
	float offset = m->viewport ? 0.0f : m->scroll_y;
	for (int i = 0; i < m->row_count; i++) {
		XentNodeId node = m->rows [i].node;
		xent_setpos(m->ctx, node, (XentPoint) {0.0f, m->items [i].y - offset});
		xent_setsize(m->ctx, node, (XentSize) {cw, m->items [i].h});
	}
	menu_body_layout(m, cw, fmaxf(0.0f, ch), inset);
	xent_setpos(m->ctx, m->shift, (XentPoint) {0.0f, 0.0f});
	xent_setsize(m->ctx, m->shift, (XentSize) {m->total_w, m->total_h});
	xent_setpos(m->ctx, m->presenter, (XentPoint) {0.0f, 0.0f});
	xent_setsize(m->ctx, m->presenter, (XentSize) {m->total_w, m->total_h});
	xent_layout(m->ctx, m->presenter, m->total_w, m->total_h);
}

static void menu_prepare_child_popup(FluxMenu *parent, FluxMenu *child, int idx) {
	if (!child->presenter && parent->store) menu_nodes_build(child, parent->store);
	flux_menu_measure(child);
	flux_popup_setsize(child->popup, child->total_w, child->total_h);
	menu_rows_sync(child);
	menu_rows_layout(child);
	if (child->input && idx < parent->row_count)
		flux_popup_sethost(child->popup, child->input, parent->rows [idx].node);
}

static FluxRect menu_submenu_anchor(FluxMenu *m, StoredItem const *it) {
	FluxDpi dpi         = flux_window_dpi(m->owner);
	float   scale       = dpi.dpi_x / FLUX_DPI_BASE;
	HWND    parent_hwnd = flux_popup_hwnd(m->popup);
	RECT    wr          = {0};
	GetWindowRect(parent_hwnd, &wr);

	float ir_x_dip = FLUX_MENU_PRESENTER_BORDER + FLUX_MENU_ITEM_MARGIN_H;
	float ir_y_dip
	  = FLUX_MENU_PRESENTER_BORDER + FLUX_MENU_PRESENTER_PAD_TOP + it->y + FLUX_MENU_ITEM_MARGIN_V - m->scroll_y;
	float ir_h_dip = it->h - 2.0f * FLUX_MENU_ITEM_MARGIN_V;
	float ir_w_dip = m->total_w - 2.0f * FLUX_MENU_PRESENTER_BORDER - 2.0f * FLUX_MENU_ITEM_MARGIN_H;

	return (FluxRect) {
	  .x = ( float ) wr.left + ir_x_dip * scale,
	  .y = ( float ) wr.top + ir_y_dip * scale,
	  .w = ir_w_dip * scale,
	  .h = ir_h_dip * scale,
	};
}

static void menu_open_child_popup(FluxMenu *m, FluxMenu *child, StoredItem const *it, bool focus_first) {
	FluxRect anchor           = menu_submenu_anchor(m, it);

	m->open_submenu           = child;
	m->open_submenu_index     = ( int ) (it - m->items);
	child->hovered_index      = -1;
	child->open_submenu_index = -1;
	child->keyboard_index     = -1;
	FluxNodeRec *anchor_row
	  = it - m->items < m->row_count ? flux_store_find(m->store, m->rows [it - m->items].node) : NULL;
	child->return_focus_suppressed = !anchor_row || !anchor_row->state.focused || anchor_row->state.suppress_focus;

	flux_popup_setrtl(child->popup, flux_popup_rtl(m->popup));
	flux_popup_show(child->popup, anchor, FLUX_PLACEMENT_RIGHT);
	flux_menu_focusrow(child, flux_menu_firstenabled(child), focus_first);
	flux_menu_invalidate(m);
	flux_menu_invalidate(child);
	flux_menu_refreshleaf(flux_menu_root(m));
}

void flux_menu_opensub(FluxMenu *m, int idx, bool focus_first) {
	if (!m || idx < 0 || idx >= m->item_count) return;
	StoredItem *it = &m->items [idx];
	if (it->type != FLUX_MENU_ITEM_SUBMENU || !it->submenu || !it->enabled) return;
	menu_forget_submenu(m);
	if (menu_focus_open_submenu(m, it, focus_first)) return;

	flux_menu_closesub(m);

	FluxMenu *child = it->submenu;
	menu_inherit_child_context(m, child, idx);
	flux_menu_measure(m);
	menu_prepare_child_popup(m, child, idx);
	menu_open_child_popup(m, child, it, focus_first);
}

static void menu_sync_row_checked(FluxMenu *m, int idx) {
	if (m->ctx && idx >= 0 && idx < m->row_count)
		xent_sem_setchecked(m->ctx, m->rows [idx].node, m->items [idx].checked ? 1u : 0u);
}

static void uncheck_radio_group(FluxMenu *m, char const *group, StoredItem const *except) {
	char const *g = group ? group : "";
	for (int i = 0; i < m->item_count; i++) {
		StoredItem *it = &m->items [i];
		if (it == except) continue;
		if (it->type == FLUX_MENU_ITEM_SUBMENU && it->submenu) uncheck_radio_group(it->submenu, group, except);
		char const *ig = it->radio_group ? it->radio_group : "";
		if (it->type == FLUX_MENU_ITEM_RADIO && strcmp(ig, g) == 0) {
			it->checked = false;
			menu_sync_row_checked(m, i);
		}
	}
}

static void menu_check_item(FluxMenu *m, int idx) {
	StoredItem *it = &m->items [idx];
	if (it->type == FLUX_MENU_ITEM_TOGGLE) {
		it->checked = !it->checked;
		menu_sync_row_checked(m, idx);
	}
	if (it->type == FLUX_MENU_ITEM_RADIO && !it->checked) {
		FluxMenu *root = m;
		while (root->parent) root = root->parent;
		uncheck_radio_group(root, it->radio_group, it);
		it->checked = true;
		menu_sync_row_checked(m, idx);
	}
}

void flux_menu_activateitem(FluxMenu *m, int idx) {
	if (!m || idx < 0 || idx >= m->item_count) return;
	StoredItem *it = &m->items [idx];
	if (it->type == FLUX_MENU_ITEM_SEPARATOR || !it->enabled) return;

	if (it->type == FLUX_MENU_ITEM_SUBMENU && it->submenu) {
		m->keyboard_index = idx;
		m->hovered_index  = -1;
		flux_menu_opensub(m, idx, true);
		return;
	}

	if (idx < m->row_count) flux_uia_note(m->store, m->rows [idx].node, -1, FLUX_UIA_EVT_INVOKED);
	menu_check_item(m, idx);

	uint64_t lifetime         = m->lifetime;
	void     (*click)(void *) = it->on_click;
	void    *click_ctx        = it->on_click_ctx;
	if (click) click(click_ctx);
	if (menu_is_live(m, lifetime)) flux_menu_dismissall(m);
}

static void menu_set_hovered(FluxMenu *m, int idx) {
	if (idx == m->hovered_index) return;
	m->hovered_index = idx;
	flux_menu_invalidate(m);
}

static void menu_row_hover(void *ctx, bool hovered) {
	MenuRow const *r = ( MenuRow const * ) ctx;
	FluxMenu      *m = r->menu;
	if (!hovered) {
		if (m->hovered_index == r->index) menu_set_hovered(m, -1);
		menu_forget_open(m);
		if (!m->parent && m->open_submenu_index == r->index) menu_close_later(m);
		return;
	}
	menu_set_hovered(m, r->index);
	if (m->parent) menu_forget_close(m->parent);
	if (m->open_submenu_index == r->index) {
		menu_forget_close(m);
		return;
	}
	StoredItem *it = &m->items [r->index];
	if (it->type == FLUX_MENU_ITEM_SUBMENU && it->submenu && it->enabled) menu_open_later(m, r->index);
	else menu_close_later(m);
}

static void menu_row_click(void *ctx) {
	MenuRow const    *r  = ( MenuRow const * ) ctx;
	StoredItem const *it = &r->menu->items [r->index];
	if (it->type == FLUX_MENU_ITEM_SUBMENU && it->submenu) flux_menu_opensub(r->menu, r->index, false);
	else flux_menu_activateitem(r->menu, r->index);
}

static void menu_row_blur(void *ctx) {
	MenuRow const *r = ctx;
	flux_menu_cancelactivation(r->menu);
	flux_menu_invalidate(r->menu);
}

static FluxScrollState *menu_viewport_data(FluxMenu const *m) {
	if (m->viewport == XENT_NODE_INVALID) return NULL;
	FluxNodeRec *nd = flux_store_find(m->store, m->viewport);
	return nd ? nd->component_data : NULL;
}

static void menu_reveal_row(FluxMenu *m, StoredItem const *it) {
	FluxScrollState *scroll = menu_viewport_data(m);
	float            offset = scroll ? scroll->scroll_y : m->scroll_y;
	float            top    = fminf(offset, it->y);
	float            next   = fminf(m->scroll_max, fmaxf(top, it->y + it->h - flux_menu_viewheight(m)));
	if (next == offset) return;
	if (scroll) {
		scroll->scroll_y = next;
		flux_scroll_offsetchanged(scroll);
		return;
	}
	m->scroll_y = next;
	menu_rows_layout(m);
}

static void menu_row_focus(void *ctx) {
	MenuRow const    *r  = ctx;
	FluxMenu         *m  = r->menu;
	StoredItem const *it = &m->items [r->index];
	m->keyboard_index    = r->index;
	menu_reveal_row(m, it);
	flux_menu_invalidate(m);
	HWND owner = flux_window_hwnd(m->owner);
	if (owner) InvalidateRect(owner, NULL, FALSE);
}

static MenuRow const *menu_row_of(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	return nd && nd->component_type == FLUX_CONTROL_MENU_ROW ? ( MenuRow const * ) nd->component_data : NULL;
}

static int menu_uia_expand(FluxStore *store, XentNodeId node) {
	MenuRow const *r = menu_row_of(store, node);
	return r && r->menu->open_submenu_index == r->index && r->menu->open_submenu ? 1 : 0;
}

char const *flux_menu_rowaccesskey(FluxStore *store, XentNodeId node) {
	MenuRow const *row = menu_row_of(store, node);
	return row ? row->menu->items [row->index].access_key : NULL;
}

bool flux_menu_rowaccessinvoke(FluxStore *store, XentNodeId node) {
	MenuRow const *row = menu_row_of(store, node);
	if (!row) return false;
	flux_menu_focusrow(row->menu, row->index, true);
	flux_menu_activateitem(row->menu, row->index);
	return true;
}

static void menu_uia_toggle(FluxStore *store, XentNodeId node) {
	MenuRow const *r = menu_row_of(store, node);
	if (!r) return;
	if (menu_uia_expand(store, node)) flux_menu_closesub(r->menu);
	else flux_menu_opensub(r->menu, r->index, true);
}

static bool menu_uia_setinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level) {
	( void ) level;
	MenuRow const *r = menu_row_of(store, node);
	if (!r) return false;
	*size = 0;
	for (int i = 0; i < r->menu->item_count; i++) {
		if (r->menu->items [i].type == FLUX_MENU_ITEM_SEPARATOR) continue;
		*size += 1;
		if (i == r->index) *pos = *size;
	}
	return true;
}

static FluxUiaHooks const menu_uia_hidden         = {.role = FLUX_UIA_HIDDEN};
static FluxUiaHooks const breadcrumb_flyout_uia   = {.role = FLUX_UIA_PANE, .klass = L"Flyout"};
static FluxUiaHooks const breadcrumb_repeater_uia = {.role = FLUX_UIA_GROUP, .klass = L""};
static FluxUiaHooks const breadcrumb_row_uia      = {
  .role     = FLUX_UIA_BUTTON,
  .patterns = FLUX_UIA_P_INVOKE,
  .klass    = L"BreadcrumbBarItem",
  .lctype   = L"breadcrumb bar item",
  .setinfo  = menu_uia_setinfo};
static FluxUiaHooks const menu_uia_item
  = {.role = FLUX_UIA_MENUITEM, .patterns = FLUX_UIA_P_INVOKE, .klass = L"MenuFlyoutItem", .setinfo = menu_uia_setinfo};
static FluxUiaHooks const menu_uia_check = {
  .role     = FLUX_UIA_MENUITEM,
  .patterns = FLUX_UIA_P_TOGGLE,
  .klass    = L"ToggleMenuFlyoutItem",
  .setinfo  = menu_uia_setinfo};
static FluxUiaHooks const menu_uia_radio = {
  .role     = FLUX_UIA_MENUITEM,
  .patterns = FLUX_UIA_P_TOGGLE,
  .klass    = L"RadioMenuFlyoutItem",
  .setinfo  = menu_uia_setinfo};
static FluxUiaHooks const menu_uia_sub = {
  .role          = FLUX_UIA_MENUITEM,
  .patterns      = FLUX_UIA_P_EXPAND,
  .expand        = menu_uia_expand,
  .toggle_expand = menu_uia_toggle,
  .klass         = L"MenuFlyoutSubItem",
  .setinfo       = menu_uia_setinfo};

static FluxUiaHooks const *menu_row_uia(FluxMenuItemType type) {
	switch (type) {
	case FLUX_MENU_ITEM_SEPARATOR : return &menu_uia_hidden;
	case FLUX_MENU_ITEM_TOGGLE    : return &menu_uia_check;
	case FLUX_MENU_ITEM_RADIO     : return &menu_uia_radio;
	case FLUX_MENU_ITEM_SUBMENU   : return &menu_uia_sub;
	default                       : return &menu_uia_item;
	}
}

static XentNodeId menu_part(FluxMenu *m, XentNodeId parent, FluxControlType type) {
	XentNodeId   n  = flux_factory_createnode(m->ctx, m->store, parent, type);
	FluxNodeRec *nd = n ? flux_store_find(m->store, n) : NULL;
	if (!nd) return XENT_NODE_INVALID;
	xent_setproto(m->ctx, n, XENT_PROTOCOL_ABSOLUTE);
	if (type == FLUX_CONTROL_CONTAINER) nd->uia = &menu_uia_hidden;
	return n;
}

static void menu_scroll_changed(void *ctx) {
	FluxMenu *m      = ctx;
	m->hovered_index = -1;
	flux_menu_invalidate(m);
}

static XentNodeId menu_create_body(FluxMenu *m) {
	if (m->shift == XENT_NODE_INVALID) return XENT_NODE_INVALID;
	if (!m->breadcrumb) return menu_part(m, m->shift, FLUX_CONTROL_CONTAINER);
	m->viewport     = flux_scroll_init(&(FluxContainerDesc) {m->ctx, m->store, m->shift});
	FluxNodeRec *nd = flux_store_find(m->store, m->viewport);
	if (!nd) return XENT_NODE_INVALID;
	nd->uia = &menu_uia_hidden;
	xent_setproto(m->ctx, m->viewport, XENT_PROTOCOL_ABSOLUTE);
	FluxScrollState *scroll       = nd->component_data;
	scroll->h_vis                 = FLUX_SCROLL_NEVER;
	scroll->on_offset_changed     = menu_scroll_changed;
	scroll->on_offset_changed_ctx = m;
	return menu_part(m, m->viewport, FLUX_CONTROL_CONTAINER);
}

static bool menu_drop_incomplete_tree(FluxMenu *m) {
	if (m->presenter != XENT_NODE_INVALID) xent_node_destroy(m->ctx, m->presenter);
	m->presenter = m->shift = m->viewport = m->body = XENT_NODE_INVALID;
	return false;
}

static bool menu_nodes_build(FluxMenu *m, FluxStore *store) {
	flux_controls_use(&flux_ctrl_menupresenter);
	flux_controls_use(&flux_ctrl_menurow);
	m->store          = store;
	m->ctx            = flux_store_ctx(store);
	m->input          = flux_store_input(store);
	m->presenter      = menu_part(m, XENT_NODE_INVALID, FLUX_CONTROL_MENU_PRESENTER);
	m->shift          = m->presenter ? menu_part(m, m->presenter, FLUX_CONTROL_CONTAINER) : XENT_NODE_INVALID;
	m->body           = menu_create_body(m);
	FluxNodeRec *root = m->presenter ? flux_store_find(store, m->presenter) : NULL;
	FluxNodeRec *body = m->body ? flux_store_find(store, m->body) : NULL;
	if (!root || !body) return menu_drop_incomplete_tree(m);
	root->component_data = m;
	if (m->breadcrumb) {
		root->uia = &breadcrumb_flyout_uia;
		body->uia = &breadcrumb_repeater_uia;
		xent_sem_setlabel(m->ctx, m->presenter, "EllipsisFlyout");
		xent_sem_setlabel(m->ctx, m->body, "EllipsisItemsRepeater");
	}
	root->focus_passive       = true;
	body->render_clip_subtree = m->viewport == XENT_NODE_INVALID;
	return flux_popup_setcontent(m->popup, m->ctx, store, m->presenter) || menu_drop_incomplete_tree(m);
}

static void menu_rows_clear(FluxMenu *m) {
	for (int i = 0; i < m->row_count; i++) xent_node_destroy(m->ctx, m->rows [i].node);
	m->row_count = 0;
}

static void menu_row_wire(FluxMenu *m, int i, XentNodeId n, FluxNodeRec *nd) {
	StoredItem const *it  = &m->items [i];
	MenuRow          *row = &m->rows [i];
	*row                  = (MenuRow) {.menu = m, .node = n, .index = i};
	nd->component_data    = row;
	nd->uia               = m->breadcrumb ? &breadcrumb_row_uia : menu_row_uia(it->type);
	nd->behavior          = (FluxNodeBehavior) {0};
	xent_setfocusable(m->ctx, n, it->enabled);
	xent_sem_setlabel(m->ctx, n, it->label);
	xent_sem_setenabled(m->ctx, n, it->enabled);
	xent_sem_setchecked(m->ctx, n, it->checked ? 1u : 0u);
	if (it->type == FLUX_MENU_ITEM_SEPARATOR) return;
	nd->behavior.on_click             = menu_row_click;
	nd->behavior.on_click_ctx         = row;
	nd->behavior.on_hover_changed     = menu_row_hover;
	nd->behavior.on_hover_changed_ctx = row;
	nd->behavior.on_focus             = menu_row_focus;
	nd->behavior.on_focus_ctx         = row;
	nd->behavior.on_blur              = menu_row_blur;
	nd->behavior.on_blur_ctx          = row;
}

static bool menu_row_make(FluxMenu *m, int i) {
	XentNodeId   n  = flux_factory_createnode(m->ctx, m->store, m->body, FLUX_CONTROL_MENU_ROW);
	FluxNodeRec *nd = n ? flux_store_find(m->store, n) : NULL;
	if (!nd) return false;
	xent_settabindex(m->ctx, n, -1);
	menu_row_wire(m, i, n, nd);
	return true;
}

static bool menu_rows_reserve(FluxMenu *m) {
	if (m->item_count <= m->row_capacity) return true;
	if (( size_t ) m->item_count > SIZE_MAX / sizeof(*m->rows)) return false;
	MenuRow *rows = realloc(m->rows, ( size_t ) m->item_count * sizeof(*rows));
	if (!rows) return false;
	m->rows         = rows;
	m->row_capacity = m->item_count;
	return true;
}

static void menu_rows_sync(FluxMenu *m) {
	if (!m->body) return;
	menu_rows_clear(m);
	if (!menu_rows_reserve(m)) return;
	for (int i = 0; i < m->item_count && menu_row_make(m, i); i++) m->row_count = i + 1;
}

static void menu_rows_update(FluxMenu *m) {
	if (!m->body) return;
	while (m->row_count > m->item_count) xent_node_destroy(m->ctx, m->rows [--m->row_count].node);
	if (!menu_rows_reserve(m)) {
		menu_rows_clear(m);
		return;
	}
	for (int i = 0; i < m->row_count; i++) {
		XentNodeId   n  = m->rows [i].node;
		FluxNodeRec *nd = flux_store_find(m->store, n);
		if (nd) menu_row_wire(m, i, n, nd);
	}
	for (int i = m->row_count; i < m->item_count && menu_row_make(m, i); i++) m->row_count = i + 1;
}

void flux_snap_menupresenter(FluxSnapCtx const *ctx) {
	FluxMenu               *m     = ( FluxMenu * ) ctx->data;
	FluxPopupMenuTransition tr    = flux_popup_menutransition(m->popup, m->total_h);
	FluxNodeRec            *shift = flux_store_find(m->store, m->shift);
	FluxNodeRec            *body  = flux_store_find(m->store, m->body);
	if (shift) shift->render_translate_y = tr.clip_translate_y;
	if (body) body->render_translate_y = tr.content_translate_y - tr.clip_translate_y;
	if (body) body->clips_children = tr.clip_translate_y == 0.0f && body->render_translate_y == 0.0f;
	ctx->snap->u.part = (FluxPartSnap) {m, -1};
}

void flux_snap_menurow(FluxSnapCtx const *ctx) {
	MenuRow const *r  = ( MenuRow const * ) ctx->data;
	ctx->snap->u.part = (FluxPartSnap) {r ? r->menu : NULL, r ? r->index : -1};
}

bool flux_menu_wheel(FluxStore *store, XentNodeId node, float delta, float *remaining) {
	( void ) remaining;
	FluxNodeRec *nd = flux_store_find(store, node);
	FluxMenu    *m  = nd ? ( FluxMenu * ) nd->component_data : NULL;
	if (!m || m->viewport != XENT_NODE_INVALID || m->scroll_max <= 0.0f) return false;
	float next = m->scroll_y - delta * FLUX_MENU_WHEEL_STEP;
	next       = next < 0.0f ? 0.0f : (next > m->scroll_max ? m->scroll_max : next);
	if (next == m->scroll_y) return true;
	m->scroll_y      = next;
	m->hovered_index = -1;
	if (m->open_submenu_index >= 0) flux_menu_closesub(m);
	menu_rows_layout(m);
	flux_menu_invalidate(m);
	return true;
}

void flux_menu_bind(FluxMenu *m, FluxStore *store, XentNodeId host) {
	if (!m || !store) return;
	if (!m->presenter && !menu_nodes_build(m, store)) return;
	m->host = host;
	if (m->input) flux_popup_sethost(m->popup, m->input, host);
}

void flux_menu_resolvetheme(FluxMenu const *m, FluxThemeColors const **out_theme, bool *out_is_dark) {
	if (m->theme.manager) {
		*out_theme         = flux_theme_colors(m->theme.manager);
		FluxThemeMode mode = flux_theme_mode(m->theme.manager);
		*out_is_dark       = (mode == FLUX_THEME_DARK) || (mode == FLUX_THEME_SYSTEM && flux_theme_systemdark());
	}
	else {
		*out_theme   = m->theme.colors;
		*out_is_dark = m->theme.is_dark;
	}
}

static bool menu_popup_closing(void *ctx) {
	FluxMenu *m = ( FluxMenu * ) ctx;
	if (m->hiding) return true;
	flux_menu_close(m, true);
	return false;
}

FluxMenu *flux_menu_create(FluxWindow *owner) {
	if (!owner) return NULL;

	FluxMenu *m = ( FluxMenu * ) calloc(1, sizeof(*m));
	if (!m) return NULL;

	m->owner = owner;
	m->popup = flux_popup_create(owner);
	if (!m->popup) {
		free(m);
		return NULL;
	}

	flux_popup_setdismissoutside(m->popup, true);
	flux_popup_onclosing(m->popup, menu_popup_closing, m);

	m->hovered_index      = -1;
	m->keyboard_index     = -1;
	m->open_submenu_index = -1;
	m->due_submenu        = -1;
	m->parent_item_index  = -1;
	menu_live_add(m);
	return m;
}

static void menu_unlink(FluxMenu *m) {
	if (m->open_submenu) {
		m->open_submenu->parent            = NULL;
		m->open_submenu->parent_item_index = -1;
		m->open_submenu                    = NULL;
	}
	if (m->parent && m->parent->open_submenu == m) {
		m->parent->open_submenu       = NULL;
		m->parent->open_submenu_index = -1;
	}
}

static void menu_free_item(StoredItem *item) {
	free(item->label);
	free(item->icon_glyph);
	free(item->accelerator_text);
	free(item->access_key);
	free(item->radio_group);
}

void flux_menu_destroy(FluxMenu *m) {
	if (!m) return;
	menu_live_remove(m);
	FluxMenu *active = m->owner ? flux_window_menu(m->owner) : NULL;
	if (active && flux_menu_root(active) == m) flux_window_setmenu(m->owner, NULL);
	menu_forget_submenu(m);
	menu_unlink(m);
	for (int i = 0; i < m->item_count; i++) menu_free_item(&m->items [i]);
	if (m->popup) flux_popup_destroy(m->popup);
	if (m->presenter) xent_node_destroy(m->ctx, m->presenter);
	free(m->items);
	free(m->rows);
	free(m);
}

void flux_menu_settheme(FluxMenu *m, FluxThemeColors const *theme, bool is_dark) {
	if (!m) return;
	m->theme.colors  = theme;
	m->theme.is_dark = is_dark;
	m->theme.manager = NULL;
}

void flux_menu_setthememanager(FluxMenu *m, FluxTheme *tm) {
	if (!m) return;
	m->theme.manager = tm;
	if (tm) {
		m->theme.colors  = NULL;
		m->theme.is_dark = false;
	}
}

void flux_menu_settext(FluxMenu *m, FluxText *tr) {
	if (m) m->text = tr;
}

void flux_menu_setminh(FluxMenu *m, float height) {
	if (m) m->min_item_height = height > 0.0f ? height : 0.0f;
}

void flux_menu_setanim(FluxMenu *m, FluxPopupAnimStyle style) {
	if (m && m->popup) flux_popup_setanim(m->popup, style);
}

void flux_menu_setplacement(FluxMenu *m, FluxPlacement placement, bool has_placement) {
	if (!m) return;
	m->preferred_placement     = placement;
	m->has_preferred_placement = has_placement;
}

FluxPlacement flux_menu_placement(FluxMenu const *m, FluxPlacement fallback) {
	return m && m->has_preferred_placement ? m->preferred_placement : fallback;
}

void flux_menu_setshowmode(FluxMenu *m, uint32_t show_mode) {
	if (!m) return;
	m->transient
	  = show_mode == XTK_FLYOUT_SHOW_TRANSIENT || show_mode == XTK_FLYOUT_SHOW_TRANSIENT_DISMISS_ON_MOVE_AWAY;
	if (m->popup) flux_popup_setmoveawaydismiss(m->popup, show_mode == XTK_FLYOUT_SHOW_TRANSIENT_DISMISS_ON_MOVE_AWAY);
}

void flux_menu_onlifecycle(FluxMenu *m, FluxMenuLifecycleFn cb, void *ctx) {
	if (!m) return;
	m->lifecycle_cb  = cb;
	m->lifecycle_ctx = ctx;
}

static bool menu_reserve_item(FluxMenu *m) {
	if (m->item_count == INT_MAX) return false;
	if (m->item_count < m->item_capacity) return true;
	int capacity = m->item_capacity > INT_MAX / 2 ? INT_MAX : m->item_capacity * 2;
	if (capacity == 0) capacity = 8;
	if (( size_t ) capacity > SIZE_MAX / sizeof(*m->items)) return false;
	StoredItem *items = realloc(m->items, ( size_t ) capacity * sizeof(*items));
	if (!items) return false;
	m->items         = items;
	m->item_capacity = capacity;
	return true;
}

int flux_menu_additem(FluxMenu *m, FluxMenuItemDef const *def) {
	if (!m || !def || !menu_reserve_item(m)) return -1;

	int         idx = m->item_count;
	StoredItem *it  = &m->items [idx];
	memset(it, 0, sizeof(*it));

	it->type             = def->type;
	it->label            = flux_str_dup(def->label);
	it->icon_glyph       = flux_str_dup(def->icon_glyph);
	it->accelerator_text = flux_str_dup(def->accelerator_text);
	it->radio_group      = flux_str_dup(def->radio_group);
	it->access_key       = flux_str_dup(def->access_key);
	it->enabled          = def->enabled;
	it->checked          = def->checked;
	it->on_click         = def->on_click;
	it->on_click_ctx     = def->on_click_ctx;
	it->submenu          = def->submenu;
	if (m->breadcrumb && def->label && !it->label) {
		menu_free_item(it);
		return -1;
	}
	m->item_count++;
	return idx;
}

int flux_menu_addsep(FluxMenu *m) {
	if (!m || !menu_reserve_item(m)) return -1;
	int         idx = m->item_count++;
	StoredItem *it  = &m->items [idx];
	memset(it, 0, sizeof(*it));
	it->type    = FLUX_MENU_ITEM_SEPARATOR;
	it->enabled = false;
	return idx;
}

void flux_menu_clear(FluxMenu *m) {
	if (!m) return;
	flux_menu_cancelactivation(m);
	menu_forget_submenu(m);
	flux_menu_closesub(m);
	for (int i = 0; i < m->item_count; i++) {
		menu_free_item(&m->items [i]);
		memset(&m->items [i], 0, sizeof(StoredItem));
	}
	m->item_count         = 0;
	m->hovered_index      = -1;
	m->keyboard_index     = -1;
	m->open_submenu_index = -1;
}

typedef struct HeldItems {
	StoredItem *items;
	int         count;
} HeldItems;

static int menu_index_now(FluxMenu const *m, HeldItems const *held, int index) {
	if (index < 0 || index >= held->count || !held->items [index].on_click_ctx) return -1;
	for (int i = 0; i < m->item_count; i++)
		if (m->items [i].on_click_ctx == held->items [index].on_click_ctx) return m->items [i].enabled ? i : -1;
	return -1;
}

static void menu_keep_submenu(FluxMenu *m, int index) {
	FluxMenu *child = m->open_submenu;
	if (!child) return;
	bool same                = index >= 0 && m->items [index].submenu == child;
	child->parent_item_index = same ? index : flux_menu_firstenabled(m);
	m->open_submenu_index    = same ? index : -1;
	if (!same) {
		flux_menu_closesub(m);
		return;
	}
	if (child->input && index < m->row_count) flux_popup_sethost(child->popup, child->input, m->rows [index].node);
	flux_popup_setanchor(child->popup, menu_submenu_anchor(m, &m->items [index]), FLUX_PLACEMENT_RIGHT);
}

static void menu_keep_focus(FluxMenu *m, bool focused, bool keyboard, int was, int index) {
	if (!focused) {
		m->keyboard_index = index;
		return;
	}
	if (index == was) return;
	m->keyboard_index = -1;
	flux_menu_focusrow(m, index >= 0 ? index : flux_menu_firstenabled(m), keyboard);
}

void flux_menu_beginitems(FluxMenu *m) {
	if (!m) return;
	if (!flux_popup_visible(m->popup)) {
		flux_menu_clear(m);
		return;
	}
	m->refilling     = true;
	m->held_items    = m->items;
	m->held_count    = m->item_count;
	m->items         = NULL;
	m->item_count    = 0;
	m->item_capacity = 0;
}

void flux_menu_enditems(FluxMenu *m) {
	if (!m || !m->refilling) return;
	HeldItems held     = {m->held_items, m->held_count};
	m->refilling       = false;
	m->held_items      = NULL;
	m->held_count      = 0;

	int          was   = m->keyboard_index;
	int          key   = menu_index_now(m, &held, was);
	int          open  = menu_index_now(m, &held, m->open_submenu_index);
	int          due   = menu_index_now(m, &held, m->due_submenu);
	XentNodeId   row   = m->input && was >= 0 && was < m->row_count ? m->rows [was].node : XENT_NODE_INVALID;
	bool         focus = row != XENT_NODE_INVALID && flux_input_focus(m->input) == row;
	FluxNodeRec *nd    = focus ? flux_store_find(m->store, row) : NULL;
	bool         shown = nd && !nd->state.suppress_focus;
	for (int i = 0; i < held.count; i++) menu_free_item(&held.items [i]);
	free(held.items);

	if (key != was) flux_menu_cancelactivation(m);
	if (due < 0) menu_forget_open(m);
	else m->due_submenu = due;
	int  hover   = m->hovered_index;
	bool hovered = hover >= 0 && hover < m->item_count && m->items [hover].type != FLUX_MENU_ITEM_SEPARATOR;
	if (!hovered) m->hovered_index = -1;
	flux_menu_measure(m);
	flux_popup_setsize(m->popup, m->total_w, m->total_h);
	menu_rows_update(m);
	menu_rows_layout(m);
	menu_keep_submenu(m, open);
	menu_keep_focus(m, focus, shown, was, key);
	flux_menu_invalidate(m);
}

int  flux_menu_nitem(FluxMenu const *m) { return m ? m->item_count : 0; }

void flux_menu_show(FluxMenu *m, FluxRect anchor, FluxPlacement placement) {
	flux_menu_showinput(m, anchor, placement, FLUX_MENU_INPUT_MOUSE);
}

void flux_menu_showinput(FluxMenu *m, FluxRect anchor, FluxPlacement placement, FluxMenuInputKind input_kind) {
	if (!m) return;
	flux_menu_cancelactivation(m);
	if (m->input && !flux_popup_visible(m->popup)) {
		m->return_focus = flux_input_focus(m->input);
		if (m->return_focus == XENT_NODE_INVALID && xent_focusable(m->ctx, m->host)) m->return_focus = m->host;
		FluxNodeRec *nd            = flux_store_find(m->store, m->return_focus);
		m->return_focus_suppressed = !nd || !nd->state.focused || nd->state.suppress_focus;
	}

	if (input_kind == FLUX_MENU_INPUT_TOUCH) {
		m->pad_top = FLUX_MENU_ITEM_PAD_TOP_TOUCH;
		m->pad_bot = FLUX_MENU_ITEM_PAD_BOT_TOUCH;
	}
	else {
		m->pad_top = FLUX_MENU_ITEM_PAD_TOP_NARROW;
		m->pad_bot = FLUX_MENU_ITEM_PAD_BOT_NARROW;
	}

	m->scroll_y             = 0.0f;
	FluxScrollState *scroll = menu_viewport_data(m);
	if (scroll) {
		scroll->scroll_y = 0.0f;
		flux_scroll_offsetchanged(scroll);
	}
	flux_menu_measure(m);
	flux_popup_setsize(m->popup, m->total_w, m->total_h);
	menu_rows_sync(m);
	if (m->breadcrumb && m->row_count != m->item_count) {
		menu_rows_clear(m);
		return;
	}
	menu_rows_layout(m);

	m->hovered_index  = -1;
	m->keyboard_index = -1;
	flux_menu_closesub(m);

	if (!m->parent && m->lifecycle_cb) m->lifecycle_cb(m->lifecycle_ctx, XTK_EVENT_OPENING);
	flux_popup_show(m->popup, anchor, placement);
	if (!m->parent) menu_announce(m, true);
	if (!m->transient || input_kind == FLUX_MENU_INPUT_KEYBOARD)
		flux_menu_focusrow(m, flux_menu_firstenabled(m), input_kind == FLUX_MENU_INPUT_KEYBOARD);
	flux_menu_refreshleaf(flux_menu_root(m));
	if (!m->parent && m->lifecycle_cb) m->lifecycle_cb(m->lifecycle_ctx, XTK_EVENT_OPENED);
}

bool flux_menu_dismiss(FluxMenu *m) { return flux_menu_close(m, true); }

void flux_menu_setrtl(FluxMenu *m, bool rtl) {
	if (m) flux_popup_setrtl(m->popup, rtl);
}

bool flux_menu_dismissall(FluxMenu *m) { return flux_menu_close(flux_menu_root(m), true); }

bool flux_menu_visible(FluxMenu const *m) { return m ? flux_popup_visible(m->popup) : false; }

void flux_menu_ondismiss(FluxMenu *m, FluxPopupDismissFn cb, void *ctx) {
	if (!m) return;
	m->dismiss_cb  = cb;
	m->dismiss_ctx = ctx;
}

FluxMenu *flux_menu_submenu(FluxMenu *m) { return m ? m->open_submenu : NULL; }

FluxMenu *flux_menu_parent(FluxMenu *m) { return m ? m->parent : NULL; }

int       flux_menu_parentidx(FluxMenu *m) { return m ? m->parent_item_index : -1; }

FluxMenu *flux_menu_active(FluxWindow *owner) { return flux_window_menu(owner); }
