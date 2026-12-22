#include "app.h"

static char const *expander_evts_text(GalleryApp *g) {
	return gallery_fmt(g, "Expanding: %d | Collapsed: %d", g->model.expand_expanding, g->model.expand_collapsed);
}

static void expander_sync(GalleryApp *g) {
	xtk_expander_setexpanded(&g->scene, g->live_control [MSG_EXPAND], g->model.expanded, (XtkChangeStamp) {0});
	xtk_expander_setexpanded(&g->scene, g->live_control [MSG_EXPAND_UP], g->model.expanded_up, (XtkChangeStamp) {0});
	xtk_checkbox_setchecked(&g->scene, g->live_control [MSG_CHECK_A], g->model.check_a, (XtkChangeStamp) {0});
	gallery_settext(g, g->live_output [MSG_EXPAND_UP], expander_evts_text(g));
}

bool page_expander_build(PageBuild *b) {
	page_sync(b, expander_sync);
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(b, parent, "Expander", "An Expander shows a header and reveals a content region when toggled.");
	XtkNodeRef ex  = page_example(b, parent, "An Expander with interactive content.");
	XtkLocalId exp = xtk_expander_create(
	  b->txn, ex,
	  &(XtkExpanderProps) {
		.set      = XTK_EXPANDER_TEXT_MASK | XTK_EXPANDER_EXPANDED_MASK,
		.text     = "This Expander is bound to the model",
		.expanded = b->app->model.expanded,
	  }
	);
	XtkNodeRef ref = xtk_ref_local(exp);
	xtk_expander_ontoggle(b->txn, ref, page_post, page_bind(b, MSG_EXPAND));
	xtk_expander_onexpanding(b->txn, ref, page_post, page_bind(b, MSG_EXPAND_EXPANDING));
	xtk_expander_oncollapsed(b->txn, ref, page_post, page_bind(b, MSG_EXPAND_COLLAPSED));
	ui_text(b->txn, ref, "Anything can live in here — it is a normal container.", 14.0f, FLUX_FONT_REGULAR);
	XtkLocalId box
	  = page_checkbox(b, ref, "Even this checkbox from the CheckBox page", b->app->model.check_a, MSG_CHECK_A);
	page_keep(b, MSG_EXPAND, exp);
	page_keep(b, MSG_CHECK_A, box);
	{
		PageDemo demo
		  = page_demo(b, page_example(b, parent, "ExpandDirection::Up with separate Expanding / Collapsed events."));
		XtkLocalId up = xtk_expander_create(
		  b->txn, demo.items,
		  &(XtkExpanderProps) {
			.set       = XTK_EXPANDER_TEXT_MASK | XTK_EXPANDER_EXPANDED_MASK | XTK_EXPANDER_DIRECTION_MASK,
			.text      = "Expands upward above the header",
			.expanded  = b->app->model.expanded_up,
			.direction = XTK_EXPAND_UP,
		  }
		);
		XtkNodeRef uref = xtk_ref_local(up);
		xtk_expander_ontoggle(b->txn, uref, page_post, page_bind(b, MSG_EXPAND_UP));
		xtk_expander_onexpanding(b->txn, uref, page_post, page_bind(b, MSG_EXPAND_EXPANDING));
		xtk_expander_oncollapsed(b->txn, uref, page_post, page_bind(b, MSG_EXPAND_COLLAPSED));
		ui_text(b->txn, uref, "Upward content panel above the header.", 14.0f, FLUX_FONT_REGULAR);
		page_keep(b, MSG_EXPAND_UP, up);
		page_keepout(b, MSG_EXPAND_UP, page_output(b, demo.row, expander_evts_text(b->app)));
	}
	return true;
}
