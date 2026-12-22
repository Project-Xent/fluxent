#include "tm_app.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	SLOT_COUNT = 3,
};

static struct {
	FluxApp         *app;
	HANDLE           thread;
	HANDLE           wake_ev;
	CRITICAL_SECTION lock;
	bool             running;
	TmSettings       cfg;
	TmSnapshot       slots [SLOT_COUNT];
	int              pub_idx;
	int              ui_idx;
	bool             clear_hist_req;
} g_w;

static void alloc_snapshot(TmSnapshot *s) {
	memset(s, 0, sizeof(*s));
	s->procs    = calloc(TM_MAX_PROC_ROWS, sizeof(TmProcInfo));
	s->services = calloc(TM_MAX_SERVICES, sizeof(TmServiceInfo));
	s->startups = calloc(TM_MAX_STARTUPS, sizeof(TmStartupInfo));
	s->history  = calloc(TM_MAX_HIST_APPS, sizeof(TmHistoryApp));
}

static void free_snapshot(TmSnapshot *s) {
	free(s->procs);
	free(s->services);
	free(s->startups);
	free(s->history);
	memset(s, 0, sizeof(*s));
}

static DWORD speed_interval_ms(int mode) {
	switch (mode) {
	case SPEED_HIGH   : return 500u;
	case SPEED_LOW    : return 4000u;
	case SPEED_PAUSED : return INFINITE;
	default           : return 1000u;
	}
}

static int free_slot(void) {
	int i = 0;
	while (i == g_w.pub_idx || i == g_w.ui_idx) i++;
	return i;
}

static void begin_slot(TmSnapshot *dst, TmSnapshot const *prev, bool clear) {
	dst->seq = (prev ? prev->seq : 0) + 1;
	if (clear) tm_extra_clear_history(dst);
	if (!clear && prev) memcpy(dst->history_since, prev->history_since, sizeof(dst->history_since));
}

static DWORD WINAPI worker_proc(LPVOID arg) {
	( void ) arg;
	tm_perf_init();
	bool     first   = true;
	uint64_t last_ms = GetTickCount64();
	while (g_w.running) {
		EnterCriticalSection(&g_w.lock);
		TmSettings cfg     = g_w.cfg;
		bool       clear   = g_w.clear_hist_req;
		g_w.clear_hist_req = false;
		int cur            = g_w.pub_idx;
		int back           = free_slot();
		LeaveCriticalSection(&g_w.lock);

		uint64_t now_ms        = GetTickCount64();
		double   dt            = ( double ) (now_ms - last_ms) / 1000.0;
		last_ms                = now_ms;
		TmSnapshot       *dst  = &g_w.slots [back];
		TmSnapshot const *prev = g_w.slots [cur].seq > 0 ? &g_w.slots [cur] : NULL;
		begin_slot(dst, prev, clear);
		tm_interval_begin();
		tm_proc_sample(dst, cfg.full_account);
		tm_perf_sample(dst, dt, prev);
		tm_proc_power(dst);
		tm_proc_pseudo(dst);
		if (!first) tm_extra_sample(dst, cfg.show_all_history);

		EnterCriticalSection(&g_w.lock);
		g_w.pub_idx      = back;
		DWORD    period  = first ? 0 : speed_interval_ms(g_w.cfg.speed_mode);
		uint64_t spent   = GetTickCount64() - now_ms;
		DWORD    wait_ms = period == INFINITE ? INFINITE : spent < period ? period - ( DWORD ) spent : 0;
		first            = false;
		LeaveCriticalSection(&g_w.lock);

		if (g_w.running && g_w.app) flux_app_post(g_w.app, xtk_msg(MSG_TICK));
		WaitForSingleObject(g_w.wake_ev, wait_ms);
	}
	return 0;
}

void tm_worker_start(FluxApp *app, TmSettings const *cfg) {
	tm_cache_init();
	tm_extra_init();
	InitializeCriticalSection(&g_w.lock);
	for (int i = 0; i < SLOT_COUNT; i++) alloc_snapshot(&g_w.slots [i]);
	g_w.app     = app;
	g_w.cfg     = *cfg;
	g_w.running = true;
	g_w.wake_ev = CreateEventW(NULL, FALSE, FALSE, NULL);
	g_w.thread  = CreateThread(NULL, 0, worker_proc, NULL, 0, NULL);
}

void tm_worker_stop(void) {
	g_w.running = false;
	if (g_w.wake_ev) SetEvent(g_w.wake_ev);
	if (g_w.thread) {
		bool ended = WaitForSingleObject(g_w.thread, 3000) == WAIT_OBJECT_0;
		CloseHandle(g_w.thread);
		if (!ended) return;
	}
	if (g_w.wake_ev) CloseHandle(g_w.wake_ev);
	for (int i = 0; i < SLOT_COUNT; i++) free_snapshot(&g_w.slots [i]);
	tm_perf_shutdown();
	tm_cache_shutdown();
	DeleteCriticalSection(&g_w.lock);
}

void tm_worker_apply_settings(TmSettings const *cfg) {
	EnterCriticalSection(&g_w.lock);
	g_w.cfg = *cfg;
	LeaveCriticalSection(&g_w.lock);
	if (g_w.wake_ev) SetEvent(g_w.wake_ev);
}

void tm_worker_request_now(void) {
	if (g_w.wake_ev) SetEvent(g_w.wake_ev);
}

void tm_worker_clear_history(void) {
	EnterCriticalSection(&g_w.lock);
	g_w.clear_hist_req = true;
	LeaveCriticalSection(&g_w.lock);
	if (g_w.wake_ev) SetEvent(g_w.wake_ev);
}

TmSnapshot const *tm_worker_acquire_latest(void) {
	EnterCriticalSection(&g_w.lock);
	g_w.ui_idx          = g_w.pub_idx;
	TmSnapshot const *s = &g_w.slots [g_w.ui_idx];
	LeaveCriticalSection(&g_w.lock);
	return s;
}

static void settings_path(wchar_t *out, int cap) {
	wchar_t base [260] = {0};
	GetEnvironmentVariableW(L"LOCALAPPDATA", base, 260);
	swprintf(out, ( size_t ) cap, L"%ls\\xentaskmgr\\settings.cfg", base [0] ? base : L".");
}

void tm_settings_defaults(TmSettings *cfg) {
	memset(cfg, 0, sizeof(*cfg));
	cfg->speed_mode         = SPEED_NORMAL;
	cfg->minimize_on_use    = true;
	cfg->show_all_history   = true;
	cfg->confirm_eco        = true;
	cfg->dump_abort_low_mem = true;
}

void tm_settings_load(TmSettings *cfg) {
	tm_settings_defaults(cfg);

	wchar_t path [300];
	settings_path(path, 300);
	FILE *f = _wfopen(path, L"rb");
	if (!f) return;
	TmSettings tmp = {0};
	if (fread(&tmp, sizeof(tmp), 1, f) == 1) *cfg = tmp;
	fclose(f);
}

void tm_settings_save(TmSettings const *cfg) {
	wchar_t base [260] = {0}, dir [300], path [300];
	GetEnvironmentVariableW(L"LOCALAPPDATA", base, 260);
	swprintf(dir, 300, L"%ls\\xentaskmgr", base [0] ? base : L".");
	CreateDirectoryW(dir, NULL);
	settings_path(path, 300);
	FILE *f = _wfopen(path, L"wb");
	if (!f) return;
	fwrite(cfg, sizeof(*cfg), 1, f);
	fclose(f);
}
