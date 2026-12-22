#include "app.h"

static void flip_page(GalleryApp *g, XtkTxn *txn, XtkNodeRef parent, int i) {
	static char const *const kTitles [] = {"Sunrise", "Forest", "Ocean", "Dunes", "Aurora"};
	XtkLocalId               card       = ui_card(txn, parent, 0.0f, XENT_FLEX_ALIGN_CENTER, 16.0f);
	ui_center(txn, card);
	ui_text(txn, xtk_ref_local(card), kTitles [i], 32.0f, FLUX_FONT_SEMI_BOLD);
	ui_text(txn, xtk_ref_local(card), gallery_fmt(g, "Page %d of 5", i + 1), 13.0f, FLUX_FONT_REGULAR);
}

static void flip_sync(GalleryApp *g) {
	xtk_flip_setsel(&g->scene, g->live_control [MSG_FLIP_SELECT], g->model.flip_page, (XtkChangeStamp) {0});
	xtk_pips_setsel(&g->scene, g->live_output [MSG_FLIP_SELECT], g->model.flip_page, (XtkChangeStamp) {0});
	xtk_pips_setsel(&g->scene, g->live_control [MSG_PIPS_WRAP], g->model.pips_wrap_sel, (XtkChangeStamp) {0});
	gallery_settext(g, g->live_output [MSG_PIPS_WRAP], gallery_fmt(g, "Page %d of 5", g->model.pips_wrap_sel + 1));
	xtk_pips_setsel(&g->scene, g->live_control [MSG_PIPS_ENDLESS], g->model.pips_endless_sel, (XtkChangeStamp) {0});
	gallery_settext(g, g->live_output [MSG_PIPS_ENDLESS], gallery_fmt(g, "Page %d", g->model.pips_endless_sel + 1));
}

bool page_flipview_build(PageBuild *b) {
	page_sync(b, flip_sync);
	int        sel    = b->app->model.flip_page;
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "FlipView",
	  "One page at a time: hover for the nav arrows, use the wheel or arrow keys, or drive it from the PipsPager below "
	  "— both post the same message."
	);
	XtkNodeRef col  = xtk_ref_local(ui_column(
	  b->txn, page_example(b, parent, "FlipView + PipsPager sharing one selected index."), 12.0f, XENT_FLEX_ALIGN_CENTER
	));
	XtkLocalId flip = xtk_flip_create(
	  b->txn, col,
	  &(XtkFlipProps) {
		.set = XTK_FLIP_W_MASK | XTK_FLIP_H_MASK | XTK_FLIP_SEL_MASK, .w = 560.0f, .h = 300.0f, .sel = sel}
	);
	for (int i = 0; i < 5; i++) flip_page(b->app, b->txn, xtk_ref_local(flip), i);
	xtk_flip_onselect(b->txn, xtk_ref_local(flip), page_post, page_bind(b, MSG_FLIP_SELECT));
	XtkLocalId pips = xtk_pips_create(
	  b->txn, col,
	  &(XtkPipsProps) {
		.set   = XTK_PIPS_SEL_MASK | XTK_PIPS_NITEM_MASK | XTK_PIPS_NAV_MASK,
		.sel   = sel,
		.nitem = 5,
		.nav   = XTK_PIPS_NAV_ON_HOVER,
	  }
	);
	xtk_pips_onselect(b->txn, xtk_ref_local(pips), page_post, page_bind(b, MSG_FLIP_SELECT));
	page_keep(b, MSG_FLIP_SELECT, flip);
	page_keepout(b, MSG_FLIP_SELECT, pips);
	XtkNodeRef wex = page_example(b, parent, "PipsPager with WrapMode=Wrap, Prev=Visible, Next=OnHover.");
	PageDemo   wd  = page_demo(b, wex);
	XtkLocalId wp  = xtk_pips_create(
	  b->txn, wd.items,
	  &(XtkPipsProps) {
		.set
	    = XTK_PIPS_SEL_MASK | XTK_PIPS_NITEM_MASK | XTK_PIPS_WRAP_MASK | XTK_PIPS_PREVVIS_MASK | XTK_PIPS_NEXTVIS_MASK,
		.sel     = b->app->model.pips_wrap_sel,
		.nitem   = 5,
		.wrap    = XTK_PIPS_WRAP_WRAP,
		.prevvis = XTK_PIPS_NAV_VISIBLE,
		.nextvis = XTK_PIPS_NAV_ON_HOVER,
	  }
	);
	xtk_pips_onselect(b->txn, xtk_ref_local(wp), page_post, page_bind(b, MSG_PIPS_WRAP));
	page_keep(b, MSG_PIPS_WRAP, wp);
	page_keepout(
	  b, MSG_PIPS_WRAP, page_output(b, wd.row, gallery_fmt(b->app, "Page %d of 5", b->app->model.pips_wrap_sel + 1))
	);
	PageDemo endless = page_demo(
	  b, page_example(b, parent, "PipsPager without a known page count: a negative count keeps adding pages.")
	);
	XtkLocalId ep = xtk_pips_create(
	  b->txn, endless.items,
	  &(XtkPipsProps) {
		.set     = XTK_PIPS_SEL_MASK | XTK_PIPS_NITEM_MASK | XTK_PIPS_PREVVIS_MASK | XTK_PIPS_NEXTVIS_MASK,
		.sel     = b->app->model.pips_endless_sel,
		.nitem   = -1,
		.prevvis = XTK_PIPS_NAV_VISIBLE,
		.nextvis = XTK_PIPS_NAV_VISIBLE,
	  }
	);
	xtk_pips_onselect(b->txn, xtk_ref_local(ep), page_post, page_bind(b, MSG_PIPS_ENDLESS));
	page_keep(b, MSG_PIPS_ENDLESS, ep);
	page_keepout(
	  b, MSG_PIPS_ENDLESS,
	  page_output(b, endless.row, gallery_fmt(b->app, "Page %d", b->app->model.pips_endless_sel + 1))
	);
	return true;
}
