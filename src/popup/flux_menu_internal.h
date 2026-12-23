#ifndef FLUX_MENU_INTERNAL_H
#define FLUX_MENU_INTERNAL_H

#include <cd2d.h>

#include "fluxent/flux_gfx.h"
#include "fluxent/flux_menu.h"
#include "fluxent/flux_node_store.h"

#define BREADCRUMB_FLYOUT_MARGIN_H 5.0f
#define BREADCRUMB_FLYOUT_MARGIN_V 3.0f
#define BREADCRUMB_FLYOUT_PAD_TOP  7.0f
#define BREADCRUMB_FLYOUT_PAD_BOT  9.0f

typedef struct StoredItem {
	FluxMenuItemType type;
	char            *label;
	char            *icon_glyph;
	char            *accelerator_text;
	char            *radio_group;
	char            *access_key;
	bool             enabled;
	bool             checked;
	void             (*on_click)(void *);
	void            *on_click_ctx;
	FluxMenu        *submenu;
	float            y;
	float            h;
} StoredItem;

typedef struct MenuRow {
	struct FluxMenu *menu;
	XentNodeId       node;
	int              index;
} MenuRow;

typedef struct ThemeRef {
	FluxThemeColors const *colors;
	FluxTheme             *manager;
	bool                   is_dark;
} ThemeRef;

struct FluxMenu {
	struct FluxMenu    *live_next;
	uint64_t            lifetime;
	FluxPopup          *popup;
	FluxWindow         *owner;
	FluxText           *text;
	ThemeRef            theme;
	FluxStore          *store;
	XentCtx            *ctx;
	struct FluxInput   *input;
	XentNodeId          host;
	XentNodeId          return_focus;
	bool                return_focus_suppressed;
	XentNodeId          presenter;
	XentNodeId          shift;
	XentNodeId          viewport;
	XentNodeId          body;
	MenuRow            *rows;
	int                 row_count;
	int                 row_capacity;

	StoredItem         *items;
	int                 item_count;
	int                 item_capacity;
	StoredItem         *held_items;
	int                 held_count;
	bool                refilling;

	bool                has_icons;
	bool                has_toggles;
	bool                has_accels;
	bool                has_submenus;
	bool                breadcrumb;

	float               col_placeholder;
	float               col_label_w;
	float               col_accel_w;

	float               total_w;
	float               total_h;
	float               pad_top;
	float               pad_bot;
	float               min_item_height;

	float               scroll_y;
	float               scroll_max;

	int                 hovered_index;
	int                 keyboard_index;
	bool                keyboard_pressed;
	int                 open_submenu_index;
	int                 due_submenu;
	bool                close_due;

	struct FluxMenu    *parent;
	struct FluxMenu    *open_submenu;
	int                 parent_item_index;

	FluxPopupDismissFn  dismiss_cb;
	void               *dismiss_ctx;
	FluxMenuLifecycleFn lifecycle_cb;
	void               *lifecycle_ctx;
	FluxPlacement       preferred_placement;
	bool                has_preferred_placement;
	bool                transient;
	bool                dismissing;
	bool                hiding;
	bool                announced;
};

void        flux_menu_resolvetheme(FluxMenu const *m, FluxThemeColors const **out_theme, bool *out_is_dark);

void        flux_menu_measure(FluxMenu *m);
float       flux_menu_bodyinset(FluxMenu const *m);
float       flux_menu_viewheight(FluxMenu const *m);

void        flux_menu_invalidate(FluxMenu *m);

FluxMenu   *flux_menu_root(FluxMenu *m);

void        flux_menu_refreshleaf(FluxMenu *root);

int         flux_menu_firstenabled(FluxMenu const *m);

int         flux_menu_lastenabled(FluxMenu const *m);

int         flux_menu_findnext(FluxMenu const *m, int from, int dir);

void        flux_menu_focusrow(FluxMenu *m, int index, bool keyboard);

void        flux_menu_cancelactivation(FluxMenu *m);

bool        flux_menu_keyevent(FluxMenu *m, FluxKey key, bool down);

bool        flux_menu_close(FluxMenu *m, bool fire_cb);

void        flux_menu_closesub(FluxMenu *m);

void        flux_menu_opensub(FluxMenu *m, int idx, bool focus_first);


void        flux_menu_activateitem(FluxMenu *m, int idx);

char const *flux_menu_rowaccesskey(FluxStore *store, XentNodeId node);
bool        flux_menu_rowaccessinvoke(FluxStore *store, XentNodeId node);

#endif
