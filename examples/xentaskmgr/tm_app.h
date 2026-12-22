#ifndef TM_APP_H
#define TM_APP_H

#include "tm_types.h"

#include <fluxent/flux_app.h>
#include <fluxent/flux_host.h>
#include <fluxent/flux_theme.h>
#include <fluxent/flux_tray.h>
#include <fluxent/flux_window.h>
#include <xtk/xtk.h>

#define TM_MAX_COLS 16

typedef enum TmMsgTag
{
	MSG_NONE = 0,
	MSG_NAV,
	MSG_SEARCH_TEXT,
	MSG_WIN_RESIZE,
	MSG_TICK,
	MSG_TOGGLE_GROUP,
	MSG_TBL_SORT,
	MSG_TBL_RESIZE,
	MSG_TBL_FIT,
	MSG_TBL_REORDER,
	MSG_TBL_SEL,
	MSG_TBL_SCROLL,
	MSG_TREE_SEL,
	MSG_TREE_EXPAND,
	MSG_RUN_OPEN,
	MSG_RUN_TEXT,
	MSG_RUN_DIALOG,
	MSG_END_TASK,
	MSG_ECO_MODE,
	MSG_ECO_DIALOG,
	MSG_OPEN_LOC,
	MSG_PROC_PROPS,
	MSG_GOTO_DETAILS,
	MSG_SEARCH_ONLINE,
	MSG_MEM_DUMP,
	MSG_RES_MEM,
	MSG_COPY_NAME,
	MSG_PERF_DEV,
	MSG_PERF_CPU_MODE,
	MSG_HIST_CLEAR,
	MSG_STARTUP_TOGGLE,
	MSG_STARTUP_ACTION,
	MSG_END_TREE,
	MSG_GROUP_TYPE,
	MSG_EXPAND_ALL,
	MSG_COLLAPSE_ALL,
	MSG_SET_PRIORITY,
	MSG_SVC_SEARCH,
	MSG_HIST_ACTION,
	MSG_USER_DISCONNECT,
	MSG_USER_MANAGE,
	MSG_USER_EXPAND,
	MSG_SVC_START,
	MSG_SVC_STOP,
	MSG_SVC_RESTART,
	MSG_SVC_OPEN_MSC,
	MSG_SET_THEME,
	MSG_SET_DEFAULT_PAGE,
	MSG_SET_SPEED,
	MSG_SET_TOPMOST,
	MSG_SET_MIN_ON_USE,
	MSG_SET_HIDE_MIN,
	MSG_SET_FULL_ACCT,
	MSG_SET_HIST_ALL,
	MSG_SET_CONFIRM_ECO,
	MSG_SET_DUMP_ABORT,
	MSG_SET_DUMP_HYPER,
	MSG_SET_DUMP_NONESS,
	MSG_SET_DUMP_USER,
	MSG_INFOBAR_CLOSE,
	MSG_TRAY_ACTIVATE,
	MSG_TRAY_CMD,
	MSG_COL_HIDE,
	MSG_COL_OPEN,
	MSG_COL_CHECK,
	MSG_COL_DIALOG,
	MSG_SWITCH_TO,
	MSG_PROC_DEBUG,
	MSG_FEEDBACK,
	MSG_AFF_OPEN,
	MSG_UAC_VIRT,
	MSG_GOTO_SERVICES,
	MSG_RES_DISK,
	MSG_RES_NET,
	MSG_AFF_CHECK,
	MSG_AFF_DIALOG,
	MSG_USER_SIGNOFF,
	MSG_USER_CONNECT,
	MSG_USER_MSG_OPEN,
	MSG_USER_DIALOG,
	MSG_USER_MSG_TITLE,
	MSG_USER_MSG_TEXT,
	MSG_SET_EXPAND,
	MSG_SET_RESET,
	MSG_SET_RESET_DIALOG,
} TmMsgTag;

typedef struct TmColDef TmColDef;

typedef struct TmTableState {
	TmColDef const *defs;
	bool            hidden [TM_MAX_COLS];
	int             ncols;
	float           widths [TM_MAX_COLS];
	float           default_widths [TM_MAX_COLS];
	int             order [TM_MAX_COLS];
	int             sort_col;
	bool            sort_desc;
	int             sel;
	char            sel_key [128];
	float           scroll_x;
} TmTableState;

typedef struct TmProcRow {
	bool     is_group;
	bool     is_section;
	int      type;
	bool     expanded;
	int      proc_idx;
	int      count;
	int      nsvc;
	int      nwin;
	bool     pkg;
	bool     is_service;
	char     key [96];
	char     name [128];
	char     status [24];
	bool     eco_mode;
	bool     suspended;
	double   cpu_pct;
	uint64_t mem_pws;
	double   disk_mb_s;
	double   net_mbps;
	double   gpu_pct;
	char     gpu_engine [40];
	double   cpu_sec;
	double   disk_pct;
	double   mem_pct;
	double   net_pct;
	double   gpu_main;
	double   gpu_npu;
	double   power;
	double   power_trend;
} TmProcRow;

typedef struct TmUserRow {
	bool is_user;
	bool expanded;
	int  user_idx;
	int  proc_idx;
} TmUserRow;

typedef struct TmModel {
	TmPageId           page;
	TmPageId           prev_page;
	char               search [128];
	float              win_w;
	float              win_h;
	bool               is_dark;
	bool               mem_percent;
	TmSettings         cfg;
	TmSnapshot const  *snap;

	TmTableState       tbl_proc;
	TmTableState       tbl_hist;
	TmTableState       tbl_start;
	TmTableState       tbl_users;
	TmTableState       tbl_det;
	TmTableState       tbl_svc;

	char               expanded_groups [64][96];
	int                nexpanded;
	bool               expand_all;
	bool               group_by_type;
	uint32_t           expanded_users [TM_MAX_USERS];
	int                nexp_users;

	TmProcRow          proc_rows [TM_MAX_PROC_ROWS];
	int                nproc_rows;
	TmUserRow          user_rows [TM_MAX_PROC_ROWS];
	int                nuser_rows;
	XtkTreeNodeDesc    tree_roots [TM_MAX_PROC_ROWS];
	XtkTreeNodeDesc    tree_kids [TM_MAX_PROC_ROWS];
	int                hist_idx [TM_MAX_HIST_APPS];
	int                nhist_rows;
	int                start_idx [TM_MAX_STARTUPS];
	int                nstart_rows;
	int                det_idx [TM_MAX_PROC_ROWS];
	int                ndet_rows;
	int                svc_idx [TM_MAX_SERVICES];
	int                nsvc_rows;

	int                perf_sel;
	bool               cpu_logical_view;

	bool               run_dlg_open;
	char               run_cmd [260];
	bool               eco_dlg_open;
	uint32_t           eco_target_pid;
	char               eco_target_name [128];
	bool               disk_percent;
	bool               net_percent;
	bool               aff_dlg_open;
	uint32_t           aff_pid;
	uint64_t           aff_mask;
	uint64_t           aff_sys;
	char               aff_name [128];
	TmMsgTag           user_dlg;
	uint32_t           user_sid;
	char               user_name [64];
	char               msg_title [128];
	char               msg_text [512];
	bool               exp_wm;
	bool               exp_lkd;
	bool               reset_dlg_open;

	char               banner [256];
	XtkInfoBarSeverity banner_sev;
	bool               banner_open;
} TmModel;

struct TmColDef {
	char const  *title;
	XtkTextAlign align;
	float        default_w;
	float        min_w;
	bool         hidden;
};

typedef struct TmTableViewCfg {
	TmPageId               page;
	TmTableState          *tbl;
	TmColDef const        *cols;
	int                    nrows;
	XtkEl                 *(*row_fn)(XtkUi *ui, void *env, int index);
	void                  *env;
	XtkEl                 *extra_header;
	XtkEl                 *(*col_content_fn)(XtkUi *ui, void *env, int col);
	XtkTreeNodeDesc const *tree_roots;
	int                    tree_nroot;
	bool                   is_tree;
	bool                   sync_scroll_x;
	int                    ncells;
	XtkMenuItemDesc const *header_extra;
	int                    nheader_extra;
} TmTableViewCfg;

void        tm_cache_init(void);
void        tm_cache_shutdown(void);
void        tm_cache_begin_frame(void);
void        tm_cache_query_file(char const *path, char *disp, int disp_cap, char *pub, int pub_cap);
void        tm_cache_sid_name(void *sid, bool full_account, char *out, int cap);
bool        tm_cache_pid_has_window(uint32_t pid);
bool        tm_cache_pid_window(uint32_t pid, char *title, int cap);
XtkResource tm_cache_icon(char const *exe_path);
XtkResource tm_cache_app_icon(void);
XtkResource tm_cache_proc_icon(char const *aumid, char const *exe_path);
XtkResource tm_cache_user_picture(char const *user);

void        tm_proc_sample(TmSnapshot *out, bool full_account);

typedef struct TmPkgApp {
	wchar_t family [128];
	char    name [128];
	int     napps;
} TmPkgApp;

void tm_appnames_refresh(void);
int  tm_appnames_packages(TmPkgApp *out, int cap);
bool tm_cache_pid_visible(uint32_t pid);
int  tm_cache_windows(TmWindowInfo *out, int cap);
void tm_package_publisher(void *process, char *out, int cap);
void tm_appname_manifest(void *process, char const *aumid, char *out, int cap);
void tm_appname_find(char const *aumid, char const *exe, char *out, int cap);

enum
{
	TM_GPU_KIND_GPU,
	TM_GPU_KIND_NPU,
	TM_GPU_KIND_MEDIA,
};

int               tm_gpu_adapter_kind(LUID luid);
int               tm_gpu_order(LUID luid);
bool              tm_gpu_power_split(void);
void              tm_proc_power(TmSnapshot *out);
void              tm_interval_begin(void);
uint64_t          tm_interval_secs(void);
bool              tm_net_take(TmSnapshot *out);
double            tm_net_capacity(void);
uint64_t          tm_net_total(void);
void              tm_power_score(TmProcRow *r);
char const       *tm_power_level(double power);
bool              tm_proc_terminate(uint32_t pid);
bool              tm_proc_set_eco(uint32_t pid, bool enable);
bool              tm_proc_open_location(char const *exe_path);
bool              tm_proc_show_properties(char const *exe_path);
bool              tm_proc_search_online(char const *name);
bool              tm_proc_is_shell(char const *exe_path);
void              tm_pkg_startups(TmSnapshot *out);
void              tm_startup_impacts(TmSnapshot *out);
void              tm_proc_pseudo(TmSnapshot *out);
char const       *tm_det_text(TmProcInfo const *p, int col);
bool              tm_pkg_family_display(wchar_t const *family, char *out, int cap);
void              tm_apphist_fill(TmSnapshot *out, bool show_all);
void              tm_apphist_clear(void);
char const       *tm_heat_text(XtkUi *ui, double v, char const *unit);
bool              tm_pkg_set_startup(char const *value_name, bool enable);
bool              tm_proc_set_priority(uint32_t pid, int level);
bool              tm_proc_restart_shell(uint32_t pid);
bool              tm_proc_dump(uint32_t pid, char *path, int cap);
bool              tm_proc_run_new(char const *cmd);

void              tm_perf_init(void);
void              tm_perf_shutdown(void);
void              tm_perf_sample(TmSnapshot *out, double dt_sec, TmSnapshot const *prev);
void              tm_info_gpu(void *adapter, LUID luid, unsigned ven, unsigned dev, TmPerfGpu *g);
bool              tm_info_gpu_temp(LUID luid, int *out);
void              tm_info_memory(TmPerfMem *m);
void              tm_info_disk(int disk, TmPerfDisk *d);
void              tm_info_nic_begin(void);
void              tm_info_nic(uint64_t luid, TmPerfNic *n);

void              tm_extra_init(void);
void              tm_extra_sample(TmSnapshot *out, bool show_all_history);
bool              tm_extra_set_startup(TmStartupInfo const *item, bool enable);
void              tm_extra_invalidate(void);
bool              tm_extra_control_service(char const *name, int action);
bool              tm_extra_disconnect_session(uint32_t session_id);
void              tm_extra_clear_history(TmSnapshot *snap);

void              tm_worker_start(FluxApp *app, TmSettings const *cfg);
void              tm_worker_stop(void);
void              tm_worker_apply_settings(TmSettings const *cfg);
void              tm_worker_request_now(void);
TmSnapshot const *tm_worker_acquire_latest(void);
void              tm_worker_clear_history(void);
void              tm_settings_load(TmSettings *cfg);
void              tm_settings_defaults(TmSettings *cfg);
void              tm_settings_save(TmSettings const *cfg);

void              tm_table_init(TmTableState *tbl, TmColDef const *cols, int ncols);
bool              tm_table_handle_msg(TmModel *m, TmMsgTag tag, XtkMsg msg);
XtkEl            *tm_row_menu(XtkUi *ui, XtkEl *row, XtkMenuItemDesc const *items, int n, int index);
void              tm_table_menu_target(TmModel *m, XtkMsg msg);
int               tm_table_visible(TmTableState const *tbl, int out [TM_MAX_COLS]);
XtkMenuItemDesc   tm_proc_res_menu(TmModel const *m);
void              tm_table_set_order(TmTableState *tbl, int const *order);
bool              tm_actions_handle(TmModel *m, XtkMsg msg);
void              tm_actions_dialogs(XtkUi *ui, TmModel *m, XtkEl *out [2]);
TmProcInfo const *tm_app_selected_proc(TmModel const *m);
bool              tm_proc_switch_to(uint32_t pid);
bool              tm_proc_window_cmd(uint32_t pid, int cmd);
bool              tm_proc_has_debugger(void);
bool              tm_proc_debug(uint32_t pid);
bool              tm_proc_get_affinity(uint32_t pid, uint64_t *proc_mask, uint64_t *sys_mask);
bool              tm_proc_set_affinity(uint32_t pid, uint64_t mask);
bool              tm_proc_set_uac_virt(uint32_t pid, bool enable);
bool              tm_proc_feedback(void);
bool              tm_session_logoff(uint32_t session_id);
bool              tm_session_message(uint32_t session_id, char const *title, char const *text);
bool              tm_session_connect(uint32_t session_id);
XtkEl            *tm_table_render(XtkUi *ui, TmTableViewCfg const *cfg);

XentDl *
tm_chart_sparkline(float const *vals, float const *vals2, int count, XentColor accent, float w, float h, bool dark);
XentDl *tm_chart_main(
  float const *vals, float const *vals2, int count, XentColor accent, float w, float h, uint64_t seq, bool dark,
  bool dashed2
);
XentDl *tm_chart_scaled(
  float const *vals, float const *vals2, int count, XentColor accent, float w, float h, uint64_t seq, bool dark,
  float vmax
);
XentDl *tm_chart_cpu_grid(TmPerfCpu const *cpu, XentColor accent, float w, float h, uint64_t seq, bool dark);

XtkEl  *tm_page_processes(XtkUi *ui, TmModel *m);
XtkEl  *tm_page_performance(XtkUi *ui, TmModel *m);
XtkEl  *tm_page_history(XtkUi *ui, TmModel *m);
XtkEl  *tm_page_startup(XtkUi *ui, TmModel *m);
XtkEl  *tm_page_users(XtkUi *ui, TmModel *m);
XtkEl  *tm_page_details(XtkUi *ui, TmModel *m);
XtkEl  *tm_page_services(XtkUi *ui, TmModel *m);
XtkEl  *tm_page_settings(XtkUi *ui, TmModel *m);

void    tm_app_apply_theme(int mode);
void    tm_app_apply_topmost(bool topmost);
void    tm_app_maybe_minimize(TmModel const *m);
void    tm_app_set_banner(TmModel *m, XtkInfoBarSeverity sev, char const *msg);
void    tm_app_rebuild_views(TmModel *m);
void    tm_devdesk_apply(HWND hwnd);
void    tm_app_capture_sel(TmModel *m);
bool    tm_str_icontains(char const *haystack, char const *needle);
int     tm_str_icmp(char const *a, char const *b);
int     tm_str_collate(char const *a, char const *b);

#endif
