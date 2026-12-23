#include "app.h"

static char const *const kThemes []     = {"Light", "Dark", "Use system setting"};
static float const       kWrapWidths [] = {560.0f, 420.0f, 260.0f};

static char const       *settings_clicks(GalleryApp *g, int slot) {
	return gallery_fmt(
	  g, "%sClicked %d times.", slot == 3 ? "The whole row is one button. " : "", g->model.settings_clicks [slot]
	);
}

static void settings_sync(GalleryApp *g) {
	XtkChangeStamp change = {0};
	for (int i = 0; i < SETTINGS_SWITCHES; i++)
		xtk_switch_setchecked(&g->scene, g->live_extra [i], g->model.settings_switch [i], change);
	for (int i = 0; i < SETTINGS_CLICKS; i++) {
		char const *clicks = settings_clicks(g, i);
		xtk_settingscard_setdescription(
		  &g->scene, g->live_extra [SETTINGS_SWITCHES + i], clicks, ( uint32_t ) strlen(clicks), change
		);
	}
	xtk_combo_setsel(&g->scene, g->live_control [MSG_SETTINGS_COMBO], g->model.settings_combo, change);
	xtk_checkbox_setchecked(&g->scene, g->live_control [MSG_SETTINGS_CHECK], g->model.settings_check, change);
	xtk_settingsexpander_setexpanded(
	  &g->scene, g->live_control [MSG_SETTINGS_EXPAND], g->model.settings_expanded, change
	);
}

static void settings_section(PageBuild *b, XtkNodeRef parent, char const *title) {
	xtk_text_create(
	  b->txn, parent,
	  &(XtkTextProps) {
		.set        = XTK_TEXT_TEXT_MASK
	                | XTK_TEXT_FONTSIZE_MASK
	                | XTK_TEXT_FONTWEIGHT_MASK
	                | XTK_TEXT_ML_MASK
	                | XTK_TEXT_MT_MASK
	                | XTK_TEXT_MB_MASK,
		.text       = title,
		.fontsize   = 14.0f,
		.fontweight = FLUX_FONT_SEMI_BOLD,
		.ml         = 1.0f,
		.mt         = 30.0f,
		.mb         = 6.0f,
	  }
	);
}

static XtkNodeRef settings_card(PageBuild *b, XtkNodeRef parent, XtkSettingsCardProps props) {
	if (props.text) props.set |= XTK_SETTINGSCARD_TEXT_MASK;
	if (props.icon) props.set |= XTK_SETTINGSCARD_ICON_MASK;
	if (props.description) props.set |= XTK_SETTINGSCARD_DESCRIPTION_MASK;
	if (props.clickable) props.set |= XTK_SETTINGSCARD_CLICKABLE_MASK;
	return xtk_ref_local(xtk_settingscard_create(b->txn, parent, &props));
}

static XtkNodeRef settings_counted(PageBuild *b, XtkNodeRef parent, int slot, XtkSettingsCardProps props) {
	props.description = settings_clicks(b->app, slot);
	XtkNodeRef card   = settings_card(b, parent, props);
	if (props.clickable) xtk_settingscard_oninvoke(b->txn, card, page_post, page_bind_i(b, MSG_SETTINGS_CLICK, slot));
	page_keepx(b, SETTINGS_SWITCHES + slot, card.u.local);
	return card;
}

static void settings_switch(PageBuild *b, XtkNodeRef card, int slot) {
	XtkLocalId sw = xtk_switch_create(
	  b->txn, card, &(XtkToggleProps) {.set = XTK_TOGGLE_CHECKED_MASK, .checked = b->app->model.settings_switch [slot]}
	);
	xtk_switch_onchange(b->txn, xtk_ref_local(sw), page_post, page_bind_i(b, MSG_SETTINGS_SWITCH, slot));
	page_keepx(b, slot, sw);
}

static void settings_cards(PageBuild *b, XtkNodeRef parent) {
	Model const *m = &b->app->model;
	settings_switch(
	  b,
	  settings_card(
		b, parent,
		(XtkSettingsCardProps) {
		  .text = "Toggle card", .icon = "\xEE\x9C\x96", .description = "A card that hosts a ToggleSwitch."}
	  ),
	  0
	);
	XtkNodeRef theme = settings_card(
	  b, parent,
	  (XtkSettingsCardProps) {
		.text = "App theme", .icon = "\xEE\x9E\x99", .description = "A card that hosts a ComboBox."}
	);
	XtkLocalId combo
	  = xtk_combo_create(b->txn, theme, &(XtkComboProps) {.set = XTK_COMBO_SEL_MASK, .sel = m->settings_combo});
	xtk_txn_setitems(b->txn, xtk_ref_local(combo), kThemes, 3);
	xtk_combo_onselect(b->txn, xtk_ref_local(combo), page_post, page_bind(b, MSG_SETTINGS_COMBO));
	page_keep(b, MSG_SETTINGS_COMBO, combo);
	settings_counted(
	  b, parent, 0, (XtkSettingsCardProps) {.text = "Clickable card", .icon = "\xEE\x9D\xA8", .clickable = true}
	);
	settings_counted(
	  b, parent, 1,
	  (XtkSettingsCardProps) {
		.set       = XTK_SETTINGSCARD_ACTIONVISIBLE_MASK,
		.text      = "Clickable card without the action icon",
		.icon      = "\xEE\x9C\xAE",
		.clickable = true,
	  }
	);
	settings_switch(
	  b,
	  settings_card(
		b, parent,
		(XtkSettingsCardProps) {
		  .set         = XTK_SETTINGSCARD_ENABLED_MASK,
		  .text        = "Disabled card",
		  .icon        = "\xEE\x9C\x81",
		  .description = "Its content is disabled with it.",
		}
	  ),
	  1
	);
}

static void settings_expander(PageBuild *b, XtkNodeRef parent) {
	Model const *m     = &b->app->model;
	XtkLocalId   local = xtk_settingsexpander_create(
	  b->txn, parent,
	  &(XtkSettingsExpanderProps) {
		.set         = XTK_SETTINGSEXPANDER_TEXT_MASK
	                 | XTK_SETTINGSEXPANDER_ICON_MASK
	                 | XTK_SETTINGSEXPANDER_DESCRIPTION_MASK
	                 | XTK_SETTINGSEXPANDER_EXPANDED_MASK,
		.text        = "SettingsExpander",
		.icon        = "\xEE\xA4\x9B",
		.description = "The header keeps its own control; the items are revealed below it.",
		.expanded    = m->settings_expanded,
	  }
	);
	XtkNodeRef exp = xtk_ref_local(local);
	xtk_settingsexpander_ontoggle(b->txn, exp, page_post, page_bind(b, MSG_SETTINGS_EXPAND));
	page_keep(b, MSG_SETTINGS_EXPAND, local);
	XtkLocalId slot = xtk_navslot_create(
	  b->txn, exp,
	  &(XtkNavSlotProps) {.set = XTK_NAVSLOT_SLOT_MASK, .slot = ( XtkNavSlot ) XTK_SETTINGS_SLOT_HEADER_CONTENT}
	);
	XtkLocalId reset = ui_button(b->txn, xtk_ref_local(slot), "Reset", NULL, XTK_BUTTON_ACCENT);
	xtk_button_oninvoke(b->txn, xtk_ref_local(reset), page_post, page_bind(b, MSG_SETTINGS_RESET));
	XtkNodeRef basic
	  = settings_counted(b, exp, 2, (XtkSettingsCardProps) {.text = "A basic SettingsCard within a SettingsExpander"});
	page_button(b, basic, "Button", MSG_SETTINGS_CLICK, 2);
	settings_counted(b, exp, 3, (XtkSettingsCardProps) {.text = "Item can be clicked too", .clickable = true});
	XtkNodeRef left = settings_card(
	  b, exp, (XtkSettingsCardProps) {.set = XTK_SETTINGSCARD_ALIGN_MASK, .align = XTK_SETTINGS_ALIGN_LEFT}
	);
	page_keep(
	  b, MSG_SETTINGS_CHECK, page_checkbox(b, left, "Left-aligned content", m->settings_check, MSG_SETTINGS_CHECK)
	);
}

bool page_settings_controls_build(PageBuild *b) {
	page_sync(b, settings_sync);
	XtkNodeRef parent = xtk_ref_local(ui_column(b->txn, xtk_ref_local(b->content), 4.0f, XENT_FLEX_ALIGN_STRETCH));
	page_header(b, parent, "SettingsCard & SettingsExpander", "Rows for a settings page, with a header and a control.");
	settings_section(b, parent, "Cards");
	settings_cards(b, parent);
	settings_section(b, parent, "Expander");
	settings_expander(b, parent);
	settings_section(b, parent, "Narrow widths");
	for (int i = 0; i < 3; i++) {
		XtkNodeRef card = settings_card(
		  b, parent,
		  (XtkSettingsCardProps) {
			.set         = XTK_SETTINGSCARD_W_MASK,
			.w           = kWrapWidths [i],
			.text        = gallery_fmt(b->app, "%.0f px wide", ( double ) kWrapWidths [i]),
			.icon        = "\xEE\x9C\x81",
			.description = "Below 476 the content wraps; below 286 the icon hides.",
		  }
		);
		settings_switch(b, card, 2 + i);
	}
	return true;
}
