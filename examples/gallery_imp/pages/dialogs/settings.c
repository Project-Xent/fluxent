#include "app.h"

static XtkNodeRef section(PageBuild *b, XtkNodeRef parent, char const *title, char const *body) {
	XtkNodeRef card = xtk_ref_local(ui_card(b->txn, parent, 4.0f, XENT_FLEX_ALIGN_START, 16.0f));
	ui_text(b->txn, card, title, 16.0f, FLUX_FONT_SEMI_BOLD);
	page_note(b, card, body);
	return card;
}

static char const *const kThemeNames [] = {"System", "Light", "Dark"};

bool                     page_settings_build(PageBuild *b) {
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(b, parent, "Settings", "About this gallery and its environment.");
	XtkNodeRef theme = section(
	  b, parent, "App theme",
	  gallery_fmt(
		b->app, "Switch between Light, Dark, and System themes with a circular ripple transition (system: %s).",
		flux_theme_systemdark() ? "Dark" : "Light"
	  )
	);
	XtkLocalId theme_row = ui_row(b->txn, theme, 8.0f, false);
	for (int i = 0; i < 3; i++) {
		XtkLocalId btn = ui_button(
		  b->txn, xtk_ref_local(theme_row), kThemeNames [i], NULL,
		  b->app->model.theme_mode == i ? XTK_BUTTON_ACCENT : XTK_BUTTON_STANDARD
		);
		xtk_button_oninvoke(b->txn, xtk_ref_local(btn), page_post, page_bind_i(b, MSG_THEME, i));
	}
	XtkNodeRef flow
	  = section(b, parent, "Layout direction", "Mirrors the whole window, as an Arabic or Hebrew UI would.");
	page_checkbox(b, flow, "Right to left", b->app->model.rtl, MSG_RTL);
	XtkNodeRef nav = section(b, parent, "Navigation style", "Moves the navigation pane to the top of the window.");
	page_checkbox(b, nav, "Top navigation", b->app->model.nav_style != 0, MSG_NAV_STYLE);
	XtkNodeRef about = section(
	  b, parent, "About",
	  "FluXent Gallery — fluxent " GALLERY_VERSION ", imperative transactions over retained controls."
	);
	xtk_link_create(
	  b->txn, about,
	  &(XtkLinkProps) {
		.set  = XTK_LINK_TEXT_MASK | XTK_LINK_URL_MASK,
		.text = "Source code",
		.url  = "https://github.com/Project-Xent",
	  }
	);
	return true;
}
