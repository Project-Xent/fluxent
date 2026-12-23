#include "gallery.h"
#include <stdio.h>

XtkEl *page_menus(XtkUi *ui, Model const *m) {
	static char const *const kChoices [] = {
	  "(nothing yet)", "Send email", "Open calendar", "Print", "File > New", "File > Open...", "File > Exit",
	  "Edit > Undo", "Edit > Redo", "Help > About"};
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(
		  ui, "Menus & links", "MenuBar and DropDownButton open flyout menus; RepeatButton fires while held; "
		  "HyperlinkButton opens a URL."
		),
		example(
		  ui, "A MenuBar with File / Edit / Help menus.",
		  xtk_card(
			ui, (XtkStackDesc) {.gap = 12, .align = XENT_FLEX_ALIGN_STRETCH},
			xtk_kids(
			  xtk_menubar(
				ui,
				(XtkMenuBarDesc) {
				  .menus =
					(XtkMenuDesc []) {
					  {.title = "File",
				       .items =
				         (XtkMenuItemDesc []) {
						   {.label = "New", .accel = "Ctrl+N", .click = xtk_msg_i(MSG_MENU, 4)},
						   {.label = "Open...", .accel = "Ctrl+O", .click = xtk_msg_i(MSG_MENU, 5)},
						   {.label = NULL},
						   {.label = "Exit", .click = xtk_msg_i(MSG_MENU, 6)},
						 },
				       .nitem = 4},
					  {.title = "Edit",
				       .items =
				         (XtkMenuItemDesc []) {
						   {.label = "Undo", .icon = "Undo", .accel = "Ctrl+Z", .click = xtk_msg_i(MSG_MENU, 7)},
						   {.label = "Redo", .icon = "Redo", .accel = "Ctrl+Y", .click = xtk_msg_i(MSG_MENU, 8)},
						 },
				       .nitem = 2},
					  {.title = "View",
				       .items =
				         (XtkMenuItemDesc []) {
						   {.label = "Word Wrap", .accel = "Alt+Z", .kind = XTK_MENU_ITEM_TOGGLE, .checked = m->menu_wrap, .click = xtk_msg_b(MSG_MENU_WRAP, !m->menu_wrap)},
						   {.label = NULL},
						   {.label = "100%", .kind = XTK_MENU_ITEM_RADIO, .group_name = "zoom", .checked = m->menu_zoom == 0, .click = xtk_msg_i(MSG_MENU_ZOOM, 0)},
						   {.label = "125%", .kind = XTK_MENU_ITEM_RADIO, .group_name = "zoom", .checked = m->menu_zoom == 1, .click = xtk_msg_i(MSG_MENU_ZOOM, 1)},
						   {.label = "150%", .kind = XTK_MENU_ITEM_RADIO, .group_name = "zoom", .checked = m->menu_zoom == 2, .click = xtk_msg_i(MSG_MENU_ZOOM, 2)},
						 },
				       .nitem = 5},
					  {.title = "Help",
				       .items = (XtkMenuItemDesc []) {{.label = "About", .click = xtk_msg_i(MSG_MENU, 9)}},
				       .nitem = 1},
					},
				  .nmenu = 4}
			  ),
			  xtk_text(ui, xtk_fmt(
				ui, "Last choice: %s | Wrap: %s | Zoom: %d%%", kChoices [m->menu_choice], m->menu_wrap ? "On" : "Off",
				100 + m->menu_zoom * 25
			  ), (XtkTextDesc) {.size = 13}))
		  )
		),
		example(
		  ui, "A DropDownButton with a menu.",
		  demo_card(
			ui,
			xtk_dropdown(
			  ui, "Actions",
			  (XtkDropdownDesc) {
				.items =
				  (XtkMenuItemDesc []) {
					{.label = "Send email", .icon = "Mail", .click = xtk_msg_i(MSG_DROPDOWN, 1)},
					{.label = "Open calendar", .icon = "Forward", .click = xtk_msg_i(MSG_DROPDOWN, 2)},
					{.label = NULL},
					{.label = "Print", .icon = "Print", .click = xtk_msg_i(MSG_DROPDOWN, 3)},
				  },
				.nitem = 4}
			),
			xtk_fmt(ui, "Last choice: %s", kChoices [m->drop_choice]),
			NULL
		  )
		),
		example(
		  ui, "A custom Flyout with LightDismissOverlayMode and lifecycle events.",
		  demo_card(
			ui,
			xtk_flyout(
			  ui, xtk_button(ui, "Open Flyout", (XtkButtonDesc) {0}),
			  (XtkFlyoutDesc) {
				.open          = m->flyout_open,
				.has_open      = true,
				.placement     = XTK_FLYOUT_PLACE_RIGHT,
				.has_placement = true,
				.overlay_mode  = XTK_LIGHT_DISMISS_ON,
				.opening       = xtk_msg(MSG_FLYOUT_EVT),
				.opened        = xtk_msg(MSG_FLYOUT_OPENED),
				.closing       = xtk_msg(MSG_FLYOUT_EVT),
				.closed        = xtk_msg(MSG_FLYOUT_CLOSE),
			  },
			  xtk_kids(
				xtk_text(ui, "Arbitrary controls inside a Flyout.", (XtkTextDesc) {.size = 13}),
				xtk_button(ui, "Dismiss", (XtkButtonDesc) {.click = xtk_msg(MSG_FLYOUT_CLOSE)})
			  )
			),
			xtk_fmt(ui, "Flyout open: %s | Events: %d", m->flyout_open ? "yes" : "no", m->flyout_evts), NULL
		  )
		),
		example(
		  ui, "A RepeatButton keeps firing while pressed.",
		  demo_card(
			ui,
			xtk_row(
			  ui, (XtkStackDesc) {.gap = 8, .align = XENT_FLEX_ALIGN_CENTER},
			  xtk_kids(
				xtk_repeat(ui, "Click and hold", (XtkButtonDesc) {.click = xtk_msg(MSG_REPEAT)}),
				xtk_repeat(
				  ui, "Slow repeat",
				  (XtkButtonDesc) {.has_delay = true, .delay_ms = 800, .interval_ms = 300, .click = xtk_msg(MSG_REPEAT)}
				)
			  )
			),
			xtk_fmt(ui, "Fired %d time%s", m->repeats, m->repeats == 1 ? "" : "s"), NULL
		  )
		),
		example(
		  ui, "A HyperlinkButton opens the project page.",
		  xtk_card(
			ui, (XtkStackDesc) {0},
			xtk_kids(
			  xtk_link(
				ui, "FluXent on GitHub", (XtkHyperlinkDesc) {.url = "https://github.com/Project-Xent"}
			  ))
		  )
		))
	);
}
