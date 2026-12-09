#include "gallery.h"

#define DET_CELL_PAD 8.0f

typedef struct DetailsEnv {
	Model const *m;
	int          rows [DET_ROWS];
} DetailsEnv;

static XtkEl *details_column(XtkUi *ui, Model const *m, int col) {
	XtkSortDirection sort = m->det_sort != col ? XTK_SORT_NONE : m->det_desc ? XTK_SORT_DESCENDING : XTK_SORT_ASCENDING;
	return xtk_colitem(
	  ui, kDetHeaders [col],
	  (XtkColItemDesc) {
		.width   = m->det_width [col],
		.sort    = sort,
		.click   = xtk_msg_i(MSG_DET_SORT, col),
		.resize  = xtk_msg_i(MSG_DET_RESIZE, col),
		.fit     = xtk_msg_i(MSG_DET_FIT, col),
		.reorder = (XtkMsg) {.tag = MSG_DET_REORDER, .d = col},
	}
	);
}

static XtkEl *details_header(XtkUi *ui, Model const *m) {
	XtkEl **kids = xtk_children_alloc(ui, DET_COLS + 1);
	for (int i = 0; i < DET_COLS; i++) kids [i] = details_column(ui, m, m->det_order [i]);
	kids [DET_COLS] = XTK_END;
	return xtk_colheader_scroll(xtk_colheader(ui, kids), m->det_scroll_x, xtk_msg(MSG_DET_SCROLL));
}

static XtkEl *details_row(XtkUi *ui, void *env, int index) {
	DetailsEnv const *e    = ( DetailsEnv const * ) env;
	int               r    = e->rows [index];
	XtkEl           **kids = xtk_children_alloc(ui, DET_COLS + 1);
	for (int i = 0; i < DET_COLS; i++) {
		int    col  = e->m->det_order [i];
		XtkEl *cell = xtk_text(
		  ui, gallery_det_cell(r, col),
		  (XtkTextDesc) {.size = col ? 12.0f : 14.0f, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS}
		);
		kids [i] = xtk_margin(
		  xtk_sized(cell, e->m->det_width [col] - DET_CELL_PAD, NAN), (XentInsets) {DET_CELL_PAD, 0, 0, 0}
		);
	}
	kids [DET_COLS]                   = XTK_END;
	XtkMenuItemDesc const row_menu [] = {
	  {"Open item", "OpenInNewWindow", false, xtk_msg_i(MSG_DET_CTX, 100 + r)},
	  {"Copy name", "Copy", false, xtk_msg_i(MSG_DET_CTX, 200 + r)},
	  {0},
	  {"Properties", "Info", false, xtk_msg_i(MSG_DET_CTX, 300 + r)},
	};
	return xtk_context_menu(ui, xtk_row(ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER}, kids), row_menu, 4);
}

static char const *details_status(XtkUi *ui, Model const *m) {
	static char const *const kActions [] = {"", "Open", "Copy", "Properties"};
	char const *act  = m->det_ctx_action >= 1 && m->det_ctx_action <= 3 ? kActions [m->det_ctx_action] : NULL;
	char const *name = act && m->det_ctx_row >= 0 ? gallery_det_cell(m->det_ctx_row, 0) : NULL;
	return name ? xtk_fmt(ui, "Scroll X: %.0f px | Context menu: %s \"%s\"", m->det_scroll_x, act, name)
	            : xtk_fmt(ui, "Scroll X: %.0f px | Right-click any row for ContextFlyout", m->det_scroll_x);
}

XtkEl *page_details(XtkUi *ui, Model const *m) {
	static DetailsEnv details;
	DetailsEnv       *env = &details;
	env->m                = m;
	gallery_det_rows(m, env->rows);
	float                 total_w      = gallery_det_total_w(m);
	XtkMenuItemDesc const card_menu [] = {
	  {"Reset sort",       "Sort",          false, xtk_msg_i(MSG_DET_SORT, 0)},
	  {"Fit first column", "AutoEnhanceOn", false, xtk_msg_i(MSG_DET_FIT,  0)},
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
		  ui, "Click a header to sort, drag/Shift+wheel to scroll header & list together, right-click any row.",
		  xtk_context_menu(
			ui,
			xtk_column(
			  ui, (XtkStackDesc) {.gap = 8, .align = XENT_FLEX_ALIGN_STRETCH},
			  xtk_kids(table, xtk_text(ui, details_status(ui, m), (XtkTextDesc) {.size = 12.0f}))
			),
			card_menu, 2
		  )
		)
	  )
	);
}
