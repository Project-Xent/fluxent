#include "tm_app.h"
#include "tm_theme.h"

#include <math.h>

static char const *const k_themes [3] = {"Use system setting", "Light", "Dark"};
static char const *const k_pages [7]
  = {"Processes", "Performance", "App history", "Startup apps", "Users", "Details", "Services"};
static char const *const k_speeds [4] = {"High", "Normal", "Low", "Paused"};

static XtkEl *
setting_row_card(XtkUi *ui, char const *icon, char const *title, char const *desc, XtkEl *control, bool dark) {
	return xtk_card(
	  ui,
	  (XtkStackDesc) {
		.padding = {16.0f, 14.0f, 16.0f, 14.0f},
          .align = XENT_FLEX_ALIGN_STRETCH
    },
	  xtk_kids(xtk_row(
		ui, (XtkStackDesc) {.gap = 16.0f, .align = XENT_FLEX_ALIGN_CENTER},
		xtk_kids(
		  xtk_fonticon(ui, icon, (XtkFontIconDesc) {.size = 18.0f}),
		  xtk_grow(
			xtk_column(
			  ui, (XtkStackDesc) {.gap = 2.0f},
			  xtk_kids(
				xtk_text(ui, title, (XtkTextDesc) {.size = 14.0f}),
				xtk_text(ui, desc, (XtkTextDesc) {.size = 12.0f, .color = tm_muted_fg(dark)})
			  )
			),
			1.0f
		  ),
		  control
		)
	  ))
	);
}

static XtkEl *setting_check(XtkUi *ui, char const *label, bool checked, TmMsgTag tag) {
	return xtk_checkbox(ui, label, (XtkToggleDesc) {.checked = checked, .change = xtk_msg(tag)});
}

static XtkEl *section_title(XtkUi *ui, char const *text) {
	return xtk_margin(
	  xtk_text(ui, text, (XtkTextDesc) {.size = 14.0f, .weight = XTK_FONT_SEMI_BOLD}),
	  (XentInsets) {0.0f, 10.0f, 0.0f, 2.0f}
	);
}

static XtkEl *combo_card(
  XtkUi *ui, char const *icon, char const *title, char const *desc, char const *const *items, int n, int sel,
  TmMsgTag tag, bool dark
) {
	XtkEl *combo = xtk_combo(ui, NULL, (XtkComboDesc) {.items = items, .nitem = n, .sel = sel, .select = xtk_msg(tag)});
	return setting_row_card(ui, icon, title, desc, xtk_sized(combo, 180.0f, NAN), dark);
}

static XtkEl *checks_column(XtkUi *ui, XtkEl *kids []) {
	return xtk_column(
	  ui,
	  (XtkStackDesc) {
		.gap = 8.0f, .padding = {50.0f, 6.0f, 12.0f, 6.0f}
    },
	  kids
	);
}

static XtkEl *other_options_card(XtkUi *ui, TmSettings const *c, bool dark) {
	XtkEl *head = xtk_row(
	  ui, (XtkStackDesc) {.gap = 16.0f, .align = XENT_FLEX_ALIGN_CENTER},
	  xtk_kids(
		xtk_fonticon(ui, "\xEE\x9C\x9D", (XtkFontIconDesc) {.size = 18.0f}),
		xtk_column(
		  ui, (XtkStackDesc) {.gap = 2.0f},
		  xtk_kids(
			xtk_text(ui, "Other options", (XtkTextDesc) {.size = 14.0f}),
			xtk_text(
			  ui, "Show full account name, show history for all processes, confirmation dialog settings",
			  (XtkTextDesc) {.size = 12.0f, .color = tm_muted_fg(dark)}
			)
		  )
		)
	  )
	);
	return xtk_card(
	  ui,
	  (XtkStackDesc) {
		.padding = {16.0f, 14.0f, 16.0f, 14.0f},
          .gap = 6.0f, .align = XENT_FLEX_ALIGN_STRETCH
    },
	  xtk_kids(
		head, checks_column(
				ui, xtk_kids(
					  setting_check(ui, "Show full account name", c->full_account, MSG_SET_FULL_ACCT),
					  setting_check(ui, "Show history for all processes", c->show_all_history, MSG_SET_HIST_ALL),
					  setting_check(ui, "Ask me before applying Efficiency mode", c->confirm_eco, MSG_SET_CONFIRM_ECO)
					)
			  )
	  )
	);
}

static XtkEl *button_card(XtkUi *ui, char const *title, char const *label, TmMsgTag tag) {
	return xtk_card(
	  ui,
	  (XtkStackDesc) {
		.padding = {16.0f, 14.0f, 16.0f, 14.0f},
          .align = XENT_FLEX_ALIGN_STRETCH
    },
	  xtk_kids(xtk_row(
		ui, (XtkStackDesc) {.gap = 16.0f, .align = XENT_FLEX_ALIGN_CENTER},
		xtk_kids(
		  xtk_grow(xtk_text(ui, title, (XtkTextDesc) {.size = 14.0f}), 1.0f),
		  xtk_button(ui, label, (XtkButtonDesc) {.click = xtk_msg(tag)})
		)
	  ))
	);
}

static XtkEl *lkd_expander(XtkUi *ui, TmModel const *m) {
	TmSettings const *c = &m->cfg;
	return xtk_expander(
	  ui, "Live kernel memory dump options",
	  (XtkExpanderDesc) {.expanded = m->exp_lkd, .toggle = xtk_msg_i(MSG_SET_EXPAND, 1)},
	  xtk_kids(checks_column(
		ui, xtk_kids(
			  setting_check(ui, "Abort if insufficient memory", c->dump_abort_low_mem, MSG_SET_DUMP_ABORT),
			  setting_check(ui, "Capture Hypervisor pages", c->dump_hypervisor, MSG_SET_DUMP_HYPER),
			  setting_check(ui, "Include nonessential pages", c->dump_nonessential, MSG_SET_DUMP_NONESS),
			  setting_check(ui, "Capture user pages", c->dump_user_pages, MSG_SET_DUMP_USER),
			  xtk_link(ui, "Learn more", (XtkHyperlinkDesc) {.url = "https://go.microsoft.com/fwlink/?linkid=2289845"})
			)
	  ))
	);
}

static XtkEl *wm_expander(XtkUi *ui, TmModel const *m) {
	TmSettings const *c = &m->cfg;
	return xtk_expander(
	  ui, "Window management", (XtkExpanderDesc) {.expanded = m->exp_wm, .toggle = xtk_msg_i(MSG_SET_EXPAND, 0)},
	  xtk_kids(checks_column(
		ui, xtk_kids(
			  setting_check(ui, "Always on top", c->always_on_top, MSG_SET_TOPMOST),
			  setting_check(ui, "Minimize on use", c->minimize_on_use, MSG_SET_MIN_ON_USE),
			  setting_check(ui, "Hide when minimized", c->hide_when_min, MSG_SET_HIDE_MIN)
			)
	  ))
	);
}

static XtkEl *reset_dialog(XtkUi *ui, TmModel const *m) {
	return xtk_dialog(
	  ui, "Do you want to reset all settings to default?",
	  (XtkDialogDesc) {
		.open           = m->reset_dlg_open,
		.primary        = "Reset",
		.close          = "Cancel",
		.default_button = XTK_DIALOG_BUTTON_CLOSE,
		.result         = xtk_msg(MSG_SET_RESET_DIALOG),
	  },
	  xtk_kids(xtk_text(
		ui, "This action resets all settings to default. Do you want to continue?", (XtkTextDesc) {.size = 13.0f}
	  ))
	);
}

XtkEl *tm_page_settings(XtkUi *ui, TmModel *m) {
	TmSettings const *c       = &m->cfg;
	bool              d       = m->is_dark;
	XtkEl            *content = xtk_column(
	  ui,
	  (XtkStackDesc) {
		.padding = {28.0f, 18.0f, 28.0f, 28.0f},
          .gap = 10.0f, .align = XENT_FLEX_ALIGN_STRETCH
    },
	  xtk_kids(
		xtk_text(ui, "Settings", (XtkTextDesc) {.size = 24.0f, .weight = XTK_FONT_SEMI_BOLD}),
		section_title(ui, "Appearance"),
		combo_card(
		  ui, "\xEE\x9E\x90", "App theme", "Select which app theme to display", k_themes, 3, c->theme_mode,
		  MSG_SET_THEME, d
		),
		section_title(ui, "General"),
		combo_card(
		  ui, "\xEE\xAC\xBB", "Default start page", "Specify which page is visible when launching Task Manager",
		  k_pages, 7, c->default_page, MSG_SET_DEFAULT_PAGE, d
		),
		combo_card(
		  ui, "\xEE\xB1\x89", "Real time update speed", "Choose how often to update the system resource usage report",
		  k_speeds, 4, c->speed_mode, MSG_SET_SPEED, d
		),
		wm_expander(ui, m), other_options_card(ui, c, d), section_title(ui, "Advanced"), lkd_expander(ui, m),
		section_title(ui, "Reset settings"), button_card(ui, "Reset all settings to default", "Reset", MSG_SET_RESET),
		section_title(ui, "Feedback"), button_card(ui, "Send feedback", "Give feedback", MSG_FEEDBACK),
		reset_dialog(ui, m)
	  )
	);
	return xtk_grow(xtk_scroll(ui, (XtkScrollDesc) {0}, xtk_kids(content)), 1.0f);
}
