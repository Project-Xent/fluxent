#include "tm_app.h"

#include <windows.h>
#include <appmodel.h>
#include <dbghelp.h>
#include <psapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <versionhelpers.h>
#include <winternl.h>
#include <wtsapi32.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct PrevProcSample {
	uint32_t pid;
	uint64_t create_time;
	uint64_t cpu_100ns;
	uint64_t io_bytes;
	uint64_t ws;
} PrevProcSample;

static PrevProcSample g_prev [TM_MAX_PROC_ROWS];
static int            g_prev_count;

typedef struct TmMemCountersEx2 {
	DWORD   cb;
	DWORD   PageFaultCount;
	SIZE_T  PeakWorkingSetSize;
	SIZE_T  WorkingSetSize;
	SIZE_T  QuotaPeakPagedPoolUsage;
	SIZE_T  QuotaPagedPoolUsage;
	SIZE_T  QuotaPeakNonPagedPoolUsage;
	SIZE_T  QuotaNonPagedPoolUsage;
	SIZE_T  PagefileUsage;
	SIZE_T  PeakPagefileUsage;
	SIZE_T  PrivateUsage;
	SIZE_T  PrivateWorkingSetSize;
	ULONG64 SharedCommitUsage;
} TmMemCountersEx2;

static uint64_t ft_to_u64(FILETIME ft) {
	ULARGE_INTEGER u = {.LowPart = ft.dwLowDateTime, .HighPart = ft.dwHighDateTime};
	return u.QuadPart;
}

static void w2u8(wchar_t const *ws, char *out, int cap) {
	if (!out || cap <= 0) return;
	out [0] = '\0';
	if (!ws || !ws [0]) return;
	WideCharToMultiByte(CP_UTF8, 0, ws, -1, out, cap, NULL, NULL);
}

static bool find_prev_sample(uint32_t pid, uint64_t create_time, PrevProcSample *out) {
	for (int i = 0; i < g_prev_count; i++) {
		if (g_prev [i].pid == pid && g_prev [i].create_time == create_time) {
			*out = g_prev [i];
			return true;
		}
	}
	return false;
}

static void token_isolation(HANDLE h, HANDLE tok, TmProcInfo *p) {
	DWORD silo = 0, appc = 0, ret = 0;
	GetTokenInformation(tok, TokenIsAppSilo, &silo, sizeof(silo), &ret);
	GetTokenInformation(tok, TokenIsAppContainer, &appc, sizeof(appc), &ret);
	UINT32      plen = 0;
	bool        pkg  = GetPackageFullName(h, &plen, NULL) == ERROR_INSUFFICIENT_BUFFER;
	char const *kind = silo ? "Silo" : !appc ? NULL : pkg ? "UWP" : "AppContainer";
	if (kind) snprintf(p->isolation, sizeof(p->isolation), "%s", kind);
}

static void fill_proc_token_info(HANDLE h, TmProcInfo *p, bool full_account) {
	HANDLE tok = NULL;
	if (!OpenProcessToken(h, TOKEN_QUERY, &tok)) {
		snprintf(p->user, sizeof(p->user), "SYSTEM");
		snprintf(p->uac, sizeof(p->uac), "Not allowed");
		return;
	}
	uint8_t buf [256];
	DWORD   ret = 0;
	if (GetTokenInformation(tok, TokenUser, buf, sizeof(buf), &ret)) {
		TOKEN_USER *tu = ( TOKEN_USER * ) buf;
		tm_cache_sid_name(tu->User.Sid, full_account, p->user, sizeof(p->user));
	}
	token_isolation(h, tok, p);
	DWORD allowed = 0, enabled = 0;
	GetTokenInformation(tok, TokenVirtualizationAllowed, &allowed, sizeof(allowed), &ret);
	GetTokenInformation(tok, TokenVirtualizationEnabled, &enabled, sizeof(enabled), &ret);
	snprintf(p->uac, sizeof(p->uac), !allowed ? "Not allowed" : enabled ? "Enabled" : "Disabled");
	CloseHandle(tok);
}

static void fill_proc_platform_eco(HANDLE h, TmProcInfo *p) {
	USHORT proc_m = 0, nat_m = 0;
	if (IsWow64Process2(h, &proc_m, &nat_m)) {
		p->is_64bit = (proc_m == IMAGE_FILE_MACHINE_UNKNOWN);
		snprintf(p->platform, sizeof(p->platform), p->is_64bit ? "64 bit" : "32 bit");
	}
	else {
		p->is_64bit = true;
		snprintf(p->platform, sizeof(p->platform), "64 bit");
	}
	DWORD                          prio      = GetPriorityClass(h);
	PROCESS_POWER_THROTTLING_STATE pt        = {.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION};
	bool                           throttled = GetProcessInformation(h, ProcessPowerThrottling, &pt, sizeof(pt))
	                                        && (pt.ControlMask & PROCESS_POWER_THROTTLING_EXECUTION_SPEED)
	                                        && (pt.StateMask & PROCESS_POWER_THROTTLING_EXECUTION_SPEED);
	p->eco_mode                              = throttled || (prio == IDLE_PRIORITY_CLASS);
	snprintf(p->status, sizeof(p->status), p->suspended ? "Suspended" : "Running");
}

static BYTE *g_spi;
static ULONG g_spi_cap;
static bool  g_spi_ok;

static bool  spi_grow(ULONG need) {
	ULONG cap = (need > g_spi_cap ? need : g_spi_cap) + (1u << 16);
	BYTE *buf = realloc(g_spi, cap);
	if (!buf) return false;
	g_spi     = buf;
	g_spi_cap = cap;
	return true;
}

static void spi_begin(void) {
	g_spi_ok = false;
	if (IsWindowsServer()) return;
	for (int tries = 0; tries < 4 && !g_spi_ok; tries++) {
		ULONG need = 0;
		g_spi_ok   = g_spi && NtQuerySystemInformation(SystemProcessInformation, g_spi, g_spi_cap, &need) >= 0;
		if (!g_spi_ok && !spi_grow(need)) return;
	}
}

static bool spi_entry_disk(BYTE const *e, uint64_t *bytes) {
	SYSTEM_PROCESS_INFORMATION const *pi  = ( SYSTEM_PROCESS_INFORMATION const * ) e;
	size_t                            ext = sizeof(*pi) + ( size_t ) pi->NumberOfThreads * 0x50;
	size_t end = pi->NextEntryOffset ? pi->NextEntryOffset : g_spi_cap - ( size_t ) (e - g_spi);
	if (ext + 2 * sizeof(uint64_t) > end) return false;
	if (pi->ImageName.Buffer && ( BYTE const * ) pi->ImageName.Buffer < e + ext + 2 * sizeof(uint64_t)) return false;
	uint64_t const *dc = ( uint64_t const * ) (e + ext);
	*bytes             = dc [0] + dc [1];
	return true;
}

static BYTE const *spi_find(uint32_t pid) {
	if (!g_spi_ok) return NULL;
	for (BYTE const *e = g_spi;;) {
		SYSTEM_PROCESS_INFORMATION const *pi = ( SYSTEM_PROCESS_INFORMATION const * ) e;
		if (( uint32_t ) ( uintptr_t ) pi->UniqueProcessId == pid) return e;
		if (!pi->NextEntryOffset) return NULL;
		e += pi->NextEntryOffset;
	}
}

static uint64_t spi_entry_pws(BYTE const *e) {
	uint64_t pws;
	memcpy(&pws, e + 0x08, sizeof(pws));
	return pws;
}

static uint64_t spi_entry_ws(BYTE const *e) {
	SIZE_T ws;
	memcpy(&ws, e + 0x90, sizeof(ws));
	return ws;
}

static void spi_fill_mem(BYTE const *e, TmProcInfo *p) {
	p->mem_pws = spi_entry_pws(e);
	if (!p->mem_ws) p->mem_ws = spi_entry_ws(e);
}

static uint64_t spi_entry_cpu(BYTE const *e) {
	uint64_t user, kernel;
	memcpy(&user, e + 0x28, sizeof(user));
	memcpy(&kernel, e + 0x30, sizeof(kernel));
	return user + kernel;
}

static bool spi_entry_suspended(BYTE const *e) {
	ULONG n;
	memcpy(&n, e + 0x4, sizeof(n));
	for (ULONG i = 0; i < n; i++) {
		ULONG state, reason;
		memcpy(&state, e + 0x100 + 0x50 * i + 0x44, sizeof(state));
		memcpy(&reason, e + 0x100 + 0x50 * i + 0x48, sizeof(reason));
		if (state != 5 || reason != 5) return false;
	}
	return n > 0;
}

static uint64_t spi_entry_create(BYTE const *e) {
	uint64_t t;
	memcpy(&t, e + 0x20, sizeof(t));
	return t;
}

static uint32_t spi_entry_handles(BYTE const *e) {
	uint32_t n;
	memcpy(&n, e + 0x60, sizeof(n));
	return n;
}

static uint32_t proc_handles(HANDLE h, BYTE const *spi) {
	DWORD n = 0;
	if (spi) return spi_entry_handles(spi);
	return GetProcessHandleCount(h, &n) ? n : 0;
}

static uint64_t interval_delta(uint64_t prev, uint64_t cur, uint64_t secs) {
	if (!prev || prev >= cur) return 0;
	return secs ? (cur - prev) / secs : cur - prev;
}

static void compute_proc_rates(TmProcInfo *p, uint64_t cpu_100ns, uint64_t io_bytes) {
	PrevProcSample prev = {0};
	if (!find_prev_sample(p->pid, p->create_time, &prev)) return;
	uint64_t secs = tm_interval_secs();
	p->cpu_delta  = cpu_100ns > prev.cpu_100ns ? cpu_100ns - prev.cpu_100ns : 0;
	p->d_cpu      = interval_delta(prev.cpu_100ns, cpu_100ns, secs);
	p->d_disk     = interval_delta(prev.io_bytes, io_bytes, secs);
	p->ws_delta   = prev.ws ? ( int64_t ) p->mem_ws - ( int64_t ) prev.ws : 0;
}

static void fill_proc_metrics(HANDLE h, TmProcInfo *p, PrevProcSample *next_prev) {
	BYTE const *spi = spi_find(p->pid);
	FILETIME    ct, et, kt, ut;
	uint64_t    cpu_100ns = 0;
	if (spi) cpu_100ns = spi_entry_cpu(spi);
	else if (GetProcessTimes(h, &ct, &et, &kt, &ut)) cpu_100ns = ft_to_u64(kt) + ft_to_u64(ut);
	p->cpu_sec           = ( double ) cpu_100ns / 10000000.0;
	TmMemCountersEx2 pmc = {.cb = sizeof(pmc)};
	if (K32GetProcessMemoryInfo(h, ( PROCESS_MEMORY_COUNTERS * ) &pmc, sizeof(pmc))) {
		p->mem_ws      = pmc.WorkingSetSize;
		p->mem_private = pmc.PrivateUsage;
		p->mem_pws     = pmc.PrivateWorkingSetSize;
	}
	if (spi) spi_fill_mem(spi, p);
	IO_COUNTERS io       = {0};
	uint64_t    io_bytes = 0;
	if (!(spi && spi_entry_disk(spi, &io_bytes)) && GetProcessIoCounters(h, &io))
		io_bytes = io.ReadTransferCount + io.WriteTransferCount;
	p->handles = proc_handles(h, spi);
	compute_proc_rates(p, cpu_100ns, io_bytes);
	next_prev->pid         = p->pid;
	next_prev->create_time = p->create_time;
	next_prev->cpu_100ns   = cpu_100ns;
	next_prev->io_bytes    = io_bytes;
	next_prev->ws          = p->mem_ws;
}

static void fill_proc_spi_only(TmProcInfo *p, PrevProcSample *next_prev) {
	*next_prev      = (PrevProcSample) {.pid = p->pid, .create_time = p->create_time};
	BYTE const *spi = spi_find(p->pid);
	if (!spi) return;
	uint64_t cpu_100ns = spi_entry_cpu(spi), io_bytes = 0;
	spi_entry_disk(spi, &io_bytes);
	spi_fill_mem(spi, p);
	p->handles = spi_entry_handles(spi);
	p->cpu_sec = ( double ) cpu_100ns / 10000000.0;
	compute_proc_rates(p, cpu_100ns, io_bytes);
	next_prev->cpu_100ns = cpu_100ns;
	next_prev->io_bytes  = io_bytes;
	next_prev->ws        = p->mem_ws;
}

typedef struct CmdCache {
	uint32_t pid;
	uint64_t create_time;
	char     text [2048];
} CmdCache;

static CmdCache g_cmd [TM_MAX_PROC_ROWS];

static void     fill_proc_cmdline(HANDLE h, TmProcInfo *p) {
	CmdCache *c = &g_cmd [(p->pid / 4) % TM_MAX_PROC_ROWS];
	if (c->pid != p->pid || c->create_time != p->create_time) {
		static BYTE buf [0x10010];
		ULONG       len = 0;
		c->pid          = p->pid;
		c->create_time  = p->create_time;
		c->text [0]     = '\0';
		if (NT_SUCCESS(NtQueryInformationProcess(h, ( PROCESSINFOCLASS ) 60, buf, sizeof(buf), &len))) {
			UNICODE_STRING const *u  = ( UNICODE_STRING const * ) buf;
			int                   wn = u->Length / 2 < 1023 ? u->Length / 2 : 1023;
			int n = WideCharToMultiByte(CP_UTF8, 0, u->Buffer, wn, c->text, sizeof(c->text) - 1, NULL, NULL);
			c->text [n > 0 ? n : 0] = '\0';
		}
	}
	snprintf(p->cmdline, sizeof(p->cmdline), "%s", c->text);
}

static void fill_proc_image(HANDLE h, TmProcInfo *p) {
	wchar_t wpath [260] = {0};
	DWORD   plen        = 260;
	if (QueryFullProcessImageNameW(h, 0, wpath, &plen)) {
		w2u8(wpath, p->exe_path, sizeof(p->exe_path));
		tm_cache_query_file(p->exe_path, p->disp_name, sizeof(p->disp_name), p->publisher, sizeof(p->publisher));
	}
	p->has_desc = p->disp_name [0] != 0;
	if (!p->disp_name [0]) snprintf(p->disp_name, sizeof(p->disp_name), "%s", p->name);
	wchar_t w [128];
	UINT32  n = 128;
	if (GetApplicationUserModelId(h, &n, w) == ERROR_SUCCESS) w2u8(w, p->aumid, sizeof(p->aumid));
	char pkg_pub [96];
	tm_package_publisher(h, pkg_pub, sizeof(pkg_pub));
	if (pkg_pub [0]) snprintf(p->publisher, sizeof(p->publisher), "%s", pkg_pub);
	tm_appname_find(p->aumid, p->exe_path, p->app_name, sizeof(p->app_name));
	if (p->aumid [0] && !p->app_name [0]) tm_appname_manifest(h, p->aumid, p->app_name, sizeof(p->app_name));
}

static WTS_PROCESS_INFOW *g_wts_procs;
static DWORD              g_wts_count;

static void               wts_begin(void) {
	if (g_wts_procs) WTSFreeMemory(g_wts_procs);
	g_wts_procs = NULL;
	g_wts_count = 0;
	if (!WTSEnumerateProcessesW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &g_wts_procs, &g_wts_count)) g_wts_procs = NULL;
}

static uint32_t session_of(uint32_t pid) {
	for (DWORD i = 0; g_wts_procs && i < g_wts_count; i++)
		if (g_wts_procs [i].ProcessId == pid) return g_wts_procs [i].SessionId;
	DWORD sid = 0;
	ProcessIdToSessionId(pid, &sid);
	return sid;
}

static void sample_one_proc(PROCESSENTRY32W const *pe, bool full_account, TmProcInfo *p, PrevProcSample *next_prev) {
	memset(p, 0, sizeof(*p));
	p->pid        = pe->th32ProcessID;
	p->parent_pid = pe->th32ParentProcessID;
	p->threads    = pe->cntThreads;
	w2u8(pe->szExeFile, p->name, sizeof(p->name));
	p->session_id   = session_of(p->pid);
	p->has_window   = tm_cache_pid_window(p->pid, p->win_title, sizeof(p->win_title));
	p->has_visible  = tm_cache_pid_visible(p->pid);
	BYTE const *spi = spi_find(p->pid);
	if (spi) p->create_time = spi_entry_create(spi);
	if (spi) p->suspended = spi_entry_suspended(spi);
	snprintf(p->disp_name, sizeof(p->disp_name), "%s", p->name);
	snprintf(p->platform, sizeof(p->platform), "64 bit");
	snprintf(p->status, sizeof(p->status), "Running");
	snprintf(p->user, sizeof(p->user), "SYSTEM");
	snprintf(p->uac, sizeof(p->uac), "Not allowed");
	if (p->pid == 0 || p->pid == 4) {
		snprintf(p->disp_name, sizeof(p->disp_name), p->pid == 0 ? "System Idle Process" : "System");
		p->platform [0] = p->uac [0] = '\0';
		fill_proc_spi_only(p, next_prev);
		return;
	}
	HANDLE h       = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, p->pid);
	bool   vm_read = h != NULL;
	if (!h) h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p->pid);
	if (!h) {
		fill_proc_spi_only(p, next_prev);
		return;
	}
	fill_proc_image(h, p);
	if (vm_read) fill_proc_cmdline(h, p);
	ULONG crit  = 0;
	p->critical = NT_SUCCESS(NtQueryInformationProcess(h, ( PROCESSINFOCLASS ) 29, &crit, sizeof(crit), NULL)) && crit;
	fill_proc_token_info(h, p, full_account);
	fill_proc_platform_eco(h, p);
	fill_proc_metrics(h, p, next_prev);
	CloseHandle(h);
}

static int enum_snap_procs(HANDLE snap, bool full_account, TmSnapshot *out, PrevProcSample *next_prev) {
	PROCESSENTRY32W pe = {.dwSize = sizeof(pe)};
	if (!Process32FirstW(snap, &pe)) return 0;
	int count = 0;
	do {
		if (count >= TM_MAX_PROC_ROWS - TM_PSEUDO_ROWS) break;
		if (pe.th32ProcessID == 0) continue;
		sample_one_proc(&pe, full_account, &out->procs [count], &next_prev [count]);
		count++;
	}
	while (Process32NextW(snap, &pe));
	return count;
}

void tm_proc_sample(TmSnapshot *out, bool full_account) {
	if (!out || !out->procs) return;
	tm_cache_begin_frame();
	tm_appnames_refresh();
	wts_begin();
	spi_begin();
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snap == INVALID_HANDLE_VALUE) return;

	PrevProcSample next_prev [TM_MAX_PROC_ROWS];
	int            count = enum_snap_procs(snap, full_account, out, next_prev);
	CloseHandle(snap);
	memcpy(g_prev, next_prev, ( size_t ) count * sizeof(g_prev [0]));
	g_prev_count = count;
	out->nproc   = count;
	out->nwindow = tm_cache_windows(out->windows, TM_MAX_WINDOWS);
}

static void pseudo_row(TmProcInfo *p, uint32_t pid, char const *name, double cpu) {
	memset(p, 0, sizeof(*p));
	p->pid     = pid;
	p->cpu_pct = cpu < 0.0 ? 0.0 : cpu;
	snprintf(p->name, sizeof(p->name), "%s", name);
	snprintf(p->disp_name, sizeof(p->disp_name), "%s", name);
	snprintf(p->status, sizeof(p->status), "Running");
	snprintf(p->user, sizeof(p->user), "SYSTEM");
}

void tm_proc_pseudo(TmSnapshot *out) {
	TmPerfCpu const *c    = &out->cpu;
	TmProcInfo      *rows = &out->procs [out->nproc];
	pseudo_row(&rows [0], 0, "System Idle Process", c->idle_pct);
	pseudo_row(&rows [1], TM_PID_NONE, "System interrupts", c->intr_pct);
	pseudo_row(&rows [2], TM_PID_NONE - 1, "Transient processes", c->transient_pct);
	out->npseudo = TM_PSEUDO_ROWS;
}

bool tm_proc_terminate(uint32_t pid) {
	if (pid <= 4) return false;
	HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
	if (!h) return false;
	BOOL ok = TerminateProcess(h, 1);
	CloseHandle(h);
	return ok != FALSE;
}

bool tm_proc_set_eco(uint32_t pid, bool enable) {
	if (pid <= 4) return false;
	HANDLE h = OpenProcess(PROCESS_SET_INFORMATION, FALSE, pid);
	if (!h) return false;
	PROCESS_POWER_THROTTLING_STATE pt = {
	  .Version     = PROCESS_POWER_THROTTLING_CURRENT_VERSION,
	  .ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED,
	  .StateMask   = enable ? PROCESS_POWER_THROTTLING_EXECUTION_SPEED : 0u,
	};
	BOOL ok = SetProcessInformation(h, ProcessPowerThrottling, &pt, sizeof(pt));
	SetPriorityClass(h, enable ? IDLE_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
	CloseHandle(h);
	return ok != FALSE;
}

bool tm_proc_open_location(char const *exe_path) {
	if (!exe_path || !exe_path [0]) return false;
	wchar_t wpath [260], arg [300];
	MultiByteToWideChar(CP_UTF8, 0, exe_path, -1, wpath, 260);
	swprintf(arg, 300, L"/select,\"%ls\"", wpath);
	return ( intptr_t ) ShellExecuteW(NULL, L"open", L"explorer.exe", arg, NULL, SW_SHOWNORMAL) > 32;
}

bool tm_proc_show_properties(char const *exe_path) {
	if (!exe_path || !exe_path [0]) return false;
	wchar_t wpath [260];
	MultiByteToWideChar(CP_UTF8, 0, exe_path, -1, wpath, 260);
	SHELLEXECUTEINFOW sei = {
	  .cbSize = sizeof(sei),
	  .fMask  = SEE_MASK_INVOKEIDLIST,
	  .lpVerb = L"properties",
	  .lpFile = wpath,
	  .nShow  = SW_SHOW};
	return ShellExecuteExW(&sei) != FALSE;
}

bool tm_proc_is_shell(char const *exe_path) {
	if (!exe_path || !exe_path [0]) return false;
	char win [MAX_PATH], want [MAX_PATH + 16];
	if (!GetWindowsDirectoryA(win, MAX_PATH)) return false;
	snprintf(want, sizeof(want), "%s\\explorer.exe", win);
	return _stricmp(exe_path, want) == 0;
}

static bool launch_shell_detached(void) {
	wchar_t cmd [MAX_PATH + 16];
	UINT    n = GetWindowsDirectoryW(cmd, MAX_PATH);
	if (!n || n >= MAX_PATH) return false;
	wcscat(cmd, L"\\explorer.exe");
	STARTUPINFOW        si = {.cb = sizeof(si)};
	PROCESS_INFORMATION pi = {0};
	if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_BREAKAWAY_FROM_JOB, NULL, NULL, &si, &pi)) return false;
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return true;
}

bool tm_proc_restart_shell(uint32_t pid) {
	if (!tm_proc_terminate(pid)) return false;
	if (launch_shell_detached()) return true;
	return ( intptr_t ) ShellExecuteW(NULL, L"open", L"explorer.exe", NULL, NULL, SW_SHOWNORMAL) > 32;
}

bool tm_proc_set_priority(uint32_t pid, int level) {
	static DWORD const k_class [6] = {
	  REALTIME_PRIORITY_CLASS, HIGH_PRIORITY_CLASS, ABOVE_NORMAL_PRIORITY_CLASS, NORMAL_PRIORITY_CLASS,
	  BELOW_NORMAL_PRIORITY_CLASS, IDLE_PRIORITY_CLASS};
	if (pid <= 4 || level < 0 || level > 5) return false;
	HANDLE h = OpenProcess(PROCESS_SET_INFORMATION, FALSE, pid);
	if (!h) return false;
	BOOL ok = SetPriorityClass(h, k_class [level]);
	CloseHandle(h);
	return ok != FALSE;
}

bool tm_proc_search_online(char const *name) {
	if (!name || !name [0]) return false;
	char url [600] = "https://www.bing.com/search?q=";
	int  n         = ( int ) strlen(url);
	for (unsigned char const *c = ( unsigned char const * ) name; *c && n < ( int ) sizeof(url) - 4; c++) {
		bool plain  = (*c >= '0' && *c <= '9') || (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || *c == '.';
		n          += plain ? snprintf(url + n, sizeof(url) - ( size_t ) n, "%c", *c)
		                    : snprintf(url + n, sizeof(url) - ( size_t ) n, "%%%02X", *c);
	}
	wchar_t wurl [600];
	MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 600);
	return ( intptr_t ) ShellExecuteW(NULL, L"open", wurl, NULL, NULL, SW_SHOWNORMAL) > 32;
}

bool tm_proc_dump(uint32_t pid, char *path, int cap) {
	wchar_t dir [MAX_PATH], file [MAX_PATH];
	if (!GetTempPathW(MAX_PATH, dir)) return false;
	swprintf(file, MAX_PATH, L"%lsxentaskmgr-%u.DMP", dir, pid);
	HANDLE proc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
	if (!proc) return false;
	HANDLE out = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	BOOL   ok
	  = out != INVALID_HANDLE_VALUE && MiniDumpWriteDump(proc, pid, out, MiniDumpWithFullMemory, NULL, NULL, NULL);
	if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
	CloseHandle(proc);
	if (!ok) {
		DeleteFileW(file);
		return false;
	}
	WideCharToMultiByte(CP_UTF8, 0, file, -1, path, cap, NULL, NULL);
	return true;
}

bool tm_proc_run_new(char const *cmd) {
	if (!cmd || !cmd [0]) return false;
	wchar_t wcmd [260];
	MultiByteToWideChar(CP_UTF8, 0, cmd, -1, wcmd, 260);
	return ( intptr_t ) ShellExecuteW(NULL, L"open", wcmd, NULL, NULL, SW_SHOWNORMAL) > 32;
}
