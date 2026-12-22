#include "tm_app.h"
#include "tm_theme.h"

#include <math.h>
#include <stdio.h>

static TmColDef const k_svc_cols [5] = {
  {"Name",        XTK_TEXT_LEFT,  180.0f, 110.0f},
  {"PID",         XTK_TEXT_RIGHT, 74.0f,  56.0f },
  {"Description", XTK_TEXT_LEFT,  330.0f, 150.0f},
  {"Status",      XTK_TEXT_LEFT,  96.0f,  72.0f },
  {"Group",       XTK_TEXT_LEFT,  130.0f, 80.0f },
};

TmColDef const *tm_svc_cols_def(void) { return k_svc_cols; }

static XtkEl   *svc_row(XtkUi *ui, void *env, int index) {
	TmModel const       *m = env;
	TmServiceInfo const *s = &m->snap->services [m->svc_idx [index]];
	int                  vis [TM_MAX_COLS];
	int                  nvis = tm_table_visible(&m->tbl_svc, vis);
	XtkEl              **kids = xtk_children_alloc(ui, nvis + 1);
	for (int i = 0; i < nvis; i++) {
		int         col = vis [i];
		char const *txt = col == 0 ? s->name
		                : col == 1 ? (s->pid ? xtk_fmt(ui, "%u", s->pid) : "")
		                : col == 2 ? s->desc
		                : col == 3 ? s->status
		                           : s->group;
		kids [i]        = xtk_margin(
		  xtk_sized(
			xtk_text(
			  ui, txt,
			  (XtkTextDesc) {
				.size = 12.5f, .align = k_svc_cols [col].align, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS}
			),
			m->tbl_svc.widths [col] - 16.0f, NAN
		  ),
		  (XentInsets) {8.0f, 0.0f, 8.0f, 0.0f}
		);
	}
	kids [nvis]                   = XTK_END;
	XtkEl                *row     = xtk_row(ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER}, kids);
	XtkMenuItemDesc const menu [] = {
	  {"Start", "Play", s->running, xtk_msg(MSG_SVC_START)},
	  {"Stop", "Stop", !s->running, xtk_msg(MSG_SVC_STOP)},
	  {"Restart", "Refresh", !s->running, xtk_msg(MSG_SVC_RESTART)},
	  {0},
	  {"Open Services", "Repair", false, xtk_msg(MSG_SVC_OPEN_MSC)},
	  {"Search online", NULL, false, xtk_msg(MSG_SVC_SEARCH)},
	  {"Go to details", "List", s->pid == 0, xtk_msg(MSG_GOTO_DETAILS)},
	};
	return tm_row_menu(ui, row, menu, 7, index);
}

XtkEl *tm_page_services(XtkUi *ui, TmModel *m) {
	bool   has_sel = m->tbl_svc.sel >= 0 && m->tbl_svc.sel < m->nsvc_rows;
	bool   running = has_sel && m->snap->services [m->svc_idx [m->tbl_svc.sel]].running;
	XtkEl *bar     = xtk_commandbar(
	  ui, (XtkCommandBarDesc) {.flat = true, .labels = XTK_LABEL_RIGHT, .more = XTK_OVERFLOW_BUTTON_VISIBLE},
	  xtk_kids(
		xtk_appbarbutton(ui, "Run new task", (XtkAppBarDesc) {.icon = "Add", .click = xtk_msg(MSG_RUN_OPEN)}),
		xtk_appbarbutton(
		  ui, "Start",
		  (XtkAppBarDesc) {.icon = "Play", .disabled = !has_sel || running, .click = xtk_msg(MSG_SVC_START)}
		),
		xtk_appbarbutton(
		  ui, "Stop", (XtkAppBarDesc) {.icon = "Stop", .disabled = !has_sel || !running, .click = xtk_msg(MSG_SVC_STOP)}
		),
		xtk_appbarbutton(
		  ui, "Restart",
		  (XtkAppBarDesc) {.icon = "Refresh", .disabled = !has_sel || !running, .click = xtk_msg(MSG_SVC_RESTART)}
		),
		xtk_appbarbutton(ui, "Open Services", (XtkAppBarDesc) {.icon = "Repair", .click = xtk_msg(MSG_SVC_OPEN_MSC)})
	  )
	);
	XtkEl *head = xtk_row(
	  ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_SPACE_BETWEEN},
	  xtk_kids(
		xtk_text(ui, "Services", (XtkTextDesc) {.size = 20.0f, .weight = XTK_FONT_SEMI_BOLD}), xtk_grow(bar, 1.0f)
	  )
	);
	XtkEl *tbl = tm_table_render(
	  ui, &(TmTableViewCfg) {
			.page          = PAGE_SERVICES,
			.tbl           = &m->tbl_svc,
			.cols          = k_svc_cols,
			.nrows         = m->nsvc_rows,
			.row_fn        = svc_row,
			.env           = m,
			.sync_scroll_x = true,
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
