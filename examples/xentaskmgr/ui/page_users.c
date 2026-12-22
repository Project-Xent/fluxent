#include "tm_app.h"
#include "tm_theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static TmColDef const k_user_cols [6] = {
  {"User",    XTK_TEXT_LEFT,  260.0f, 140.0f},
  {"Status",  XTK_TEXT_LEFT,  100.0f, 70.0f },
  {"CPU",     XTK_TEXT_RIGHT, 86.0f,  64.0f },
  {"Memory",  XTK_TEXT_RIGHT, 108.0f, 76.0f },
  {"Disk",    XTK_TEXT_RIGHT, 88.0f,  64.0f },
  {"Network", XTK_TEXT_RIGHT, 92.0f,  64.0f },
};

static XtkTreeNodeDesc const k_user_stub = {.text = ""};

typedef struct UserRowVals {
	char const *name;
	char const *status;
	bool        eco;
	double      cpu;
	uint64_t    mem;
	double      disk;
	double      net;
} UserRowVals;

TmColDef const *tm_user_cols_def(void) { return k_user_cols; }

static XtkEl   *user_heat(XtkUi *ui, float w, char const *txt, double ratio, bool dark, bool sel) {
	XtkEl *t   = xtk_text(ui, txt, (XtkTextDesc) {.size = 12.0f, .align = XTK_TEXT_RIGHT, .nowrap = true});
	XtkEl *box = xtk_row(
	  ui,
	  (XtkStackDesc) {
		.padding = {6.0f, 4.0f, 8.0f, 4.0f},
          .align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_END
    },
	  xtk_kids(xtk_grow(t, 1.0f))
	);
	return xtk_sized(
	  xtk_style(ui, box, &(XtkStyle) {.mask = XTK_STYLE_BACKGROUND, .background = tm_heat_color(ratio, dark, sel)}), w,
	  30.0f
	);
}

static char const *user_proc_label(TmProcInfo const *p) { return p->disp_name [0] ? p->disp_name : p->name; }

static UserRowVals extract_user_row_vals(XtkUi *ui, TmModel const *m, TmUserRow const *r) {
	if (r->is_user) {
		TmUserInfo const *u = &m->snap->users [r->user_idx];
		return (UserRowVals) {
		  .name   = xtk_fmt(ui, "%s (%u)", u->name, u->proc_count),
		  .status = strcmp(u->status, "Active") ? u->status : "",
		  .cpu    = u->cpu_pct,
		  .mem    = u->mem_ws,
		  .disk   = u->disk_mb_s,
		  .net    = u->net_mbps,
		};
	}
	TmProcInfo const *p = &m->snap->procs [r->proc_idx];
	return (UserRowVals) {
	  .name   = user_proc_label(p),
	  .status = !p->eco_mode && p->suspended ? "Suspended" : "",
	  .eco    = p->eco_mode,
	  .cpu    = p->cpu_pct,
	  .mem    = p->mem_pws,
	  .disk   = p->disk_mb_s,
	  .net    = p->net_mbps,
	};
}

static XtkEl *user_name_cell(XtkUi *ui, TmModel const *m, TmUserRow const *r, char const *name, float w) {
	XtkEl *ico = NULL;
	if (r->is_user) {
		char const *user
		  = m->snap && r->user_idx >= 0 && r->user_idx < m->snap->nuser ? m->snap->users [r->user_idx].name : "";
		ico = xtk_avatar(
		  ui, (XtkPersonPictureDesc) {.display_name = user, .image = tm_cache_user_picture(user), .size = 28.0f}
		);
	}
	else {
		char const *exe
		  = m->snap && r->proc_idx >= 0 && r->proc_idx < m->snap->nproc ? m->snap->procs [r->proc_idx].exe_path : NULL;
		ico = xtk_sized(
		  xtk_image(ui, (XtkImageDesc) {.source = tm_cache_icon(exe), .stretch = XTK_IMAGE_UNIFORM}), 16.0f, 16.0f
		);
	}
	XtkEl *lbl = xtk_text(ui, name, (XtkTextDesc) {.size = 13.0f, .nowrap = true, .trim = XTK_TRIM_CHAR_ELLIPSIS});
	return xtk_sized(
	  xtk_row(
		ui,
		(XtkStackDesc) {
		  .padding = {0.0f, 0.0f, 8.0f, 0.0f},
            .gap = 8.0f, .align = XENT_FLEX_ALIGN_CENTER
    },
		xtk_kids(ico, xtk_grow(lbl, 1.0f))
	  ),
	  w, 30.0f
	);
}

static XtkEl *user_status_cell(XtkUi *ui, UserRowVals const *v, float w, bool dark) {
	XtkEl *leaf = v->eco ? xtk_fonticon(
							 ui, "\xEE\xB0\x8A",
							 (XtkFontIconDesc) {.size = 13.0f, .color = xtk_color_rgba(0x4c, 0xc3, 0x55, 0xff)}
						   )
	                     : NULL;
	XtkEl *txt  = xtk_text(ui, v->status, (XtkTextDesc) {.size = 12.0f, .color = tm_muted_fg(dark), .nowrap = true});
	return xtk_sized(
	  xtk_row(
		ui,
		(XtkStackDesc) {
		  .padding = {8.0f, 0.0f, 8.0f, 0.0f},
            .gap = 4.0f, .align = XENT_FLEX_ALIGN_CENTER
    },
		xtk_kids(txt, leaf)
	  ),
	  w, 30.0f
	);
}

static XtkEl *
user_col_cell(XtkUi *ui, TmModel const *m, TmUserRow const *r, UserRowVals const *v, int col, float w, bool sel) {
	switch (col) {
	case 0 : return user_name_cell(ui, m, r, v->name, w);
	case 1 : return user_status_cell(ui, v, w, m->is_dark);
	case 2 : return user_heat(ui, w, tm_heat_text(ui, v->cpu, "%"), v->cpu / 40.0, m->is_dark, sel);
	case 3 : {
		double mb = ( double ) v->mem / (1024.0 * 1024.0);
		return user_heat(ui, w, tm_heat_text(ui, mb, " MB"), mb / 2500.0, m->is_dark, sel);
	}
	case 4  : return user_heat(ui, w, tm_heat_text(ui, v->disk, " MB/s"), v->disk / 40.0, m->is_dark, sel);
	default : return user_heat(ui, w, tm_heat_text(ui, v->net, " Mbps"), v->net / 20.0, m->is_dark, sel);
	}
}

static int user_menu(TmUserInfo const *u, TmUserRow const *r, int index, XtkMenuItemDesc *out) {
	bool active = strcmp(u->status, "Disconnected") != 0;
	int  n      = 0;
	out [n++] = (XtkMenuItemDesc) {r->expanded ? "Collapse" : "Expand", NULL, false, xtk_msg_i(MSG_TREE_EXPAND, index)};
	out [n++] = (XtkMenuItemDesc) {"Connect", NULL, active, xtk_msg(MSG_USER_CONNECT)};
	out [n++] = (XtkMenuItemDesc) {"Disconnect", NULL, !active, xtk_msg(MSG_USER_DISCONNECT)};
	out [n++] = (XtkMenuItemDesc) {"Sign off", NULL, false, xtk_msg(MSG_USER_SIGNOFF)};
	out [n++] = (XtkMenuItemDesc) {"Send message", NULL, false, xtk_msg(MSG_USER_MSG_OPEN)};
	out [n++] = (XtkMenuItemDesc) {0};
	out [n++] = (XtkMenuItemDesc) {"Manage user accounts", NULL, false, xtk_msg(MSG_USER_MANAGE)};
	return n;
}

static XtkEl *user_row(XtkUi *ui, void *env, int index) {
	TmModel const   *m    = env;
	TmUserRow const *r    = &m->user_rows [index];
	bool             sel  = m->tbl_users.sel == index;
	float            lead = r->is_user ? 40.0f : 56.0f;
	UserRowVals      v    = extract_user_row_vals(ui, m, r);
	int              vis [TM_MAX_COLS];
	int              nvis = tm_table_visible(&m->tbl_users, vis);
	XtkEl          **kids = xtk_children_alloc(ui, nvis + 1);
	for (int i = 0; i < nvis; i++) {
		int   col = vis [i];
		float w   = i == 0 ? fmaxf(24.0f, m->tbl_users.widths [col] - lead) : m->tbl_users.widths [col];
		kids [i]  = user_col_cell(ui, m, r, &v, col, w, sel);
	}
	kids [nvis] = XTK_END;
	XtkEl *row  = xtk_row(ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER}, kids);
	if (!r->is_user) return row;
	XtkMenuItemDesc menu [8];
	int             n = user_menu(&m->snap->users [r->user_idx], r, index, menu);
	return tm_row_menu(ui, row, menu, n, index);
}

static char const *user_summary_text(XtkUi *ui, TmSnapshot const *s, int col) {
	if (!s || col < 2 || col > 5) return "0%";
	double vals [4] = {s->total_cpu, s->total_mem, s->total_disk, s->total_net};
	return xtk_fmt(ui, "%.0f%%", vals [col - 2]);
}

static XtkEl *user_col_header(XtkUi *ui, void *env, int col) {
	TmModel const *m   = env;
	XtkEl         *lbl = xtk_text(
	  ui, k_user_cols [col].title,
	  (XtkTextDesc) {
		.size   = 12.0f,
		.weight = XTK_FONT_SEMI_BOLD,
		.align  = k_user_cols [col].align,
		.color  = tm_muted_fg(m->is_dark),
		.nowrap = true,
	  }
	);
	if (col < 2) {
		return xtk_sized(
		  xtk_column(
			ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_START, .justify = XENT_FLEX_JUSTIFY_END, .fill = true},
			xtk_kids(lbl)
		  ),
		  NAN, 44.0f
		);
	}
	XtkEl *pct = xtk_text(
	  ui, user_summary_text(ui, m->snap, col),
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

static XtkTreeNodeDesc const *
fill_user_kids(TmModel *m, int start, int kids, uint32_t proc_count, int *ko, int *out_n) {
	if (kids > 0) {
		XtkTreeNodeDesc *ch = &m->tree_kids [*ko];
		for (int k = 0; k < kids; k++) {
			TmProcInfo const *p = &m->snap->procs [m->user_rows [start + k].proc_idx];
			ch [k]              = (XtkTreeNodeDesc) {.text = user_proc_label(p)};
		}
		*ko    += kids;
		*out_n  = kids;
		return ch;
	}
	*out_n = proc_count > 0u ? 1 : 0;
	return proc_count > 0u ? &k_user_stub : NULL;
}

static XtkTreeNodeDesc *build_user_tree_roots(TmModel *m, int *out_n) {
	*out_n = 0;
	if (m->nuser_rows <= 0) return NULL;
	int r = 0, ko = 0, i = 0;
	while (i < m->nuser_rows) {
		TmUserRow const  *ur   = &m->user_rows [i];
		TmUserInfo const *u    = &m->snap->users [ur->user_idx];
		int               kids = 0;
		while (i + 1 + kids < m->nuser_rows && !m->user_rows [i + 1 + kids].is_user) kids++;
		XtkTreeNodeDesc *nd = &m->tree_roots [r++];
		memset(nd, 0, sizeof(*nd));
		nd->text      = u->name;
		nd->expanded  = ur->expanded && kids > 0;
		nd->children  = fill_user_kids(m, i + 1, kids, u->proc_count, &ko, &nd->child_count);
		i            += 1 + kids;
	}
	*out_n = r;
	return m->tree_roots;
}

XtkEl *tm_page_users(XtkUi *ui, TmModel *m) {
	bool has_sel = m->tbl_users.sel >= 0 && m->tbl_users.sel < m->nuser_rows && m->user_rows [m->tbl_users.sel].is_user;
	XtkEl *bar   = xtk_commandbar(
	  ui, (XtkCommandBarDesc) {.flat = true, .labels = XTK_LABEL_RIGHT, .more = XTK_OVERFLOW_BUTTON_VISIBLE},
	  xtk_kids(
		xtk_appbarbutton(ui, "Run new task", (XtkAppBarDesc) {.icon = "Add", .click = xtk_msg(MSG_RUN_OPEN)}),
		xtk_appbarbutton(
		  ui, "Disconnect",
		  (XtkAppBarDesc) {.icon = "Cancel", .disabled = !has_sel, .click = xtk_msg(MSG_USER_DISCONNECT)}
		),
		xtk_appbarbutton(
		  ui, "Manage user accounts", (XtkAppBarDesc) {.icon = "People", .click = xtk_msg(MSG_USER_MANAGE)}
		)
	  )
	);
	XtkEl *head = xtk_row(
	  ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_CENTER, .justify = XENT_FLEX_JUSTIFY_SPACE_BETWEEN},
	  xtk_kids(xtk_text(ui, "Users", (XtkTextDesc) {.size = 20.0f, .weight = XTK_FONT_SEMI_BOLD}), xtk_grow(bar, 1.0f))
	);
	int              nroot = 0;
	XtkTreeNodeDesc *roots = build_user_tree_roots(m, &nroot);
	XtkEl           *tbl   = tm_table_render(
	  ui, &(TmTableViewCfg) {
			.page           = PAGE_USERS,
			.tbl            = &m->tbl_users,
			.cols           = k_user_cols,
			.nrows          = m->nuser_rows,
			.row_fn         = user_row,
			.env            = m,
			.col_content_fn = user_col_header,
			.tree_roots     = roots,
			.tree_nroot     = nroot,
			.is_tree        = true,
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
