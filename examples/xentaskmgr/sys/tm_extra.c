#include "tm_app.h"

#include <windows.h>
#include <shlobj.h>
#include <wtsapi32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void w2u8(wchar_t const *ws, char *out, int cap) {
	if (!out || cap <= 0) return;
	out [0] = '\0';
	if (!ws || !ws [0]) return;
	WideCharToMultiByte(CP_UTF8, 0, ws, -1, out, cap, NULL, NULL);
}

static void u82w(char const *s, wchar_t *out, int cap) {
	if (!out || cap <= 0) return;
	out [0] = L'\0';
	if (!s || !s [0]) return;
	MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
}

static char const *svc_state_text(DWORD st) {
	switch (st) {
	case SERVICE_RUNNING       : return "Running";
	case SERVICE_STOPPED       : return "Stopped";
	case SERVICE_PAUSED        : return "Paused";
	case SERVICE_START_PENDING : return "Starting";
	case SERVICE_STOP_PENDING  : return "Stopping";
	default                    : return "Stopped";
	}
}

static void svchost_group(wchar_t const *cmd, char *out, int cap) {
	wchar_t const *k = cmd ? wcsstr(cmd, L" -k ") : NULL;
	if (!k) return;
	k += 4;
	while (*k == L' ') k++;
	int n = 0;
	while (k [n] && k [n] != L' ' && n < 127) n++;
	wchar_t grp [128];
	wcsncpy(grp, k, ( size_t ) n);
	grp [n] = L'\0';
	w2u8(grp, out, cap);
}

typedef struct SvcGroup {
	wchar_t name [96];
	char    group [64];
} SvcGroup;

static SvcGroup g_svc_groups [TM_MAX_SERVICES];
static int      g_nsvc_groups;

static void     read_service_group(SC_HANDLE scm, wchar_t const *svc_name, char *out, int cap) {
	SC_HANDLE s = OpenServiceW(scm, svc_name, SERVICE_QUERY_CONFIG);
	if (!s) return;
	DWORD needed = 0;
	QueryServiceConfigW(s, NULL, 0, &needed);
	QUERY_SERVICE_CONFIGW *cfg = needed > 0 && needed <= 8192 ? malloc(needed) : NULL;
	if (cfg && QueryServiceConfigW(s, cfg, needed, &needed)) svchost_group(cfg->lpBinaryPathName, out, cap);
	free(cfg);
	CloseServiceHandle(s);
}

static void query_service_group(SC_HANDLE scm, wchar_t const *svc_name, char *out, int cap) {
	for (int i = 0; i < g_nsvc_groups; i++) {
		if (_wcsicmp(g_svc_groups [i].name, svc_name) != 0) continue;
		snprintf(out, ( size_t ) cap, "%s", g_svc_groups [i].group);
		return;
	}
	read_service_group(scm, svc_name, out, cap);
	if (g_nsvc_groups >= TM_MAX_SERVICES) return;
	SvcGroup *g = &g_svc_groups [g_nsvc_groups++];
	wcsncpy(g->name, svc_name, 95);
	snprintf(g->group, sizeof(g->group), "%s", out);
}

static void fill_service_entry(SC_HANDLE scm, ENUM_SERVICE_STATUS_PROCESSW const *src, TmServiceInfo *si) {
	memset(si, 0, sizeof(*si));
	w2u8(src->lpServiceName, si->name, sizeof(si->name));
	w2u8(src->lpDisplayName, si->desc, sizeof(si->desc));
	si->pid     = src->ServiceStatusProcess.dwProcessId;
	si->running = (src->ServiceStatusProcess.dwCurrentState == SERVICE_RUNNING);
	snprintf(si->status, sizeof(si->status), "%s", svc_state_text(src->ServiceStatusProcess.dwCurrentState));
	query_service_group(scm, src->lpServiceName, si->group, sizeof(si->group));
}

static uint8_t *enum_services(SC_HANDLE scm, DWORD *cnt) {
	DWORD bytes = 0, resume = 0;
	EnumServicesStatusExW(
	  scm, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_STATE_ALL, NULL, 0, &bytes, cnt, &resume, NULL
	);
	uint8_t *buf = bytes ? malloc(bytes) : NULL;
	if (buf
	    && !EnumServicesStatusExW(
		  scm, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_STATE_ALL, buf, bytes, &bytes, cnt, &resume, NULL
		))
	{
		free(buf);
		buf = NULL;
	}
	return buf;
}

static void sample_services(TmSnapshot *out) {
	if (!out->services) return;
	SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_ENUMERATE_SERVICE);
	if (!scm) return;
	DWORD    cnt = 0;
	uint8_t *buf = enum_services(scm, &cnt);
	if (buf) {
		ENUM_SERVICE_STATUS_PROCESSW const *arr = ( ENUM_SERVICE_STATUS_PROCESSW const * ) buf;
		int                                 n   = ( int ) cnt > TM_MAX_SERVICES ? TM_MAX_SERVICES : ( int ) cnt;
		for (int i = 0; i < n; i++) fill_service_entry(scm, &arr [i], &out->services [i]);
		out->nservice = n;
	}
	free(buf);
	CloseServiceHandle(scm);
}

enum
{
	STARTUP_HKCU_RUN,
	STARTUP_HKLM_RUN,
	STARTUP_HKLM_RUN32,
	STARTUP_USER_FOLDER,
	STARTUP_COMMON_FOLDER,
};

static HKEY startup_root(uint8_t source) {
	return source == STARTUP_HKCU_RUN || source == STARTUP_USER_FOLDER ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE;
}

static wchar_t const *startup_approved_key(uint8_t source) {
	switch (source) {
	case STARTUP_HKLM_RUN32  : return L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run32";
	case STARTUP_USER_FOLDER :
	case STARTUP_COMMON_FOLDER :
		return L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\StartupFolder";
	default : return L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
	}
}

static bool query_startup_approved(uint8_t source, wchar_t const *val_name) {
	HKEY hk = NULL;
	if (RegOpenKeyExW(startup_root(source), startup_approved_key(source), 0, KEY_READ, &hk) != ERROR_SUCCESS)
		return true;
	uint8_t data [16] = {0};
	DWORD   sz        = sizeof(data);
	bool    enabled   = true;
	if (RegQueryValueExW(hk, val_name, NULL, NULL, data, &sz) == ERROR_SUCCESS && sz >= 1)
		enabled = (data [0] & 1u) == 0u;
	RegCloseKey(hk);
	return enabled;
}

static void expand_exe_path(char const *raw, char *out, int cap) {
	if (!raw || !raw [0]) {
		out [0] = '\0';
		return;
	}
	wchar_t wr [260] = {0}, we [260] = {0};
	MultiByteToWideChar(CP_UTF8, 0, raw, -1, wr, 260);
	DWORD n = ExpandEnvironmentStringsW(wr, we, 260);
	w2u8((n > 0 && n <= 260) ? we : wr, out, cap);
}

static bool file_exists(char const *path) {
	wchar_t w [260];
	MultiByteToWideChar(CP_UTF8, 0, path, -1, w, 260);
	DWORD a = GetFileAttributesW(w);
	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void unquoted_exe(char const *cmd, char *out, int cap) {
	char raw [260];
	int  total = ( int ) strlen(cmd) < ( int ) sizeof(raw) - 1 ? ( int ) strlen(cmd) : ( int ) sizeof(raw) - 1;
	out [0]    = '\0';
	for (int len = 1; len <= total; len++) {
		if (len < total && cmd [len] != ' ') continue;
		memcpy(raw, cmd, ( size_t ) len);
		raw [len] = '\0';
		expand_exe_path(raw, out, cap);
		if (file_exists(out)) return;
	}
	char const *sp  = strchr(cmd, ' ');
	int         len = sp && sp - cmd < total ? ( int ) (sp - cmd) : total;
	memcpy(raw, cmd, ( size_t ) len);
	raw [len] = '\0';
	expand_exe_path(raw, out, cap);
}

static void extract_exe_from_cmd(char const *cmd, char *out, int cap) {
	if (!cmd || !cmd [0]) {
		out [0] = '\0';
		return;
	}
	char raw [260];
	if (cmd [0] == '"') {
		char const *end = strchr(cmd + 1, '"');
		int         len = end ? ( int ) (end - (cmd + 1)) : ( int ) strlen(cmd + 1);
		if (len >= ( int ) sizeof(raw)) len = ( int ) sizeof(raw) - 1;
		memcpy(raw, cmd + 1, ( size_t ) len);
		raw [len] = '\0';
		expand_exe_path(raw, out, cap);
		return;
	}
	unquoted_exe(cmd, out, cap);
}

static void file_title(char const *path, char *out, int cap) {
	char const *slash = strrchr(path, '\\');
	char const *base  = slash ? slash + 1 : path;
	size_t      n     = strlen(base);
	if (n > 4 && !_stricmp(base + n - 4, ".lnk")) n -= 4;
	snprintf(out, ( size_t ) cap, "%.*s", ( int ) n, base);
}

static void finish_startup_entry(TmStartupInfo *s) {
	tm_cache_query_file(s->exe_path, s->name, sizeof(s->name), s->publisher, sizeof(s->publisher));
	if (!s->name [0] && file_exists(s->exe_path)) file_title(s->exe_path, s->name, sizeof(s->name));
	if (!s->name [0]) snprintf(s->name, sizeof(s->name), "%s", s->value_name);
	snprintf(s->impact, sizeof(s->impact), s->enabled ? "Not measured" : "None");
}

static void enum_startup_folder(int csidl, uint8_t source, TmSnapshot *out) {
	wchar_t dir [MAX_PATH], pat [MAX_PATH + 4];
	if (SHGetFolderPathW(NULL, csidl, NULL, SHGFP_TYPE_CURRENT, dir) != S_OK) return;
	swprintf(pat, MAX_PATH + 4, L"%ls\\*", dir);
	WIN32_FIND_DATAW fd;
	HANDLE           h = FindFirstFileW(pat, &fd);
	if (h == INVALID_HANDLE_VALUE) return;
	do {
		if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) continue;
		if (out->nstartup >= TM_MAX_STARTUPS) break;
		TmStartupInfo *s = &out->startups [out->nstartup++];
		memset(s, 0, sizeof(*s));
		wchar_t full [MAX_PATH * 2];
		swprintf(full, MAX_PATH * 2, L"%ls\\%ls", dir, fd.cFileName);
		w2u8(fd.cFileName, s->value_name, sizeof(s->value_name));
		w2u8(full, s->command, sizeof(s->command));
		w2u8(full, s->exe_path, sizeof(s->exe_path));
		s->source  = source;
		s->enabled = query_startup_approved(source, fd.cFileName);
		finish_startup_entry(s);
	}
	while (FindNextFileW(h, &fd));
	FindClose(h);
}

static void enum_run_key(uint8_t source, TmSnapshot *out) {
	HKEY           hk  = NULL;
	wchar_t const *sub = source == STARTUP_HKLM_RUN32
	                     ? L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run"
	                     : L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
	if (RegOpenKeyExW(startup_root(source), sub, 0, KEY_READ, &hk) != ERROR_SUCCESS) return;
	for (DWORD idx = 0; out->nstartup < TM_MAX_STARTUPS; idx++) {
		wchar_t vname [96] = {0}, val [260] = {0};
		DWORD   vn = 96, vs = sizeof(val), tp = 0;
		if (RegEnumValueW(hk, idx, vname, &vn, NULL, &tp, ( LPBYTE ) val, &vs) != ERROR_SUCCESS) break;
		if (tp != REG_SZ && tp != REG_EXPAND_SZ) continue;
		TmStartupInfo *s = &out->startups [out->nstartup++];
		memset(s, 0, sizeof(*s));
		w2u8(vname, s->value_name, sizeof(s->value_name));
		w2u8(val, s->command, sizeof(s->command));
		s->source  = source;
		s->enabled = query_startup_approved(source, vname);
		extract_exe_from_cmd(s->command, s->exe_path, sizeof(s->exe_path));
		finish_startup_entry(s);
	}
	RegCloseKey(hk);
}

static void sample_startups(TmSnapshot *out) {
	if (!out->startups) return;
	out->nstartup = 0;
	enum_run_key(STARTUP_HKCU_RUN, out);
	enum_run_key(STARTUP_HKLM_RUN, out);
	enum_run_key(STARTUP_HKLM_RUN32, out);
	enum_startup_folder(CSIDL_STARTUP, STARTUP_USER_FOLDER, out);
	enum_startup_folder(CSIDL_COMMON_STARTUP, STARTUP_COMMON_FOLDER, out);
	tm_pkg_startups(out);
	tm_startup_impacts(out);
	HKEY hk = NULL;
	if (RegOpenKeyExW(
		  HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Power", 0, KEY_READ, &hk
		)
	    == ERROR_SUCCESS)
	{
		DWORD post_ms = 0, sz = sizeof(post_ms);
		if (RegQueryValueExW(hk, L"FwPOSTTime", NULL, NULL, ( LPBYTE ) &post_ms, &sz) == ERROR_SUCCESS)
			out->bios_sec = ( double ) post_ms / 1000.0;
		RegCloseKey(hk);
	}
}

static void tally_user_procs(TmSnapshot const *out, TmUserInfo *u) {
	for (int p = 0; p < out->nproc; p++) {
		if (out->procs [p].session_id != u->session_id) continue;
		u->proc_count++;
		u->cpu_pct   += out->procs [p].cpu_pct;
		u->mem_ws    += out->procs [p].mem_pws;
		u->disk_mb_s += out->procs [p].disk_mb_s;
		u->net_mbps  += out->procs [p].net_mbps;
	}
}

static bool sample_one_user(WTS_SESSION_INFOW const *sess, TmSnapshot const *out, TmUserInfo *u) {
	wchar_t *uname = NULL;
	DWORD    ub    = 0;
	bool     ok    = WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, sess->SessionId, WTSUserName, &uname, &ub)
	              && uname
	              && uname [0];
	if (!ok) {
		if (uname) WTSFreeMemory(uname);
		return false;
	}
	memset(u, 0, sizeof(*u));
	u->session_id = sess->SessionId;
	w2u8(uname, u->name, sizeof(u->name));
	snprintf(u->status, sizeof(u->status), sess->State == WTSActive ? "Active" : "Disconnected");
	WTSFreeMemory(uname);
	tally_user_procs(out, u);
	return true;
}

static void sample_users(TmSnapshot *out) {
	PWTS_SESSION_INFOW sess = NULL;
	DWORD              cnt  = 0;
	out->nuser              = 0;
	if (!WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &sess, &cnt) || !sess) return;
	for (DWORD i = 0; i < cnt && out->nuser < TM_MAX_USERS; i++)
		if (sample_one_user(&sess [i], out, &out->users [out->nuser])) out->nuser++;
	WTSFreeMemory(sess);
}

void tm_extra_init(void) { }

enum
{
	SERVICES_REFRESH_MS = 3000,
	STARTUPS_REFRESH_MS = 30000,
};

static struct {
	TmServiceInfo *services;
	int            nservice;
	ULONGLONG      services_at;
	TmStartupInfo *startups;
	int            nstartup;
	double         bios_sec;
	ULONGLONG      startups_at;
	volatile LONG  dirty;
} g_cache;

void        tm_extra_invalidate(void) { InterlockedExchange(&g_cache.dirty, 1); }

static bool cache_stale(ULONGLONG at, ULONGLONG now, ULONGLONG period, bool dirty) {
	return dirty || !at || now - at >= period;
}

static void refresh_services(TmSnapshot *out, ULONGLONG now, bool dirty) {
	if (!out->services) return;
	if (!g_cache.services) g_cache.services = calloc(TM_MAX_SERVICES, sizeof(*g_cache.services));
	if (!g_cache.services) return;
	if (cache_stale(g_cache.services_at, now, SERVICES_REFRESH_MS, dirty)) {
		sample_services(out);
		g_cache.nservice = out->nservice;
		memcpy(g_cache.services, out->services, ( size_t ) out->nservice * sizeof(*out->services));
		g_cache.services_at = now;
		return;
	}
	out->nservice = g_cache.nservice;
	memcpy(out->services, g_cache.services, ( size_t ) g_cache.nservice * sizeof(*out->services));
}

static void refresh_startups(TmSnapshot *out, ULONGLONG now, bool dirty) {
	if (!out->startups) return;
	if (!g_cache.startups) g_cache.startups = calloc(TM_MAX_STARTUPS, sizeof(*g_cache.startups));
	if (!g_cache.startups) return;
	if (cache_stale(g_cache.startups_at, now, STARTUPS_REFRESH_MS, dirty)) {
		sample_startups(out);
		g_cache.nstartup = out->nstartup;
		g_cache.bios_sec = out->bios_sec;
		memcpy(g_cache.startups, out->startups, ( size_t ) out->nstartup * sizeof(*out->startups));
		g_cache.startups_at = now;
		return;
	}
	out->nstartup = g_cache.nstartup;
	out->bios_sec = g_cache.bios_sec;
	memcpy(out->startups, g_cache.startups, ( size_t ) g_cache.nstartup * sizeof(*out->startups));
}

void tm_extra_sample(TmSnapshot *out, bool show_all_history) {
	ULONGLONG now   = GetTickCount64();
	bool      dirty = InterlockedExchange(&g_cache.dirty, 0) != 0;
	refresh_services(out, now, dirty);
	refresh_startups(out, now, dirty);
	sample_users(out);
	tm_apphist_fill(out, show_all_history);
}

bool tm_extra_set_startup(TmStartupInfo const *item, bool enable) {
	if (!item || !item->value_name [0]) return false;
	if (item->source == TM_STARTUP_PACKAGED) {
		bool ok = tm_pkg_set_startup(item->value_name, enable);
		tm_extra_invalidate();
		return ok;
	}
	HKEY    root = startup_root(item->source);
	HKEY    hk   = NULL;
	wchar_t vname [96];
	u82w(item->value_name, vname, 96);
	if (RegCreateKeyExW(root, startup_approved_key(item->source), 0, NULL, 0, KEY_SET_VALUE, NULL, &hk, NULL)
	    != ERROR_SUCCESS)
		return false;
	uint8_t buf [12] = {enable ? 0x02u : 0x03u, 0};
	LSTATUS st       = RegSetValueExW(hk, vname, 0, REG_BINARY, buf, sizeof(buf));
	RegCloseKey(hk);
	tm_extra_invalidate();
	return st == ERROR_SUCCESS;
}

bool tm_extra_control_service(char const *name, int action) {
	if (!name || !name [0]) return false;
	wchar_t wname [96];
	u82w(name, wname, 96);
	SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
	if (!scm) return false;
	DWORD     access = action == 0 ? SERVICE_START : (SERVICE_STOP | SERVICE_START);
	SC_HANDLE svc    = OpenServiceW(scm, wname, access);
	if (!svc) {
		CloseServiceHandle(scm);
		return false;
	}
	SERVICE_STATUS ss = {0};
	bool           ok = false;
	switch (action) {
	case 0 : ok = StartServiceW(svc, 0, NULL) != FALSE; break;
	case 1 : ok = ControlService(svc, SERVICE_CONTROL_STOP, &ss) != FALSE; break;
	default :
		ControlService(svc, SERVICE_CONTROL_STOP, &ss);
		Sleep(150);
		ok = StartServiceW(svc, 0, NULL) != FALSE;
		break;
	}
	CloseServiceHandle(svc);
	CloseServiceHandle(scm);
	tm_extra_invalidate();
	return ok;
}

bool tm_extra_disconnect_session(uint32_t session_id) {
	return WTSDisconnectSession(WTS_CURRENT_SERVER_HANDLE, session_id, FALSE) != FALSE;
}

void tm_extra_clear_history(TmSnapshot *snap) {
	if (!snap) return;
	snap->nhistory = 0;
	tm_apphist_clear();
}
