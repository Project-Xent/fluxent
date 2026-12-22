#include "tm_app.h"
#include "tm_theme.h"

#include <fluxent/flux_controls.h>
#include <fluxent/flux_gfx.h>
#include <shellapi.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

TmColDef const      *tm_proc_cols_def(void);
TmColDef const      *tm_hist_cols_def(void);
TmColDef const      *tm_start_cols_def(void);
TmColDef const      *tm_user_cols_def(void);
TmColDef const      *tm_det_cols_def(void);
TmColDef const      *tm_svc_cols_def(void);

static FluxApp      *g_app;
static FluxTrayIcon *g_tray;
static HMENU         g_tray_menu;
static int           g_tray_pct = -1;

enum
{
	TRAY_RESTORE = 1,
	TRAY_CLOSE,
	TRAY_TOPMOST,
};

static void                 tray_refresh(TmSnapshot const *s);
static void                 handle_tray_cmd(TmModel *m, int cmd);
static TmModel              g_model;

static XtkNavItemDesc const k_nav_items [7] = {
  {XTK_NAV_ITEM, "AppIconDefault", "Processes"   },
  {XTK_NAV_ITEM, "Diagnostic",     "Performance" },
  {XTK_NAV_ITEM, "History",        "App history" },
  {XTK_NAV_ITEM, "Speedometer",    "Startup apps"},
  {XTK_NAV_ITEM, "People",         "Users"       },
  {XTK_NAV_ITEM, "BulletedList",   "Details"     },
  {XTK_NAV_ITEM, "Puzzle",         "Services"    },
};

int tm_str_icmp(char const *a, char const *b) {
	unsigned char ca = 0, cb = 0;
	for (; a && b; a++, b++) {
		ca = ( unsigned char ) tolower(( unsigned char ) *a);
		cb = ( unsigned char ) tolower(( unsigned char ) *b);
		if (ca != cb || !ca) break;
	}
	return ( int ) ca - ( int ) cb;
}

int tm_str_collate(char const *a, char const *b) {
	wchar_t wa [256], wb [256];
	if (!MultiByteToWideChar(CP_UTF8, 0, a ? a : "", -1, wa, 256)) wa [0] = 0;
	if (!MultiByteToWideChar(CP_UTF8, 0, b ? b : "", -1, wb, 256)) wb [0] = 0;
	int r = CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE, wa, -1, wb, -1, NULL, NULL, 0);
	return r ? r - CSTR_EQUAL : tm_str_icmp(a, b);
}

bool tm_str_icontains(char const *haystack, char const *needle) {
	if (!needle || !needle [0]) return true;
	if (!haystack) return false;
	size_t nlen = strlen(needle);
	for (char const *p = haystack; *p; p++) {
		size_t i = 0;
		while (i < nlen && p [i] && tolower(( unsigned char ) p [i]) == tolower(( unsigned char ) needle [i])) i++;
		if (i == nlen) return true;
	}
	return false;
}

static bool match_proc_query(TmProcInfo const *p, char const *q) {
	if (!q || !q [0]) return true;
	char pid_s [24];
	snprintf(pid_s, sizeof(pid_s), "%u", p->pid);
	return tm_str_icontains(p->disp_name, q)
	    || tm_str_icontains(p->name, q)
	    || tm_str_icontains(p->publisher, q)
	    || tm_str_icontains(pid_s, q);
}

static int find_group(TmProcRow const *groups, int ng, char const *key) {
	for (int i = 0; i < ng; i++)
		if (tm_str_icmp(groups [i].key, key) == 0) return i;
	return -1;
}

static bool is_group_expanded(TmModel const *m, char const *key) {
	for (int i = 0; i < m->nexpanded; i++)
		if (tm_str_icmp(m->expanded_groups [i], key) == 0) return !m->expand_all;
	return m->expand_all;
}

static void toggle_group_key(TmModel *m, char const *key) {
	for (int i = 0; i < m->nexpanded; i++) {
		if (tm_str_icmp(m->expanded_groups [i], key) == 0) {
			m->expanded_groups [i][0] = '\0';
			return;
		}
	}
	for (int i = 0; i < 64; i++) {
		if (i < m->nexpanded && m->expanded_groups [i][0]) continue;
		snprintf(m->expanded_groups [i], sizeof(m->expanded_groups [i]), "%s", key);
		if (i == m->nexpanded) m->nexpanded++;
		return;
	}
}

static TmModel const *g_sort_m;

enum
{
	PROC_TYPE_APP,
	PROC_TYPE_BACKGROUND,
	PROC_TYPE_WINDOWS,
};

static char const *const k_windows_paths [] = {
  "%windir%\\system32\\winlogon.exe",
  "%windir%\\system32\\wininit.exe",
  "%windir%\\system32\\csrss.exe",
  "%windir%\\system32\\lsass.exe",
  "%windir%\\system32\\smss.exe",
  "%windir%\\system32\\services.exe",
  "%windir%\\system32\\taskeng.exe",
  "%windir%\\system32\\taskhost.exe",
  "%windir%\\system32\\dwm.exe",
  "%windir%\\system32\\conhost.exe",
  "%windir%\\system32\\svchost.exe",
  "%windir%\\system32\\sihost.exe",
  "%programfiles%\\Windows Defender\\msmpeng.exe",
  "%programfiles%\\Windows Defender\\nissrv.exe",
  "%windir%\\system32\\backgroundTaskHost.exe",
  "%windir%\\system32\\backgroundTransferHost.exe",
};

#define TM_WINDOWS_PATHS ( int ) (sizeof(k_windows_paths) / sizeof(k_windows_paths [0]))

static bool is_windows_path(char const *path) {
	static char exp [TM_WINDOWS_PATHS][MAX_PATH];
	if (!exp [0][0])
		for (int i = 0; i < TM_WINDOWS_PATHS; i++) ExpandEnvironmentStringsA(k_windows_paths [i], exp [i], MAX_PATH);
	for (int i = 0; i < TM_WINDOWS_PATHS; i++)
		if (_stricmp(path, exp [i]) == 0) return true;
	return false;
}

static char const *const k_windows_images [] = {
  "msmpeng.exe",
  "msmpengcp.exe",
  "nissrv.exe",
  "ism.exe",
  "dwm.exe",
  "lsass.exe",
  "consent.exe",
  "userinit.exe",
  "wininit.exe",
  "winlogon.exe",
  "wudfhost.exe",
  "sihost.exe",
  "ctfmon.exe",
  "smss.exe",
  "csrss.exe",
  "services.exe",
  "searchhost.exe",
  "runtimebroker.exe",
  "textinputhost.exe",
  "tabtip.exe",
  "logonui.exe",
  "lockapp.exe",
  "systemsettings.exe",
  "securityhealthservice.exe",
  "applicationframehost.exe",
  "fontdrvhost.exe",
  "startmenuexperiencehost.exe",
  "shellexperiencehost.exe",
  "spoolsv.exe",
  "sgrmbroker.exe",
  "svchost.exe",
  "memcompression",
  "ntoskrnl.exe",
  "system",
};

static bool is_windows_image(char const *path) {
	char const *base = strrchr(path, '\\');
	base             = base ? base + 1 : path;
	for (size_t i = 0; i < sizeof(k_windows_images) / sizeof(k_windows_images [0]); i++)
		if (_stricmp(base, k_windows_images [i]) == 0) return true;
	return false;
}

static int proc_type(TmProcInfo const *p) {
	bool minimal = !p->exe_path [0] && (strcmp(p->name, "Secure System") == 0 || strcmp(p->name, "Registry") == 0);
	if (p->pid <= 4 || minimal || p->critical || is_windows_path(p->exe_path)) return PROC_TYPE_WINDOWS;
	return p->has_window ? PROC_TYPE_APP : PROC_TYPE_BACKGROUND;
}

static int               cmp_f64(double a, double b) { return a < b ? -1 : a > b ? 1 : 0; }

static int               cmp_u64(uint64_t a, uint64_t b) { return a < b ? -1 : a > b ? 1 : 0; }

static TmProcInfo const *row_single_proc(TmProcRow const *r) {
	TmSnapshot const *s = g_sort_m->snap;
	if (r->proc_idx < 0 || r->proc_idx >= s->nproc || (r->is_group && r->count > 1)) return NULL;
	return &s->procs [r->proc_idx];
}

static char const *row_sort_text(TmProcRow const *r, int c) {
	if (c == 0) return r->name;
	if (c == 7) return r->gpu_engine;
	TmSnapshot const *s = g_sort_m->snap;
	TmProcInfo const *p = r->proc_idx >= 0 && r->proc_idx < s->nproc ? &s->procs [r->proc_idx] : NULL;
	if (!p) return "";
	if (c == 9) return p->publisher;
	if (c == 11) return p->name;
	TmProcInfo const *one = row_single_proc(r);
	if (!one) return "";
	return c == 15 ? one->isolation : one->cmdline;
}

static double row_sort_num(TmProcRow const *r, int c) {
	switch (c) {
	case 1  : return r->eco_mode;
	case 2  : return r->cpu_pct;
	case 3  : return ( double ) r->mem_pws;
	case 4  : return r->disk_mb_s;
	case 5  : return r->net_mbps;
	case 6  : return r->gpu_pct;
	case 8  : return r->type;
	case 13 : return r->power;
	case 14 : return r->power_trend;
	default : {
		TmProcInfo const *p = row_single_proc(r);
		return p ? p->pid : 0.0;
	}
	}
}

static int cmp_proc_groups(void const *pa, void const *pb) {
	TmProcRow const *a = pa, *b = pb;
	int              c    = g_sort_m->tbl_proc.sort_col;
	bool             text = c == 0 || c == 7 || c == 9 || c == 11 || c == 12 || c == 15;
	int              r    = text ? tm_str_collate(row_sort_text(a, c), row_sort_text(b, c))
	                             : cmp_f64(row_sort_num(a, c), row_sort_num(b, c));
	return g_sort_m->tbl_proc.sort_desc ? -r : r;
}

static void merge_group_gpu(TmProcRow *g, TmProcInfo const *p) {
	if (p->gpu_engine [0] && (g->gpu_engine [0] == 0 || (p->gpu_pct > 0.0 && p->gpu_pct >= g->gpu_pct)))
		snprintf(g->gpu_engine, sizeof(g->gpu_engine), "%s", p->gpu_engine);
	g->gpu_pct   = fmin(100.0, g->gpu_pct + p->gpu_pct);
	g->gpu_main  = fmax(g->gpu_main, p->gpu_main);
	g->gpu_npu   = fmax(g->gpu_npu, p->gpu_npu);
	g->cpu_sec  += p->cpu_sec;
	g->disk_pct  = fmin(100.0, g->disk_pct + p->disk_pct);
	g->mem_pct   = fmin(100.0, g->mem_pct + (p->suspended ? 0.0 : p->mem_pct));
	g->net_pct   = fmin(100.0, g->net_pct + p->net_pct);
}

static char g_proc_key [TM_MAX_PROC_ROWS][96];

static bool group_standalone(TmProcInfo const *p) {
	char const *img  = p->exe_path [0] ? p->exe_path : p->name;
	char const *base = strrchr(img, '\\');
	base             = base ? base + 1 : img;
	return p->pid <= 4
	    || is_windows_image(img)
	    || _stricmp(base, "conhost.exe") == 0
	    || _stricmp(base, "explorer.exe") == 0;
}

static int proc_index(TmSnapshot const *s, uint32_t pid) {
	for (int i = 0; i < s->nproc; i++)
		if (s->procs [i].pid == pid) return i;
	return -1;
}

static bool is_broker_aumid(char const *a) {
	char const *bang = strchr(a, '!');
	return bang && _strnicmp(bang + 1, "runtimebroker", 13) == 0;
}

static char const *broker_owner(TmSnapshot const *s, char const *aumid) {
	size_t      n     = ( size_t ) (strchr(aumid, '!') - aumid) + 1;
	char const *owner = NULL;
	for (int i = 0; i < s->nproc; i++) {
		char const *a = s->procs [i].aumid;
		if (_strnicmp(a, aumid, n) != 0 || is_broker_aumid(a)) continue;
		if (owner && _stricmp(owner, a) != 0) return aumid;
		owner = a;
	}
	return owner ? owner : aumid;
}

static int tree_parent(TmSnapshot const *s, int i) {
	TmProcInfo const *p = &s->procs [i];
	if (p->has_visible || !p->create_time || group_standalone(p)) return -1;
	int q = proc_index(s, p->parent_pid);
	if (q < 0 || q == i) return -1;
	TmProcInfo const *pp = &s->procs [q];
	if (!pp->create_time || pp->create_time > p->create_time) return -1;
	return !pp->aumid [0] && group_standalone(pp) ? -1 : q;
}

static int group_key(TmSnapshot const *s, int i, char *out, size_t cap) {
	for (int depth = 0; depth < 64; depth++) {
		TmProcInfo const *p = &s->procs [i];
		if (p->aumid [0]) {
			snprintf(out, cap, "A:%s", is_broker_aumid(p->aumid) ? broker_owner(s, p->aumid) : p->aumid);
			return i;
		}
		int q = tree_parent(s, i);
		if (q < 0) break;
		i = q;
	}
	snprintf(out, cap, "P:%u", s->procs [i].pid);
	return i;
}

static char const *kernel_desc(void) {
	static char desc [128];
	static bool done;
	if (done) return desc;
	done = true;
	wchar_t path [MAX_PATH], *val = NULL;
	UINT    n = GetSystemDirectoryW(path, MAX_PATH), vl = 0;

	struct {
		WORD lang, cp;
	} *tr = NULL;

	swprintf(path + n, MAX_PATH - n, L"\\ntoskrnl.exe");
	DWORD sz  = GetFileVersionInfoSizeW(path, NULL);
	void *buf = sz ? malloc(sz) : NULL;
	if (buf
	    && GetFileVersionInfoW(path, 0, sz, buf)
	    && VerQueryValueW(buf, L"\\VarFileInfo\\Translation", ( void ** ) &tr, &vl)
	    && vl >= 4)
	{
		wchar_t q [64];
		swprintf(q, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", tr->lang, tr->cp);
		if (VerQueryValueW(buf, q, ( void ** ) &val, &vl) && val)
			WideCharToMultiByte(CP_UTF8, 0, val, -1, desc, sizeof(desc), NULL, NULL);
	}
	free(buf);
	return desc;
}

static bool is_minimal_proc(TmProcInfo const *p, char const *name) {
	return !p->exe_path [0] && strcmp(p->name, name) == 0;
}

static void proc_label(TmProcInfo const *p, bool bitness, char *out, size_t cap) {
	if (p->pid == 4 || is_minimal_proc(p, "Secure System") || is_minimal_proc(p, "Registry")) {
		snprintf(out, cap, "%s", p->pid == 4 || !kernel_desc() [0] ? "ntoskrnl.exe" : kernel_desc());
		return;
	}
	char base [128];
	snprintf(base, sizeof(base), "%s", p->app_name [0] ? p->app_name : p->disp_name);
	char *dot = strrchr(base, '.');
	if (dot && !p->app_name [0] && p->has_desc) *dot = '\0';
	for (size_t n = strlen(base); n && isspace(( unsigned char ) base [n - 1]); n--) base [n - 1] = '\0';
	snprintf(out, cap, bitness && strcmp(p->platform, "32 bit") == 0 ? "%s (32 bit)" : "%s", base);
}

static int open_group(TmModel const *m, TmProcRow *groups, int *ng, int root, char const *key) {
	int g = find_group(groups, *ng, key);
	if (g >= 0 || *ng >= TM_MAX_GROUPS) return g;
	g             = (*ng)++;
	TmProcRow *gr = &groups [g];
	memset(gr, 0, sizeof(*gr));
	gr->is_group = true;
	gr->type     = PROC_TYPE_WINDOWS;
	gr->proc_idx = root;
	gr->expanded = is_group_expanded(m, key);
	snprintf(gr->key, sizeof(gr->key), "%s", key);
	proc_label(&m->snap->procs [root], false, gr->name, sizeof(gr->name));
	return g;
}

static char const *const k_svchost_groups [] = {
  "AppHost",
  "AxInstSvGroup",
  "BthSvcs",
  "DcomLaunch",
  "Defragsvc",
  "GpSvcGroup",
  "IIsSvcs",
  "ImgSvc",
  "LocalService",
  "LocalServiceAndNoImpersonation",
  "LocalServiceNetworkRestricted",
  "LocalServiceNoNetwork",
  "LocalServicePeernet",
  "LocalSystemNetworkRestricted",
  "Netsvcs",
  "NetworkService",
  "NetworkServiceAndNoImpersonation",
  "NetworkServiceNetworkRestricted",
  "PeerDist",
  "Print",
  "RegSvc",
  "Rpcss",
  "SdrSvc",
  "SecSvcs",
  "Swprv",
  "WbioSvcGroup",
  "WcsSvc",
  "WersvcGroup",
  "IcService",
  "srmsvcs",
  "UnistackSvcGroup",
  "utcsvc",
};

static unsigned short const k_svchost_ids [] = {
  0x832d,
  0x8314,
  0x8315,
  0x8316,
  0x8317,
  0x8331,
  0x832e,
  0x8318,
  0x8319,
  0x831a,
  0x831b,
  0x831c,
  0x831d,
  0x831e,
  0x831f,
  0x8320,
  0x8321,
  0x8322,
  0x8323,
  0x832f,
  0x8324,
  0x8325,
  0x8326,
  0x8327,
  0x8328,
  0x8329,
  0x832a,
  0x832b,
  0x832c,
  0x8330,
  0x8332,
  0x8333,
};

static bool taskmgr_string(unsigned id, char *out, size_t cap) {
	static HMODULE mod;
	if (!mod) mod = LoadLibraryExW(L"taskmgr.exe", NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
	wchar_t w [160];
	int     n = mod ? LoadStringW(mod, id, w, 160) : 0;
	if (n <= 0) return false;
	WideCharToMultiByte(CP_UTF8, 0, w, -1, out, ( int ) cap, NULL, NULL);
	return true;
}

static int host_services(TmSnapshot const *s, uint32_t pid, char const **first, char const **first_name) {
	int n = 0;
	for (int i = 0; s->services && i < s->nservice; i++) {
		TmServiceInfo const *sv = &s->services [i];
		if (!sv->running || sv->pid != pid) continue;
		if (n++ == 0) *first = sv->desc, *first_name = sv->name;
	}
	return n;
}

static void group_from_args(char const *args, char const *flag, char *out, size_t cap) {
	char const *k = strstr(args, flag);
	out [0]       = '\0';
	if (!k) return;
	k += 3;
	while (*k == ' ') k++;
	size_t n = strcspn(k, " \"");
	snprintf(out, cap, "%.*s", ( int ) n, k);
}

static void svchost_group(TmProcInfo const *p, char const *svc, char *out, size_t cap) {
	group_from_args(p->cmdline, "-k ", out, cap);
	if (out [0]) return;
	wchar_t key [160], img [512];
	DWORD   sz = sizeof(img);
	swprintf(key, 160, L"SYSTEM\\CurrentControlSet\\Services\\%hs", svc);
	if (RegGetValueW(
		  HKEY_LOCAL_MACHINE, key, L"ImagePath", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, NULL, img, &sz
		)
	    != ERROR_SUCCESS)
		return;
	char u8 [512];
	WideCharToMultiByte(CP_UTF8, 0, img, -1, u8, sizeof(u8), NULL, NULL);
	group_from_args(u8, "-k ", out, cap);
}

static void svchost_name(TmProcInfo const *p, int nsvc, char const *desc, char const *svc, char *out, size_t cap) {
	char prefix [64], split [96];
	group_from_args(p->cmdline, "-s ", split, sizeof(split));
	bool single = split [0] || (nsvc == 1 && !p->cmdline [0]);
	if (single && taskmgr_string(0x8334, prefix, sizeof(prefix))) {
		snprintf(out, cap, "%s%s", prefix, desc);
		return;
	}
	char grp [64];
	svchost_group(p, svc, grp, sizeof(grp));
	for (size_t i = 0; grp [0] && i < sizeof(k_svchost_ids) / sizeof(k_svchost_ids [0]); i++)
		if (_stricmp(grp, k_svchost_groups [i]) == 0 && taskmgr_string(k_svchost_ids [i], out, cap)) return;
	if (grp [0]) snprintf(out, cap, "%s", grp);
}

static bool is_svchost(TmProcInfo const *p) {
	char const *base = strrchr(p->exe_path, '\\');
	return _stricmp(base ? base + 1 : p->name, "svchost.exe") == 0;
}

static void service_host_name(TmSnapshot const *s, TmProcRow *g) {
	TmProcInfo const *p    = &s->procs [g->proc_idx];
	char const       *desc = "", *svc = "";
	g->nsvc = host_services(s, p->pid, &desc, &svc);
	if (g->nsvc && is_svchost(p)) svchost_name(p, g->nsvc, desc, svc, g->name, sizeof(g->name));
	if (g->nsvc > 1) {
		char base [128];
		snprintf(base, sizeof(base), "%s", g->name);
		snprintf(g->name, sizeof(g->name), "%s (%d)", base, g->nsvc);
	}
}

static int window_count(TmSnapshot const *s, uint32_t pid) {
	int n = 0;
	for (int i = 0; i < s->nwindow; i++) n += s->windows [i].pid == pid;
	return n;
}

static void finish_group_name(TmSnapshot const *s, TmProcRow *g) {
	char base [128];
	snprintf(base, sizeof(base), "%s", g->name);
	g->pkg       = strncmp(g->key, "A:", 2) == 0;
	g->suspended = g->suspended && g->count == 1 && !g->pkg;
	g->nwin      = g->count == 1 && !g->pkg ? window_count(s, s->procs [g->proc_idx].pid) : 0;
	if (g->count > 1) snprintf(g->name, sizeof(g->name), "%s (%d)", base, g->count);
	else {
		proc_label(&s->procs [g->proc_idx], true, g->name, sizeof(g->name));
		service_host_name(s, g);
	}
}

static void accumulate_proc_group(TmModel const *m, TmProcRow *groups, int *ng, int proc_idx) {
	TmProcInfo const *p    = &m->snap->procs [proc_idx];
	int               root = group_key(m->snap, proc_idx, g_proc_key [proc_idx], sizeof(g_proc_key [0]));
	int               g    = open_group(m, groups, ng, root, g_proc_key [proc_idx]);
	if (g < 0) return;
	if (p->app_name [0] && !m->snap->procs [groups [g].proc_idx].app_name [0])
		snprintf(groups [g].name, sizeof(groups [g].name), "%s", p->app_name);
	groups [g].count++;
	if (proc_type(p) < groups [g].type) groups [g].type = proc_type(p);
	groups [g].cpu_pct   += p->cpu_pct;
	groups [g].mem_pws   += p->suspended ? 0 : p->mem_pws;
	groups [g].disk_mb_s += p->disk_mb_s;
	groups [g].net_mbps  += p->net_mbps;
	merge_group_gpu(&groups [g], p);
	if (p->eco_mode) groups [g].eco_mode = true;
	if (p->suspended) groups [g].suspended = true;
}

static void append_service_rows(TmModel *m, TmProcRow const *gr) {
	uint32_t pid = m->snap->procs [gr->proc_idx].pid;
	for (int i = 0; m->snap->services && i < m->snap->nservice && m->nproc_rows < TM_MAX_PROC_ROWS; i++) {
		TmServiceInfo const *sv = &m->snap->services [i];
		if (!sv->running || sv->pid != pid) continue;
		TmProcRow *dst = &m->proc_rows [m->nproc_rows++];
		*dst           = (TmProcRow) {.is_service = true, .type = gr->type, .proc_idx = -1};
		snprintf(dst->name, sizeof(dst->name), "%s", sv->desc);
		snprintf(dst->key, sizeof(dst->key), "s:%s", sv->name);
	}
}

static void append_window_rows(TmModel *m, TmProcRow const *gr) {
	uint32_t pid = m->snap->procs [gr->proc_idx].pid;
	for (int i = 0; i < m->snap->nwindow && m->nproc_rows < TM_MAX_PROC_ROWS; i++) {
		if (m->snap->windows [i].pid != pid) continue;
		TmProcRow *dst = &m->proc_rows [m->nproc_rows++];
		*dst           = (TmProcRow) {.is_service = true, .type = gr->type, .proc_idx = -1};
		snprintf(dst->name, sizeof(dst->name), "%s", m->snap->windows [i].title);
		snprintf(dst->key, sizeof(dst->key), "w:%u:%d", pid, i);
	}
}

static void append_group_children(TmModel *m, TmProcRow const *gr) {
	if (gr->expanded && gr->count == 1 && gr->nsvc > 0) append_service_rows(m, gr);
	if (gr->expanded && gr->nwin > 0 && gr->nsvc == 0) append_window_rows(m, gr);
	if (!gr->expanded || (gr->count <= 1 && !gr->pkg)) return;
	for (int i = 0; i < m->snap->nproc && m->nproc_rows < TM_MAX_PROC_ROWS; i++) {
		TmProcInfo const *p = &m->snap->procs [i];
		if (strcmp(g_proc_key [i], gr->key) != 0 || !match_proc_query(p, m->search)) continue;
		TmProcRow *dst = &m->proc_rows [m->nproc_rows++];
		*dst           = (TmProcRow) {
		  .is_group    = false,
		  .type        = proc_type(p),
		  .proc_idx    = i,
		  .gpu_pct     = p->gpu_pct,
		  .power       = p->power,
		  .power_trend = p->power_trend,
		  .disk_pct    = p->disk_pct,
		  .mem_pct     = p->suspended ? 0.0 : p->mem_pct,
		  .net_pct     = p->net_pct,
		  .eco_mode    = p->eco_mode,
		  .suspended   = p->suspended,
		  .cpu_pct     = p->cpu_pct,
		  .mem_pws     = p->suspended ? 0 : p->mem_pws,
		  .disk_mb_s   = p->disk_mb_s,
		  .net_mbps    = p->net_mbps,
		};
		snprintf(dst->gpu_engine, sizeof(dst->gpu_engine), "%s", p->gpu_engine);
		proc_label(p, true, dst->name, sizeof(dst->name));
	}
}

static void append_typed_groups(TmModel *m, TmProcRow const *groups, int ng) {
	static char const *const k_titles [3] = {"Apps", "Background processes", "Windows processes"};
	for (int t = 0; t < 3; t++) {
		int n = 0;
		for (int g = 0; g < ng; g++) n += groups [g].type == t;
		if (n == 0 || m->nproc_rows >= TM_MAX_PROC_ROWS) continue;
		TmProcRow *sec = &m->proc_rows [m->nproc_rows++];
		*sec           = (TmProcRow) {.is_group = true, .is_section = true, .proc_idx = -1};
		snprintf(sec->name, sizeof(sec->name), "%s (%d)", k_titles [t], n);
		snprintf(sec->key, sizeof(sec->key), "\x01%d", t);
		for (int g = 0; g < ng && m->nproc_rows < TM_MAX_PROC_ROWS; g++) {
			if (groups [g].type != t) continue;
			m->proc_rows [m->nproc_rows++] = groups [g];
			append_group_children(m, &groups [g]);
		}
	}
}

static void build_proc_rows(TmModel *m) {
	m->nproc_rows = 0;
	if (!m->snap) return;
	static TmProcRow groups [TM_MAX_GROUPS];
	int              ng = 0;
	for (int i = 0; i < m->snap->nproc; i++)
		if (!is_minimal_proc(&m->snap->procs [i], "Memory Compression")
		    && match_proc_query(&m->snap->procs [i], m->search))
			accumulate_proc_group(m, groups, &ng, i);
	for (int i = 0; i < ng; i++) {
		tm_power_score(&groups [i]);
		finish_group_name(m->snap, &groups [i]);
	}
	g_sort_m = m;
	qsort(groups, ( size_t ) ng, sizeof(groups [0]), cmp_proc_groups);
	if (m->group_by_type) {
		append_typed_groups(m, groups, ng);
		return;
	}
	for (int g = 0; g < ng && m->nproc_rows < TM_MAX_PROC_ROWS; g++) {
		m->proc_rows [m->nproc_rows++] = groups [g];
		append_group_children(m, &groups [g]);
	}
}

static int cmp_hist(void const *pa, void const *pb) {
	int                 ia = *( int const * ) pa, ib = *( int const * ) pb;
	TmHistoryApp const *a = &g_sort_m->snap->history [ia], *b = &g_sort_m->snap->history [ib];
	int                 c = g_sort_m->tbl_hist.sort_col;
	int                 r = c == 0 ? tm_str_collate(a->name, b->name)
	                      : c == 1 ? cmp_f64(a->cpu_sec, b->cpu_sec)
	                               : cmp_u64(a->net_bytes, b->net_bytes);
	return g_sort_m->tbl_hist.sort_desc ? -r : r;
}

static int cmp_start(void const *pa, void const *pb) {
	int                  ia = *( int const * ) pa, ib = *( int const * ) pb;
	TmStartupInfo const *a = &g_sort_m->snap->startups [ia], *b = &g_sort_m->snap->startups [ib];
	int                  c = g_sort_m->tbl_start.sort_col;
	int                  r = c == 0 ? tm_str_collate(a->name, b->name)
	                       : c == 1 ? tm_str_collate(a->publisher, b->publisher)
	                       : c == 2 ? (( int ) a->enabled - ( int ) b->enabled)
	                                : tm_str_collate(a->impact, b->impact);
	return g_sort_m->tbl_start.sort_desc ? -r : r;
}

static int det_num_cmp(TmProcInfo const *a, TmProcInfo const *b, int col) {
	if (col == 1) return cmp_u64(a->pid, b->pid);
	if (col == 4) return cmp_f64(a->cpu_pct, b->cpu_pct);
	return (a->ws_delta > b->ws_delta) - (a->ws_delta < b->ws_delta);
}

static int cmp_det(void const *pa, void const *pb) {
	int               ia = *( int const * ) pa, ib = *( int const * ) pb;
	TmProcInfo const *a = &g_sort_m->snap->procs [ia], *b = &g_sort_m->snap->procs [ib];
	int               col = g_sort_m->tbl_det.sort_col;
	char const       *ta  = tm_det_text(a, col);
	int               r   = ta ? tm_str_collate(ta, tm_det_text(b, col)) : det_num_cmp(a, b, col);
	return g_sort_m->tbl_det.sort_desc ? -r : r;
}

static int cmp_svc(void const *pa, void const *pb) {
	int                  ia = *( int const * ) pa, ib = *( int const * ) pb;
	TmServiceInfo const *a = &g_sort_m->snap->services [ia], *b = &g_sort_m->snap->services [ib];
	int                  c = g_sort_m->tbl_svc.sort_col;
	int                  r = c == 0 ? tm_str_collate(a->name, b->name)
	                       : c == 1 ? cmp_u64(a->pid, b->pid)
	                       : c == 2 ? tm_str_collate(a->desc, b->desc)
	                       : c == 3 ? tm_str_collate(a->status, b->status)
	                                : tm_str_collate(a->group, b->group);
	return g_sort_m->tbl_svc.sort_desc ? -r : r;
}

static bool user_expanded(TmModel const *m, uint32_t sid) {
	for (int i = 0; i < m->nexp_users; i++)
		if (m->expanded_users [i] == sid) return true;
	return false;
}

static void append_user_children(TmModel *m, uint32_t sid) {
	for (int p = 0; p < m->snap->nproc && m->nuser_rows < TM_MAX_PROC_ROWS; p++)
		if (m->snap->procs [p].session_id == sid) m->user_rows [m->nuser_rows++] = (TmUserRow) {.proc_idx = p};
}

static void build_user_rows(TmModel *m) {
	m->nuser_rows = 0;
	if (!m->snap) return;
	for (int u = 0; u < m->snap->nuser && m->nuser_rows < TM_MAX_PROC_ROWS; u++) {
		if (!tm_str_icontains(m->snap->users [u].name, m->search)) continue;
		bool exp                       = user_expanded(m, m->snap->users [u].session_id);
		m->user_rows [m->nuser_rows++] = (TmUserRow) {.is_user = true, .expanded = exp, .user_idx = u};
		if (exp) append_user_children(m, m->snap->users [u].session_id);
	}
}

typedef void (*TmRowKeyFn)(TmModel const *m, int row, char *out, size_t n);

typedef struct TmSelTable {
	TmTableState *tbl;
	int           nrows;
	TmRowKeyFn    key;
} TmSelTable;

static void key_proc(TmModel const *m, int row, char *out, size_t n) {
	TmProcRow const *r = &m->proc_rows [row];
	if (r->is_group || r->proc_idx < 0 || r->proc_idx >= m->snap->nproc) snprintf(out, n, "g:%s", r->key);
	else snprintf(out, n, "p:%u", m->snap->procs [r->proc_idx].pid);
}

static void key_user(TmModel const *m, int row, char *out, size_t n) {
	TmUserRow const *r = &m->user_rows [row];
	if (r->is_user) snprintf(out, n, "u:%u", m->snap->users [r->user_idx].session_id);
	else snprintf(out, n, "c:%u", m->snap->procs [r->proc_idx].pid);
}

static void key_det(TmModel const *m, int row, char *out, size_t n) {
	snprintf(out, n, "p:%u", m->snap->procs [m->det_idx [row]].pid);
}

static void key_svc(TmModel const *m, int row, char *out, size_t n) {
	snprintf(out, n, "%s", m->snap->services [m->svc_idx [row]].name);
}

static void key_hist(TmModel const *m, int row, char *out, size_t n) {
	snprintf(out, n, "%s", m->snap->history [m->hist_idx [row]].name);
}

static void key_start(TmModel const *m, int row, char *out, size_t n) {
	TmStartupInfo const *s = &m->snap->startups [m->start_idx [row]];
	snprintf(out, n, "%s|%s", s->name, s->value_name);
}

static int sel_tables(TmModel *m, TmSelTable out [6]) {
	out [0] = (TmSelTable) {&m->tbl_proc, m->nproc_rows, key_proc};
	out [1] = (TmSelTable) {&m->tbl_users, m->nuser_rows, key_user};
	out [2] = (TmSelTable) {&m->tbl_det, m->ndet_rows, key_det};
	out [3] = (TmSelTable) {&m->tbl_svc, m->nsvc_rows, key_svc};
	out [4] = (TmSelTable) {&m->tbl_hist, m->nhist_rows, key_hist};
	out [5] = (TmSelTable) {&m->tbl_start, m->nstart_rows, key_start};
	return 6;
}

static TmSelTable const *sel_table_of_page(TmSelTable const t [6], TmModel const *m) {
	static TmPageId const k_page [6]
	  = {PAGE_PROCESSES, PAGE_USERS, PAGE_DETAILS, PAGE_SERVICES, PAGE_HISTORY, PAGE_STARTUP};
	for (int i = 0; i < 6; i++)
		if (k_page [i] == m->page) return &t [i];
	return NULL;
}

void tm_app_capture_sel(TmModel *m) {
	TmSelTable t [6];
	sel_tables(m, t);
	TmSelTable const *cur = m->snap ? sel_table_of_page(t, m) : NULL;
	if (!cur) return;
	cur->tbl->sel_key [0] = 0;
	if (cur->tbl->sel >= 0 && cur->tbl->sel < cur->nrows)
		cur->key(m, cur->tbl->sel, cur->tbl->sel_key, sizeof(cur->tbl->sel_key));
}

static void resolve_sel(TmModel const *m, TmSelTable const *t) {
	if (!t->tbl->sel_key [0]) {
		t->tbl->sel = -1;
		return;
	}
	char key [128];
	for (int i = 0; i < t->nrows; i++) {
		t->key(m, i, key, sizeof(key));
		if (strcmp(key, t->tbl->sel_key) == 0) {
			t->tbl->sel = i;
			return;
		}
	}
	t->tbl->sel         = -1;
	t->tbl->sel_key [0] = 0;
}

static void resolve_all_sel(TmModel *m) {
	TmSelTable t [6];
	int        n = sel_tables(m, t);
	for (int i = 0; i < n; i++) resolve_sel(m, &t [i]);
}

static bool det_listed(TmProcInfo const *p, char const *query) {
	return strcmp(p->name, "Memory Compression") != 0 && match_proc_query(p, query);
}

void tm_app_rebuild_views(TmModel *m) {
	if (!m->snap) return;
	g_sort_m = m;
	build_proc_rows(m);
	build_user_rows(m);

	m->nhist_rows = 0;
	for (int i = 0; i < m->snap->nhistory; i++)
		if (tm_str_icontains(m->snap->history [i].name, m->search)) m->hist_idx [m->nhist_rows++] = i;
	qsort(m->hist_idx, ( size_t ) m->nhist_rows, sizeof(int), cmp_hist);

	m->nstart_rows = 0;
	for (int i = 0; i < m->snap->nstartup; i++) {
		TmStartupInfo const *s = &m->snap->startups [i];
		if (tm_str_icontains(s->name, m->search) || tm_str_icontains(s->publisher, m->search))
			m->start_idx [m->nstart_rows++] = i;
	}
	qsort(m->start_idx, ( size_t ) m->nstart_rows, sizeof(int), cmp_start);

	m->ndet_rows = 0;
	for (int i = 0; i < m->snap->nproc + m->snap->npseudo; i++)
		if (det_listed(&m->snap->procs [i], m->search)) m->det_idx [m->ndet_rows++] = i;
	qsort(m->det_idx, ( size_t ) m->ndet_rows, sizeof(int), cmp_det);

	m->nsvc_rows = 0;
	for (int i = 0; i < m->snap->nservice; i++) {
		TmServiceInfo const *sv = &m->snap->services [i];
		if (tm_str_icontains(sv->name, m->search) || tm_str_icontains(sv->desc, m->search))
			m->svc_idx [m->nsvc_rows++] = i;
	}
	qsort(m->svc_idx, ( size_t ) m->nsvc_rows, sizeof(int), cmp_svc);
	resolve_all_sel(m);
}

void tm_app_set_banner(TmModel *m, XtkInfoBarSeverity sev, char const *msg) {
	m->banner_sev  = sev;
	m->banner_open = true;
	snprintf(m->banner, sizeof(m->banner), "%s", msg ? msg : "");
}

void tm_app_apply_theme(int mode) {
	FluxThemeMode tm   = mode == 1 ? FLUX_THEME_LIGHT : mode == 2 ? FLUX_THEME_DARK : FLUX_THEME_SYSTEM;
	bool          dark = mode == 2 ? true : mode == 1 ? false : flux_theme_systemdark();
	g_model.is_dark    = dark;
	if (!g_app) return;
	flux_theme_setmode(flux_app_theme(g_app), tm);
	flux_window_setdark(flux_app_window(g_app), dark);
	flux_app_redraw(g_app);
}

void tm_app_apply_topmost(bool topmost) {
	if (g_tray_menu) CheckMenuItem(g_tray_menu, TRAY_TOPMOST, MF_BYCOMMAND | (topmost ? MF_CHECKED : MF_UNCHECKED));
	if (!g_app) return;
	HWND hwnd = flux_app_hwnd(g_app);
	if (hwnd) SetWindowPos(hwnd, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
}

void tm_app_maybe_minimize(TmModel const *m) {
	if (!g_app || !m->cfg.minimize_on_use) return;
	HWND hwnd = flux_app_hwnd(g_app);
	if (hwnd) ShowWindow(hwnd, SW_MINIMIZE);
}

static TmProcInfo const *find_proc_by_pid(TmSnapshot const *s, uint32_t pid) {
	for (int i = 0; i < s->nproc; i++)
		if (s->procs [i].pid == pid) return &s->procs [i];
	return NULL;
}

static TmProcInfo const *selected_proc(TmModel const *m);

TmProcInfo const        *tm_app_selected_proc(TmModel const *m) { return selected_proc(m); }

static TmProcInfo const *selected_proc(TmModel const *m) {
	if (!m->snap) return NULL;
	if (m->page == PAGE_PROCESSES && m->tbl_proc.sel >= 0 && m->tbl_proc.sel < m->nproc_rows) {
		int idx = m->proc_rows [m->tbl_proc.sel].proc_idx;
		return idx >= 0 && idx < m->snap->nproc ? &m->snap->procs [idx] : NULL;
	}
	if (m->page == PAGE_DETAILS && m->tbl_det.sel >= 0 && m->tbl_det.sel < m->ndet_rows)
		return &m->snap->procs [m->det_idx [m->tbl_det.sel]];
	if (m->page == PAGE_SERVICES && m->tbl_svc.sel >= 0 && m->tbl_svc.sel < m->nsvc_rows)
		return find_proc_by_pid(m->snap, m->snap->services [m->svc_idx [m->tbl_svc.sel]].pid);
	return NULL;
}

static TmProcRow const *selected_group_row(TmModel const *m) {
	if (m->page != PAGE_PROCESSES || m->tbl_proc.sel < 0 || m->tbl_proc.sel >= m->nproc_rows) return NULL;
	TmProcRow const *row = &m->proc_rows [m->tbl_proc.sel];
	return row->is_group && row->count > 1 ? row : NULL;
}

static bool terminate_group(TmModel const *m, TmProcRow const *row) {
	bool all = true;
	for (int i = 0; i < m->snap->nproc; i++) {
		TmProcInfo const *q = &m->snap->procs [i];
		if (strcmp(g_proc_key [i], row->key) != 0 || !match_proc_query(q, m->search)) continue;
		all = tm_proc_terminate(q->pid) && all;
	}
	return all;
}

static void end_selected_task(TmModel *m, TmProcInfo const *p) {
	TmProcRow const *group = selected_group_row(m);
	bool             shell = !group && tm_proc_is_shell(p->exe_path);
	bool ok = group ? terminate_group(m, group) : shell ? tm_proc_restart_shell(p->pid) : tm_proc_terminate(p->pid);
	if (!ok) tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Access denied terminating process.");
	else tm_worker_request_now();
}

static void toggle_proc_eco(TmModel *m, TmProcInfo const *p) {
	if (m->cfg.confirm_eco && !p->eco_mode) {
		m->eco_dlg_open   = true;
		m->eco_target_pid = p->pid;
		snprintf(m->eco_target_name, sizeof(m->eco_target_name), "%s", p->disp_name);
		return;
	}
	if (tm_proc_set_eco(p->pid, !p->eco_mode)) tm_worker_request_now();
	else tm_app_set_banner(m, XTK_INFOBAR_WARNING, "Unable to change Efficiency mode for this process.");
}

static void goto_proc_details(TmModel *m, uint32_t pid) {
	m->prev_page = m->page;
	m->page      = PAGE_DETAILS;
	snprintf(m->search, sizeof(m->search), "%u", pid);
	tm_app_rebuild_views(m);
}

static bool terminate_tree(TmModel const *m, uint32_t pid, int depth) {
	bool ok = true;
	for (int i = 0; depth < 16 && i < m->snap->nproc; i++) {
		TmProcInfo const *q = &m->snap->procs [i];
		if (q->parent_pid == pid && q->pid != pid) ok = terminate_tree(m, q->pid, depth + 1) && ok;
	}
	return tm_proc_terminate(pid) && ok;
}

static void set_selected_priority(TmModel *m, TmProcInfo const *p, int level) {
	if (tm_proc_set_priority(p->pid, level)) tm_worker_request_now();
	else tm_app_set_banner(m, XTK_INFOBAR_WARNING, "Unable to set priority for this process.");
}

static void dump_selected_proc(TmModel *m, TmProcInfo const *p) {
	char path [300];
	if (!tm_proc_dump(p->pid, path, ( int ) sizeof(path))) {
		tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Unable to create the memory dump file for this process.");
		return;
	}
	char text [400];
	snprintf(text, sizeof(text), "Dump file created: %s", path);
	tm_app_set_banner(m, XTK_INFOBAR_SUCCESS, text);
}

static bool handle_proc_actions(TmModel *m, XtkMsg msg) {
	if (msg.tag == MSG_RES_MEM) {
		m->mem_percent = msg.i != 0;
		return true;
	}
	if (msg.tag == MSG_ECO_DIALOG) {
		m->eco_dlg_open = false;
		if (msg.i == XTK_DIALOG_PRIMARY && tm_proc_set_eco(m->eco_target_pid, true)) tm_worker_request_now();
		return true;
	}
	TmProcInfo const *p = selected_proc(m);
	if (!p) return false;
	switch (msg.tag) {
	case MSG_END_TASK : end_selected_task(m, p); return true;
	case MSG_ECO_MODE : toggle_proc_eco(m, p); return true;
	case MSG_OPEN_LOC :
		if (tm_proc_open_location(p->exe_path)) tm_app_maybe_minimize(m);
		return true;
	case MSG_PROC_PROPS    : tm_proc_show_properties(p->exe_path); return true;
	case MSG_GOTO_DETAILS  : goto_proc_details(m, p->pid); return true;
	case MSG_SEARCH_ONLINE : tm_proc_search_online(p->disp_name [0] ? p->disp_name : p->name); return true;
	case MSG_MEM_DUMP      : dump_selected_proc(m, p); return true;
	case MSG_END_TREE :
		if (terminate_tree(m, p->pid, 0)) tm_worker_request_now();
		else tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Access denied terminating process.");
		return true;
	case MSG_SET_PRIORITY : set_selected_priority(m, p, msg.i); return true;
	default               : return false;
	}
}

typedef struct BoolCfgField {
	TmMsgTag tag;
	size_t   off;
	bool     notify_worker;
} BoolCfgField;

static BoolCfgField const k_bool_cfg [10] = {
  {MSG_SET_MIN_ON_USE,  offsetof(TmSettings, minimize_on_use),    false},
  {MSG_SET_HIDE_MIN,    offsetof(TmSettings, hide_when_min),      false},
  {MSG_SET_FULL_ACCT,   offsetof(TmSettings, full_account),       true },
  {MSG_SET_HIST_ALL,    offsetof(TmSettings, show_all_history),   true },
  {MSG_SET_CONFIRM_ECO, offsetof(TmSettings, confirm_eco),        false},
  {MSG_SET_DUMP_ABORT,  offsetof(TmSettings, dump_abort_low_mem), false},
  {MSG_SET_DUMP_HYPER,  offsetof(TmSettings, dump_hypervisor),    false},
  {MSG_SET_DUMP_NONESS, offsetof(TmSettings, dump_nonessential),  false},
  {MSG_SET_DUMP_USER,   offsetof(TmSettings, dump_user_pages),    false},
  {MSG_SET_TOPMOST,     offsetof(TmSettings, always_on_top),      false},
};

static bool handle_settings_msg(TmModel *m, XtkMsg msg) {
	if (msg.tag == MSG_SET_THEME) {
		m->cfg.theme_mode = msg.i;
		tm_app_apply_theme(msg.i);
		tm_settings_save(&m->cfg);
		return true;
	}
	if (msg.tag == MSG_SET_DEFAULT_PAGE || msg.tag == MSG_SET_SPEED) {
		if (msg.tag == MSG_SET_DEFAULT_PAGE) m->cfg.default_page = msg.i;
		else {
			m->cfg.speed_mode = msg.i;
			tm_worker_apply_settings(&m->cfg);
		}
		tm_settings_save(&m->cfg);
		return true;
	}
	for (size_t i = 0; i < 10; i++) {
		if (k_bool_cfg [i].tag != ( TmMsgTag ) msg.tag) continue;
		*( bool * ) (( uint8_t * ) &m->cfg + k_bool_cfg [i].off) = msg.b;
		if (msg.tag == MSG_SET_TOPMOST) tm_app_apply_topmost(msg.b);
		if (k_bool_cfg [i].notify_worker) tm_worker_apply_settings(&m->cfg);
		tm_settings_save(&m->cfg);
		return true;
	}
	return false;
}

static void toggle_user_expand(TmModel *m, int user_idx) {
	if (!m->snap || user_idx < 0 || user_idx >= m->snap->nuser) return;
	uint32_t sid = m->snap->users [user_idx].session_id;
	for (int i = 0; i < m->nexp_users; i++) {
		if (m->expanded_users [i] == sid) {
			m->expanded_users [i] = m->expanded_users [--m->nexp_users];
			tm_app_rebuild_views(m);
			return;
		}
	}
	if (m->nexp_users < TM_MAX_USERS) m->expanded_users [m->nexp_users++] = sid;
	tm_app_rebuild_views(m);
}

static void handle_svc_msg(TmModel *m, TmMsgTag tag) {
	if (m->tbl_svc.sel < 0 || m->tbl_svc.sel >= m->nsvc_rows) return;
	TmServiceInfo const *sv  = &m->snap->services [m->svc_idx [m->tbl_svc.sel]];
	int                  act = tag == MSG_SVC_START ? 0 : tag == MSG_SVC_STOP ? 1 : 2;
	if (tm_extra_control_service(sv->name, act)) tm_worker_request_now();
	else tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Access denied controlling service (requires Administrator).");
}

static void handle_svc_search(TmModel *m) {
	if (m->tbl_svc.sel < 0 || m->tbl_svc.sel >= m->nsvc_rows) return;
	tm_proc_search_online(m->snap->services [m->svc_idx [m->tbl_svc.sel]].name);
}

static void handle_hist_action(TmModel *m, int action) {
	if (m->tbl_hist.sel < 0 || m->tbl_hist.sel >= m->nhist_rows) return;
	TmHistoryApp const *h = &m->snap->history [m->hist_idx [m->tbl_hist.sel]];
	if (action == 0) tm_proc_search_online(h->name);
	else tm_proc_show_properties(h->exe_path);
}

static void handle_startup_toggle(TmModel *m, int enable) {
	if (m->tbl_start.sel < 0 || m->tbl_start.sel >= m->nstart_rows) return;
	TmStartupInfo const *s = &m->snap->startups [m->start_idx [m->tbl_start.sel]];
	if (tm_extra_set_startup(s, enable != 0)) tm_worker_request_now();
	else tm_app_set_banner(m, XTK_INFOBAR_WARNING, "Administrator privileges required to modify HKLM startup.");
}

static void handle_startup_action(TmModel *m, int action) {
	if (m->tbl_start.sel < 0 || m->tbl_start.sel >= m->nstart_rows) return;
	TmStartupInfo const *s = &m->snap->startups [m->start_idx [m->tbl_start.sel]];
	if (action == 0 && tm_proc_open_location(s->exe_path)) tm_app_maybe_minimize(m);
	else if (action == 1) tm_proc_search_online(s->name);
	else if (action == 2) tm_proc_show_properties(s->exe_path);
}

static void handle_view_msg(TmModel *m, TmMsgTag tag) {
	if (tag == MSG_GROUP_TYPE) m->group_by_type = !m->group_by_type;
	else {
		m->nexpanded  = 0;
		m->expand_all = tag == MSG_EXPAND_ALL;
	}
	tm_app_rebuild_views(m);
}

static void handle_toggle_group_msg(TmModel *m, int proc_idx) {
	if (!m->snap || proc_idx < 0 || proc_idx >= m->snap->nproc) return;
	for (int i = 0; i < m->nproc_rows; i++) {
		TmProcRow const *r = &m->proc_rows [i];
		if (!r->is_group || r->is_section || r->proc_idx != proc_idx) continue;
		toggle_group_key(m, r->key);
		break;
	}
	tm_app_rebuild_views(m);
}

static void handle_tree_expand_msg(TmModel *m, int flat) {
	if (!m->snap || flat < 0) return;
	if (m->page == PAGE_PROCESSES
	    && flat < m->nproc_rows
	    && m->proc_rows [flat].is_group
	    && !m->proc_rows [flat].is_section)
	{
		toggle_group_key(m, m->proc_rows [flat].key);
		tm_app_rebuild_views(m);
	}
	else if (m->page == PAGE_USERS && flat < m->nuser_rows && m->user_rows [flat].is_user) {
		toggle_user_expand(m, m->user_rows [flat].user_idx);
	}
}

static void handle_extra_actions(TmModel *m, XtkMsg msg) {
	switch (msg.tag) {
	case MSG_TOGGLE_GROUP   : handle_toggle_group_msg(m, msg.i); return;
	case MSG_USER_EXPAND    : toggle_user_expand(m, msg.i); return;
	case MSG_TREE_EXPAND    : handle_tree_expand_msg(m, msg.i); return;
	case MSG_HIST_CLEAR     : tm_worker_clear_history(); return;
	case MSG_STARTUP_TOGGLE : handle_startup_toggle(m, msg.i); return;
	case MSG_STARTUP_ACTION : handle_startup_action(m, msg.i); return;
	case MSG_GROUP_TYPE     :
	case MSG_EXPAND_ALL     :
	case MSG_COLLAPSE_ALL   : handle_view_msg(m, ( TmMsgTag ) msg.tag); return;
	case MSG_SVC_SEARCH     : handle_svc_search(m); return;
	case MSG_HIST_ACTION    : handle_hist_action(m, msg.i); return;
	case MSG_SVC_START      :
	case MSG_SVC_STOP       :
	case MSG_SVC_RESTART    : handle_svc_msg(m, ( TmMsgTag ) msg.tag); return;
	case MSG_SVC_OPEN_MSC   : ShellExecuteW(NULL, L"open", L"services.msc", NULL, NULL, SW_SHOWNORMAL); return;
	case MSG_USER_MANAGE : ShellExecuteW(NULL, L"open", L"ms-settings:otherusers", NULL, NULL, SW_SHOWNORMAL); return;
	default              : return;
	}
}

static bool handle_shell_nav_search(TmModel *m, XtkMsg msg) {
	if (msg.tag == MSG_TICK) {
		m->snap = tm_worker_acquire_latest();
		tm_app_rebuild_views(m);
		if (g_app) flux_gfx_trim(flux_app_gfx(g_app), 0);
		if (g_app) tm_devdesk_apply(flux_app_hwnd(g_app));
		tray_refresh(m->snap);
		return true;
	}
	if (msg.tag == MSG_NAV) {
		m->prev_page = m->page;
		m->page      = msg.i == XTK_NAV_SETTINGS ? PAGE_SETTINGS : ( TmPageId ) msg.i;
		return true;
	}
	if (msg.tag == MSG_SEARCH_TEXT) {
		snprintf(m->search, sizeof(m->search), "%s", msg.ptr ? ( char const * ) msg.ptr : "");
		tm_app_rebuild_views(m);
		return true;
	}
	return false;
}

static bool handle_run_dlg_msg(TmModel *m, XtkMsg msg) {
	if (msg.tag == MSG_RUN_OPEN) {
		m->run_dlg_open = true;
		return true;
	}
	if (msg.tag == MSG_RUN_TEXT) {
		snprintf(m->run_cmd, sizeof(m->run_cmd), "%s", msg.ptr ? ( char const * ) msg.ptr : "");
		return true;
	}
	if (msg.tag != MSG_RUN_DIALOG) return false;
	m->run_dlg_open = false;
	if (msg.i == XTK_DIALOG_PRIMARY && !tm_proc_run_new(m->run_cmd))
		tm_app_set_banner(m, XTK_INFOBAR_ERROR, "Windows cannot find the specified program.");
	return true;
}

static bool handle_shell_msg(TmModel *m, XtkMsg msg) {
	if (handle_shell_nav_search(m, msg) || handle_run_dlg_msg(m, msg)) return true;
	switch (msg.tag) {
	case MSG_PERF_DEV      : m->perf_sel = msg.i; return true;
	case MSG_PERF_CPU_MODE : m->cpu_logical_view = msg.i != 0; return true;
	case MSG_INFOBAR_CLOSE : m->banner_open = false; return true;
	case MSG_TRAY_ACTIVATE :
		if (g_app) ShowWindow(flux_app_hwnd(g_app), SW_RESTORE);
		return true;
	case MSG_TRAY_CMD : handle_tray_cmd(m, msg.i); return true;
	default           : return false;
	}
}

static void tm_update(void *model, XtkMsg msg) {
	TmModel *m = model;
	if (tm_table_handle_msg(m, ( TmMsgTag ) msg.tag, msg)) return;
	tm_table_menu_target(m, msg);
	if (tm_actions_handle(m, msg)) return;
	if (handle_shell_msg(m, msg)) return;
	if (handle_proc_actions(m, msg)) return;
	if (handle_settings_msg(m, msg)) return;
	handle_extra_actions(m, msg);
}

typedef XtkEl *(*TmPageBuildFn)(XtkUi *ui, TmModel *m);

static XtkEl  *render_page(XtkUi *ui, TmModel *m) {
	static TmPageBuildFn const k_pages [PAGE_COUNT] = {
	  [PAGE_PROCESSES]   = tm_page_processes,
	  [PAGE_PERFORMANCE] = tm_page_performance,
	  [PAGE_HISTORY]     = tm_page_history,
	  [PAGE_STARTUP]     = tm_page_startup,
	  [PAGE_USERS]       = tm_page_users,
	  [PAGE_DETAILS]     = tm_page_details,
	  [PAGE_SERVICES]    = tm_page_services,
	  [PAGE_SETTINGS]    = tm_page_settings,
	};
	TmPageBuildFn fn = ( unsigned ) m->page < PAGE_COUNT ? k_pages [m->page] : tm_page_processes;
	return fn(ui, m);
}

static XtkEl *build_dialogs(XtkUi *ui, TmModel *m, XtkEl **out_eco) {
	XtkEl *run_dlg = xtk_dialog(
	  ui, "Create new task",
	  (XtkDialogDesc) {
		.open           = m->run_dlg_open,
		.primary        = "OK",
		.close          = "Cancel",
		.default_button = XTK_DIALOG_BUTTON_PRIMARY,
		.result         = xtk_msg(MSG_RUN_DIALOG),
	  },
	  xtk_kids(xtk_column(
		ui, (XtkStackDesc) {.gap = 10.0f, .align = XENT_FLEX_ALIGN_STRETCH},
		xtk_kids(
		  xtk_text(
			ui, "Type the name of a program, folder, document, or Internet resource.", (XtkTextDesc) {.size = 13.0f}
		  ),
		  xtk_textbox(ui, "cmd.exe", (XtkTextBoxDesc) {.content = m->run_cmd, .change = xtk_msg(MSG_RUN_TEXT)})
		)
	  ))
	);
	*out_eco = xtk_dialog(
	  ui, "Efficiency mode",
	  (XtkDialogDesc) {
		.open           = m->eco_dlg_open,
		.primary        = "Turn on Efficiency mode",
		.close          = "Cancel",
		.default_button = XTK_DIALOG_BUTTON_PRIMARY,
		.result         = xtk_msg(MSG_ECO_DIALOG),
	  },
	  xtk_kids(xtk_text(
		ui,
		xtk_fmt(
		  ui, "Efficiency mode will lower process priority for \"%s\" to improve energy efficiency.", m->eco_target_name
		),
		(XtkTextDesc) {.size = 13.0f}
	  ))
	);
	return run_dlg;
}

static XtkEl *tm_view(XtkUi *ui, void *model) {
	TmModel *m      = model;
	XtkEl   *search = xtk_sized(
	  xtk_suggest(
		ui, "Type a name, publisher, or PID to search",
		(XtkAutoSuggestDesc) {
		  .content    = m->search,
		  .query_icon = "Search",
		  .on_text    = xtk_msg(MSG_SEARCH_TEXT),
		  .query      = xtk_msg(MSG_SEARCH_TEXT)}
	  ),
	  380.0f, NAN
	);
	XtkEl *tb = xtk_titlebar_slots(
	  ui, "Task Manager", (XtkTitleBarDesc) {.icon_image = tm_cache_app_icon(), .integrate_window = true}, NULL, search,
	  NULL
	);
	XtkNavTransitionKind tr   = xtk_nav_transition(( int ) m->prev_page, ( int ) m->page, XTK_NAV_PANE_AUTO);
	XtkEl               *page = xtk_keyed(ui, xtk_fmt(ui, "tm-page-%d", ( int ) m->page), render_page(ui, m));
	XtkEl               *frm
	  = xtk_grow(xtk_frame(ui, (XtkFrameDesc) {.transition = tr, .page_key = ( int ) m->page + 1}, page), 1.0f);
	XtkEl *ban
	  = m->banner_open
	    ? xtk_margin(
			xtk_infobar(
			  ui, "Task Manager", m->banner,
			  (XtkInfoBarDesc) {.severity = m->banner_sev, .closable = true, .close = xtk_msg(MSG_INFOBAR_CLOSE)}
			),
			(XentInsets) {16.0f, 8.0f, 16.0f, 0.0f}
		  )
	    : NULL;
	XtkEl *nav = xtk_grow(
	  xtk_nav(
		ui,
		(XtkNavDesc) {
		  .items            = k_nav_items,
		  .nitem            = 7,
		  .sel              = m->page == PAGE_SETTINGS ? XTK_NAV_SETTINGS : ( int ) m->page,
		  .pane_mode        = XTK_NAV_PANE_AUTO,
		  .window_title_bar = XTK_NAV_TITLE_BAR_NONE,
		  .back_button      = XTK_NAV_BACK_COLLAPSED,
		  .hide_header      = true,
		  .hide_settings    = false,
		  .select           = xtk_msg(MSG_NAV)},
		xtk_kids(xtk_grow(
		  xtk_column(ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_STRETCH, .fill = true}, xtk_kids(ban, frm)), 1.0f
		))
	  ),
	  1.0f
	);
	XtkEl *eco_dlg = NULL;
	XtkEl *run_dlg = build_dialogs(ui, m, &eco_dlg);
	XtkEl *more [2];
	tm_actions_dialogs(ui, m, more);
	return xtk_grow(
	  xtk_column(
		ui, (XtkStackDesc) {.align = XENT_FLEX_ALIGN_STRETCH, .fill = true},
		xtk_kids(tb, nav, run_dlg, eco_dlg, more [0], more [1])
	  ),
	  1.0f
	);
}

static void update_win_dips(void) {
	if (!g_app) return;
	FluxWindow *win   = flux_app_window(g_app);
	FluxSize    px    = flux_window_size(win);
	FluxDpi     dpi   = flux_window_dpi(win);
	float       scale = dpi.dpi_x > 0.0f ? dpi.dpi_x / FLUX_DPI_BASE : 1.0f;
	g_model.win_w     = px.w / scale;
	g_model.win_h     = px.h / scale;
}

static void on_win_resize(void *ctx, int width, int height) {
	( void ) ctx;
	( void ) width;
	( void ) height;
	update_win_dips();
	if (g_app && g_model.cfg.hide_when_min && IsIconic(flux_app_hwnd(g_app))) ShowWindow(flux_app_hwnd(g_app), SW_HIDE);
	if (g_app) flux_app_post(g_app, xtk_msg(MSG_WIN_RESIZE));
}

static HICON make_cpu_icon(int pct) {
	enum
	{
		S = 16,
	};

	BITMAPV5HEADER bh = {
	  .bV5Size        = sizeof(bh),
	  .bV5Width       = S,
	  .bV5Height      = -S,
	  .bV5Planes      = 1,
	  .bV5BitCount    = 32,
	  .bV5Compression = BI_RGB};
	void   *bits  = NULL;
	HBITMAP color = CreateDIBSection(NULL, ( BITMAPINFO * ) &bh, DIB_RGB_COLORS, &bits, NULL, 0);
	if (!color) return NULL;
	uint32_t *px   = bits;
	int       fill = (pct * 14 + 50) / 100;
	for (int y = 0; y < S; y++) {
		for (int x = 0; x < S; x++) {
			bool edge      = x == 0 || y == 0 || x == S - 1 || y == S - 1;
			px [y * S + x] = edge ? 0xff4cc355u : (y >= S - 1 - fill ? 0xff4cc355u : 0xc0101010u);
		}
	}
	HBITMAP  mask = CreateBitmap(S, S, 1, 1, NULL);
	ICONINFO ii   = {TRUE, 0, 0, mask, color};
	HICON    ic   = CreateIconIndirect(&ii);
	DeleteObject(mask);
	DeleteObject(color);
	return ic;
}

static void on_tray_activate(void *ctx);

static void set_window_icons(HWND hwnd) {
	HINSTANCE inst = GetModuleHandleW(NULL);
	HANDLE    big
	  = LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
	HANDLE small = LoadImageW(
	  inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0
	);
	if (big) SendMessageW(hwnd, WM_SETICON, ICON_BIG, ( LPARAM ) big);
	if (small) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, ( LPARAM ) small);
}

static void on_tray_command(void *ctx, uint32_t command) {
	( void ) ctx;
	if (g_app) flux_app_post(g_app, xtk_msg_i(MSG_TRAY_CMD, ( int32_t ) command));
}

static void tray_refresh(TmSnapshot const *s) {
	if (!g_tray || !s) return;
	int pct = ( int ) (s->total_cpu + 0.5);
	if (pct == g_tray_pct) return;
	g_tray_pct = pct;
	wchar_t tip [128];
	_snwprintf(
	  tip, 128, L"Task Manager\nCPU: %d%%  Memory: %.0f%%\nDisk: %.0f%%  Network: %.0f%%", pct, s->total_mem,
	  s->total_disk, s->total_net
	);
	tip [127]  = 0;
	HICON icon = make_cpu_icon(pct);
	flux_tray_update(
	  g_tray,
	  &(FluxTrayDesc) {
		.icon = icon, .tooltip = tip, .menu = g_tray_menu, .activate = on_tray_activate, .command = on_tray_command}
	);
	if (icon) DestroyIcon(icon);
}

static void handle_tray_cmd(TmModel *m, int cmd) {
	HWND hwnd = g_app ? flux_app_hwnd(g_app) : NULL;
	if (!hwnd) return;
	if (cmd == TRAY_RESTORE) {
		ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
		SetForegroundWindow(hwnd);
	}
	else if (cmd == TRAY_CLOSE) PostMessageW(hwnd, WM_CLOSE, 0, 0);
	else if (cmd == TRAY_TOPMOST) {
		m->cfg.always_on_top = !m->cfg.always_on_top;
		tm_app_apply_topmost(m->cfg.always_on_top);
		tm_settings_save(&m->cfg);
	}
}

static void on_tray_activate(void *ctx) {
	( void ) ctx;
	if (!g_app) return;
	ShowWindow(flux_app_hwnd(g_app), SW_SHOW);
	flux_app_post(g_app, xtk_msg(MSG_TRAY_ACTIVATE));
}

static void on_app_start(FluxApp *app, void *user) {
	( void ) user;
	g_app = app;
	update_win_dips();
	flux_window_addresizeobs(flux_app_window(app), on_win_resize, NULL);
	tm_app_apply_theme(g_model.cfg.theme_mode);
	g_tray_menu = CreatePopupMenu();
	AppendMenuW(g_tray_menu, MF_STRING, TRAY_RESTORE, L"&Restore");
	AppendMenuW(g_tray_menu, MF_STRING, TRAY_CLOSE, L"&Close");
	AppendMenuW(g_tray_menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(g_tray_menu, MF_STRING, TRAY_TOPMOST, L"&Always on top");
	tm_app_apply_topmost(g_model.cfg.always_on_top);
	set_window_icons(flux_app_hwnd(app));
	HICON icon = make_cpu_icon(0);
	flux_tray_create(
	  flux_app_window(app),
	  &(FluxTrayDesc) {
		.icon     = icon,
		.tooltip  = L"Task Manager",
		.menu     = g_tray_menu,
		.activate = on_tray_activate,
		.command  = on_tray_command},
	  &g_tray
	);
	if (icon) DestroyIcon(icon);
	tm_worker_start(app, &g_model.cfg);
}

static void on_app_stop(FluxApp *app, void *user) {
	( void ) app;
	( void ) user;
	tm_worker_stop();
	g_tray = NULL;
	if (g_tray_menu) DestroyMenu(g_tray_menu);
	g_tray_menu = NULL;
	g_app       = NULL;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmdLine, int showCmd) {
	( void ) hInst;
	( void ) hPrev;
	( void ) cmdLine;
	( void ) showCmd;

	flux_controls_use(&flux_ctrl_container);
	flux_controls_use(&flux_ctrl_text);
	flux_controls_use(&flux_ctrl_button);
	flux_controls_use(&flux_ctrl_checkbox);
	flux_controls_use(&flux_ctrl_appbarbutton);
	flux_controls_use(&flux_ctrl_commandbar);
	flux_controls_use(&flux_ctrl_image);
	flux_controls_use(&flux_ctrl_fonticon);
	flux_controls_use(&flux_ctrl_expander);
	flux_controls_use(&flux_ctrl_combo);
	flux_controls_use(&flux_ctrl_list);
	flux_controls_use(&flux_ctrl_dialog);
	flux_controls_use(&flux_ctrl_canvas);
	flux_controls_use(&flux_ctrl_tree);
	flux_controls_use(&flux_ctrl_textbox);
	flux_controls_use(&flux_ctrl_suggest);
	flux_controls_use(&flux_ctrl_scroll);
	flux_controls_use(&flux_ctrl_menufly);
	flux_controls_use(&flux_ctrl_nav);
	flux_controls_use(&flux_ctrl_link);
	flux_controls_use(&flux_ctrl_infobar);
	flux_controls_use(&flux_ctrl_frame);
	flux_controls_use(&flux_ctrl_divider);
	flux_controls_use(&flux_ctrl_colheader);
	flux_controls_use(&flux_ctrl_colitem);
	flux_controls_use(&flux_ctrl_card);
	flux_controls_use(&flux_ctrl_avatar);
	flux_controls_use(&flux_ctrl_titlebar);
	tm_settings_load(&g_model.cfg);
	g_model.page
	  = ( TmPageId ) (g_model.cfg.default_page >= 0 && g_model.cfg.default_page < 7 ? g_model.cfg.default_page : 0);
	g_model.is_dark = g_model.cfg.theme_mode == 2 ? true
	                : g_model.cfg.theme_mode == 1 ? false
	                                              : flux_theme_systemdark();

	tm_table_init(&g_model.tbl_proc, tm_proc_cols_def(), 16);
	tm_table_set_order(&g_model.tbl_proc, (int const []) {0, 8, 1, 9, 10, 11, 12, 2, 3, 4, 5, 6, 7, 13, 14, 15});
	g_model.tbl_proc.sort_col  = 3;
	g_model.tbl_proc.sort_desc = true;
	g_model.group_by_type      = true;
	tm_table_init(&g_model.tbl_hist, tm_hist_cols_def(), 4);
	tm_table_init(&g_model.tbl_start, tm_start_cols_def(), 4);
	tm_table_init(&g_model.tbl_users, tm_user_cols_def(), 6);
	tm_table_init(&g_model.tbl_det, tm_det_cols_def(), 8);
	tm_table_init(&g_model.tbl_svc, tm_svc_cols_def(), 5);

	FluxThemeMode init_tm = g_model.cfg.theme_mode == 1 ? FLUX_THEME_LIGHT
	                      : g_model.cfg.theme_mode == 2 ? FLUX_THEME_DARK
	                                                    : FLUX_THEME_SYSTEM;
	return flux_run(
	  &(FluxAppCfg) {
		.title    = L"Task Manager",
		.width    = 1180,
		.height   = 760,
		.theme    = init_tm,
		.backdrop = FLUX_BACKDROP_MICA,
		.on_start = on_app_start,
		.on_stop  = on_app_stop},
	  &g_model, tm_update, tm_view
	);
}
