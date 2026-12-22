#include "gallery.h"

static XtkEl *nav_demo_header(XtkUi *ui, void const *header) {
	return xtk_margin(
	  xtk_text(ui, header, (XtkTextDesc) {.size = 28, .weight = FLUX_FONT_SEMI_BOLD}), (XentInsets) {16, 8, 16, 0}
	);
}

static XtkEl *nav_demo_pane_header(XtkUi *ui) {
	XtkEl *row = xtk_row(
	  ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER},
	  xtk_kids(xtk_text(ui, "Menu", (XtkTextDesc) {.size = 14, .nowrap = true}))
	);
	return xtk_nav_slot(ui, XTK_NAV_SLOT_HEADER, xtk_sized(row, NAN, 48.0f));
}

static char const *nav_display_name(int mode) {
	if (mode == XTK_NAV_DISPLAY_EXPANDED) return "Expanded";
	if (mode == XTK_NAV_DISPLAY_COMPACT) return "Compact";
	return "Minimal";
}

static XtkEl *nav_demo_pane_footer(XtkUi *ui) {
	return xtk_nav_slot(
	  ui, XTK_NAV_SLOT_FOOTER,
	  xtk_margin(xtk_text(ui, "Pane footer", (XtkTextDesc) {.size = 12}), (XentInsets) {12, 4, 12, 4})
	);
}

static XtkEl *nav_demo_body(XtkUi *ui, Model const *m) {
	char const  *title = gallery_nav_demo_title(m->nav_demo_sel, m->nav_demo_lazy_loaded);
	XtkFrameDesc fd    = xtk_framestack_desc(&m->nav_frame);
	XtkEl       *page  = xtk_column(
	  ui,
	  (XtkStackDesc) {
		.gap = 6, .padding = {16, 12, 16, 12}
    },
	  xtk_kids(
		xtk_text(ui, xtk_fmt(ui, "Selected: %s", title), (XtkTextDesc) {.size = 14}),
		xtk_text(
		  ui,
		  xtk_fmt(
			ui, "DisplayMode: %s | Pane events: %d | BackStack: %d | ForwardStack: %d",
			nav_display_name(m->nav_demo_display), m->nav_demo_pane_evts, xtk_framestack_backdepth(&m->nav_frame),
			xtk_framestack_forwarddepth(&m->nav_frame)
		  ),
		  (XtkTextDesc) {.size = 12}
		)
	  )
	);
	return xtk_grow(xtk_frame(ui, fd, page), 1.0f);
}

static XtkEl *nav_demo(XtkUi *ui, Model const *m) {
	XtkNavPaneMode mode = kNavDemoPaneModes [m->nav_demo_mode];
	bool           top  = mode == XTK_NAV_PANE_TOP;
	XtkNavItemDesc items [GALLERY_NAV_DEMO_ITEMS_LAZY];
	int            nitem = gallery_nav_demo_items(m->nav_demo_lazy_loaded, m->nav_demo_lazy_expanded, items);
	return xtk_sized(
	  xtk_nav(
		ui,
		(XtkNavDesc) {
		  .items                   = items,
		  .nitem                   = nitem,
		  .sel                     = m->nav_demo_sel,
		  .pane_mode               = mode,
		  .pane_title              = "Navigation",
		  .hide_settings           = m->nav_demo_hide,
		  .hide_header             = m->nav_demo_hide_header,
		  .hide_pane_toggle        = m->nav_demo_hide_toggle,
		  .open_pane_length        = m->nav_demo_narrow_pane ? 240.0f : 0.0f,
		  .selection_follows_focus = m->nav_demo_follow_focus,
		  .back_enabled            = xtk_framestack_cangoback(&m->nav_frame),
		  .back_requested          = xtk_msg(MSG_NAV_DEMO_BACK),
		  .select                  = xtk_msg(MSG_NAV_DEMO),
		  .expand                  = xtk_msg(MSG_NAV_DEMO_EXPAND),
		  .pane_opening            = xtk_msg(MSG_NAV_DEMO_PANE_EVT),
		  .pane_opened             = xtk_msg(MSG_NAV_DEMO_PANE_EVT),
		  .pane_closing            = xtk_msg(MSG_NAV_DEMO_PANE_EVT),
		  .pane_closed             = xtk_msg(MSG_NAV_DEMO_PANE_EVT),
		  .display_changed         = xtk_msg(MSG_NAV_DEMO_DISPLAY),
		},
		xtk_kids(
		  top ? nav_demo_pane_header(ui) : NULL, nav_demo_pane_footer(ui),
		  xtk_nav_slot(
			ui, XTK_NAV_SLOT_SEARCH,
			xtk_suggest(
			  ui, "Find a page",
			  (XtkAutoSuggestDesc) {.suggestions = kNavDemoSuggestions, .nitem = 2, .query_icon = "Search"}
			)
		  ),
		  xtk_nav_headertemplate(ui, "Page header", nav_demo_header),
		  xtk_nav_slot(
			ui, XTK_NAV_SLOT_CONTENT_OVERLAY,
			xtk_margin(xtk_text(ui, "Navigation preview", (XtkTextDesc) {.size = 12}), (XentInsets) {8, 6, 8, 6})
		  ),
		  nav_demo_body(ui, m)
		)
	  ),
	  NAN, 440.0f
	);
}

static XtkEl *nav_demo_options(XtkUi *ui, Model const *m) {
	return xtk_row(
	  ui, (XtkStackDesc) {.gap = 12, .align = XENT_FLEX_ALIGN_CENTER, .wrap = XENT_FLEX_WRAP},
	  xtk_kids(
		xtk_combo(
		  ui, "Pane display mode",
		  (XtkComboDesc) {
			.items  = kNavDemoModes,
			.nitem  = GALLERY_NAV_DEMO_MODES,
			.sel    = m->nav_demo_mode,
			.select = xtk_msg(MSG_NAV_DEMO_MODE)}
		),
		xtk_button(
		  ui, "Forward",
		  (XtkButtonDesc) {.disabled = !xtk_framestack_cangoforward(&m->nav_frame), .click = xtk_msg(MSG_NAV_DEMO_FWD)}
		),
		xtk_checkbox(
		  ui, "Hide Settings", (XtkToggleDesc) {.checked = m->nav_demo_hide, .change = xtk_msg(MSG_NAV_DEMO_HIDE)}
		),
		xtk_button(ui, "Select Settings", (XtkButtonDesc) {.click = xtk_msg(MSG_NAV_DEMO_PICK)}),
		xtk_checkbox(
		  ui, "Hide page header outside Minimal",
		  (XtkToggleDesc) {.checked = m->nav_demo_hide_header, .change = xtk_msg(MSG_NAV_DEMO_HIDE_HEADER)}
		),
		xtk_checkbox(
		  ui, "Hide pane toggle",
		  (XtkToggleDesc) {.checked = m->nav_demo_hide_toggle, .change = xtk_msg(MSG_NAV_DEMO_HIDE_TOGGLE)}
		),
		xtk_checkbox(
		  ui, "OpenPaneLength 240",
		  (XtkToggleDesc) {.checked = m->nav_demo_narrow_pane, .change = xtk_msg(MSG_NAV_DEMO_NARROW_PANE)}
		),
		xtk_checkbox(
		  ui, "SelectionFollowsFocus",
		  (XtkToggleDesc) {.checked = m->nav_demo_follow_focus, .change = xtk_msg(MSG_NAV_DEMO_FOLLOW_FOCUS)}
		)
	  )
	);
}

XtkEl *page_navigation_view(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 16, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(ui, "NavigationView", "Try the pane modes, Back, and the built-in Settings item."),
		nav_demo_options(ui, m), nav_demo(ui, m)
	  )
	);
}
