#include "tm_app.h"
#include "tm_theme.h"

#include <math.h>
#include <stdio.h>

static TmColDef const k_start_cols [4] = {
  {"Name",           XTK_TEXT_LEFT, 280.0f, 140.0f},
  {"Publisher",      XTK_TEXT_LEFT, 200.0f, 100.0f},
  {"Status",         XTK_TEXT_LEFT, 100.0f, 80.0f },
  {"Startup impact", XTK_TEXT_LEFT, 130.0f, 90.0f },
};

TmColDef const *tm_start_cols_def(void) { return k_start_cols; }

static XtkEl   *start_col_cell(XtkUi *ui, TmStartupInfo const *s, int col, float w) {
	if (col == 0) {
		XtkEl *ico = xtk_sized(
		  xtk_image(ui, (XtkImageDesc) {.source = tm_cache_icon(s->exe_path), .stretch = XTK_IMAGE_UNIFORM}), 16.0f,
		  16.0f
		);
		XtkEl *txt
		  = xtk_text(ui, s->name, (XtkTextDesc) {.size = 13.0f, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS});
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
	char const *txt = col == 1 ? s->publisher : col == 2 ? (s->enabled ? "Enabled" : "Disabled") : s->impact;
	return xtk_margin(
	  xtk_sized(
		xtk_text(ui, txt, (XtkTextDesc) {.size = 13.0f, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS}), w - 16.0f, NAN
	  ),
	  (XentInsets) {8.0f, 0.0f, 8.0f, 0.0f}
	);
}

static XtkEl *start_row(XtkUi *ui, void *env, int index) {
	TmModel const       *m = env;
	TmStartupInfo const *s = &m->snap->startups [m->start_idx [index]];
	int                  vis [TM_MAX_COLS];
	int                  nvis = tm_table_visible(&m->tbl_start, vis);
	XtkEl              **kids = xtk_children_alloc(ui, nvis + 1);
	for (int i = 0; i < nvis; i++) {
		int col  = vis [i];
		kids [i] = start_col_cell(ui, s, col, m->tbl_start.widths [col]);
	}
	kids [nvis]                   = XTK_END;
	XtkEl                *row     = xtk_row(ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER}, kids);
	XtkMenuItemDesc const menu [] = {
	  {"Enable", "Check", s->enabled, xtk_msg_i(MSG_STARTUP_TOGGLE, 1)},
	  {"Disable", "Cancel", !s->enabled, xtk_msg_i(MSG_STARTUP_TOGGLE, 0)},
	  {0},
	  {"Open file location", "Folder", false, xtk_msg_i(MSG_STARTUP_ACTION, 0)},
	  {"Search online", NULL, false, xtk_msg_i(MSG_STARTUP_ACTION, 1)},
	  {"Properties", "Info", false, xtk_msg_i(MSG_STARTUP_ACTION, 2)},
	};
	return tm_row_menu(ui, row, menu, 6, index);
}

XtkEl *tm_page_startup(XtkUi *ui, TmModel *m) {
	bool   has_sel = m->tbl_start.sel >= 0 && m->tbl_start.sel < m->nstart_rows;
	bool   enabled = has_sel && m->snap->startups [m->start_idx [m->tbl_start.sel]].enabled;
	XtkEl *bar     = xtk_commandbar(
	  ui, (XtkCommandBarDesc) {.flat = true, .labels = XTK_LABEL_RIGHT, .more = XTK_OVERFLOW_BUTTON_VISIBLE},
	  xtk_kids(
		xtk_appbarbutton(ui, "Run new task", (XtkAppBarDesc) {.icon = "Add", .click = xtk_msg(MSG_RUN_OPEN)}),
		xtk_appbarbutton(
		  ui, "Enable",
		  (XtkAppBarDesc) {.icon = "Check", .disabled = !has_sel || enabled, .click = xtk_msg_i(MSG_STARTUP_TOGGLE, 1)}
		),
		xtk_appbarbutton(
		  ui, "Disable",
		  (XtkAppBarDesc) {
			.icon = "Cancel", .disabled = !has_sel || !enabled, .click = xtk_msg_i(MSG_STARTUP_TOGGLE, 0)}
		),
		xtk_appbarbutton(
		  ui, "Properties",
		  (XtkAppBarDesc) {.icon = "Info", .disabled = !has_sel, .click = xtk_msg_i(MSG_STARTUP_ACTION, 2)}
		)
	  )
	);
	XtkEl *head = xtk_row(
	  ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_SPACE_BETWEEN},
	  xtk_kids(
		xtk_text(ui, "Startup apps", (XtkTextDesc) {.size = 20.0f, .weight = XTK_FONT_SEMI_BOLD}), xtk_grow(bar, 1.0f)
	  )
	);
	double bios = m->snap ? m->snap->bios_sec : 0.0;
	XtkEl *sub  = xtk_row(
	  ui, (XtkStackDesc) {.justify = XENT_FLEX_JUSTIFY_END},
	  xtk_kids(xtk_text(
		ui, bios > 0.0 ? xtk_fmt(ui, "Last BIOS time: %.1f seconds", bios) : "Last BIOS time: Not measured",
		(XtkTextDesc) {.size = 12.0f, .color = tm_muted_fg(m->is_dark)}
	  ))
	);
	XtkEl *tbl = tm_table_render(
	  ui, &(TmTableViewCfg) {
			.page         = PAGE_STARTUP,
			.tbl          = &m->tbl_start,
			.cols         = k_start_cols,
			.nrows        = m->nstart_rows,
			.row_fn       = start_row,
			.env          = m,
			.extra_header = sub,
		  }
	);
	return xtk_grow(
	  xtk_column(
		ui,
		(XtkStackDesc) {
		  .padding = {20.0f, 10.0f, 16.0f, 10.0f},
            .gap = 6.0f, .align = XENT_FLEX_ALIGN_STRETCH, .fill = true
    },
		xtk_kids(head, tbl)
	  ),
	  1.0f
	);
}
