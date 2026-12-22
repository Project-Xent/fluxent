#include "tm_app.h"

#include <string.h>
#include "tm_theme.h"

#include <math.h>
#include <stdio.h>

static TmColDef const k_det_cols [8] = {
  {"Name",                       XTK_TEXT_LEFT,  210.0f, 120.0f},
  {"PID",                        XTK_TEXT_RIGHT, 74.0f,  56.0f },
  {"Status",                     XTK_TEXT_LEFT,  92.0f,  72.0f },
  {"User name",                  XTK_TEXT_LEFT,  140.0f, 90.0f },
  {"CPU",                        XTK_TEXT_RIGHT, 62.0f,  48.0f },
  {"Working set delta (memory)", XTK_TEXT_RIGHT, 106.0f, 80.0f },
  {"Platform",                   XTK_TEXT_LEFT,  78.0f,  60.0f },
  {"UAC virtualization",         XTK_TEXT_LEFT,  126.0f, 90.0f },
};

TmColDef const *tm_det_cols_def(void) { return k_det_cols; }

char const     *tm_det_text(TmProcInfo const *p, int col) {
	char const *fields [8] = {p->name, NULL, p->status, p->user, NULL, NULL, p->platform, p->uac};
	return fields [col & 7];
}

static char const *det_cell_str(XtkUi *ui, TmProcInfo const *p, int col) {
	char const *text = tm_det_text(p, col);
	if (text) return text;
	if (col == 4) return xtk_fmt(ui, "%02.0f ", p->cpu_pct);
	if (col == 5) return xtk_fmt(ui, "%lld K", ( long long ) (p->ws_delta / 1024));
	return p->pid >= TM_PID_NONE - 1 ? "-" : xtk_fmt(ui, "%u", p->pid);
}

static XtkEl *det_col_cell(XtkUi *ui, TmProcInfo const *p, int col, float w) {
	if (col == 0) {
		XtkEl *ico = xtk_sized(
		  xtk_image(ui, (XtkImageDesc) {.source = tm_cache_icon(p->exe_path), .stretch = XTK_IMAGE_UNIFORM}), 16.0f,
		  16.0f
		);
		XtkEl *txt
		  = xtk_text(ui, p->name, (XtkTextDesc) {.size = 12.5f, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS});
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
	XtkEl *txt = xtk_text(
	  ui, det_cell_str(ui, p, col),
	  (XtkTextDesc) {.size = 12.5f, .align = k_det_cols [col].align, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS}
	);
	return xtk_margin(xtk_sized(txt, w - 16.0f, NAN), (XentInsets) {8.0f, 0.0f, 8.0f, 0.0f});
}

static XtkMenuItemDesc const k_prio_sub [6] = {
  {.label = "Realtime",     .click = {.tag = MSG_SET_PRIORITY, .i = 0}},
  {.label = "High",         .click = {.tag = MSG_SET_PRIORITY, .i = 1}},
  {.label = "Above normal", .click = {.tag = MSG_SET_PRIORITY, .i = 2}},
  {.label = "Normal",       .click = {.tag = MSG_SET_PRIORITY, .i = 3}},
  {.label = "Below normal", .click = {.tag = MSG_SET_PRIORITY, .i = 4}},
  {.label = "Low",          .click = {.tag = MSG_SET_PRIORITY, .i = 5}},
};

static bool hosts_service(TmSnapshot const *s, uint32_t pid) {
	for (int i = 0; pid && i < s->nservice; i++)
		if (s->services [i].pid == pid) return true;
	return false;
}

static int det_menu(TmModel const *m, TmProcInfo const *p, XtkMenuItemDesc *out) {
	bool sys  = p->pid <= 4;
	int  n    = 0;
	out [n++] = (XtkMenuItemDesc) {"End task", "Cancel", sys, xtk_msg(MSG_END_TASK)};
	out [n++] = (XtkMenuItemDesc) {"End process tree", NULL, sys, xtk_msg(MSG_END_TREE)};
	out [n++] = (XtkMenuItemDesc) {"Provide feedback", NULL, false, xtk_msg(MSG_FEEDBACK)};
	out [n++] = (XtkMenuItemDesc) {0};
	out [n++] = (XtkMenuItemDesc) {"Efficiency mode", "Check", sys, xtk_msg(MSG_ECO_MODE)};
	out [n++] = (XtkMenuItemDesc) {.label = "Set priority", .disabled = sys, .items = k_prio_sub, .nitem = 6};
	out [n++] = (XtkMenuItemDesc) {"Set affinity", NULL, sys, xtk_msg(MSG_AFF_OPEN)};
	out [n++] = (XtkMenuItemDesc) {0};
	if (tm_proc_has_debugger()) out [n++] = (XtkMenuItemDesc) {"Debug", NULL, sys, xtk_msg(MSG_PROC_DEBUG)};
	out [n++]
	  = (XtkMenuItemDesc) {"UAC virtualization", NULL, strcmp(p->uac, "Not allowed") == 0, xtk_msg(MSG_UAC_VIRT)};
	out [n++] = (XtkMenuItemDesc) {"Create memory dump file", NULL, sys, xtk_msg(MSG_MEM_DUMP)};
	out [n++] = (XtkMenuItemDesc) {0};
	out [n++] = (XtkMenuItemDesc) {"Open file location", "Folder", sys, xtk_msg(MSG_OPEN_LOC)};
	out [n++] = (XtkMenuItemDesc) {"Search online", NULL, sys, xtk_msg(MSG_SEARCH_ONLINE)};
	out [n++] = (XtkMenuItemDesc) {"Properties", "Info", sys, xtk_msg(MSG_PROC_PROPS)};
	if (hosts_service(m->snap, p->pid))
		out [n++] = (XtkMenuItemDesc) {"Go to service(s)", NULL, false, xtk_msg(MSG_GOTO_SERVICES)};
	return n;
}

static XtkEl *det_row(XtkUi *ui, void *env, int index) {
	TmModel const    *m = env;
	TmProcInfo const *p = &m->snap->procs [m->det_idx [index]];
	int               vis [TM_MAX_COLS];
	int               nvis = tm_table_visible(&m->tbl_det, vis);
	XtkEl           **kids = xtk_children_alloc(ui, nvis + 1);
	for (int i = 0; i < nvis; i++) {
		int col  = vis [i];
		kids [i] = det_col_cell(ui, p, col, m->tbl_det.widths [col]);
	}
	kids [nvis]         = XTK_END;
	XtkEl          *row = xtk_row(ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER}, kids);
	XtkMenuItemDesc menu [18];
	int             n = det_menu(m, p, menu);
	return tm_row_menu(ui, row, menu, n, index);
}

XtkEl *tm_page_details(XtkUi *ui, TmModel *m) {
	bool   has_sel = m->tbl_det.sel >= 0 && m->tbl_det.sel < m->ndet_rows;
	XtkEl *bar     = xtk_commandbar(
	  ui, (XtkCommandBarDesc) {.flat = true, .labels = XTK_LABEL_RIGHT, .more = XTK_OVERFLOW_BUTTON_VISIBLE},
	  xtk_kids(
		xtk_appbarbutton(ui, "Run new task", (XtkAppBarDesc) {.icon = "Add", .click = xtk_msg(MSG_RUN_OPEN)}),
		xtk_appbarbutton(
		  ui, "End task", (XtkAppBarDesc) {.icon = "Cancel", .disabled = !has_sel, .click = xtk_msg(MSG_END_TASK)}
		)
	  )
	);
	XtkEl *head = xtk_row(
	  ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_SPACE_BETWEEN},
	  xtk_kids(
		xtk_text(ui, "Details", (XtkTextDesc) {.size = 20.0f, .weight = XTK_FONT_SEMI_BOLD}), xtk_grow(bar, 1.0f)
	  )
	);
	XtkEl *tbl = tm_table_render(
	  ui, &(TmTableViewCfg) {
			.page          = PAGE_DETAILS,
			.tbl           = &m->tbl_det,
			.cols          = k_det_cols,
			.nrows         = m->ndet_rows,
			.row_fn        = det_row,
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
