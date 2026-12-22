#include "gallery.h"

static char const *const kShareTargets [3] = {"Email", "Copy link", "Nearby share"};

static XtkEl            *command(XtkUi *ui, int i, bool secondary, char const *accel) {
	return xtk_appbarbutton(
	  ui, kCbCommands [i],
	  (XtkAppBarDesc) {
		.icon      = kCbCommands [i],
		.accel     = accel,
		.secondary = secondary,
		.click     = xtk_msg_i(MSG_CB_ACTION, i),
	  }
	);
}

static XtkEl *share_button(XtkUi *ui) {
	XtkMenuItemDesc const share_menu [3] = {
	  {"Email",        "Mail",  false, xtk_msg_i(MSG_CB_FLYOUT_ITEM, 0)},
	  {"Copy link",    "Link",  false, xtk_msg_i(MSG_CB_FLYOUT_ITEM, 1)},
	  {"Nearby share", "Share", false, xtk_msg_i(MSG_CB_FLYOUT_ITEM, 2)},
	};
	return xtk_appbarbutton(
	  ui, "Share",
	  (XtkAppBarDesc) {
		.icon  = "Share",
		.items = share_menu,
		.nitem = 3,
		.click = xtk_msg_i(MSG_CB_ACTION, 2),
	  }
	);
}

static char const *bar_status(XtkUi *ui, Model const *m) {
	char const *cmd = m->cb_last >= 0 ? kCbCommands [m->cb_last] : "none";
	char const *fly
	  = m->cb_flyout_choice >= 0 && m->cb_flyout_choice < 3 ? kShareTargets [m->cb_flyout_choice] : "none";
	char const *flt = m->cb_filter && m->cb_filter [0] ? m->cb_filter : "empty";
	return xtk_fmt(
	  ui, "Cmd: %s | Share flyout: %s | Filter: %s | Stage: %s (%d)", cmd, fly, flt,
	  m->cb_stage ? m->cb_stage : "Closed", m->cb_evts
	);
}

static char const *overflow_status(XtkUi *ui, Model const *m) {
	char const *act = m->cb_ovf_action == XTK_OVERFLOW_ADDING   ? "AddingToOverflow"
	                : m->cb_ovf_action == XTK_OVERFLOW_REMOVING ? "RemovingFromOverflow"
	                                                            : "none";
	return xtk_fmt(ui, "DynamicOverflowItemsChanging: %s (%d)", act, m->cb_ovf_count);
}

static XtkEl *labeled_bar(XtkUi *ui, Model const *m) {
	XtkEl *left = xtk_margin(
	  xtk_text(ui, "Now editing: roadmap.docx", (XtkTextDesc) {.size = 13.0f, .weight = XTK_FONT_SEMI_BOLD}),
	  (XentInsets) {8.0f, 0, 12.0f, 0}
	);
	XtkEl *filter_box = xtk_appbarelement(
	  ui,
	  (XtkAppBarDesc) {
		.has_padding = true, .padding = {4.0f, 8.0f, 4.0f, 0}
    },
	  xtk_sized(
		xtk_textbox(
		  ui, "Quick filter...", (XtkTextBoxDesc) {.content = m->cb_filter, .change = xtk_msg(MSG_CB_FILTER)}
		),
		136.0f, NAN
	  )
	);
	return xtk_commandbar(
	  ui,
	  (XtkCommandBarDesc) {
		.open    = m->cb_open,
		.change  = xtk_msg(MSG_CB_OPEN),
		.opening = xtk_msg(MSG_CB_OPENING),
		.opened  = xtk_msg(MSG_CB_OPENED),
		.closing = xtk_msg(MSG_CB_CLOSING),
		.closed  = xtk_msg(MSG_CB_CLOSED),
	  },
	  xtk_kids(
		left, filter_box, command(ui, 0, false, NULL), command(ui, 1, false, NULL), share_button(ui),
		xtk_appbarsep(ui, (XtkAppBarDesc) {0}),
		xtk_appbartoggle(
		  ui, "Favorite", (XtkAppBarDesc) {.icon = "Favorite", .checked = m->cb_fav, .change = xtk_msg(MSG_CB_FAV)}
		),
		command(ui, 8, true, "Ctrl+I"), command(ui, 9, true, "Ctrl+P")
	  )
	);
}

static XtkEl *dynamic_bar(XtkUi *ui, Model const *m) {
	return xtk_commandbar(
	  ui,
	  (XtkCommandBarDesc) {
		.labels            = XTK_LABEL_RIGHT,
		.dynamic           = true,
		.overflow_changing = xtk_msg(MSG_CB_OVERFLOW),
	  },
	  xtk_kids(
		xtk_margin(xtk_text(ui, "Toolbar", (XtkTextDesc) {.size = 13.0f}), (XentInsets) {8.0f, 0, 12.0f, 0}),
		command(ui, 0, false, NULL), command(ui, 1, false, NULL), command(ui, 2, false, NULL),
		command(ui, 3, false, NULL), xtk_appbarsep(ui, (XtkAppBarDesc) {0}), command(ui, 4, false, NULL),
		command(ui, 5, false, NULL), command(ui, 6, false, NULL), command(ui, 7, false, NULL),
		xtk_appbartoggle(
		  ui, "Bold",
		  (XtkAppBarDesc) {.icon = "Font", .checked = m->cb_bold, .secondary = true, .change = xtk_msg(MSG_CB_BOLD)}
		),
		command(ui, 8, true, "Ctrl+I")
	  )
	);
}

static XtkEl *minimal_bar(XtkUi *ui) {
	return xtk_commandbar(
	  ui, (XtkCommandBarDesc) {.mode = XTK_APPBAR_MINIMAL},
	  xtk_kids(command(ui, 0, false, NULL), command(ui, 1, false, NULL), command(ui, 9, true, "Ctrl+P"))
	);
}

static XtkEl *bar_card(XtkUi *ui, XtkEl *bar, char const *status) {
	return xtk_card(
	  ui, (XtkStackDesc) {.gap = 12, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(xtk_text(ui, status, (XtkTextDesc) {.size = 13}), bar)
	);
}

XtkEl *page_commandbar(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(ui, "CommandBar", "A toolbar for primary commands, with secondary commands in an overflow menu."),
		example(
		  ui, "Custom left Content, AppBarElementContainer (TextBox), AppBarButton.Flyout (Share), Opening/Closing.",
		  bar_card(ui, labeled_bar(ui, m), bar_status(ui, m))
		),
		example(
		  ui, "Labels on the right with dynamic overflow and DynamicOverflowItemsChanging.",
		  bar_card(ui, dynamic_bar(ui, m), overflow_status(ui, m))
		),
		example(ui, "Minimal closed display mode.", bar_card(ui, minimal_bar(ui), bar_status(ui, m)))
	  )
	);
}
