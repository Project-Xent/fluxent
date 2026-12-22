#include "app.h"

static char const *const kModes []     = {"Inline", "CompactInline", "Overlay", "CompactOverlay"};
static char const *const kNavLabels [] = {"People", "Globe", "Message", "Mail"};

static char const       *content_text(GalleryApp *g) {
	int nav = g->model.split_nav;
	return nav >= 0 && nav < 4 ? gallery_fmt(g, "%s Page", kNavLabels [nav]) : "";
}

static char const *split_evts_text(GalleryApp *g) { return gallery_fmt(g, "Pane events: %d", g->model.split_evts); }

static void        split_view_sync(GalleryApp *g) {
	XtkCtrl view = g->live_control [MSG_SPLIT_TOGGLE];
	xtk_splitview_setopen(&g->scene, view, g->model.split_open, (XtkChangeStamp) {0});
	xtk_splitview_setdisplay(&g->scene, view, ( uint32_t ) g->model.split_mode, (XtkChangeStamp) {0});
	xtk_splitview_setplacement(
	  &g->scene, view, g->model.split_right ? XTK_SPLITVIEW_RIGHT : XTK_SPLITVIEW_LEFT, (XtkChangeStamp) {0}
	);
	xtk_splitview_setopenlen(&g->scene, view, g->model.split_open_len, (XtkChangeStamp) {0});
	xtk_splitview_setcompactlen(&g->scene, view, g->model.split_compact_len, (XtkChangeStamp) {0});
	xtk_splitview_setoverlaymode(
	  &g->scene, view, g->model.split_scrim ? XTK_LIGHT_DISMISS_ON : XTK_LIGHT_DISMISS_AUTO, (XtkChangeStamp) {0}
	);
	xtk_checkbox_setchecked(&g->scene, g->live_control [MSG_SPLIT_OPEN], g->model.split_open, (XtkChangeStamp) {0});
	gallery_settext(g, g->live_output [MSG_SPLIT_NAV], content_text(g));
	gallery_settext(g, g->live_output [MSG_SPLIT_EVT], split_evts_text(g));
}

static void pane_items(PageBuild *b, XtkNodeRef pane) {
	XtkNodeRef column = xtk_ref_local(ui_column(b->txn, pane, 12.0f, XENT_FLEX_ALIGN_STRETCH));
	xtk_text_create(
	  b->txn, column,
	  &(XtkTextProps) {
		.set
	    = XTK_TEXT_TEXT_MASK | XTK_TEXT_FONTSIZE_MASK | XTK_TEXT_FONTWEIGHT_MASK | XTK_TEXT_ML_MASK | XTK_TEXT_MT_MASK,
		.text       = "PANE CONTENT",
		.fontsize   = 14.0f,
		.fontweight = FLUX_FONT_SEMI_BOLD,
		.ml         = 60.0f,
		.mt         = 12.0f,
	  }
	);
	for (int i = 0; i < 4; i++) {
		XtkLocalId item = ui_button(b->txn, column, kNavLabels [i], kNavLabels [i], XTK_BUTTON_SUBTLE);
		page_on(b, item, XTK_EVENT_INVOKE, MSG_SPLIT_NAV, i);
	}
}

static XtkNodeRef option_column(PageBuild *b, XtkNodeRef parent, char const *header) {
	XtkNodeRef column = xtk_ref_local(ui_column(b->txn, parent, 4.0f, XENT_FLEX_ALIGN_START));
	ui_text(b->txn, column, header, 14.0f, FLUX_FONT_REGULAR);
	return column;
}

static void length_slider(PageBuild *b, XtkNodeRef parent, char const *header, int tag, float lo, float hi, float v) {
	XtkNodeRef column = option_column(b, parent, header);
	XtkLocalId slider = xtk_slider_create(
	  b->txn, column,
	  &(XtkSliderProps) {
		.set
	    = XTK_SLIDER_W_MASK | XTK_SLIDER_MIN_MASK | XTK_SLIDER_MAX_MASK | XTK_SLIDER_VALUE_MASK | XTK_SLIDER_STEP_MASK,
		.w     = 196.0f,
		.min   = lo,
		.max   = hi,
		.value = v,
		.step  = 8.0f,
	  }
	);
	xtk_slider_onchange(b->txn, xtk_ref_local(slider), page_post, page_bind(b, tag));
}

static void options(PageBuild *b, XtkNodeRef parent) {
	Model const *m      = &b->app->model;
	XtkNodeRef   column = xtk_ref_local(ui_column(b->txn, parent, 12.0f, XENT_FLEX_ALIGN_START));
	XtkLocalId   open   = page_checkbox(b, column, "IsPaneOpen", m->split_open, MSG_SPLIT_OPEN);
	page_keep(b, MSG_SPLIT_OPEN, open);
	page_checkbox(b, column, "Pane on right", m->split_right, MSG_SPLIT_PLACE);
	XtkNodeRef mode  = option_column(b, column, "DisplayMode");
	XtkLocalId combo = xtk_combo_create(
	  b->txn, mode, &(XtkComboProps) {.set = XTK_COMBO_W_MASK | XTK_COMBO_SEL_MASK, .w = 196.0f, .sel = m->split_mode}
	);
	xtk_txn_setitems(b->txn, xtk_ref_local(combo), kModes, 4);
	xtk_combo_onselect(b->txn, xtk_ref_local(combo), page_post, page_bind(b, MSG_SPLIT_MODE));
	length_slider(b, column, "OpenPaneLength", MSG_SPLIT_OPENLEN, 128.0f, 500.0f, m->split_open_len);
	length_slider(b, column, "CompactPaneLength", MSG_SPLIT_COMPACTLEN, 24.0f, 128.0f, m->split_compact_len);
	page_checkbox(b, column, "LightDismissOverlayMode: On", m->split_scrim, MSG_SPLIT_SCRIM);
	page_keepout(b, MSG_SPLIT_EVT, page_note(b, column, split_evts_text(b->app)));
}

static void content_area(PageBuild *b, XtkNodeRef body) {
	XtkNodeRef column = xtk_ref_local(ui_column(b->txn, body, 12.0f, XENT_FLEX_ALIGN_START));
	xtk_text_create(
	  b->txn, column,
	  &(XtkTextProps) {
		.set
	    = XTK_TEXT_TEXT_MASK | XTK_TEXT_FONTSIZE_MASK | XTK_TEXT_FONTWEIGHT_MASK | XTK_TEXT_ML_MASK | XTK_TEXT_MT_MASK,
		.text       = "SPLITVIEW CONTENT",
		.fontsize   = 14.0f,
		.fontweight = FLUX_FONT_SEMI_BOLD,
		.ml         = 12.0f,
		.mt         = 12.0f,
	  }
	);
	XtkLocalId text = xtk_text_create(
	  b->txn, column,
	  &(XtkTextProps) {
		.set      = XTK_TEXT_TEXT_MASK | XTK_TEXT_FONTSIZE_MASK | XTK_TEXT_ML_MASK,
		.text     = content_text(b->app),
		.fontsize = 14.0f,
		.ml       = 12.0f,
	  }
	);
	page_keepout(b, MSG_SPLIT_NAV, text);
}

bool page_split_view_build(PageBuild *b) {
	page_sync(b, split_view_sync);
	Model const *m      = &b->app->model;
	XtkNodeRef   parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "SplitView",
	  "A collapsible side pane beside main content: Inline and CompactInline push the content; Overlay and "
	  "CompactOverlay float the pane over it."
	);
	XtkNodeRef example = page_example(b, parent, "A basic SplitView.");
	XtkNodeRef row     = xtk_ref_local(ui_row(b->txn, example, 24.0f, true));
	XtkLocalId view    = xtk_splitview_create(
	  b->txn, row,
	  &(XtkSplitViewProps) {
		.set         = XTK_SPLITVIEW_W_MASK
	                 | XTK_SPLITVIEW_H_MASK
	                 | XTK_SPLITVIEW_OPEN_MASK
	                 | XTK_SPLITVIEW_DISPLAY_MASK
	                 | XTK_SPLITVIEW_PLACEMENT_MASK
	                 | XTK_SPLITVIEW_OPENLEN_MASK
	                 | XTK_SPLITVIEW_COMPACTLEN_MASK
	                 | XTK_SPLITVIEW_OVERLAYMODE_MASK,
		.w           = 400.0f,
		.h           = 300.0f,
		.open        = m->split_open,
		.display     = ( uint32_t ) m->split_mode,
		.placement   = m->split_right ? XTK_SPLITVIEW_RIGHT : XTK_SPLITVIEW_LEFT,
		.openlen     = m->split_open_len,
		.compactlen  = m->split_compact_len,
		.overlaymode = m->split_scrim ? XTK_LIGHT_DISMISS_ON : XTK_LIGHT_DISMISS_AUTO,
	  }
	);
	XtkNodeRef body = xtk_ref_local(xtk_splitbody_create(b->txn, xtk_ref_local(view), NULL));
	xtk_splitview_onopen(b->txn, xtk_ref_local(view), page_post, page_bind(b, MSG_SPLIT_OPEN));
	xtk_splitview_onopening(b->txn, xtk_ref_local(view), page_post, page_bind(b, MSG_SPLIT_EVT));
	xtk_splitview_onopened(b->txn, xtk_ref_local(view), page_post, page_bind(b, MSG_SPLIT_EVT));
	xtk_splitview_onclosing(b->txn, xtk_ref_local(view), page_post, page_bind(b, MSG_SPLIT_EVT));
	xtk_splitview_onclosed(b->txn, xtk_ref_local(view), page_post, page_bind(b, MSG_SPLIT_EVT));
	XtkNodeRef pane = xtk_ref_local(xtk_splitpane_create(b->txn, xtk_ref_local(view), NULL));
	content_area(b, body);
	pane_items(b, pane);
	options(b, row);
	page_keep(b, MSG_SPLIT_TOGGLE, view);
	return true;
}
