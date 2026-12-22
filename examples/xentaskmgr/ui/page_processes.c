#include "tm_app.h"
#include "tm_theme.h"

#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static TmColDef const k_proc_cols [16] = {
  {"Name", XTK_TEXT_LEFT, 296.0f, 160.0f},
  {"Status", XTK_TEXT_LEFT, 110.0f, 80.0f},
  {"CPU", XTK_TEXT_RIGHT, 86.0f, 64.0f},
  {"Memory", XTK_TEXT_RIGHT, 108.0f, 76.0f},
  {"Disk", XTK_TEXT_RIGHT, 88.0f, 64.0f},
  {"Network", XTK_TEXT_RIGHT, 92.0f, 64.0f},
  {"GPU", XTK_TEXT_RIGHT, 80.0f, 60.0f, true},
  {"GPU engine", XTK_TEXT_LEFT, 130.0f, 90.0f, true},
  {"Type", XTK_TEXT_LEFT, 140.0f, 80.0f, true},
  {"Publisher", XTK_TEXT_LEFT, 170.0f, 80.0f, true},
  {"PID", XTK_TEXT_RIGHT, 72.0f, 50.0f, true},
  {"Process name", XTK_TEXT_LEFT, 150.0f, 80.0f, true},
  {"Command line", XTK_TEXT_LEFT, 300.0f, 100.0f, true},
  {"Power usage", XTK_TEXT_LEFT, 110.0f, 80.0f, true},
  {"Power usage trend", XTK_TEXT_LEFT, 130.0f, 80.0f, true},
  {"Isolation", XTK_TEXT_LEFT, 110.0f, 70.0f, true},
};

static XtkTreeNodeDesc const k_proc_stub = {.text = ""};

TmColDef const              *tm_proc_cols_def(void) { return k_proc_cols; }

static XtkEl *
heat_cell_aligned(XtkUi *ui, float width, char const *txt, double ratio, bool dark, bool selected, XtkTextAlign align) {
	XtkEl *t = xtk_text(
	  ui, txt, (XtkTextDesc) {.size = 12.0f, .align = align, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS}
	);
	XtkEl *box = xtk_row(
	  ui,
	  (XtkStackDesc) {
		.padding = {6.0f, 4.0f, 8.0f, 4.0f},
		.align   = XENT_FLEX_ALIGN_CENTER,
		.justify = XENT_FLEX_JUSTIFY_END,
		.fill    = false,
	},
	  xtk_kids(xtk_grow(t, 1.0f))
	);
	return xtk_sized(
	  xtk_style(
		ui, box, &(XtkStyle) {.mask = XTK_STYLE_BACKGROUND, .background = tm_heat_color(ratio, dark, selected)}
	  ),
	  width, 30.0f
	);
}

static XtkEl *heat_cell(XtkUi *ui, float width, char const *txt, double ratio, bool dark, bool selected) {
	return heat_cell_aligned(ui, width, txt, ratio, dark, selected, XTK_TEXT_RIGHT);
}

static XtkEl *proc_name_cell(XtkUi *ui, TmModel const *m, TmProcRow const *row, float width) {
	TmProcInfo const *p
	  = m->snap && row->proc_idx >= 0 && row->proc_idx < m->snap->nproc ? &m->snap->procs [row->proc_idx] : NULL;
	XtkResource src = p ? tm_cache_proc_icon(p->aumid, p->exe_path) : tm_cache_icon(NULL);
	XtkEl *ico = xtk_sized(xtk_image(ui, (XtkImageDesc) {.source = src, .stretch = XTK_IMAGE_UNIFORM}), 16.0f, 16.0f);
	XtkEl *title
	  = xtk_text(ui, row->name, (XtkTextDesc) {.size = 13.0f, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS});
	return xtk_sized(
	  xtk_row(
		ui,
		(XtkStackDesc) {
		  .padding = {0.0f, 0.0f, 8.0f, 0.0f},
            .gap = 8.0f, .align = XENT_FLEX_ALIGN_CENTER
    },
		xtk_kids(ico, xtk_grow(title, 1.0f))
	  ),
	  width, 30.0f
	);
}

static XtkEl *proc_status_cell(XtkUi *ui, TmProcRow const *row, float width, bool dark) {
	XtkEl *leaf = row->eco_mode ? xtk_fonticon(
									ui, "\xEE\xB0\x8A",
									(XtkFontIconDesc) {.size = 13.0f, .color = xtk_color_rgba(0x4c, 0xc3, 0x55, 0xff)}
								  )
	                            : NULL;
	XtkEl *txt  = (!row->eco_mode && row->suspended)
	              ? xtk_text(ui, "Suspended", (XtkTextDesc) {.size = 12.0f, .color = tm_muted_fg(dark), .nowrap = true})
	              : NULL;
	return xtk_sized(
	  xtk_row(
		ui,
		(XtkStackDesc) {
		  .padding = {8.0f, 0.0f, 8.0f, 0.0f},
            .align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_END
    },
		xtk_kids(txt, leaf)
	  ),
	  width, 30.0f
	);
}

static XtkEl *text_cell(XtkUi *ui, char const *txt, float width, XtkTextAlign align) {
	XtkEl *t = xtk_text(
	  ui, txt, (XtkTextDesc) {.size = 12.5f, .align = align, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS}
	);
	return xtk_margin(xtk_sized(t, fmaxf(8.0f, width - 16.0f), NAN), (XentInsets) {8.0f, 0.0f, 8.0f, 0.0f});
}

static TmProcInfo const *row_proc(TmModel const *m, TmProcRow const *r) {
	bool ok = m->snap && r->proc_idx >= 0 && r->proc_idx < m->snap->nproc;
	return ok ? &m->snap->procs [r->proc_idx] : NULL;
}

static char const *proc_field(XtkUi *ui, TmProcInfo const *p, bool one, int col) {
	if (col == 9) return p->publisher;
	if (col == 15) return p->isolation;
	if (!one) return "";
	if (col == 10) return xtk_fmt(ui, "%u", p->pid);
	if (col == 11) return p->pid == 4 ? "ntoskrnl.exe" : p->name;
	return p->cmdline;
}

static char const *proc_text(XtkUi *ui, TmModel const *m, TmProcRow const *r, int col) {
	static char const *const k_types [3] = {"App", "Background process", "Windows process"};
	if (col == 7) return r->gpu_engine;
	if (col == 8) return r->type >= 0 && r->type < 3 ? k_types [r->type] : "";
	TmProcInfo const *p = row_proc(m, r);
	return p ? proc_field(ui, p, !(r->is_group && (r->count > 1 || r->pkg)), col) : "";
}

static void locale_seps(char *thou, char *dec) {
	static char t [8], d [8] = ".";
	static bool done;
	if (!done) {
		wchar_t w [8];
		if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_STHOUSAND, w, 8))
			WideCharToMultiByte(CP_UTF8, 0, w, -1, t, sizeof(t), NULL, NULL);
		if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SDECIMAL, w, 8))
			WideCharToMultiByte(CP_UTF8, 0, w, -1, d, sizeof(d), NULL, NULL);
		done = true;
	}
	memcpy(thou, t, sizeof(t)), memcpy(dec, d, sizeof(d));
}

char const *tm_heat_text(XtkUi *ui, double v, char const *unit) {
	if (!(v > 0.0)) return xtk_fmt(ui, "0%s", unit);
	char thou [8], dec [8], digits [32], out [48];
	locale_seps(thou, dec);
	long long tenths = llround((v < ( double ) 0.1f ? 0.1 : v) * 10.0);
	int       n      = snprintf(digits, sizeof(digits), "%lld", tenths / 10);
	size_t    k      = 0;
	for (int i = 0; i < n; i++) {
		if (i && (n - i) % 3 == 0) k += ( size_t ) snprintf(out + k, sizeof(out) - k, "%s", thou);
		out [k++] = digits [i];
	}
	snprintf(out + k, sizeof(out) - k, "%s%lld", dec, tenths % 10);
	return xtk_fmt(ui, "%s%s", out, unit);
}

static XtkEl *pct_cell(XtkUi *ui, float width, double pct, bool dark, bool selected) {
	return heat_cell(ui, width, tm_heat_text(ui, pct, "%"), pct / 25.0, dark, selected);
}

static XtkEl *res_cell(XtkUi *ui, TmModel const *m, TmProcRow const *r, int col, float width, bool selected) {
	bool dark = m->is_dark;
	if (col == 3 && m->mem_percent) return pct_cell(ui, width, r->mem_pct, dark, selected);
	if (col == 4 && m->disk_percent) return pct_cell(ui, width, r->disk_pct, dark, selected);
	if (col == 5 && m->net_percent) return pct_cell(ui, width, r->net_pct, dark, selected);
	if (col == 4)
		return heat_cell(ui, width, tm_heat_text(ui, r->disk_mb_s, " MB/s"), r->disk_mb_s / 50.0, dark, selected);
	if (col == 5)
		return heat_cell(ui, width, tm_heat_text(ui, r->net_mbps, " Mbps"), r->net_mbps / 25.0, dark, selected);
	double mb = ( double ) r->mem_pws / (1024.0 * 1024.0);
	return heat_cell(ui, width, tm_heat_text(ui, mb, " MB"), mb / 1500.0, dark, selected);
}

static XtkEl *power_cell(XtkUi *ui, TmModel const *m, double level, float width, bool selected) {
	return heat_cell_aligned(ui, width, tm_power_level(level), level / 100.0, m->is_dark, selected, XTK_TEXT_LEFT);
}

static XtkEl *metric_cell(XtkUi *ui, TmModel const *m, TmProcRow const *r, int col, float width, bool selected) {
	if (col >= 3 && col <= 5) return res_cell(ui, m, r, col, width, selected);
	if (col == 13 || col == 14) return power_cell(ui, m, col == 13 ? r->power : r->power_trend, width, selected);
	double v = col == 2 ? r->cpu_pct : r->gpu_pct;
	return heat_cell(ui, width, tm_heat_text(ui, v, "%"), v / 40.0, m->is_dark, selected);
}

static XtkEl *proc_col_cell(XtkUi *ui, TmModel const *m, TmProcRow const *r, int col, float width, bool selected) {
	if (col == 0) return proc_name_cell(ui, m, r, width);
	if (r->is_service) return text_cell(ui, "", width, k_proc_cols [col].align);
	if (col == 1) return proc_status_cell(ui, r, width, m->is_dark);
	if (col <= 6 || col == 13 || col == 14) return metric_cell(ui, m, r, col, width, selected);
	return text_cell(ui, proc_text(ui, m, r, col), width, k_proc_cols [col].align);
}

static XtkEl *section_row(XtkUi *ui, TmModel const *m, TmProcRow const *r) {
	XtkEl *title = xtk_sized(
	  xtk_row(
		ui,
		(XtkStackDesc) {
		  .padding = {8.0f, 0.0f, 0.0f, 0.0f},
            .align = XENT_FLEX_ALIGN_CENTER
    },
		xtk_kids(xtk_text(
		  ui, r->name,
		  (XtkTextDesc) {.size = 16.0f, .weight = XTK_FONT_REGULAR, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS}
		))
	  ),
	  m->tbl_proc.widths [m->tbl_proc.order [0]], 40.0f
	);
	return xtk_row(ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER}, xtk_kids(title));
}

static XtkMenuItemDesc g_res_pick [6];
static XtkMenuItemDesc g_res_sub [3];

static void            res_pick(int at, char const *label, TmMsgTag tag, bool percent) {
	g_res_pick [at] = (XtkMenuItemDesc) {
	  "Percents", percent ? "CheckMark" : NULL, false, {.tag = tag, .i = 1}
    };
	g_res_pick [at + 1] = (XtkMenuItemDesc) {
	  "Values", percent ? NULL : "CheckMark", false, {.tag = tag, .i = 0}
    };
	g_res_sub [at / 2] = (XtkMenuItemDesc) {.label = label, .items = &g_res_pick [at], .nitem = 2};
}

XtkMenuItemDesc tm_proc_res_menu(TmModel const *m) {
	res_pick(0, "Memory", MSG_RES_MEM, m->mem_percent);
	res_pick(2, "Disk", MSG_RES_DISK, m->disk_percent);
	res_pick(4, "Network", MSG_RES_NET, m->net_percent);
	return (XtkMenuItemDesc) {.label = "Resource values", .items = g_res_sub, .nitem = 3};
}

static int proc_menu(TmModel const *m, TmProcRow const *r, int index, uint32_t pid, bool shell, XtkMenuItemDesc *out) {
	bool sys    = pid <= 4;
	bool single = !(r->is_group && r->count > 1);
	int  n      = 0;
	if (!single)
		out [n++]
		  = (XtkMenuItemDesc) {r->expanded ? "Collapse" : "Expand", NULL, false, xtk_msg_i(MSG_TREE_EXPAND, index)};
	if (r->type == 0) out [n++] = (XtkMenuItemDesc) {"Switch to", NULL, false, xtk_msg(MSG_SWITCH_TO)};
	out [n++]
	  = (XtkMenuItemDesc) {shell ? "Restart" : "End task", shell ? "Refresh" : "Cancel", sys, xtk_msg(MSG_END_TASK)};
	out [n++] = tm_proc_res_menu(m);
	out [n++] = (XtkMenuItemDesc) {"Provide feedback", NULL, false, xtk_msg(MSG_FEEDBACK)};
	out [n++] = (XtkMenuItemDesc) {0};
	out [n++] = (XtkMenuItemDesc) {"Efficiency mode", "Check", sys, xtk_msg(MSG_ECO_MODE)};
	if (single && tm_proc_has_debugger()) out [n++] = (XtkMenuItemDesc) {"Debug", NULL, sys, xtk_msg(MSG_PROC_DEBUG)};
	out [n++] = (XtkMenuItemDesc) {"Create memory dump file", NULL, sys, xtk_msg(MSG_MEM_DUMP)};
	out [n++] = (XtkMenuItemDesc) {0};
	out [n++] = (XtkMenuItemDesc) {"Go to details", "List", sys, xtk_msg(MSG_GOTO_DETAILS)};
	out [n++] = (XtkMenuItemDesc) {"Open file location", "Folder", sys, xtk_msg(MSG_OPEN_LOC)};
	out [n++] = (XtkMenuItemDesc) {"Search online", NULL, sys, xtk_msg(MSG_SEARCH_ONLINE)};
	out [n++] = (XtkMenuItemDesc) {"Properties", "Info", sys, xtk_msg(MSG_PROC_PROPS)};
	return n;
}

static XtkEl *proc_row(XtkUi *ui, void *env, int index) {
	TmModel const   *m = env;
	TmProcRow const *r = &m->proc_rows [index];
	if (r->is_section) return section_row(ui, m, r);
	bool    sel  = m->tbl_proc.sel == index;
	float   lead = r->is_group ? 40.0f : 56.0f;
	int     vis [TM_MAX_COLS];
	int     nvis = tm_table_visible(&m->tbl_proc, vis);
	XtkEl **kids = xtk_children_alloc(ui, nvis + 1);
	for (int i = 0; i < nvis; i++) {
		int   col   = vis [i];
		float width = i == 0 ? fmaxf(24.0f, m->tbl_proc.widths [col] - lead) : m->tbl_proc.widths [col];
		kids [i]    = proc_col_cell(ui, m, r, col, width, sel);
	}
	kids [nvis]     = XTK_END;
	XtkEl   *row_el = xtk_row(ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER}, kids);
	bool     has    = m->snap && r->proc_idx >= 0 && r->proc_idx < m->snap->nproc;
	uint32_t pid    = has ? m->snap->procs [r->proc_idx].pid : 0u;
	bool     shell  = has && !(r->is_group && r->count > 1) && tm_proc_is_shell(m->snap->procs [r->proc_idx].exe_path);
	XtkMenuItemDesc menu [16];
	int             n = proc_menu(m, r, index, pid, shell, menu);
	return tm_row_menu(ui, row_el, menu, n, index);
}

static char const *summary_pct_text(XtkUi *ui, TmSnapshot const *s, int col) {
	if (!s || col < 2 || col > 6) return "0%";
	double vals [5] = {s->hdr_cpu, s->hdr_mem, s->hdr_disk, s->hdr_net, s->hdr_gpu};
	return xtk_fmt(ui, "%d%%", ( int ) (fmin(100.0, fmax(0.0, vals [col - 2])) + 0.5));
}

static XtkEl *proc_col_header(XtkUi *ui, void *env, int col) {
	TmModel const *m   = env;
	XtkEl         *lbl = xtk_text(
	  ui, k_proc_cols [col].title,
	  (XtkTextDesc) {
		.size   = 12.0f,
		.weight = XTK_FONT_SEMI_BOLD,
		.align  = k_proc_cols [col].align,
		.color  = tm_muted_fg(m->is_dark),
		.nowrap = true,
	  }
	);
	if (col < 2 || col > 6) {
		return xtk_sized(
		  xtk_column(
			ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_START, .justify = XENT_FLEX_JUSTIFY_END, .fill = true},
			xtk_kids(lbl)
		  ),
		  NAN, 44.0f
		);
	}
	XtkEl *pct = xtk_text(
	  ui, summary_pct_text(ui, m->snap, col),
	  (XtkTextDesc) {.size = 18.0f, .weight = XTK_FONT_SEMI_BOLD, .align = XTK_TEXT_RIGHT, .nowrap = true}
	);
	return xtk_sized(
	  xtk_column(
		ui, (XtkStackDesc) {.gap = 2.0f, .align = XENT_FLEX_ALIGN_END, .justify = XENT_FLEX_JUSTIFY_END, .fill = true},
		xtk_kids(pct, lbl)
	  ),
	  NAN, 44.0f
	);
}

static XtkTreeNodeDesc const *fill_proc_kids(TmModel *m, int start, int kids, int count, int *ko, int *out_n) {
	if (kids > 0) {
		XtkTreeNodeDesc *ch = &m->tree_kids [*ko];
		for (int k = 0; k < kids; k++) ch [k] = (XtkTreeNodeDesc) {.text = m->proc_rows [start + k].name};
		*ko    += kids;
		*out_n  = kids;
		return ch;
	}
	*out_n = count > 1 ? 1 : 0;
	return count > 1 ? &k_proc_stub : NULL;
}

static XtkTreeNodeDesc *build_proc_tree_roots(TmModel *m, int *out_n) {
	*out_n = 0;
	if (m->nproc_rows <= 0) return NULL;
	int r = 0, ko = 0, i = 0;
	while (i < m->nproc_rows) {
		TmProcRow const *gr   = &m->proc_rows [i];
		int              kids = 0;
		while (i + 1 + kids < m->nproc_rows && !m->proc_rows [i + 1 + kids].is_group) kids++;
		XtkTreeNodeDesc *nd = &m->tree_roots [r++];
		memset(nd, 0, sizeof(*nd));
		nd->text     = gr->name;
		nd->header   = gr->is_section;
		nd->expanded = gr->expanded && kids > 0;
		nd->children = fill_proc_kids(
		  m, i + 1, kids, gr->nsvc > 0 || gr->nwin > 0 || gr->pkg ? 2 : gr->count, &ko, &nd->child_count
		);
		i += 1 + kids;
	}
	*out_n = r;
	return m->tree_roots;
}

XtkEl *tm_page_processes(XtkUi *ui, TmModel *m) {
	bool   has_sel   = m->tbl_proc.sel >= 0 && m->tbl_proc.sel < m->nproc_rows;
	bool   shell_sel = has_sel
	                && m->snap
	                && !(m->proc_rows [m->tbl_proc.sel].is_group && m->proc_rows [m->tbl_proc.sel].count > 1)
	                && m->proc_rows [m->tbl_proc.sel].proc_idx >= 0
	                && m->proc_rows [m->tbl_proc.sel].proc_idx < m->snap->nproc
	                && tm_proc_is_shell(m->snap->procs [m->proc_rows [m->tbl_proc.sel].proc_idx].exe_path);
	XtkEl *bar       = xtk_commandbar(
	  ui, (XtkCommandBarDesc) {.flat = true, .labels = XTK_LABEL_RIGHT, .more = XTK_OVERFLOW_BUTTON_VISIBLE},
	  xtk_kids(
		xtk_appbarbutton(ui, "Run new task", (XtkAppBarDesc) {.icon = "Add", .click = xtk_msg(MSG_RUN_OPEN)}),
		xtk_appbarbutton(
		  ui, shell_sel ? "Restart" : "End task",
		  (XtkAppBarDesc) {
			.icon = shell_sel ? "Refresh" : "Cancel", .disabled = !has_sel, .click = xtk_msg(MSG_END_TASK)}
		),
		xtk_appbarbutton(
		  ui, "Efficiency mode",
		  (XtkAppBarDesc) {.icon = "\xEE\xB0\x8A", .disabled = !has_sel, .click = xtk_msg(MSG_ECO_MODE)}
		),
		xtk_appbartoggle(
		  ui, "Group by type",
		  (XtkAppBarDesc) {.secondary = true, .checked = m->group_by_type, .change = xtk_msg(MSG_GROUP_TYPE)}
		),
		xtk_appbarbutton(ui, "Expand all", (XtkAppBarDesc) {.secondary = true, .click = xtk_msg(MSG_EXPAND_ALL)}),
		xtk_appbarbutton(ui, "Collapse all", (XtkAppBarDesc) {.secondary = true, .click = xtk_msg(MSG_COLLAPSE_ALL)})
	  )
	);
	XtkEl *head = xtk_row(
	  ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER},
	  xtk_kids(
		xtk_text(ui, "Processes", (XtkTextDesc) {.size = 20.0f, .weight = XTK_FONT_SEMI_BOLD}), xtk_grow(bar, 1.0f)
	  )
	);
	int              nroot = 0;
	XtkTreeNodeDesc *roots = build_proc_tree_roots(m, &nroot);
	XtkMenuItemDesc  res   = tm_proc_res_menu(m);
	XtkEl           *tbl   = tm_table_render(
	  ui, &(TmTableViewCfg) {
			.page           = PAGE_PROCESSES,
			.tbl            = &m->tbl_proc,
			.cols           = k_proc_cols,
			.nrows          = m->nproc_rows,
			.row_fn         = proc_row,
			.env            = m,
			.col_content_fn = proc_col_header,
			.tree_roots     = roots,
			.tree_nroot     = nroot,
			.is_tree        = true,
			.header_extra   = &res,
			.nheader_extra  = 1,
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
