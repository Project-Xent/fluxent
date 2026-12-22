#include "tm_app.h"
#include "tm_theme.h"

#include <math.h>
#include <stdio.h>

static TmColDef const k_hist_cols [4] = {
  {"Name",          XTK_TEXT_LEFT,  320.0f, 160.0f},
  {"CPU time",      XTK_TEXT_RIGHT, 120.0f, 80.0f },
  {"Network",       XTK_TEXT_RIGHT, 120.0f, 80.0f },
  {"Notifications", XTK_TEXT_RIGHT, 120.0f, 80.0f },
};

TmColDef const *tm_hist_cols_def(void) { return k_hist_cols; }

static XtkEl   *hist_heat(XtkUi *ui, float width, char const *txt, double ratio, bool dark, bool sel) {
	XtkEl *t   = xtk_text(ui, txt, (XtkTextDesc) {.size = 12.5f, .align = XTK_TEXT_RIGHT, .nowrap = true});
	XtkEl *box = xtk_row(
	  ui,
	  (XtkStackDesc) {
		.padding = {6.0f, 6.0f, 8.0f, 6.0f},
          .align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_END
    },
	  xtk_kids(xtk_grow(t, 1.0f))
	);
	return xtk_sized(
	  xtk_style(ui, box, &(XtkStyle) {.mask = XTK_STYLE_BACKGROUND, .background = tm_heat_color(ratio, dark, sel)}),
	  width, 34.0f
	);
}

static char const *fmt_cpu_hms(XtkUi *ui, double sec) {
	int total = sec > 0.0 && sec < 1.0 ? 1 : ( int ) sec;
	return xtk_fmt(ui, "%d:%02d:%02d", total / 3600, (total % 3600) / 60, total % 60);
}

static XtkEl *hist_col_cell(XtkUi *ui, TmModel const *m, TmHistoryApp const *h, int col, float w, bool sel) {
	if (col == 0) {
		XtkEl *ico = xtk_sized(
		  xtk_image(ui, (XtkImageDesc) {.source = tm_cache_icon(h->exe_path), .stretch = XTK_IMAGE_UNIFORM}), 16.0f,
		  16.0f
		);
		XtkEl *txt
		  = xtk_text(ui, h->name, (XtkTextDesc) {.size = 13.0f, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS});
		return xtk_sized(
		  xtk_row(
			ui,
			(XtkStackDesc) {
			  .padding = {8.0f, 0.0f, 8.0f, 0.0f},
                .gap = 8.0f, .align = XENT_FLEX_ALIGN_CENTER
        },
			xtk_kids(ico, xtk_grow(txt, 1.0f))
		  ),
		  w, 34.0f
		);
	}
	if (col == 1) return hist_heat(ui, w, fmt_cpu_hms(ui, h->cpu_sec), h->cpu_sec / 600.0, m->is_dark, sel);
	double mb = ( double ) (col == 2 ? h->net_bytes : h->notify_bytes) / (1024.0 * 1024.0);
	return hist_heat(ui, w, tm_heat_text(ui, mb, " MB"), mb / 50.0, m->is_dark, sel);
}

static XtkEl *hist_row(XtkUi *ui, void *env, int index) {
	TmModel const      *m   = env;
	TmHistoryApp const *h   = &m->snap->history [m->hist_idx [index]];
	bool                sel = m->tbl_hist.sel == index;
	int                 vis [TM_MAX_COLS];
	int                 nvis = tm_table_visible(&m->tbl_hist, vis);
	XtkEl             **kids = xtk_children_alloc(ui, nvis + 1);
	for (int i = 0; i < nvis; i++) {
		int col  = vis [i];
		kids [i] = hist_col_cell(ui, m, h, col, m->tbl_hist.widths [col], sel);
	}
	kids [nvis]                   = XTK_END;
	XtkEl                *row     = xtk_row(ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER}, kids);
	XtkMenuItemDesc const menu [] = {
	  {"Search online", NULL,   false,            xtk_msg_i(MSG_HIST_ACTION, 0)},
	  {"Properties",    "Info", !h->exe_path [0], xtk_msg_i(MSG_HIST_ACTION, 1)},
	};
	return tm_row_menu(ui, row, menu, 2, index);
}

XtkEl *tm_page_history(XtkUi *ui, TmModel *m) {
	char const *since = m->snap && m->snap->history_since [0] ? m->snap->history_since : "today";
	XtkEl      *head  = xtk_row(
	  ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_SPACE_BETWEEN},
	  xtk_kids(
		xtk_text(ui, "App history", (XtkTextDesc) {.size = 20.0f, .weight = XTK_FONT_SEMI_BOLD}),
		xtk_grow(
		  xtk_commandbar(
			ui, (XtkCommandBarDesc) {.flat = true, .labels = XTK_LABEL_RIGHT, .more = XTK_OVERFLOW_BUTTON_VISIBLE},
			xtk_kids(
			  xtk_appbarbutton(ui, "Run new task", (XtkAppBarDesc) {.icon = "Add", .click = xtk_msg(MSG_RUN_OPEN)})
			)
		  ),
		  1.0f
		)
	  )
	);
	XtkEl *sub = xtk_column(
	  ui, (XtkStackDesc) {.gap = 2.0f, .align = XENT_FLEX_ALIGN_START},
	  xtk_kids(
		xtk_text(
		  ui, xtk_fmt(ui, "Resource usage since %s for current user and system accounts.", since),
		  (XtkTextDesc) {.size = 12.5f, .color = tm_muted_fg(m->is_dark)}
		),
		xtk_link(ui, "Delete usage history", (XtkHyperlinkDesc) {.click = xtk_msg(MSG_HIST_CLEAR)})
	  )
	);
	XtkEl *tbl = tm_table_render(
	  ui, &(TmTableViewCfg) {
			.page   = PAGE_HISTORY,
			.tbl    = &m->tbl_hist,
			.cols   = k_hist_cols,
			.nrows  = m->nhist_rows,
			.row_fn = hist_row,
			.env    = m,
		  }
	);
	return xtk_grow(
	  xtk_column(
		ui,
		(XtkStackDesc) {
		  .padding = {20.0f, 10.0f, 16.0f, 10.0f},
            .gap = 8.0f, .align = XENT_FLEX_ALIGN_STRETCH, .fill = true
    },
		xtk_kids(head, sub, tbl)
	  ),
	  1.0f
	);
}
