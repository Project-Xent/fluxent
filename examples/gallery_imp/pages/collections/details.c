#include "app.h"

#include <math.h>

#define DET_CELL_PAD 8.0f
#define DET_SLOT_ROW DET_COLS

static int              det_built [DET_COLS];
static bool             det_hidden_built [DET_COLS];
static int              det_nvis;

static XtkTextAlign     det_align(int col) { return col == 3 ? XTK_TEXT_RIGHT : XTK_TEXT_LEFT; }

static XtkSortDirection det_sort(Model const *m, int col) {
	return m->det_sort != col ? XTK_SORT_NONE : m->det_desc ? XTK_SORT_DESCENDING : XTK_SORT_ASCENDING;
}

static uint32_t det_reorder(void *arg, XtkEvent const *event) {
	GalleryBind const *bind = ( GalleryBind const * ) arg;
	gallery_post(bind->app, (XtkMsg) {.tag = MSG_DET_REORDER, .d = bind->i, .i = event->payload.u.i32});
	return XTK_EVENT_HANDLED;
}

static void det_column(PageBuild *b, XtkNodeRef header, int slot, int col) {
	Model const *m     = &b->app->model;
	XtkLocalId   local = xtk_colitem_create(
	  b->txn, header,
	  &(XtkColumnProps) {
		.set   = XTK_COLUMN_W_MASK
	           | XTK_COLUMN_MINW_MASK
	           | XTK_COLUMN_MAXW_MASK
	           | XTK_COLUMN_ALIGN_MASK
	           | XTK_COLUMN_TEXT_MASK
	           | XTK_COLUMN_SORT_MASK,
		.w     = m->det_width [col],
		.minw  = 80.0f,
		.maxw  = 480.0f,
		.align = det_align(col),
		.text  = kDetHeaders [col],
		.sort  = det_sort(m, col),
	  }
	);
	XtkNodeRef ref = xtk_ref_local(local);
	xtk_colitem_oninvoke(b->txn, ref, page_post, page_bind_i(b, MSG_DET_SORT, col));
	xtk_colitem_onresize(b->txn, ref, page_post, page_bind_i(b, MSG_DET_RESIZE, col));
	xtk_colitem_onfit(b->txn, ref, page_post, page_bind_i(b, MSG_DET_FIT, col));
	xtk_colitem_onreorder(b->txn, ref, det_reorder, page_bind_i(b, MSG_DET_REORDER, col));
	page_keepx(b, slot, local);
}

static void det_row(PageBuild *b, XtkNodeRef parent, int r, int const rows [DET_ROWS]) {
	Model const *m   = &b->app->model;
	XtkNodeRef   row = xtk_ref_local(ui_row(b->txn, parent, 0.0f, false));
	int          vis = 0;
	for (int p = 0; p < DET_COLS; p++) {
		int col = m->det_order [p];
		if (m->det_hidden [col]) continue;
		XtkLocalId cell = xtk_text_create(
		  b->txn, row,
		  &(XtkTextProps) {
			.set       = XTK_TEXT_TEXT_MASK
		               | XTK_TEXT_FONTSIZE_MASK
		               | XTK_TEXT_TEXTALIGN_MASK
		               | XTK_TEXT_TEXTWRAP_MASK
		               | XTK_TEXT_TRIM_MASK
		               | XTK_TEXT_W_MASK
		               | XTK_TEXT_ML_MASK
		               | XTK_TEXT_MR_MASK,
			.text      = gallery_det_cell(rows [r], col),
			.fontsize  = col ? 12.0f : 14.0f,
			.textalign = det_align(col),
			.textwrap  = false,
			.trim      = XTK_TRIM_CHAR_ELLIPSIS,
			.w         = m->det_width [col] - 2.0f * DET_CELL_PAD,
			.ml        = DET_CELL_PAD,
			.mr        = DET_CELL_PAD,
		  }
		);
		page_keepx(b, DET_SLOT_ROW + r * DET_COLS + vis, cell);
		vis++;
	}
}

static void det_sync_cells(GalleryApp *g, int const rows [DET_ROWS]) {
	for (int r = 0; r < DET_ROWS; r++) {
		int vis = 0;
		for (int p = 0; p < DET_COLS; p++) {
			int col = g->model.det_order [p];
			if (g->model.det_hidden [col]) continue;
			XtkCtrl cell = g->live_extra [DET_SLOT_ROW + r * DET_COLS + vis];
			gallery_settext(g, cell, gallery_det_cell(rows [r], col));
			xtk_ctrl_setf32(
			  &g->scene, cell, XTK_PROP_WIDTH, g->model.det_width [col] - 2.0f * DET_CELL_PAD, (XtkChangeStamp) {0}
			);
			vis++;
		}
	}
}

static void det_sync(GalleryApp *g) {
	Model const *m = &g->model;
	for (int p = 0; p < DET_COLS; p++)
		if (det_built [p] != m->det_order [p] || det_hidden_built [p] != m->det_hidden [p]) g->rebuild_request = true;
	if (g->rebuild_request) return;
	int vis = 0;
	for (int p = 0; p < DET_COLS; p++) {
		int col = m->det_order [p];
		if (m->det_hidden [col]) continue;
		xtk_colitem_setw(&g->scene, g->live_extra [vis], m->det_width [col], (XtkChangeStamp) {0});
		xtk_colitem_setsort(&g->scene, g->live_extra [vis], det_sort(m, col), (XtkChangeStamp) {0});
		vis++;
	}
	int rows [DET_ROWS];
	gallery_det_rows(m, rows);
	det_sync_cells(g, rows);
}

static void det_toolbar(PageBuild *b, XtkNodeRef card) {
	Model const *m   = &b->app->model;
	XtkNodeRef   bar = xtk_ref_local(ui_row(b->txn, card, 12.0f, true));
	for (int col = 1; col < DET_COLS; col++) {
		XtkLocalId cb = xtk_checkbox_create(
		  b->txn, bar,
		  &(XtkCheckBoxProps) {
			.set     = XTK_CHECKBOX_TEXT_MASK | XTK_CHECKBOX_CHECKED_MASK,
			.text    = kDetHeaders [col],
			.checked = !m->det_hidden [col],
		  }
		);
		xtk_checkbox_onchange(b->txn, xtk_ref_local(cb), page_post, page_bind_i(b, MSG_DET_TOGGLE_COL, col));
	}
	page_button(b, bar, "Size all to fit", MSG_DET_FIT_ALL, 0);
}

bool page_details_build(PageBuild *b) {
	page_sync(b, det_sync);
	Model const *m      = &b->app->model;
	XtkNodeRef   parent = xtk_ref_local(b->content);
	page_header(b, parent, "Details header", "File Explorer's column header over a list, as Files builds it.");
	XtkNodeRef card = page_example(
	  b, parent, "Click to sort, drag/double-click/keyboard splitter to resize, drag or Alt+Left/Right to reorder."
	);
	det_toolbar(b, card);
	XtkNodeRef list   = xtk_ref_local(xtk_list_create(
	  b->txn, card,
	  &(XtkListProps) {
		.set   = XTK_LIST_H_MASK | XTK_LIST_SEL_MASK | XTK_LIST_NITEM_MASK | XTK_LIST_ITEMH_MASK,
		.h     = 420.0f,
		.sel   = -1,
		.nitem = DET_ROWS,
		.itemh = 36.0f,
	  }
	));
	XtkNodeRef top    = xtk_ref_local(xtk_container_create(
	  b->txn, list,
	  &(XtkContainerProps) {
		.set  = XTK_CONTAINER_DIR_MASK
	          | XTK_CONTAINER_PL_MASK
	          | XTK_CONTAINER_PR_MASK
	          | XTK_CONTAINER_FITW_MASK
	          | XTK_CONTAINER_FITH_MASK,
		.dir  = XTK_STACK_ROW,
		.pl   = 16.0f,
		.pr   = 12.0f,
		.fitw = true,
		.fith = true,
	  }
	));
	XtkNodeRef header = xtk_ref_local(xtk_colheader_create(b->txn, top, &(XtkColHeaderProps) {0}));
	det_nvis          = 0;
	for (int p = 0; p < DET_COLS; p++) {
		det_built [p]        = m->det_order [p];
		det_hidden_built [p] = m->det_hidden [p];
		if (!m->det_hidden [m->det_order [p]]) det_column(b, header, det_nvis++, m->det_order [p]);
	}
	int rows [DET_ROWS];
	gallery_det_rows(m, rows);
	for (int r = 0; r < DET_ROWS; r++)
		det_row(b, xtk_ref_local(xtk_txn_create(b->txn, XTK_CTRL_LISTITEM, list, xtk_ref_none(), NULL, 0)), r, rows);
	return true;
}
