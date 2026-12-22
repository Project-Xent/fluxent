#include "app.h"

static char const *const kHeroNames [] = {"Auto", "Top", "Bottom"};

static char const       *events_text(GalleryApp *g) {
	return gallery_fmt(g, "Action clicks: %d. Last close reason: %d.", g->model.tip_actions, g->model.tip_close_reason);
}

static void tip_sync(GalleryApp *g) {
	bool    open = g->model.tip_open;
	XtkCtrl tip  = g->live_control [MSG_TIP_OPEN];
	xtk_teachtip_setconstrain(&g->scene, tip, !g->model.tip_unconstrain, (XtkChangeStamp) {0});
	xtk_teachtip_setheroplacement(
	  &g->scene, tip, ( XtkTeachTipHeroPlacement ) g->model.tip_hero_place, (XtkChangeStamp) {0}
	);
	xtk_teachtip_setopen(&g->scene, tip, open, (XtkChangeStamp) {0});
	xtk_button_settext(&g->scene, g->live_extra [0], open ? "Hide tip" : "Show tip", 0, (XtkChangeStamp) {0});
	xtk_button_settext(
	  &g->scene, g->live_extra [1], gallery_fmt(g, "Hero: %s", kHeroNames [g->model.tip_hero_place]), 0,
	  (XtkChangeStamp) {0}
	);
	gallery_settext(g, g->live_output [MSG_TIP_OPEN], open ? "Tip is open." : "Tip is closed.");
	gallery_settext(g, g->live_output [MSG_TIP_ACTION], events_text(g));
}

bool page_teaching_tip_build(PageBuild *b) {
	page_sync(b, tip_sync);
	Model const *m      = &b->app->model;
	bool         open   = m->tip_open;
	XtkNodeRef   parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "TeachingTip", "A lightweight teaching surface with subtitle, action, and close affordances."
	);
	PageDemo demo = page_demo(
	  b, page_example(b, parent, "TeachingTip with HeroContent, custom Content, and ShouldConstrainToRootBounds.")
	);
	XtkNodeRef col = xtk_ref_local(ui_column(b->txn, demo.items, 8.0f, XENT_FLEX_ALIGN_START));
	XtkNodeRef row = xtk_ref_local(ui_row(b->txn, col, 8.0f, false));
	page_keepx(b, 0, page_button(b, row, open ? "Hide tip" : "Show tip", MSG_TIP_OPEN, 0));
	page_keepx(
	  b, 1, page_button(b, row, gallery_fmt(b->app, "Hero: %s", kHeroNames [m->tip_hero_place]), MSG_TIP_HERO_PLACE, 0)
	);
	page_checkbox(b, col, "Unconstrained to window bounds", m->tip_unconstrain, MSG_TIP_UNCONSTRAIN);
	page_keepout(b, MSG_TIP_OPEN, page_output(b, demo.row, open ? "Tip is open." : "Tip is closed."));
	XtkLocalId tip = xtk_teachtip_create(
	  b->txn, parent,
	  &(XtkTeachingTipProps) {
		.set           = XTK_TEACHTIP_TEXT_MASK
	                   | XTK_TEACHTIP_SUBTITLE_MASK
	                   | XTK_TEACHTIP_ICON_MASK
	                   | XTK_TEACHTIP_ACTION_MASK
	                   | XTK_TEACHTIP_ACTIONACCENT_MASK
	                   | XTK_TEACHTIP_UNTARGETED_MASK
	                   | XTK_TEACHTIP_CONSTRAIN_MASK
	                   | XTK_TEACHTIP_HEROPLACEMENT_MASK
	                   | XTK_TEACHTIP_OPEN_MASK,
		.text          = "Welcome to FluXent",
		.subtitle      = "Explore the WinUI 3 control gallery.",
		.icon          = "Lightbulb",
		.action        = "Got it",
		.actionaccent  = true,
		.untargeted    = true,
		.constrain     = !m->tip_unconstrain,
		.heroplacement = ( XtkTeachTipHeroPlacement ) m->tip_hero_place,
		.open          = open,
	  }
	);
	XtkLocalId hero = xtk_navslot_create(
	  b->txn, xtk_ref_local(tip),
	  &(XtkNavSlotProps) {.set = XTK_NAVSLOT_SLOT_MASK, .slot = ( XtkNavSlot ) XTK_TIP_SLOT_HERO}
	);
	XtkNodeRef banner = xtk_ref_local(ui_padded(b->txn, xtk_ref_local(hero), 0.0f, XENT_FLEX_ALIGN_CENTER, 12.0f));
	ui_color(b->txn, banner, XTK_PROP_STYLE_BG, xtk_color_rgba(0x00, 0x78, 0xd4, 0x33));
	ui_text(b->txn, banner, "HERO BANNER", 12.0f, FLUX_FONT_SEMI_BOLD);
	ui_text(b->txn, xtk_ref_local(tip), "Custom body content inside MainContentPresenter.", 12.0f, FLUX_FONT_REGULAR);
	xtk_teachtip_oninvoke(b->txn, xtk_ref_local(tip), page_post, page_bind(b, MSG_TIP_ACTION));
	xtk_teachtip_onclose(b->txn, xtk_ref_local(tip), page_post, page_bind(b, MSG_TIP_CLOSE));
	page_keep(b, MSG_TIP_OPEN, tip);
	XtkNodeRef card
	  = xtk_ref_local(ui_card(b->txn, page_example(b, parent, "Tip events."), 0.0f, XENT_FLEX_ALIGN_START, 16.0f));
	page_keepout(b, MSG_TIP_ACTION, page_note(b, card, events_text(b->app)));
	return true;
}
