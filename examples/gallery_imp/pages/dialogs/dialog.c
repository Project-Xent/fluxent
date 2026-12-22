#include "app.h"

static char const *result_text(GalleryApp *g) {
	static char const *const kResults [] = {"Cancelled", "Deleted", "Secondary"};
	int                      r           = g->model.dialog_result;
	return gallery_fmt(
	  g, "Last result: %s | Closing events: %d", r >= 0 && r <= 2 ? kResults [r] : "(none yet)",
	  g->model.dialog_closings
	);
}

static void dialog_sync(GalleryApp *g) {
	XtkCtrl dlg = g->live_control [MSG_DIALOG_OPEN];
	xtk_dialog_setprimaryenabled(&g->scene, dlg, g->model.dialog_primary_en, (XtkChangeStamp) {0});
	xtk_dialog_setfullsize(&g->scene, dlg, g->model.dialog_full, (XtkChangeStamp) {0});
	xtk_dialog_setclosable(&g->scene, dlg, !g->model.dialog_lock, (XtkChangeStamp) {0});
	xtk_dialog_setopen(&g->scene, dlg, g->model.dialog_open, (XtkChangeStamp) {0});
	xtk_checkbox_setchecked(&g->scene, g->live_extra [0], g->model.dialog_lock, (XtkChangeStamp) {0});
	xtk_checkbox_setchecked(&g->scene, g->live_extra [1], g->model.dialog_lock, (XtkChangeStamp) {0});
	gallery_settext(g, g->live_output [MSG_DIALOG_RESULT], result_text(g));
}

bool page_dialog_build(PageBuild *b) {
	page_sync(b, dialog_sync);
	Model const *m      = &b->app->model;
	XtkNodeRef   parent = xtk_ref_local(b->content);
	page_header(b, parent, "ContentDialog", "A modal dialog controlled by the model: open while a flag is true.");
	PageDemo demo = page_demo(
	  b,
	  page_example(
		b, parent, "A dialog with Delete / Cancel buttons, enabled toggles, FullSizeDesired, and cancellable Closing."
	  )
	);
	XtkNodeRef col = xtk_ref_local(ui_column(b->txn, demo.items, 8.0f, XENT_FLEX_ALIGN_START));
	page_button(b, col, "Show dialog", MSG_DIALOG_OPEN, 0);
	page_checkbox(b, col, "IsPrimaryButtonEnabled", m->dialog_primary_en, MSG_DIALOG_PRIMARY_EN);
	page_checkbox(b, col, "FullSizeDesired", m->dialog_full, MSG_DIALOG_FULL);
	page_keepx(b, 0, page_checkbox(b, col, "Cancel Closing event", m->dialog_lock, MSG_DIALOG_LOCK));
	page_keepout(b, MSG_DIALOG_RESULT, page_output(b, demo.row, result_text(b->app)));
	XtkLocalId dialog = xtk_dialog_create(
	  b->txn, parent,
	  &(XtkDialogProps) {
		.set             = XTK_DIALOG_TEXT_MASK
	                     | XTK_DIALOG_PRIMARY_MASK
	                     | XTK_DIALOG_SECONDARY_MASK
	                     | XTK_DIALOG_CLOSE_MASK
	                     | XTK_DIALOG_DEFAULT_BUTTON_MASK
	                     | XTK_DIALOG_PRIMARY_ENABLED_MASK
	                     | XTK_DIALOG_FULL_SIZE_MASK
	                     | XTK_DIALOG_CLOSABLE_MASK
	                     | XTK_DIALOG_OPEN_MASK,
		.text            = "Delete file?",
		.primary         = "Delete",
		.secondary       = "Archive",
		.close           = "Cancel",
		.default_button  = XTK_DIALOG_BUTTON_CLOSE,
		.primary_enabled = m->dialog_primary_en,
		.full_size       = m->dialog_full,
		.closable        = !m->dialog_lock,
		.open            = m->dialog_open,
	  }
	);
	xtk_dialog_onclosing(b->txn, xtk_ref_local(dialog), page_post, page_bind(b, MSG_DIALOG_CLOSING));
	xtk_dialog_onclose(b->txn, xtk_ref_local(dialog), page_post, page_bind(b, MSG_DIALOG_RESULT));
	ui_text(
	  b->txn, xtk_ref_local(dialog), "This file will be permanently removed. This cannot be undone.", 14.0f,
	  FLUX_FONT_REGULAR
	);
	page_keepx(b, 1, page_checkbox(b, xtk_ref_local(dialog), "Cancel Closing event", m->dialog_lock, MSG_DIALOG_LOCK));
	page_keep(b, MSG_DIALOG_OPEN, dialog);
	return true;
}
