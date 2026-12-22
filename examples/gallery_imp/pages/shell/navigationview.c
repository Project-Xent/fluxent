#include "app.h"

enum
{
	DEMO_HEADER_TEXT,
	DEMO_HEADER_ROW,
	DEMO_FRAME,
	DEMO_STATUS_TEXT,
};

static bool        nav_lazy_built;

static bool        nav_demo_top(Model const *m) { return kNavDemoPaneModes [m->nav_demo_mode] == XTK_NAV_PANE_TOP; }

static char const *nav_demo_header_text(Model const *m) { return nav_demo_top(m) ? "Menu" : ""; }

static char const *nav_display_name(int mode) {
	if (mode == XTK_NAV_DISPLAY_EXPANDED) return "Expanded";
	if (mode == XTK_NAV_DISPLAY_COMPACT) return "Compact";
	return "Minimal";
}

static char const *nav_demo_selection(GalleryApp *g) {
	return gallery_fmt(g, "Selected: %s", gallery_nav_demo_title(g->model.nav_demo_sel, g->model.nav_demo_lazy_loaded));
}

static char const *nav_demo_status(GalleryApp *g) {
	Model const *m = &g->model;
	return gallery_fmt(
	  g, "DisplayMode: %s | Pane events: %d | BackStack: %d | ForwardStack: %d", nav_display_name(m->nav_demo_display),
	  m->nav_demo_pane_evts, xtk_framestack_backdepth(&m->nav_frame), xtk_framestack_forwarddepth(&m->nav_frame)
	);
}

static void nav_demo_reload_lazy(GalleryApp *g, XtkCtrl view) {
	XtkTxn txn;
	if (!xtk_txn_begin(&g->scene, &txn)) return;
	XtkNavItemDesc items [GALLERY_NAV_DEMO_ITEMS_LAZY];
	int            n = gallery_nav_demo_items(g->model.nav_demo_lazy_loaded, g->model.nav_demo_lazy_expanded, items);
	xtk_txn_setnav(&txn, xtk_ref_existing(view), &(XtkNavDesc) {.items = items, .nitem = n});
	XtkBatchResult *res = xtk_txn_commit(&txn, NULL);
	if (res) xtk_batchresult_destroy(res);
	nav_lazy_built = g->model.nav_demo_lazy_loaded;
}

static void nav_demo_sync(GalleryApp *g) {
	Model const   *m      = &g->model;
	XtkCtrl        view   = g->live_control [MSG_NAV_DEMO];
	XtkChangeStamp change = {0};
	if (nav_lazy_built != m->nav_demo_lazy_loaded) nav_demo_reload_lazy(g, view);
	xtk_nav_setdisplay(&g->scene, view, kNavDemoPaneModes [m->nav_demo_mode], change);
	xtk_nav_setsettingsvisible(&g->scene, view, !m->nav_demo_hide, change);
	xtk_nav_setalwaysshowheader(&g->scene, view, !m->nav_demo_hide_header, change);
	xtk_nav_setshowtoggle(&g->scene, view, !m->nav_demo_hide_toggle, change);
	xtk_nav_setopenlen(&g->scene, view, m->nav_demo_narrow_pane ? 240.0f : 0.0f, change);
	xtk_nav_setfollowfocus(&g->scene, view, m->nav_demo_follow_focus, change);
	xtk_nav_setbackenabled(&g->scene, view, xtk_framestack_cangoback(&m->nav_frame), change);
	xtk_nav_setsel(&g->scene, view, m->nav_demo_sel, change);
	XtkFrameDesc fd = xtk_framestack_desc(&m->nav_frame);
	xtk_frame_settransition(&g->scene, g->live_extra [DEMO_FRAME], fd.transition, change);
	xtk_frame_setisback(&g->scene, g->live_extra [DEMO_FRAME], fd.is_back, change);
	xtk_frame_setpagekey(&g->scene, g->live_extra [DEMO_FRAME], fd.page_key, change);
	xtk_button_setenabled(
	  &g->scene, g->live_control [MSG_NAV_DEMO_FWD], xtk_framestack_cangoforward(&m->nav_frame), change
	);
	xtk_container_seth(&g->scene, g->live_extra [DEMO_HEADER_ROW], nav_demo_top(m) ? 48.0f : 0.0f, change);
	gallery_settext(g, g->live_extra [DEMO_HEADER_TEXT], nav_demo_header_text(m));
	gallery_settext(g, g->live_output [MSG_NAV_DEMO], nav_demo_selection(g));
	gallery_settext(g, g->live_extra [DEMO_STATUS_TEXT], nav_demo_status(g));
}

static XtkNodeRef nav_demo_slot(XtkTxn *txn, XtkNodeRef view, XtkNavSlot slot) {
	return xtk_ref_local(
	  xtk_navslot_create(txn, view, &(XtkNavSlotProps) {.set = XTK_NAVSLOT_SLOT_MASK, .slot = slot})
	);
}

static void nav_demo_pane_header(PageBuild *b, XtkNodeRef view) {
	XtkNodeRef parent = nav_demo_slot(b->txn, view, XTK_NAV_SLOT_HEADER);
	XtkLocalId row    = xtk_container_create(
	  b->txn, parent,
	  &(XtkContainerProps) {
		.set   = XTK_CONTAINER_H_MASK | XTK_CONTAINER_DIR_MASK | XTK_CONTAINER_ITEMS_MASK | XTK_CONTAINER_FITW_MASK,
		.h     = nav_demo_top(&b->app->model) ? 48.0f : 0.0f,
		.dir   = XTK_STACK_ROW,
		.items = XENT_FLEX_ALIGN_CENTER,
		.fitw  = true}
	);
	XtkLocalId text
	  = ui_text(b->txn, xtk_ref_local(row), nav_demo_header_text(&b->app->model), 14.0f, FLUX_FONT_REGULAR);
	page_keepx(b, DEMO_HEADER_TEXT, text);
	page_keepx(b, DEMO_HEADER_ROW, row);
}

static XtkLocalId
nav_demo_text(XtkTxn *txn, XtkNodeRef parent, char const *text, float size, uint32_t weight, XentInsets margin) {
	return xtk_text_create(
	  txn, parent,
	  &(XtkTextProps) {
		.set        = XTK_TEXT_TEXT_MASK
	                | XTK_TEXT_FONTSIZE_MASK
	                | XTK_TEXT_FONTWEIGHT_MASK
	                | XTK_TEXT_ML_MASK
	                | XTK_TEXT_MT_MASK
	                | XTK_TEXT_MR_MASK
	                | XTK_TEXT_MB_MASK,
		.text       = text,
		.fontsize   = size,
		.fontweight = weight,
		.ml         = margin.left,
		.mt         = margin.top,
		.mr         = margin.right,
		.mb         = margin.bottom}
	);
}

static void nav_demo_slots(PageBuild *b, XtkNodeRef view) {
	nav_demo_pane_header(b, view);
	XtkNodeRef footer = nav_demo_slot(b->txn, view, XTK_NAV_SLOT_FOOTER);
	nav_demo_text(b->txn, footer, "Pane footer", 12, FLUX_FONT_REGULAR, (XentInsets) {12, 4, 12, 4});
	XtkNodeRef search  = nav_demo_slot(b->txn, view, XTK_NAV_SLOT_SEARCH);
	XtkLocalId suggest = xtk_suggest_create(
	  b->txn, search,
	  &(XtkSuggestProps) {
		.set = XTK_SUGGEST_PLACEHOLDER_MASK | XTK_SUGGEST_ICON_MASK, .placeholder = "Find a page", .icon = "Search"}
	);
	xtk_txn_setitems(b->txn, xtk_ref_local(suggest), kNavDemoSuggestions, 2);
	XtkNodeRef header = nav_demo_slot(b->txn, view, XTK_NAV_SLOT_PAGE_HEADER);
	nav_demo_text(b->txn, header, "Page header", 28, FLUX_FONT_SEMI_BOLD, (XentInsets) {16, 8, 16, 0});
	XtkNodeRef overlay = nav_demo_slot(b->txn, view, XTK_NAV_SLOT_CONTENT_OVERLAY);
	nav_demo_text(b->txn, overlay, "Navigation preview", 12, FLUX_FONT_REGULAR, (XentInsets) {8, 6, 8, 6});
}

static bool nav_demo_preview(PageBuild *b, XtkNodeRef parent) {
	Model const   *m = &b->app->model;
	XtkNavItemDesc items [GALLERY_NAV_DEMO_ITEMS_LAZY];
	int            nitem = gallery_nav_demo_items(m->nav_demo_lazy_loaded, m->nav_demo_lazy_expanded, items);
	nav_lazy_built       = m->nav_demo_lazy_loaded;
	XtkLocalId nav       = xtk_nav_create(
	  b->txn, parent,
	  &(XtkNavProps) {
		.set                = XTK_NAV_H_MASK
	                        | XTK_NAV_SEL_MASK
	                        | XTK_NAV_DISPLAY_MASK
	                        | XTK_NAV_PANE_TITLE_MASK
	                        | XTK_NAV_SETTINGS_VISIBLE_MASK
	                        | XTK_NAV_ALWAYS_SHOW_HEADER_MASK
	                        | XTK_NAV_SHOWTOGGLE_MASK
	                        | XTK_NAV_OPENLEN_MASK
	                        | XTK_NAV_FOLLOWFOCUS_MASK
	                        | XTK_NAV_BACK_ENABLED_MASK,
		.h                  = 440.0f,
		.sel                = m->nav_demo_sel,
		.display            = kNavDemoPaneModes [m->nav_demo_mode],
		.pane_title         = "Navigation",
		.settings_visible   = !m->nav_demo_hide,
		.always_show_header = !m->nav_demo_hide_header,
		.showtoggle         = !m->nav_demo_hide_toggle,
		.openlen            = m->nav_demo_narrow_pane ? 240.0f : 0.0f,
		.followfocus        = m->nav_demo_follow_focus,
		.back_enabled       = xtk_framestack_cangoback(&m->nav_frame)}
	);
	XtkNodeRef view = xtk_ref_local(nav);
	if (!xtk_txn_setnav(b->txn, view, &(XtkNavDesc) {.items = items, .nitem = nitem})) return false;
	xtk_nav_onselect(b->txn, view, page_post, page_bind(b, MSG_NAV_DEMO));
	xtk_nav_onbackrequested(b->txn, view, page_post, page_bind(b, MSG_NAV_DEMO_BACK));
	xtk_nav_onexpand(b->txn, view, page_post, page_bind(b, MSG_NAV_DEMO_EXPAND));
	xtk_nav_onopening(b->txn, view, page_post, page_bind(b, MSG_NAV_DEMO_PANE_EVT));
	xtk_nav_onopened(b->txn, view, page_post, page_bind(b, MSG_NAV_DEMO_PANE_EVT));
	xtk_nav_onclosing(b->txn, view, page_post, page_bind(b, MSG_NAV_DEMO_PANE_EVT));
	xtk_nav_onclosed(b->txn, view, page_post, page_bind(b, MSG_NAV_DEMO_PANE_EVT));
	xtk_nav_ondisplaychanged(b->txn, view, page_post, page_bind(b, MSG_NAV_DEMO_DISPLAY));
	nav_demo_slots(b, view);
	XtkFrameDesc fd    = xtk_framestack_desc(&m->nav_frame);
	XtkLocalId   frame = xtk_frame_create(
	  b->txn, view,
	  &(XtkFrameProps) {
		.set  = XTK_FRAME_GROW_MASK | XTK_FRAME_TRANSITION_MASK | XTK_FRAME_IS_BACK_MASK | XTK_FRAME_PAGE_KEY_MASK,
		.grow = 1.0f,
		.transition = fd.transition,
		.is_back    = fd.is_back,
		.page_key   = fd.page_key}
	);
	page_keepx(b, DEMO_FRAME, frame);
	XtkLocalId body = xtk_container_create(
	  b->txn, xtk_ref_local(frame),
	  &(XtkContainerProps) {
		.set  = XTK_CONTAINER_DIR_MASK
	          | XTK_CONTAINER_GAP_MASK
	          | XTK_CONTAINER_FITH_MASK
	          | XTK_CONTAINER_PL_MASK
	          | XTK_CONTAINER_PT_MASK
	          | XTK_CONTAINER_PR_MASK
	          | XTK_CONTAINER_PB_MASK,
		.dir  = XTK_STACK_COLUMN,
		.gap  = 6.0f,
		.fith = true,
		.pl   = 16,
		.pt   = 12,
		.pr   = 16,
		.pb   = 12}
	);
	page_keepout(
	  b, MSG_NAV_DEMO, ui_text(b->txn, xtk_ref_local(body), nav_demo_selection(b->app), 14, FLUX_FONT_REGULAR)
	);
	page_keepx(
	  b, DEMO_STATUS_TEXT, ui_text(b->txn, xtk_ref_local(body), nav_demo_status(b->app), 12, FLUX_FONT_REGULAR)
	);
	page_keep(b, MSG_NAV_DEMO, nav);
	return true;
}

static void nav_demo_options(PageBuild *b, XtkNodeRef parent) {
	Model const *m     = &b->app->model;
	XtkNodeRef   row   = xtk_ref_local(ui_row(b->txn, parent, 12.0f, true));
	XtkLocalId   combo = xtk_combo_create(
	  b->txn, row,
	  &(XtkComboProps) {
		.set         = XTK_COMBO_PLACEHOLDER_MASK | XTK_COMBO_SEL_MASK,
		.placeholder = "Pane display mode",
		.sel         = m->nav_demo_mode}
	);
	xtk_txn_setitems(b->txn, xtk_ref_local(combo), kNavDemoModes, GALLERY_NAV_DEMO_MODES);
	xtk_combo_onselect(b->txn, xtk_ref_local(combo), page_post, page_bind(b, MSG_NAV_DEMO_MODE));
	XtkLocalId fwd = page_button(b, row, "Forward", MSG_NAV_DEMO_FWD, 0);
	ui_enable(b->txn, fwd, xtk_framestack_cangoforward(&m->nav_frame));
	page_keep(b, MSG_NAV_DEMO_FWD, fwd);
	page_checkbox(b, row, "Hide Settings", m->nav_demo_hide, MSG_NAV_DEMO_HIDE);
	page_button(b, row, "Select Settings", MSG_NAV_DEMO_PICK, 0);
	page_checkbox(b, row, "Hide page header outside Minimal", m->nav_demo_hide_header, MSG_NAV_DEMO_HIDE_HEADER);
	page_checkbox(b, row, "Hide pane toggle", m->nav_demo_hide_toggle, MSG_NAV_DEMO_HIDE_TOGGLE);
	page_checkbox(b, row, "OpenPaneLength 240", m->nav_demo_narrow_pane, MSG_NAV_DEMO_NARROW_PANE);
	page_checkbox(b, row, "SelectionFollowsFocus", m->nav_demo_follow_focus, MSG_NAV_DEMO_FOLLOW_FOCUS);
}

bool page_navigation_view_build(PageBuild *b) {
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(b, parent, "NavigationView", "Try the pane modes, Back, and the built-in Settings item.");
	nav_demo_options(b, parent);
	page_sync(b, nav_demo_sync);
	return nav_demo_preview(b, parent);
}
