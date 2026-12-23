#include "gallery.h"

static char const *const kThemes []     = {"Light", "Dark", "Use system setting"};
static float const       kWrapWidths [] = {560.0f, 420.0f, 260.0f};

static XtkEl            *settings_section(XtkUi *ui, char const *title) {
	return xtk_margin(
	  xtk_text(ui, title, (XtkTextDesc) {.size = 14, .weight = FLUX_FONT_SEMI_BOLD}), (XentInsets) {1, 30, 0, 6}
	);
}

static XtkEl *settings_switch(XtkUi *ui, Model const *m, int slot) {
	return xtk_switch(
	  ui, (XtkToggleDesc) {.checked = m->settings_switch [slot], .change = xtk_msg_i(MSG_SETTINGS_SWITCH, slot)}
	);
}

static char const *settings_clicked(XtkUi *ui, Model const *m, int slot) {
	return xtk_fmt(ui, "Clicked %d times.", m->settings_clicks [slot]);
}

static XtkEl *settings_expander(XtkUi *ui, Model const *m) {
	return xtk_settingsexpander(
	  ui, "SettingsExpander",
	  (XtkSettingsExpanderDesc) {
		.icon        = "\xEE\xA4\x9B",
		.description = "The header keeps its own control; the items are revealed below it.",
		.expanded    = m->settings_expanded,
		.toggle      = xtk_msg(MSG_SETTINGS_EXPAND),
	  },
	  xtk_kids(
		xtk_settings_slot(
		  ui, XTK_SETTINGS_SLOT_HEADER_CONTENT,
		  xtk_button(ui, "Reset", (XtkButtonDesc) {.style = XTK_BUTTON_ACCENT, .click = xtk_msg(MSG_SETTINGS_RESET)})
		),
		xtk_settingscard(
		  ui, "A basic SettingsCard within a SettingsExpander",
		  (XtkSettingsCardDesc) {.description = settings_clicked(ui, m, 2)},
		  xtk_kids(xtk_button(ui, "Button", (XtkButtonDesc) {.click = xtk_msg_i(MSG_SETTINGS_CLICK, 2)}))
		),
		xtk_settingscard(
		  ui, "Item can be clicked too",
		  (XtkSettingsCardDesc) {
			.description = xtk_fmt(ui, "The whole row is one button. %s", settings_clicked(ui, m, 3)),
			.clickable   = true,
			.click       = xtk_msg_i(MSG_SETTINGS_CLICK, 3)},
		  xtk_kids(NULL)
		),
		xtk_settingscard(
		  ui, NULL, (XtkSettingsCardDesc) {.align = XTK_SETTINGS_ALIGN_LEFT},
		  xtk_kids(xtk_checkbox(
			ui, "Left-aligned content",
			(XtkToggleDesc) {.checked = m->settings_check, .change = xtk_msg(MSG_SETTINGS_CHECK)}
		  ))
		)
	  )
	);
}

static XtkEl *settings_wrap_demo(XtkUi *ui, Model const *m, int slot) {
	float width = kWrapWidths [slot];
	return xtk_sized(
	  xtk_settingscard(
		ui, xtk_fmt(ui, "%.0f px wide", ( double ) width),
		(XtkSettingsCardDesc) {
		  .icon = "\xEE\x9C\x81", .description = "Below 476 the content wraps; below 286 the icon hides."},
		xtk_kids(settings_switch(ui, m, 2 + slot))
	  ),
	  width, NAN
	);
}

XtkEl *page_settings_controls(XtkUi *ui, Model const *m) {
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 4, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(ui, "SettingsCard & SettingsExpander", "Rows for a settings page, with a header and a control."),
		settings_section(ui, "Cards"),
		xtk_settingscard(
		  ui, "Toggle card",
		  (XtkSettingsCardDesc) {.icon = "\xEE\x9C\x96", .description = "A card that hosts a ToggleSwitch."},
		  xtk_kids(settings_switch(ui, m, 0))
		),
		xtk_settingscard(
		  ui, "App theme",
		  (XtkSettingsCardDesc) {.icon = "\xEE\x9E\x99", .description = "A card that hosts a ComboBox."},
		  xtk_kids(xtk_combo(
			ui, NULL,
			(XtkComboDesc) {
			  .items = kThemes, .nitem = 3, .sel = m->settings_combo, .select = xtk_msg(MSG_SETTINGS_COMBO)}
		  ))
		),
		xtk_settingscard(
		  ui, "Clickable card",
		  (XtkSettingsCardDesc) {
			.icon        = "\xEE\x9D\xA8",
			.description = settings_clicked(ui, m, 0),
			.clickable   = true,
			.click       = xtk_msg_i(MSG_SETTINGS_CLICK, 0),
		  },
		  xtk_kids(NULL)
		),
		xtk_settingscard(
		  ui, "Clickable card without the action icon",
		  (XtkSettingsCardDesc) {
			.icon             = "\xEE\x9C\xAE",
			.description      = settings_clicked(ui, m, 1),
			.clickable        = true,
			.hide_action_icon = true,
			.click            = xtk_msg_i(MSG_SETTINGS_CLICK, 1)},
		  xtk_kids(NULL)
		),
		xtk_settingscard(
		  ui, "Disabled card",
		  (XtkSettingsCardDesc) {
			.icon = "\xEE\x9C\x81", .description = "Its content is disabled with it.", .disabled = true},
		  xtk_kids(settings_switch(ui, m, 1))
		),
		settings_section(ui, "Expander"), settings_expander(ui, m), settings_section(ui, "Narrow widths"),
		settings_wrap_demo(ui, m, 0), settings_wrap_demo(ui, m, 1), settings_wrap_demo(ui, m, 2)
	  )
	);
}
