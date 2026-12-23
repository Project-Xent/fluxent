#ifndef FLUX_INIT_NAV_H
#define FLUX_INIT_NAV_H

#include "fluxent/fluxent.h"
#include "controls/state/flux_component_state.h"
#include "store/flux_node_rec.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct FluxNavViewDesc {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  parent;
	FluxWindow *window;
	FluxText   *text;
	FluxTheme  *theme;
	FluxInput  *input;
	float       width;
	float       height;
	int         mode;
	int         pane;
	bool        adaptive;
	bool        window_title_bar;
	char const *app_title;
	void        (*on_selection_changed)(void *ctx, int index);
	void       *userdata;
	XentNodeId *out_content;
} FluxNavViewDesc;

XentNodeId flux_nav_init(FluxNavViewDesc const *info);
uint32_t   flux_nav_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd);

bool       flux_nav_setchrome(FluxStore *store, XentNodeId nav, uint32_t flags, char const *app_title);

bool       flux_nav_resetitems(FluxStore *store, XentNodeId nav, uint32_t capacity);

int        flux_nav_additem(FluxStore *store, XentNodeId nav, char const *icon_name, char const *label);

int        flux_nav_addfooter(FluxStore *store, XentNodeId nav, char const *icon_name, char const *label);

void       flux_nav_select(FluxStore *store, XentNodeId nav, int index);

void       flux_nav_setselected(FluxStore *store, XentNodeId nav, int index);

void       flux_nav_setpanemode(FluxStore *store, XentNodeId nav, int pane_mode);

XentNodeId flux_nav_contentnode(FluxStore *store, XentNodeId nav);

int        flux_nav_addseparator(FluxStore *store, XentNodeId nav);

int        flux_nav_addheader(FluxStore *store, XentNodeId nav, char const *label);
int        flux_nav_addfooterheader(FluxStore *store, XentNodeId nav, char const *label);

int  flux_nav_addchild(FluxStore *store, XentNodeId nav, int parent_index, char const *icon_name, char const *label);
void flux_nav_setitemmeta(
  FluxStore *store, XentNodeId nav, int index, bool unrealized, bool expanded, bool has_badge, uint8_t badge_mode,
  int32_t badge_value, char const *badge_icon
);
void flux_nav_finishload(FluxStore *store, XentNodeId nav);
void flux_nav_setshowpanetoggle(FluxStore *store, XentNodeId nav, bool show);
void flux_nav_setopenpanelength(FluxStore *store, XentNodeId nav, float length);
void flux_nav_setcompactpanelength(FluxStore *store, XentNodeId nav, float length);
void flux_nav_setcompactthreshold(FluxStore *store, XentNodeId nav, float width);
void flux_nav_setexpandedthreshold(FluxStore *store, XentNodeId nav, float width);
void flux_nav_setfollowfocus(FluxStore *store, XentNodeId nav, bool enabled);

typedef struct FluxTabViewDesc {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  parent;
	FluxWindow *window;
	FluxText   *text;
	FluxInput  *input;
	int         width_mode;
	int         close_overlay;
	bool        disable_reorder;
	void        (*on_selection_changed)(void *ctx, int index);
	void       *selection_ctx;
	bool        (*on_close_requested)(void *ctx, int index);
	void       *close_requested_ctx;
	void        (*on_tab_closed)(void *ctx, int index);
	void       *tab_closed_ctx;
	void        (*on_add_tab)(void *ctx);
	void       *add_tab_ctx;
} FluxTabViewDesc;

XentNodeId flux_tabs_init(FluxTabViewDesc const *info);

int        flux_tabs_addtab(
  FluxStore *store, XentNodeId tabview, char const *icon_name, char const *label, XentNodeId *out_content
);

bool flux_tabs_setitems(FluxStore *store, XentNodeId tabview, char const *const *pairs, int count);
bool flux_tabs_mountitems(
  FluxStore *store, XentNodeId tabview, char const *const *pairs, int count, int selected, bool add_visible
);

XentNodeId flux_tabs_contentnode(FluxStore *store, XentNodeId tabview);

bool       flux_tabs_accelerator(FluxStore *store, XentNodeId tabview, FluxKey key);
void       flux_tabs_synclayout(FluxStore *store, XentNodeId tabview);

void       flux_tabs_select(FluxStore *store, XentNodeId tabview, int index);

void       flux_tabs_setaddvisible(FluxStore *store, XentNodeId tabview, bool visible);
void       flux_tabs_setwidthmode(FluxStore *store, XentNodeId tabview, int mode);
void       flux_tabs_setcloseoverlay(FluxStore *store, XentNodeId tabview, int overlay);
void       flux_tabs_setclosable(FluxStore *store, XentNodeId tabview, uint8_t const *not_closable, uint32_t count);
void       flux_tabs_setcanreorder(FluxStore *store, XentNodeId tabview, bool can_reorder);

typedef struct FluxTitleBarDesc {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  parent;
	FluxWindow *window;
	char const *title;
	char const *subtitle;
	char const *icon;
	bool        show_back;
	bool        back_disabled;
	bool        show_pane_toggle;
	bool        integrate_window;
	void        (*on_back)(void *ctx);
	void       *back_ctx;
	void        (*on_pane_toggle)(void *ctx);
	void       *pane_toggle_ctx;
} FluxTitleBarDesc;

XentNodeId flux_titlebar_init(FluxTitleBarDesc const *info);

void       flux_titlebar_sync(XentCtx *ctx, XentNodeId node, struct FluxNodeRec *nd);
uint32_t   flux_titlebar_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, struct FluxNodeRec *nd);

void       flux_titlebar_settitle(FluxStore *store, XentNodeId id, char const *title, char const *subtitle);

void       flux_titlebar_setback(FluxStore *store, XentNodeId id, bool show, bool disabled);

void       flux_titlebar_settoggle(FluxStore *store, XentNodeId id, bool show);

void       flux_titlebar_seticon(FluxStore *store, XentNodeId id, char const *icon);
void       flux_titlebar_seticonimage(FluxStore *store, XentNodeId id, char const *path);
void       flux_titlebar_setwindowintegration(FluxStore *store, XentNodeId id, bool integrate);

typedef struct FluxMenuBarDesc {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  parent;
	FluxWindow *window;
	FluxText   *text;
	FluxTheme  *theme;
} FluxMenuBarDesc;

XentNodeId flux_menubar_init(FluxMenuBarDesc const *info);
XentNodeId flux_menubar_contentnode(FluxStore *store, XentNodeId bar);

FluxMenu  *flux_menubar_addmenu(FluxStore *store, XentNodeId bar, char const *title);
void       flux_menubar_clearmenus(FluxStore *store, XentNodeId bar);
void       flux_menubar_dropmenu(FluxStore *store, XentNodeId bar, FluxMenu *menu);
bool flux_menubar_addmenuref(FluxStore *store, XentNodeId bar, char const *title, FluxMenu *flyout, XentNodeId source);
char const *flux_menubar_itemaccesskey(FluxStore *store, XentNodeId node);
XentNodeId  flux_cmdbar_accesssource(FluxStore *store, XentNodeId node);

typedef struct FluxBreadcrumbBarDesc {
	XentCtx           *ctx;
	FluxStore         *store;
	XentNodeId         parent;
	FluxWindow        *window;
	FluxText          *text;
	FluxTheme         *theme;
	FluxInput         *input;
	char const *const *items;
	int                item_count;
	bool               disabled;
	void               (*on_item_clicked)(void *ctx, int index);
	void              *userdata;
} FluxBreadcrumbBarDesc;

XentNodeId flux_breadcrumb_init(FluxBreadcrumbBarDesc const *info);

void       flux_breadcrumb_setitems(FluxStore *store, XentNodeId bar, char const *const *items, int count);

void       flux_breadcrumb_setdisabled(FluxStore *store, XentNodeId bar, bool disabled);

void       flux_breadcrumb_sync(XentCtx *ctx, XentNodeId bar, struct FluxNodeRec *nd);

typedef struct FluxSelectorBarDesc {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  parent;
	FluxInput  *input;
	FluxWindow *window;
	int         item_count;
	int         selected;
	void        (*on_select)(void *ctx, int index);
	void       *userdata;
} FluxSelectorBarDesc;

XentNodeId flux_selector_init(FluxSelectorBarDesc const *info);

void       flux_selector_setitem(
  FluxStore *store, XentNodeId bar, int i, char const *text, uint32_t icon_glyph, bool disabled
);

void flux_selector_setitems(FluxStore *store, XentNodeId bar, XtkSelectorItem const *items, int count, int selected);

void flux_selector_setselected(FluxStore *store, XentNodeId bar, int index);

static bool inline flux_nav_slotstretch(uint32_t slot) {
	return slot == XTK_NAV_SLOT_SEARCH
	    || (slot >= XTK_NAV_SLOT_PAGE_HEADER && slot != XTK_SETTINGS_SLOT_HEADER_CONTENT);
}

typedef struct FluxSegmentedDesc {
	XentCtx    *ctx;
	FluxStore  *store;
	XentNodeId  parent;
	FluxInput  *input;
	FluxWindow *window;
} FluxSegmentedDesc;

XentNodeId flux_segmented_init(FluxSegmentedDesc const *info);
void       flux_segmented_retarget(FluxStore *store, XentNodeId node);
void flux_segmented_setitems(FluxStore *store, XentNodeId node, XtkSegmentedItem const *items, int count, int selected);
void flux_segmented_setselected(FluxStore *store, XentNodeId node, int index);
bool flux_segmented_setselranges(FluxStore *store, XentNodeId node, void const *data, uint32_t len);
XtkSelRange const *flux_segmented_selranges(FluxStore *store, XentNodeId node, uint32_t *out_count);
void               flux_segmented_setselmode(FluxStore *store, XentNodeId node, XtkListSelMode mode);
void               flux_segmented_setstyle(FluxStore *store, XentNodeId node, XtkSegmentedStyle style);
void               flux_segmented_setvertical(FluxStore *store, XentNodeId node, bool vertical);
void               flux_segmented_setenabled(FluxStore *store, XentNodeId node, bool enabled);

typedef struct FluxPagerDesc {
	XentCtx                     *ctx;
	FluxStore                   *store;
	XentNodeId                   parent;
	int                          count;
	int                          selected;
	int                          display_mode;
	int                          first_button;
	int                          prev_button;
	int                          next_button;
	int                          last_button;
	char const                  *prefix;
	char const                  *suffix;
	bool                         hide_ends;
	struct FluxControlEnv const *env;
	void                         (*on_select)(void *ctx, int index);
	void                        *userdata;
} FluxPagerDesc;

XentNodeId flux_pager_init(FluxPagerDesc const *info);
void       flux_pager_sync(XentNodeId node, struct FluxNodeRec *nd);
int        flux_pager_focus(struct FluxPagerState const *d, int *page);

void       flux_pager_configure(FluxStore *store, XentNodeId id, int count, int selected, int display_mode);
void       flux_pager_setends(FluxStore *store, XentNodeId id, bool hide);

void       flux_pager_setselected(FluxStore *store, XentNodeId id, int index);

void       flux_pager_setbuttons(FluxStore *store, XentNodeId id, int first, int prev, int next, int last);
void       flux_pager_settext(FluxStore *store, XentNodeId id, char const *prefix, char const *suffix);

typedef struct FluxPipsPagerDesc {
	XentCtx   *ctx;
	FluxStore *store;
	XentNodeId parent;
	bool       vertical;
	void       (*on_select)(void *ctx, int index);
	void      *userdata;
} FluxPipsPagerDesc;

XentNodeId flux_pips_init(FluxPipsPagerDesc const *info);

void flux_pips_configure(FluxStore *store, XentNodeId pips, int count, int selected, int max_visible, int nav_vis);
void flux_pips_setvertical(FluxStore *store, XentNodeId pips, bool vertical);
void flux_pips_setcount(FluxStore *store, XentNodeId pips, int count);
void flux_pips_setselected(FluxStore *store, XentNodeId pips, int selected);
void flux_pips_setmaxvisible(FluxStore *store, XentNodeId pips, int max_visible);
void flux_pips_setnavvisibility(FluxStore *store, XentNodeId pips, int nav_vis);
void flux_pips_setprevvisibility(FluxStore *store, XentNodeId pips, int prev_vis);
void flux_pips_setnextvisibility(FluxStore *store, XentNodeId pips, int next_vis);
void flux_pips_setwrap(FluxStore *store, XentNodeId pips, int wrap);

#endif
