#include "tm_app.h"
#include "tm_theme.h"

#include <math.h>
#include <string.h>

static TmTableState *active_table_for_page(TmModel *m) {
	static size_t const k_off [PAGE_COUNT] = {
	  [PAGE_PROCESSES] = offsetof(TmModel, tbl_proc),
	  [PAGE_HISTORY]   = offsetof(TmModel, tbl_hist),
	  [PAGE_STARTUP]   = offsetof(TmModel, tbl_start),
	  [PAGE_USERS]     = offsetof(TmModel, tbl_users),
	  [PAGE_DETAILS]   = offsetof(TmModel, tbl_det),
	  [PAGE_SERVICES]  = offsetof(TmModel, tbl_svc),
	};
	if (( unsigned ) m->page >= PAGE_COUNT || m->page == PAGE_PERFORMANCE || m->page == PAGE_SETTINGS) return NULL;
	return ( TmTableState * ) (( uint8_t * ) m + k_off [m->page]);
}

void tm_table_init(TmTableState *tbl, TmColDef const *cols, int ncols) {
	memset(tbl, 0, sizeof(*tbl));
	tbl->ncols = ncols > TM_MAX_COLS ? TM_MAX_COLS : ncols;
	tbl->sel   = -1;
	tbl->defs  = cols;
	for (int i = 0; i < tbl->ncols; i++) {
		tbl->hidden [i]         = cols [i].hidden;
		tbl->widths [i]         = cols [i].default_w;
		tbl->default_widths [i] = cols [i].default_w;
		tbl->order [i]          = i;
	}
}

int tm_table_visible(TmTableState const *tbl, int out [TM_MAX_COLS]) {
	int n = 0;
	for (int i = 0; i < tbl->ncols; i++)
		if (!tbl->hidden [tbl->order [i]]) out [n++] = tbl->order [i];
	return n;
}

static void reorder_col(TmTableState *tbl, int col, int vis_dst) {
	int vis [TM_MAX_COLS];
	int nvis = tm_table_visible(tbl, vis);
	if (vis_dst < 0 || vis_dst >= nvis) return;
	int dst = 0;
	while (dst < tbl->ncols && tbl->order [dst] != vis [vis_dst]) dst++;
	if (dst >= tbl->ncols) return;
	int from = 0;
	while (from < tbl->ncols && tbl->order [from] != col) from++;
	if (from >= tbl->ncols || from == dst) return;
	int step = dst > from ? 1 : -1;
	for (int i = from; i != dst; i += step) tbl->order [i] = tbl->order [i + step];
	tbl->order [dst] = col;
}

static void handle_table_sort_or_size(TmModel *m, TmTableState *tbl, TmMsgTag tag, XtkMsg msg) {
	if (tag == MSG_TBL_SORT) {
		tbl->sort_desc = tbl->sort_col == msg.i ? !tbl->sort_desc : true;
		tbl->sort_col  = msg.i;
		tm_app_rebuild_views(m);
		return;
	}
	if (msg.i < 0 || msg.i >= tbl->ncols) return;
	if (tag == MSG_TBL_RESIZE && msg.f >= 48.0f) tbl->widths [msg.i] = msg.f;
	else if (tag == MSG_TBL_FIT) tbl->widths [msg.i] = tbl->default_widths [msg.i] + 24.0f;
}

static bool handle_tbl_state(TmTableState *tbl, TmMsgTag tag, XtkMsg msg) {
	if (tag == MSG_TBL_REORDER) {
		reorder_col(tbl, ( int ) msg.d, msg.i);
		return true;
	}
	if (tag == MSG_TBL_SEL) {
		tbl->sel = msg.i;
		return true;
	}
	if (tag == MSG_TREE_SEL) {
		tbl->sel = msg.i > 0 ? msg.i - 1 : -1;
		return true;
	}
	if (tag == MSG_TBL_SCROLL) {
		tbl->scroll_x = xtk_msg_scrollpos(msg).x;
		return true;
	}
	return false;
}

enum
{
	ROW_MENU_POOL = 48,
};

typedef struct RowMenuPool {
	XtkMenuItemDesc items [ROW_MENU_POOL];
	int             used;
} RowMenuPool;

static XtkMenuItemDesc const *row_menu_copy(RowMenuPool *p, XtkMenuItemDesc const *src, int n, double row) {
	if (n <= 0 || !src || p->used + n > ROW_MENU_POOL) return NULL;
	XtkMenuItemDesc *dst  = &p->items [p->used];
	p->used              += n;
	for (int i = 0; i < n; i++) {
		dst [i] = src [i];
		if (dst [i].click.tag) dst [i].click.d = row;
		dst [i].items = row_menu_copy(p, src [i].items, src [i].nitem, row);
	}
	return dst;
}

XtkEl *tm_row_menu(XtkUi *ui, XtkEl *row, XtkMenuItemDesc const *items, int n, int index) {
	RowMenuPool pool = {0};
	return xtk_context_menu(ui, row, row_menu_copy(&pool, items, n, ( double ) index + 1.0), n);
}

void tm_table_menu_target(TmModel *m, XtkMsg msg) {
	TmTableState *tbl = active_table_for_page(m);
	if (!tbl || msg.d < 1.0) return;
	tbl->sel = ( int ) msg.d - 1;
	tm_app_capture_sel(m);
}

static bool handle_col_msg(TmTableState *tbl, TmMsgTag tag, XtkMsg msg) {
	if (tag != MSG_COL_CHECK) return false;
	if (msg.i > 0 && msg.i < tbl->ncols) tbl->hidden [msg.i] = !tbl->hidden [msg.i];
	return true;
}

void tm_table_set_order(TmTableState *tbl, int const *order) {
	for (int i = 0; i < tbl->ncols; i++) tbl->order [i] = order [i];
}

bool tm_table_handle_msg(TmModel *m, TmMsgTag tag, XtkMsg msg) {
	TmTableState *tbl = active_table_for_page(m);
	if (!tbl) return false;
	if (handle_col_msg(tbl, tag, msg)) return true;
	if (tag == MSG_TBL_SORT || tag == MSG_TBL_RESIZE || tag == MSG_TBL_FIT) {
		handle_table_sort_or_size(m, tbl, tag, msg);
		return true;
	}
	bool handled = handle_tbl_state(tbl, tag, msg);
	if (handled && (tag == MSG_TBL_SEL || tag == MSG_TREE_SEL)) tm_app_capture_sel(m);
	return handled;
}

static XtkEl *with_header_menu(XtkUi *ui, TmTableViewCfg const *cfg, XtkEl *target) {
	TmTableState const *tbl = cfg->tbl;
	XtkMenuItemDesc     menu [TM_MAX_COLS + 4];
	int                 n = 0;
	for (int i = 0; i < tbl->ncols; i++) {
		int c = tbl->order [i];
		if (c == 0) continue;
		menu [n++] = (XtkMenuItemDesc) {
		  cfg->cols [c].title, tbl->hidden [c] ? NULL : "CheckMark", false, xtk_msg_i(MSG_COL_CHECK, c)};
	}
	if (cfg->nheader_extra > 0) menu [n++] = (XtkMenuItemDesc) {0};
	for (int i = 0; i < cfg->nheader_extra && i < 3; i++) menu [n++] = cfg->header_extra [i];
	return xtk_context_menu(ui, target, menu, n);
}

static XtkEl *build_header_item(XtkUi *ui, TmTableViewCfg const *cfg, int col) {
	TmTableState const *tbl    = cfg->tbl;
	XtkSortDirection    sort   = tbl->sort_col != col ? XTK_SORT_NONE
	                           : tbl->sort_desc       ? XTK_SORT_DESCENDING
	                                                  : XTK_SORT_ASCENDING;
	XtkEl              *custom = cfg->col_content_fn ? cfg->col_content_fn(ui, cfg->env, col) : NULL;
	XtkColItemDesc      desc   = {
	  .width       = tbl->widths [col],
	  .min_width   = cfg->cols [col].min_w,
	  .align       = cfg->cols [col].align,
	  .sort        = sort,
	  .has_padding = custom != NULL,
	  .padding     = {8.0f, 6.0f, 8.0f, 6.0f},
	  .click       = xtk_msg_i(MSG_TBL_SORT, col),
	  .resize      = xtk_msg_i(MSG_TBL_RESIZE, col),
	  .fit         = xtk_msg_i(MSG_TBL_FIT, col),
	  .reorder     = (XtkMsg) {.tag = MSG_TBL_REORDER, .d = col},
	};
	XtkEl *item = custom ? xtk_colitem_content(ui, cfg->cols [col].title, desc, custom)
	                     : xtk_colitem(ui, cfg->cols [col].title, desc);
	return with_header_menu(ui, cfg, item);
}

static XtkEl *build_table_body(XtkUi *ui, TmTableViewCfg const *cfg, float totalw) {
	TmTableState const *tbl = cfg->tbl;
	if (cfg->is_tree) {
		return xtk_grow(
		  xtk_tree(
			ui,
			(XtkTreeDesc) {
			  .roots    = cfg->tree_roots,
			  .nroot    = cfg->tree_nroot,
			  .item     = cfg->row_fn,
			  .env      = cfg->env,
			  .sel_mode = XTK_TREE_SELECT_SINGLE,
			  .sel      = tbl->sel >= 0 ? tbl->sel + 1 : 0,
			  .rowh     = 30.0f,
			  .cells    = cfg->ncells,
			  .contentw = totalw + 8.0f,
			  .scroll_x = tbl->scroll_x,
			  .scroll_y = NAN,
			  .scroll   = xtk_msg(MSG_TBL_SCROLL),
			  .select   = xtk_msg(MSG_TREE_SEL),
			  .expand   = xtk_msg(MSG_TREE_EXPAND),
			}
		  ),
		  1.0f
		);
	}
	return xtk_grow(
	  xtk_list(
		ui,
		(XtkListDesc) {
		  .nitem    = cfg->nrows,
		  .itemh    = 34.0f,
		  .item     = cfg->row_fn,
		  .env      = cfg->env,
		  .sel_mode = XTK_LIST_SELECT_SINGLE,
		  .sel      = tbl->sel,
		  .select   = xtk_msg(MSG_TBL_SEL),
		  .contentw = totalw + 28.0f,
		  .scroll_x = tbl->scroll_x,
		  .scroll_y = NAN,
		  .scroll   = xtk_msg(MSG_TBL_SCROLL),
		}
	  ),
	  1.0f
	);
}

XtkEl *tm_table_render(XtkUi *ui, TmTableViewCfg const *cfg) {
	TmTableState *tbl = cfg->tbl;
	int           vis [TM_MAX_COLS];
	int           nvis   = tm_table_visible(tbl, vis);
	XtkEl       **hitems = xtk_children_alloc(ui, nvis + 1);
	float         totalw = 0.0f;
	for (int i = 0; i < nvis; i++) {
		hitems [i]  = build_header_item(ui, cfg, vis [i]);
		totalw     += tbl->widths [vis [i]];
	}
	hitems [nvis]           = XTK_END;
	TmTableViewCfg body_cfg = *cfg;
	body_cfg.ncells         = nvis;
	cfg                     = &body_cfg;

	XentInsets hm     = cfg->is_tree ? (XentInsets) {4.0f, 0.0f, 4.0f, 0.0f} : (XentInsets) {16.0f, 0.0f, 12.0f, 0.0f};
	XtkEl     *colhdr = xtk_colheader_scroll(xtk_colheader(ui, hitems), tbl->scroll_x, xtk_msg(MSG_TBL_SCROLL));
	colhdr            = with_header_menu(ui, cfg, colhdr);
	XtkEl *header_row = xtk_margin(colhdr, hm);
	XtkEl *body       = build_table_body(ui, cfg, totalw);

	return xtk_grow(
	  xtk_column(
		ui, (XtkStackDesc) {.gap = 0, .align = XENT_FLEX_ALIGN_STRETCH, .fill = true},
		xtk_kids(cfg->extra_header, header_row, xtk_divider(ui), body)
	  ),
	  1.0f
	);
}
