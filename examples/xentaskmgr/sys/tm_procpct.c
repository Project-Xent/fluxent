#include "tm_app.h"

#include <windows.h>
#include <math.h>
#include <string.h>

enum
{
	WIN_SHORT = 3,
	WIN_DISK  = 6,
	WARMUP    = 3,
};

typedef struct Window {
	int idx;
	int len;
} Window;

typedef struct ProcWin {
	uint32_t pid;
	double   mem [WIN_SHORT], mem_sum;
	double   net [WIN_SHORT], net_sum, net_pct;
	uint64_t net_prev, net_rate;
	double   disk [WIN_DISK], disk_sum;
	uint64_t dval [WIN_DISK], dval_sum;
} ProcWin;

typedef struct Totals {
	uint64_t mem, disk, net;
	double   cpu_scale, idle_pct, sys_mem, sys_disk, sys_net;
} Totals;

static int      g_warm  = 1;
static Window   g_short = {0, 1};
static Window   g_disk  = {0, 1};
static Window   g_net   = {0, 1};
static ProcWin  g_wins [TM_MAX_PROC_ROWS];
static int      g_nwins;
static double   g_sys_disk [WIN_DISK], g_sys_disk_sum;
static double   g_sys_mem [WIN_SHORT], g_sys_mem_sum;
static double   g_sys_net [WIN_SHORT], g_sys_net_sum, g_sys_net_pct;
static uint64_t g_secs = 1;
static uint64_t g_last_time;

void            tm_interval_begin(void) {
	FILETIME ft;
	GetSystemTimeAsFileTime(&ft);
	uint64_t now = (( uint64_t ) ft.dwHighDateTime << 32) | ft.dwLowDateTime;
	g_secs       = 1;
	if (g_last_time && now >= g_last_time) {
		uint64_t d = now - g_last_time, r = d + 5000000u;
		if (r >= d && r >= 10000000u) g_secs = r / 10000000u;
	}
	g_last_time = now;
}

uint64_t    tm_interval_secs(void) { return g_secs; }

static void window_step(Window *w, int cap) {
	if (w->len < cap) w->len++;
	if (++w->idx >= cap) w->idx = 0;
}

static void windows_advance(bool net) {
	if (g_warm < WARMUP) {
		g_warm++;
		return;
	}
	window_step(&g_short, WIN_SHORT);
	window_step(&g_disk, WIN_DISK);
	if (net) window_step(&g_net, WIN_SHORT);
}

static double pct_push(double *ring, double *sum, Window const *w, double v) {
	double s      = *sum - ring [w->idx];
	*sum          = (s > 0.0001 ? s : 0.0) + v;
	ring [w->idx] = v;
	return fmin(100.0, *sum / w->len);
}

static uint64_t val_push(uint64_t *ring, uint64_t *sum, Window const *w, uint64_t v) {
	*sum          += v - ring [w->idx];
	ring [w->idx]  = v;
	return *sum / ( uint64_t ) w->len;
}

static double share(uint64_t v, uint64_t total) {
	return total ? fmin(100.0, 100.0 * ( double ) v / ( double ) total) : 0.0;
}

static ProcWin win_for(uint32_t pid) {
	for (int i = 0; i < g_nwins; i++)
		if (g_wins [i].pid == pid) return g_wins [i];
	return (ProcWin) {.pid = pid};
}

static double system_disk(TmSnapshot const *out) {
	double sum = 0.0;
	for (int i = 0; i < out->ndisk; i++) sum += out->disks [i].active_pct;
	double v = out->ndisk ? sum / out->ndisk : 0.0;
	return pct_push(g_sys_disk, &g_sys_disk_sum, &g_disk, v >= 100.0 ? 100.0 : fmax(0.0, v));
}

static double system_net(bool fresh) {
	if (!fresh) return g_sys_net_pct;
	double cap    = tm_net_capacity();
	double pct    = cap > 0.0 ? fmin(100.0, fmax(0.0, 100.0 * ( double ) tm_net_total() / cap)) : 0.0;
	g_sys_net_pct = pct_push(g_sys_net, &g_sys_net_sum, &g_net, pct);
	return g_sys_net_pct;
}

static double cpu_scale(TmPerfCpu *c, TmSnapshot const *out) {
	double total = c->busy_time + c->idle_time, procs = 0.0;
	c->idle_pct = c->intr_pct = c->transient_pct = 0.0;
	if (total < 10000.0) return 0.0;
	for (int i = 0; i < out->nproc; i++) procs += out->procs [i].pid ? ( double ) out->procs [i].cpu_delta : 0.0;
	double idle      = c->idle_time / total;
	double transient = fmax(c->busy_time - c->intr_time - procs, 0.0) / total;
	double rest      = fmax(1.0 - idle - transient, 0.0);
	double attrib    = c->intr_time + procs;
	double scale     = attrib > 0.0 ? rest / attrib * 100.0 : 0.0;
	c->idle_pct      = idle * 100.0;
	c->transient_pct = transient * 100.0;
	c->intr_pct      = c->intr_time * scale;
	return scale;
}

static Totals collect_totals(TmSnapshot *out, bool fresh) {
	MEMORYSTATUSEX ms = {.dwLength = sizeof(ms)};
	Totals         t  = {
	  .cpu_scale = cpu_scale(&out->cpu, out),
	  .sys_mem   = GlobalMemoryStatusEx(&ms) ? fmin(100.0, ( double ) ms.dwMemoryLoad) : 0.0,
	  .sys_disk  = system_disk(out),
	  .sys_net   = system_net(fresh)};
	t.idle_pct = out->cpu.idle_pct;
	for (int i = 0; i < out->nproc; i++) {
		TmProcInfo const *p  = &out->procs [i];
		t.mem               += p->mem_pws;
		t.disk              += p->d_disk;
		t.net               += fresh ? p->d_net : 0;
	}
	return t;
}

static void net_delta(TmProcInfo *p, ProcWin *w, bool fresh) {
	if (fresh) {
		uint64_t cum = p->d_net;
		w->net_rate  = w->net_prev && w->net_prev < cum ? (cum - w->net_prev) / tm_interval_secs() : 0;
		w->net_prev  = cum;
	}
	p->d_net = w->net_rate;
}

static void proc_percents(TmProcInfo *p, ProcWin *w, Totals const *t, bool fresh) {
	p->cpu_pct   = p->pid ? fmin(100.0, ( double ) p->cpu_delta * t->cpu_scale) : t->idle_pct;
	p->mem_pct   = pct_push(w->mem, &w->mem_sum, &g_short, share(p->mem_pws, t->mem) * t->sys_mem / 100.0);
	p->disk_pct  = pct_push(w->disk, &w->disk_sum, &g_disk, share(p->d_disk, t->disk)) * t->sys_disk / 100.0;
	p->disk_mb_s = ( double ) val_push(w->dval, &w->dval_sum, &g_disk, p->d_disk) / (1024.0 * 1024.0);
	if (fresh) w->net_pct = pct_push(w->net, &w->net_sum, &g_net, share(p->d_net, t->net) * t->sys_net / 100.0);
	p->net_pct  = w->net_pct;
	p->net_mbps = ( double ) p->d_net * 8.0 / 1000000.0;
}

static double power_clamp(double v) { return fmin(100.0, fmax(0.0, v)); }

void          tm_power_score(TmProcRow *r) {
	static double ncpu;
	if (ncpu < 1.0) ncpu = fmax(1.0, ( double ) GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
	uint64_t uptime = GetTickCount64() * 10000ull;
	uint64_t life   = ( uint64_t ) (r->cpu_sec * 10000000.0) / (uptime ? uptime : 1);
	double   gpu    = tm_gpu_power_split() ? r->gpu_main + r->gpu_npu : fmax(r->gpu_main, r->gpu_npu);
	double   io     = 0.1 * r->disk_pct + 0.1 * gpu;
	r->power        = power_clamp(ncpu * r->cpu_pct + io);
	r->power_trend  = power_clamp(( double ) life + r->cpu_pct + io);
}

static void proc_power(TmProcInfo *p) {
	TmProcRow r = {
	  .cpu_pct  = p->cpu_pct,
	  .cpu_sec  = p->cpu_sec,
	  .disk_pct = p->disk_pct,
	  .gpu_main = p->gpu_main,
	  .gpu_npu  = p->gpu_npu};
	tm_power_score(&r);
	p->power       = r.power;
	p->power_trend = r.power_trend;
}

static void set_header(TmSnapshot *out, Totals const *t) {
	double scale = 100.0 / (1e7 * fmax(1.0, ( double ) GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)));
	double cpu   = 0.0;
	for (int i = 0; i < out->nproc; i++) cpu += out->procs [i].pid ? ( double ) out->procs [i].d_cpu * scale : 0.0;
	out->hdr_cpu  = fmin(100.0, ceil(cpu));
	out->hdr_mem  = pct_push(g_sys_mem, &g_sys_mem_sum, &g_short, t->sys_mem);
	out->hdr_disk = t->sys_disk;
	out->hdr_net  = t->sys_net;
}

void tm_proc_power(TmSnapshot *out) {
	static ProcWin next [TM_MAX_PROC_ROWS];
	bool           fresh = tm_net_take(out);
	for (int i = 0; i < out->nproc; i++) {
		next [i] = win_for(out->procs [i].pid);
		net_delta(&out->procs [i], &next [i], fresh);
	}
	Totals t = collect_totals(out, fresh);
	for (int i = 0; i < out->nproc; i++) {
		proc_percents(&out->procs [i], &next [i], &t, fresh);
		proc_power(&out->procs [i]);
	}
	memcpy(g_wins, next, ( size_t ) out->nproc * sizeof(next [0]));
	g_nwins = out->nproc;
	set_header(out, &t);
	windows_advance(fresh);
}

char const *tm_power_level(double power) {
	if (power >= 90.0) return "Very high";
	if (power >= 60.0) return "High";
	if (power >= 30.0) return "Moderate";
	if (power >= 10.0) return "Low";
	return "Very low";
}
