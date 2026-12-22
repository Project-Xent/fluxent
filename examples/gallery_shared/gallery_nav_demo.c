#include "gallery_model.h"

char const *const    kNavDemoModes [GALLERY_NAV_DEMO_MODES]     = {"LeftCompact", "LeftMinimal", "Top", "Left", "Auto"};
XtkNavPaneMode const kNavDemoPaneModes [GALLERY_NAV_DEMO_MODES] = {
  XTK_NAV_PANE_LEFT_COMPACT,
  XTK_NAV_PANE_LEFT_MINIMAL,
  XTK_NAV_PANE_TOP,
  XTK_NAV_PANE_LEFT,
  XTK_NAV_PANE_AUTO,
};

XtkNavItemDesc const kNavDemoItems [GALLERY_NAV_DEMO_ITEMS] = {
  {.kind = XTK_NAV_HEADER, .label = "Tools"},
  {.kind = XTK_NAV_ITEM, .icon = "Home", .label = "Home"},
  {.kind = XTK_NAV_ITEM, .icon = "Folder", .label = "Documents", .unrealized = true},
  {.kind         = XTK_NAV_ITEM,
   .icon        = "Favorite",
   .label       = "Favorites",
   .has_badge   = true,
   .badge_mode  = XTK_BADGE_NUMBER,
   .badge_value = 3},
  {.kind = XTK_NAV_FOOTER_HEADER, .label = "Info"},
  {.kind = XTK_NAV_FOOTER, .icon = "Help", .label = "Help", .has_badge = true, .badge_mode = XTK_BADGE_DOT},
};

static XtkNavItemDesc const kNavDemoLazyItems [GALLERY_NAV_DEMO_ITEMS_LAZY] = {
  {.kind = XTK_NAV_HEADER, .label = "Tools"},
  {.kind = XTK_NAV_ITEM, .icon = "Home", .label = "Home"},
  {.kind = XTK_NAV_ITEM, .icon = "Folder", .label = "Documents"},
  {.kind = XTK_NAV_CHILD, .icon = "Document", .label = "Specs"},
  {.kind = XTK_NAV_CHILD, .icon = "Edit", .label = "Drafts"},
  {.kind         = XTK_NAV_ITEM,
   .icon        = "Favorite",
   .label       = "Favorites",
   .has_badge   = true,
   .badge_mode  = XTK_BADGE_NUMBER,
   .badge_value = 3},
  {.kind = XTK_NAV_FOOTER_HEADER, .label = "Info"},
  {.kind = XTK_NAV_FOOTER, .icon = "Help", .label = "Help", .has_badge = true, .badge_mode = XTK_BADGE_DOT},
};

int gallery_nav_demo_items(bool lazy_loaded, bool lazy_expanded, XtkNavItemDesc out [GALLERY_NAV_DEMO_ITEMS_LAZY]) {
	int                   n   = lazy_loaded ? GALLERY_NAV_DEMO_ITEMS_LAZY : GALLERY_NAV_DEMO_ITEMS;
	XtkNavItemDesc const *src = lazy_loaded ? kNavDemoLazyItems : kNavDemoItems;
	for (int i = 0; i < n; i++) out [i] = src [i];
	out [2].expanded = lazy_expanded;
	return n;
}

char const *const kNavDemoSuggestions [2] = {"Documents", "Favorites"};

char const       *gallery_nav_demo_title(int selected, bool lazy_loaded) {
	if (selected == XTK_NAV_SETTINGS) return "Settings";
	int                   n   = lazy_loaded ? GALLERY_NAV_DEMO_ITEMS_LAZY : GALLERY_NAV_DEMO_ITEMS;
	XtkNavItemDesc const *src = lazy_loaded ? kNavDemoLazyItems : kNavDemoItems;
	if (selected >= 0 && selected < n) return src [selected].label;
	return "None";
}
