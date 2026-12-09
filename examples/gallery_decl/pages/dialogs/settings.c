#include "gallery.h"

static XtkEl *section(XtkUi *ui, char const *title, char const *body, XtkEl *extra) {
	return xtk_card(
	  ui, (XtkStackDesc) {.gap = 4},
	  xtk_kids(
		xtk_text(ui, title, (XtkTextDesc) {.size = 16, .weight = FLUX_FONT_SEMI_BOLD}),
		xtk_text(ui, body, (XtkTextDesc) {.size = 13}), extra
	  )
	);
}

static XtkEl *check(XtkUi *ui, char const *text, bool checked, int tag) {
	return xtk_checkbox(ui, text, (XtkToggleDesc) {.checked = checked, .change = xtk_msg(tag)});
}

static XtkEl *theme_button(XtkUi *ui, Model const *m, char const *label, FluxThemeMode mode) {
	return xtk_button(
	  ui, label,
	  (XtkButtonDesc) {
		.style = m->theme_mode == ( int ) mode ? XTK_BUTTON_ACCENT : XTK_BUTTON_STANDARD,
		.click = xtk_msg_i(MSG_THEME, ( int ) mode),
	  }
	);
}

XtkEl *page_settings(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(ui, "Settings", "About this gallery and its environment."),
		section(
		  ui, "App theme",
		  xtk_fmt(
			ui, "Switch between Light, Dark, and System themes with a circular ripple transition (system: %s).",
			flux_theme_systemdark() ? "Dark" : "Light"
		  ),
		  xtk_row(
			ui, (XtkStackDesc) {.gap = 8},
			xtk_kids(
			  theme_button(ui, m, "System", FLUX_THEME_SYSTEM), theme_button(ui, m, "Light", FLUX_THEME_LIGHT),
			  theme_button(ui, m, "Dark", FLUX_THEME_DARK)
			)
		  )
		),
		section(
		  ui, "Layout direction", "Mirrors the whole window, as an Arabic or Hebrew UI would.",
		  check(ui, "Right to left", m->rtl, MSG_RTL)
		),
		section(
		  ui, "Navigation style", "Moves the navigation pane to the top of the window.",
		  check(ui, "Top navigation", m->nav_style != 0, MSG_NAV_STYLE)
		),
		section(
		  ui, "About", "FluXent Gallery — fluxent " GALLERY_VERSION ", declarative layer over retained controls.",
		  xtk_link(ui, "Source code", (XtkHyperlinkDesc) {.url = "https://github.com/Project-Xent"})
		)
	  )
	);
}
