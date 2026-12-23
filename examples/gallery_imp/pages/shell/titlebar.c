#include "app.h"

static char const *clicks_text(GalleryApp *g) {
	return gallery_fmt(
	  g, "Back clicks: %d.  Pane-toggle clicks: %d.", g->model.tb_back_clicks, g->model.tb_pane_clicks
	);
}

static void title_bar_sync(GalleryApp *g) {
	gallery_settext(g, g->live_output [MSG_TB_BACK], clicks_text(g));
	if ((g->live_extra [0] != XTK_CTRL_INVALID) != g->model.tb_slots) g->rebuild_request = true;
}

static XtkNodeRef title_slot(PageBuild *b, XtkNodeRef bar, XtkTitleBarSlot slot) {
	return xtk_ref_local(
	  xtk_navslot_create(b->txn, bar, &(XtkNavSlotProps) {.set = XTK_NAVSLOT_SLOT_MASK, .slot = ( XtkNavSlot ) slot})
	);
}

static void title_slots_example(PageBuild *b, XtkNodeRef parent) {
	XtkNodeRef column = xtk_ref_local(ui_column(
	  b->txn, page_example(b, parent, "Content, left header, and right header"), 8.0f, XENT_FLEX_ALIGN_STRETCH
	));
	page_button(b, column, "Toggle title bar slots", MSG_TB_SLOTS, 0);
	XtkNodeRef bar = xtk_ref_local(xtk_titlebar_create(
	  b->txn, column,
	  &(XtkTitleBarProps) {
		.set      = XTK_TITLEBAR_TEXT_MASK | XTK_TITLEBAR_SUBTITLE_MASK,
		.text     = "FluXent Gallery",
		.subtitle = "Preview",
	  }
	));
	if (!b->app->model.tb_slots) return;
	XtkNodeRef left = title_slot(b, bar, XTK_TITLE_BAR_SLOT_LEFT_HEADER);
	ui_text(b->txn, left, "Left header", 12.0f, FLUX_FONT_REGULAR);
	page_button(b, title_slot(b, bar, XTK_TITLE_BAR_SLOT_CONTENT), "Remove slots", MSG_TB_SLOTS, 0);
	ui_text(b->txn, title_slot(b, bar, XTK_TITLE_BAR_SLOT_RIGHT_HEADER), "Right header", 12.0f, FLUX_FONT_REGULAR);
	page_keepx(b, 0, left.u.local);
}

bool page_title_bar_build(PageBuild *b) {
	page_sync(b, title_bar_sync);
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "TitleBar",
	  "A window title-bar band: an app icon, title and subtitle, plus optional back and pane-toggle buttons. Opt into "
	  "window integration to make the band drag the window."
	);
	XtkNodeRef card = xtk_ref_local(ui_card(
	  b->txn, page_example(b, parent, "Icon, title, subtitle, back and pane-toggle buttons."), 0.0f,
	  XENT_FLEX_ALIGN_STRETCH, 0.0f
	));
	XtkLocalId bar  = xtk_titlebar_create(
	  b->txn, card,
	  &(XtkTitleBarProps) {
		.set        = XTK_TITLEBAR_TEXT_MASK
	                | XTK_TITLEBAR_SUBTITLE_MASK
	                | XTK_TITLEBAR_ICON_MASK
	                | XTK_TITLEBAR_SHOWBACK_MASK
	                | XTK_TITLEBAR_SHOWTOGGLE_MASK,
		.text       = "FluXent Gallery",
		.subtitle   = "Preview",
		.icon       = "Home",
		.showback   = true,
		.showtoggle = true,
	  }
	);
	xtk_titlebar_oninvoke(b->txn, xtk_ref_local(bar), page_post, page_bind(b, MSG_TB_BACK));
	page_on(b, bar, XTK_EVENT_TOGGLE, MSG_TB_PANE, 0);
	title_slots_example(b, parent);
	XtkNodeRef events
	  = xtk_ref_local(ui_card(b->txn, page_example(b, parent, "Button events."), 0.0f, XENT_FLEX_ALIGN_START, 16.0f));
	page_keepout(b, MSG_TB_BACK, page_note(b, events, clicks_text(b->app)));
	return true;
}
