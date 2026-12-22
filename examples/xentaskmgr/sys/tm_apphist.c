#include <windows.h>
#include <appmodel.h>
#include <objbase.h>

#include "tm_app.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#define HIST_REFRESH_MS   60000ull
#define HIST_WINDOW_100NS (30ull * 86400ull * 10000000ull)
#define HIST_MAX_KEYS     4096
#define HIST_BUCKETS      8192

typedef struct SruVal {
	uint16_t id;
	uint16_t pad [3];
	uint64_t a;
	uint64_t b;
} SruVal;

typedef struct SruRec {
	uint8_t  head [0x28];
	void    *owner;
	uint16_t nval;
	uint16_t pad [3];
	SruVal  *vals;
} SruRec;

typedef struct SruSet {
	uint32_t count;
	uint32_t pad;
	SruRec  *recs;
} SruSet;

typedef HRESULT(WINAPI *SruQueryFn)(DWORD, SYSTEMTIME const *, SYSTEMTIME const *, DWORD, SruSet **);
typedef void(WINAPI *SruFreeFn)(SruSet *);

typedef struct HistKey {
	wchar_t  key [300];
	double   cycles;
	uint64_t net;
	bool     has_cpu;
	bool     used;
} HistKey;

static struct {
	CRITICAL_SECTION lock;
	bool             init;
	SruQueryFn       query;
	SruFreeFn        free_set;
	HistKey         *keys;
	int              nkey;
	int             *buckets;
	TmHistoryApp    *apps;
	TmHistoryApp    *stage;
	TmPkgApp        *pkgs;
	BYTE             me [SECURITY_MAX_SID_SIZE];
	wchar_t          svchost [MAX_PATH];
	wchar_t          dwm [MAX_PATH];
	int              napp;
	ULONGLONG        at;
	volatile LONG    busy;
	FILETIME         since;
	char             since_text [32];
} g_h;

static void user_sid(BYTE *out) {
	HANDLE tok = NULL;
	BYTE   buf [sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
	DWORD  len = 0;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return;
	if (GetTokenInformation(tok, TokenUser, buf, sizeof(buf), &len))
		CopySid(SECURITY_MAX_SID_SIZE, out, (( TOKEN_USER * ) buf)->User.Sid);
	CloseHandle(tok);
}

static void system_exe_key(wchar_t *out, wchar_t const *exe) {
	wchar_t sys [MAX_PATH], dev [MAX_PATH];
	UINT    n = GetSystemDirectoryW(sys, MAX_PATH);
	if (n < 3 || !QueryDosDeviceW((wchar_t [3]) {sys [0], L':', 0}, dev, MAX_PATH)) return;
	swprintf(out, MAX_PATH, L"%ls%ls\\%ls", dev, sys + 2, exe);
}

static bool account_shown(PSID sid) {
	if (!sid || !IsValidSid(sid)) return false;
	if (IsValidSid(g_h.me) && EqualSid(sid, g_h.me)) return true;
	return IsWellKnownSid(sid, WinLocalSystemSid)
	    || IsWellKnownSid(sid, WinNtAuthoritySid)
	    || IsWellKnownSid(sid, WinNetworkServiceSid)
	    || IsWellKnownSid(sid, WinLocalServiceSid)
	    || IsWellKnownSid(sid, WinServiceSid);
}

static void hist_init(void) {
	if (g_h.init) return;
	g_h.init = true;
	InitializeCriticalSection(&g_h.lock);
	HMODULE mod = LoadLibraryExW(L"srumapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
	if (!mod) return;
	g_h.query    = ( SruQueryFn ) ( void * ) GetProcAddress(mod, "SruQueryStats");
	g_h.free_set = ( SruFreeFn ) ( void * ) GetProcAddress(mod, "SruFreeRecordSet");
	g_h.keys     = calloc(HIST_MAX_KEYS, sizeof(HistKey));
	g_h.buckets  = malloc(HIST_BUCKETS * sizeof(int));
	g_h.apps     = calloc(TM_MAX_HIST_APPS, sizeof(TmHistoryApp));
	g_h.stage    = calloc(TM_MAX_HIST_APPS, sizeof(TmHistoryApp));
	g_h.pkgs     = calloc(TM_MAX_HIST_APPS, sizeof(TmPkgApp));
	user_sid(g_h.me);
	system_exe_key(g_h.svchost, L"svchost.exe");
	system_exe_key(g_h.dwm, L"dwm.exe");
}

static double cpu_hz(void) {
	DWORD mhz = 0, sz = sizeof(mhz);
	RegGetValueW(
	  HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz", RRF_RT_REG_DWORD, NULL, &mhz,
	  &sz
	);
	return mhz ? ( double ) mhz * 1e6 : 1e9;
}

static void path_key(wchar_t const *name, wchar_t *out, int cap) {
	wcsncpy(out, name, ( size_t ) cap - 1);
	out [cap - 1]  = L'\0';
	wchar_t *group = wcsstr(out, L" [");
	if (group) *group = L'\0';
}

static wchar_t const *system_key(wchar_t const *name, DWORD kind) {
	if (!_wcsicmp(name, L"System Interrupts")) return L"#System interrupts";
	if (!_wcsicmp(name, L"System") || !_wcsnicmp(name, L"System\\", 7)) return L"#System";
	return kind == 0 ? g_h.svchost : L"~";
}

static void record_key(wchar_t const *name, DWORD kind, wchar_t *out, int cap) {
	UINT32 len = ( UINT32 ) cap;
	if (name [0] == L'\\') path_key(name, out, cap);
	else if (PackageFamilyNameFromFullName(name, &len, out) != ERROR_SUCCESS)
		wcsncpy(out, system_key(name, kind), ( size_t ) cap);
}

static uint32_t key_hash(wchar_t const *k) {
	uint32_t h = 2166136261u;
	for (; *k; k++) h = (h ^ ( uint32_t ) towlower(*k)) * 16777619u;
	return h;
}

static HistKey *find_key(wchar_t const *key) {
	if (!key [0]) return NULL;
	uint32_t b = key_hash(key) & (HIST_BUCKETS - 1);
	while (g_h.buckets [b] >= 0 && _wcsicmp(g_h.keys [g_h.buckets [b]].key, key)) b = (b + 1) & (HIST_BUCKETS - 1);
	if (g_h.buckets [b] >= 0) return &g_h.keys [g_h.buckets [b]];
	if (g_h.nkey >= HIST_MAX_KEYS) return NULL;
	g_h.buckets [b] = g_h.nkey;
	HistKey *k      = &g_h.keys [g_h.nkey++];
	memset(k, 0, sizeof(*k));
	wcsncpy(k->key, key, 299);
	return k;
}

static void add_record(SruRec const *r, DWORD kind) {
	wchar_t const *name = *( wchar_t const *const * ) (r->head + 0x18);
	wchar_t        key [300];
	if (!name || !(account_shown(r->owner) || _wcsicmp(name, g_h.dwm) == 0)) return;
	record_key(name, kind, key, 300);
	HistKey *k = find_key(key);
	if (!k) return;
	for (uint16_t v = 0; v < r->nval; v++) {
		SruVal const *x = &r->vals [v];
		if (kind == 1 && x->id <= 1) k->cycles += ( double ) x->a;
		if (kind == 0 && (x->id == 3 || x->id == 4)) k->net += x->a;
	}
	k->has_cpu = k->has_cpu || kind == 1;
}

static bool run_query(DWORD kind, SYSTEMTIME const *from, SYSTEMTIME const *to) {
	SruSet *set = NULL;
	if (FAILED(g_h.query(kind, from, to, 2, &set)) || !set) set = NULL;
	if (!set && (FAILED(g_h.query(kind, from, to, 1, &set)) || !set)) return false;
	for (uint32_t i = 0; i < set->count; i++) add_record(&set->recs [i], kind);
	if (g_h.free_set) g_h.free_set(set);
	return true;
}

static void dos_path(wchar_t const *dev, wchar_t *out, int cap) {
	wchar_t drives [256], target [MAX_PATH];
	out [0] = L'\0';
	if (!GetLogicalDriveStringsW(255, drives)) return;
	for (wchar_t const *d = drives; *d; d += wcslen(d) + 1) {
		wchar_t letter [3] = {d [0], L':', 0};
		size_t  n          = QueryDosDeviceW(letter, target, MAX_PATH) ? wcslen(target) : 0;
		if (!n || _wcsnicmp(dev, target, n) || dev [n] != L'\\') continue;
		swprintf(out, ( size_t ) cap, L"%ls%ls", letter, dev + n);
		return;
	}
}

static bool path_app(HistKey const *k, TmHistoryApp *a) {
	wchar_t dos [MAX_PATH];
	dos_path(k->key, dos, MAX_PATH);
	if (!dos [0] || GetFileAttributesW(dos) == INVALID_FILE_ATTRIBUTES) return false;
	wchar_t const *base = wcsrchr(dos, L'\\');
	WideCharToMultiByte(CP_UTF8, 0, base ? base + 1 : dos, -1, a->name, sizeof(a->name), NULL, NULL);
	WideCharToMultiByte(CP_UTF8, 0, dos, -1, a->exe_path, sizeof(a->exe_path), NULL, NULL);
	return true;
}

static void add_usage(TmHistoryApp *a, HistKey const *k, double hz) {
	a->cpu_sec   += k->cycles / hz;
	a->net_bytes += k->net;
}

static int add_packages(double hz, int n) {
	int npkg = tm_appnames_packages(g_h.pkgs, TM_MAX_HIST_APPS);
	for (int i = 0; i < npkg && n < TM_MAX_HIST_APPS; i++) {
		TmHistoryApp *a = &g_h.stage [n++];
		memset(a, 0, sizeof(*a));
		snprintf(a->name, sizeof(a->name), "%s", g_h.pkgs [i].name);
		a->packaged = true;
		HistKey *k  = find_key(g_h.pkgs [i].family);
		if (k) add_usage(a, k, hz);
		if (k) k->used = true;
	}
	return n;
}

static bool key_used(HistKey const *k) { return k->has_cpu || k->net > 0; }

static void add_leftovers(double hz, TmHistoryApp *gone) {
	for (int i = 0; i < g_h.nkey; i++) {
		HistKey const *k = &g_h.keys [i];
		if (key_used(k) && !k->used && k->key [0] != L'\\' && k->key [0] != L'#') add_usage(gone, k, hz);
	}
}

static bool special_app(HistKey const *k, TmHistoryApp *a) {
	WideCharToMultiByte(CP_UTF8, 0, k->key + 1, -1, a->name, sizeof(a->name), NULL, NULL);
	return true;
}

static bool remote_key(HistKey const *k) { return _wcsnicmp(k->key, L"\\Device\\Mup\\", 12) == 0; }

static int  add_paths(double hz, int n, TmHistoryApp *bins) {
	for (int i = 0; i < g_h.nkey && n < TM_MAX_HIST_APPS; i++) {
		HistKey const *k = &g_h.keys [i];
		if (!key_used(k) || (k->key [0] != L'\\' && k->key [0] != L'#')) continue;
		TmHistoryApp *a = &g_h.stage [n];
		memset(a, 0, sizeof(*a));
		bool remote = remote_key(k);
		bool live   = !remote && (k->key [0] == L'#' ? special_app(k, a) : path_app(k, a));
		add_usage(live ? a : &bins [remote], k, hz);
		n += live;
	}
	return n;
}

static int add_bins(TmHistoryApp const *bins, int n) {
	for (int b = 0; b < 2 && n < TM_MAX_HIST_APPS; b++)
		if (bins [b].cpu_sec > 0.0 || bins [b].net_bytes > 0) g_h.stage [n++] = bins [b];
	return n;
}

static int build_apps(void) {
	double       hz       = cpu_hz();
	TmHistoryApp bins [2] = {{.name = "Uninstalled processes"}, {.name = "Remote processes"}};
	int          n        = add_paths(hz, 0, bins);
	n                     = add_packages(hz, n);
	add_leftovers(hz, &bins [0]);
	return add_bins(bins, n);
}

static void window_times(SYSTEMTIME *from, SYSTEMTIME *to) {
	FILETIME now;
	GetSystemTimeAsFileTime(&now);
	ULARGE_INTEGER n = {.LowPart = now.dwLowDateTime, .HighPart = now.dwHighDateTime};
	ULARGE_INTEGER s = {.LowPart = g_h.since.dwLowDateTime, .HighPart = g_h.since.dwHighDateTime};
	if (!s.QuadPart || n.QuadPart - s.QuadPart > HIST_WINDOW_100NS) s.QuadPart = n.QuadPart - HIST_WINDOW_100NS;
	FILETIME   fs = {s.LowPart, s.HighPart}, local;
	SYSTEMTIME ls;
	FileTimeToSystemTime(&fs, from);
	FileTimeToSystemTime(&now, to);
	FileTimeToLocalFileTime(&fs, &local);
	FileTimeToSystemTime(&local, &ls);
	snprintf(g_h.since_text, sizeof(g_h.since_text), "%d/%d/%d", ls.wMonth, ls.wDay, ls.wYear);
}

static DWORD WINAPI refresh_proc(LPVOID arg) {
	( void ) arg;
	CoInitializeEx(NULL, COINIT_MULTITHREADED);
	EnterCriticalSection(&g_h.lock);
	SYSTEMTIME from, to;
	window_times(&from, &to);
	LeaveCriticalSection(&g_h.lock);
	g_h.nkey = 0;
	memset(g_h.buckets, 0xff, HIST_BUCKETS * sizeof(int));
	if (run_query(1, &from, &to)) run_query(0, &from, &to);
	int n = build_apps();
	EnterCriticalSection(&g_h.lock);
	memcpy(g_h.apps, g_h.stage, ( size_t ) n * sizeof(TmHistoryApp));
	g_h.napp = n;
	LeaveCriticalSection(&g_h.lock);
	CoUninitialize();
	InterlockedExchange(&g_h.busy, 0);
	return 0;
}

static void kick_refresh(void) {
	if (g_h.at && GetTickCount64() - g_h.at < HIST_REFRESH_MS) return;
	if (InterlockedExchange(&g_h.busy, 1)) return;
	g_h.at   = GetTickCount64();
	HANDLE t = CreateThread(NULL, 0, refresh_proc, NULL, 0, NULL);
	if (t) CloseHandle(t);
	if (!t) InterlockedExchange(&g_h.busy, 0);
}

static void copy_out(TmSnapshot *out, bool show_all) {
	out->nhistory = 0;
	for (int i = 0; i < g_h.napp && out->nhistory < TM_MAX_HIST_APPS; i++)
		if (show_all || g_h.apps [i].packaged) out->history [out->nhistory++] = g_h.apps [i];
	snprintf(out->history_since, sizeof(out->history_since), "%s", g_h.since_text);
}

void tm_apphist_fill(TmSnapshot *out, bool show_all) {
	hist_init();
	if (!out->history || !g_h.query || !g_h.keys || !g_h.apps || !g_h.stage || !g_h.pkgs || !g_h.buckets) return;
	kick_refresh();
	EnterCriticalSection(&g_h.lock);
	copy_out(out, show_all);
	LeaveCriticalSection(&g_h.lock);
}

void tm_apphist_clear(void) {
	hist_init();
	EnterCriticalSection(&g_h.lock);
	GetSystemTimeAsFileTime(&g_h.since);
	g_h.at = 0;
	LeaveCriticalSection(&g_h.lock);
}
