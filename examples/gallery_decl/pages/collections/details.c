#include "gallery.h"

#define DET_CELL_PAD 8.0f

typedef struct DetailsEnv {
	Model const *m;
	int          rows [DET_ROWS];
} DetailsEnv;

static XtkTextAlign det_align(int col) { return col == 3 ? XTK_TEXT_RIGHT : XTK_TEXT_LEFT; }

static XtkEl       *details_column(XtkUi *ui, Model const *m, int col) {
	XtkSortDirection sort = m->det_sort != col ? XTK_SORT_NONE : m->det_desc ? XTK_SORT_DESCENDING : XTK_SORT_ASCENDING;
	return xtk_colitem(
	  ui, kDetHeaders [col],
	  (XtkColItemDesc) {
		.width     = m->det_width [col],
		.min_width = 80.0f,
		.max_width = 480.0f,
		.align     = det_align(col),
		.sort      = sort,
		.click     = xtk_msg_i(MSG_DET_SORT, col),
		.resize    = xtk_msg_i(MSG_DET_RESIZE, col),
		.fit       = xtk_msg_i(MSG_DET_FIT, col),
		.reorder   = (XtkMsg) {.tag = MSG_DET_REORDER, .d = col},
	}
	);
}

static XtkEl *details_header(XtkUi *ui, Model const *m) {
	XtkEl **kids = xtk_children_alloc(ui, DET_COLS + 1);
	int     n    = 0;
	for (int i = 0; i < DET_COLS; i++) {
		int col = m->det_order [i];
		if (!m->det_hidden [col]) kids [n++] = details_column(ui, m, col);
	}
	kids [n]                      = XTK_END;
	XtkMenuItemDesc const menu [] = {
	  {.label    = "Date modified",
	   .kind    = XTK_MENU_ITEM_TOGGLE,
	   .checked = !m->det_hidden [1],
	   .click   = xtk_msg_i(MSG_DET_TOGGLE_COL, 1)},
	  {.label    = "Type",
	   .kind    = XTK_MENU_ITEM_TOGGLE,
	   .checked = !m->det_hidden [2],
	   .click   = xtk_msg_i(MSG_DET_TOGGLE_COL, 2)},
	  {.label    = "Size",
	   .kind    = XTK_MENU_ITEM_TOGGLE,
	   .checked = !m->det_hidden [3],
	   .click   = xtk_msg_i(MSG_DET_TOGGLE_COL, 3)},
	  {0},
	  {.label = "Size all columns to fit", .icon = "AutoEnhanceOn", .click = xtk_msg(MSG_DET_FIT_ALL)},
	};
	XtkEl *hdr = xtk_colheader_scroll(xtk_colheader(ui, kids), m->det_scroll_x, xtk_msg(MSG_DET_SCROLL));
	return xtk_context_menu(ui, hdr, menu, 5);
}

static XtkEl *details_row(XtkUi *ui, void *env, int index) {
	DetailsEnv const *e    = ( DetailsEnv const * ) env;
	int               r    = e->rows [index];
	XtkEl           **kids = xtk_children_alloc(ui, DET_COLS + 1);
	int               n    = 0;
	for (int i = 0; i < DET_COLS; i++) {
		int col = e->m->det_order [i];
		if (e->m->det_hidden [col]) continue;
		XtkEl *cell = xtk_text(
		  ui, gallery_det_cell(r, col),
		  (XtkTextDesc) {
			.size   = col ? 12.0f : 14.0f,
			.align  = det_align(col),
			.nowrap = true,
			.trim   = XTK_TRIM_CHAR_ELLIPSIS,
		  }
		);
		kids [n++] = xtk_margin(
		  xtk_sized(cell, e->m->det_width [col] - 2.0f * DET_CELL_PAD, NAN),
		  (XentInsets) {DET_CELL_PAD, 0, DET_CELL_PAD, 0}
		);
	}
	kids [n]                          = XTK_END;
	XtkMenuItemDesc const row_menu [] = {
	  {"Open item", "OpenInNewWindow", false, xtk_msg_i(MSG_DET_CTX, 100 + r)},
	  {"Copy name", "Copy", false, xtk_msg_i(MSG_DET_CTX, 200 + r)},
	  {0},
	  {"Properties", "Info", false, xtk_msg_i(MSG_DET_CTX, 300 + r)},
	};
	return xtk_context_menu(ui, xtk_row(ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER}, kids), row_menu, 4);
}

static XtkEl *details_toolbar(XtkUi *ui, Model const *m) {
	return xtk_row(
	  ui, (XtkStackDesc) {.gap = 12, .align = XENT_FLEX_ALIGN_CENTER, .wrap = XENT_FLEX_WRAP},
	  xtk_kids(
		xtk_checkbox(
		  ui, "Date modified",
		  (XtkToggleDesc) {.checked = !m->det_hidden [1], .change = xtk_msg_i(MSG_DET_TOGGLE_COL, 1)}
		),
		xtk_checkbox(
		  ui, "Type", (XtkToggleDesc) {.checked = !m->det_hidden [2], .change = xtk_msg_i(MSG_DET_TOGGLE_COL, 2)}
		),
		xtk_checkbox(
		  ui, "Size", (XtkToggleDesc) {.checked = !m->det_hidden [3], .change = xtk_msg_i(MSG_DET_TOGGLE_COL, 3)}
		),
		xtk_button(ui, "Size all to fit", (XtkButtonDesc) {.click = xtk_msg(MSG_DET_FIT_ALL)})
	  )
	);
}

static char const *details_status(XtkUi *ui, Model const *m) {
	static char const *const kActions [] = {"", "Open", "Copy", "Properties"};
	char const *act  = m->det_ctx_action >= 1 && m->det_ctx_action <= 3 ? kActions [m->det_ctx_action] : NULL;
	char const *name = act && m->det_ctx_row >= 0 ? gallery_det_cell(m->det_ctx_row, 0) : NULL;
	return name
	       ? xtk_fmt(ui, "Scroll X: %.0f px | Context menu: %s \"%s\"", m->det_scroll_x, act, name)
	       : xtk_fmt(
			   ui,
			   "Scroll X: %.0f px | Right-click header to toggle columns, Tab to splitter or Alt+Left/Right to reorder",
			   m->det_scroll_x
			 );
}

XtkEl *page_details(XtkUi *ui, Model const *m) {
	static DetailsEnv details;
	DetailsEnv       *env = &details;
	env->m                = m;
	gallery_det_rows(m, env->rows);
	float                 total_w      = gallery_det_total_w(m);
	XtkMenuItemDesc const card_menu [] = {
	  {"Reset sort", "Sort", false, xtk_msg_i(MSG_DET_SORT, 0)},
	  {"Size all to fit", "AutoEnhanceOn", false, xtk_msg(MSG_DET_FIT_ALL)},
	};
	XtkEl *table = xtk_column(
	  ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		xtk_margin(details_header(ui, m), (XentInsets) {16.0f, 0, 12.0f, 0}), xtk_sized(
																				xtk_list(
																				  ui,
																				  (XtkListDesc) {
																					.nitem    = DET_ROWS,
																					.itemh    = 36.0f,
																					.item     = details_row,
																					.env      = env,
																					.contentw = total_w + 28.0f,
																					.scroll_x = m->det_scroll_x,
																					.scroll_y = NAN,
																					.scroll   = xtk_msg(MSG_DET_SCROLL),
																				  }
																				),
																				NAN, 380.0f
																			  )
	  )
	);
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(
		  ui, "Details header", "File Explorer's column header over a virtualized list, horizontally synced."
		),
		example(
		  ui, "Click to sort, drag/double-click/keyboard splitter to resize, drag or Alt+Left/Right to reorder.",
		  xtk_context_menu(
			ui,
			xtk_column(
			  ui, (XtkStackDesc) {.gap = 8, .align = XENT_FLEX_ALIGN_STRETCH},
			  xtk_kids(
				details_toolbar(ui, m), table, xtk_text(ui, details_status(ui, m), (XtkTextDesc) {.size = 12.0f})
			  )
			),
			card_menu, 2
		  )
		)
	  )
	);
}
