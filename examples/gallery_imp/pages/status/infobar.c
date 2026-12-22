#include "app.h"

static char const *action_count_text(GalleryApp *g) {
	return gallery_fmt(g, "Action clicks: %d", g->model.bar_actions);
}

static void infobar_sync(GalleryApp *g) {
	xtk_infobar_setopen(
	  &g->scene, g->live_control [MSG_BAR_CUSTOM_TOGGLE], g->model.bar_custom_open, (XtkChangeStamp) {0}
	);
	xtk_infobar_seticonvisible(
	  &g->scene, g->live_control [MSG_BAR_CUSTOM_TOGGLE], g->model.bar_icon_vis, (XtkChangeStamp) {0}
	);
	xtk_button_settext(
	  &g->scene, g->live_extra [BAR_COUNT], g->model.bar_custom_open ? "Close InfoBar" : "Open InfoBar", 0,
	  (XtkChangeStamp) {0}
	);
	gallery_settext(g, g->live_output [MSG_BAR_ACTION], action_count_text(g));
	XtkTxn txn;
	for (int i = 0; i < BAR_COUNT; i++)
		if (g->model.bar_open [i] && g->live_extra [i] == XTK_CTRL_INVALID) g->rebuild_request = true;
	if (g->rebuild_request || !xtk_txn_begin(&g->scene, &txn)) return;
	for (int i = 0; i < BAR_COUNT; i++) {
		if (g->model.bar_open [i] || g->live_extra [i] == XTK_CTRL_INVALID) continue;
		xtk_txn_drop(&txn, xtk_ref_existing(g->live_extra [i]));
		g->live_extra [i] = XTK_CTRL_INVALID;
	}
	XtkBatchResult *result = xtk_txn_commit(&txn, NULL);
	if (result) xtk_batchresult_destroy(result);
}

bool page_infobar_build(PageBuild *b) {
	static char const *const kTitles [BAR_COUNT] = {"Informational", "Success", "Warning", "Error"};
	page_sync(b, infobar_sync);
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "InfoBar", "Use an InfoBar for essential status messages. Closing one just flips a model flag."
	);
	XtkNodeRef col = xtk_ref_local(ui_column(
	  b->txn, page_example(b, parent, "One bar per severity; close them, then restore."), 8.0f, XENT_FLEX_ALIGN_STRETCH
	));
	for (int i = 0; i < BAR_COUNT; i++) {
		if (!b->app->model.bar_open [i]) continue;
		XtkLocalId bar = xtk_infobar_create(
		  b->txn, col,
		  &(XtkInfoBarProps) {
			.set
		    = XTK_INFOBAR_TEXT_MASK | XTK_INFOBAR_MESSAGE_MASK | XTK_INFOBAR_SEVERITY_MASK | XTK_INFOBAR_CLOSABLE_MASK,
			.text     = kTitles [i],
			.message  = "Essential app message; closable like the real control.",
			.severity = ( uint32_t ) i,
			.closable = true,
		  }
		);
		xtk_infobar_onclose(b->txn, xtk_ref_local(bar), page_post, page_bind_i(b, MSG_BAR_CLOSE, i));
		page_keepx(b, i, bar);
	}
	XtkLocalId reset = page_button(b, col, "Restore all info bars", MSG_BARS_RESET, 0);
	xtk_txn_set(
	  b->txn, xtk_ref_local(reset), XTK_PROP_ALIGN_SELF,
	  (XtkValue) {.kind = XTK_VALUE_ENUM, .u.u32 = XENT_FLEX_ALIGN_START}, (XtkChangeStamp) {0}
	);
	page_keep(b, MSG_BARS_RESET, reset);
	{
		Model const *m   = &b->app->model;
		XtkNodeRef   ex2 = xtk_ref_local(ui_column(
		  b->txn,
		  page_example(b, parent, "Controlled IsOpen, ActionButton, custom Icon, IsIconVisible, and custom Content."),
		  8.0f, XENT_FLEX_ALIGN_STRETCH
		));
		XtkNodeRef   row = xtk_ref_local(ui_row(b->txn, ex2, 12.0f, false));
		page_keepx(
		  b, BAR_COUNT,
		  page_button(b, row, m->bar_custom_open ? "Close InfoBar" : "Open InfoBar", MSG_BAR_CUSTOM_TOGGLE, 0)
		);
		page_checkbox(b, row, "IsIconVisible", m->bar_icon_vis, MSG_BAR_ICON_VIS);
		page_keepout(b, MSG_BAR_ACTION, page_note(b, row, action_count_text(b->app)));
		XtkLocalId custom = xtk_infobar_create(
		  b->txn, ex2,
		  &(XtkInfoBarProps) {
			.set         = XTK_INFOBAR_TEXT_MASK
		                 | XTK_INFOBAR_MESSAGE_MASK
		                 | XTK_INFOBAR_SEVERITY_MASK
		                 | XTK_INFOBAR_CLOSABLE_MASK
		                 | XTK_INFOBAR_OPEN_MASK
		                 | XTK_INFOBAR_ICONVISIBLE_MASK
		                 | XTK_INFOBAR_ICON_MASK
		                 | XTK_INFOBAR_ACTION_MASK,
			.text        = "Syncing",
			.message     = "Background workspace sync in progress.",
			.severity    = XTK_INFOBAR_INFORMATIONAL,
			.closable    = true,
			.open        = m->bar_custom_open,
			.iconvisible = m->bar_icon_vis,
			.icon        = "Sync",
			.action      = "Retry",
		  }
		);
		xtk_infobar_oninvoke(b->txn, xtk_ref_local(custom), page_post, page_bind(b, MSG_BAR_ACTION));
		xtk_infobar_onclose(b->txn, xtk_ref_local(custom), page_post, page_bind(b, MSG_BAR_CUSTOM_TOGGLE));
		xtk_progress_create(
		  b->txn, xtk_ref_local(custom),
		  &(XtkProgressProps) {.set = XTK_PROGRESS_VALUE_MASK | XTK_PROGRESS_MAX_MASK, .value = 65.0f, .max = 100.0f}
		);
		page_keep(b, MSG_BAR_CUSTOM_TOGGLE, custom);
	}
	return true;
}
