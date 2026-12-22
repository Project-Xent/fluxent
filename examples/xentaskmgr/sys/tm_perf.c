#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <dxgi1_4.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <powerbase.h>
#include <psapi.h>
#include <winioctl.h>
#include <winternl.h>

#include "tm_app.h"

#include <ctype.h>
#include <intrin.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifndef SystemProcessorPerformanceInformation
  #define SystemProcessorPerformanceInformation 8
#endif

typedef struct LocalCpuPerf {
	LARGE_INTEGER IdleTime;
	LARGE_INTEGER KernelTime;
	LARGE_INTEGER UserTime;
	LARGE_INTEGER DpcTime;
	LARGE_INTEGER InterruptTime;
	ULONG         InterruptCount;
} LocalCpuPerf;

typedef struct LocalProcPowerInfo {
	ULONG Number;
	ULONG MaxMhz;
	ULONG CurrentMhz;
	ULONG MhzLimit;
	ULONG MaxIdleState;
	ULONG CurrentIdleState;
} LocalProcPowerInfo;

typedef struct PrevDiskSample {
	uint64_t read_bytes;
	uint64_t write_bytes;
	uint64_t idle_time;
	uint64_t query_time;
	uint64_t io_time;
	uint64_t io_count;
	bool     valid;
} PrevDiskSample;

typedef struct PrevNicSample {
	uint64_t luid;
	uint64_t in_octets;
	uint64_t out_octets;
} PrevNicSample;

typedef struct StaticGpuInfo {
	LUID      luid;
	TmPerfGpu info;
} StaticGpuInfo;

typedef struct LocalMemList {
	ULONG_PTR zero, free, modified, modified_nowrite, bad;
	ULONG_PTR standby [8], repurposed [8];
	ULONG_PTR modified_pagefile;
} LocalMemList;

static struct {
	bool           inited;
	char           cpu_name [128];
	double         base_ghz;
	uint32_t       sockets;
	uint32_t       cores;
	uint32_t       logical;
	uint32_t       l1_kb;
	uint32_t       l2_kb;
	uint32_t       l3_kb;
	bool           virtualized;
	LocalCpuPerf   prev_cpu [TM_MAX_CORES];
	bool           has_prev_cpu;
	PrevDiskSample prev_disk [TM_MAX_DISKS];
	PrevNicSample  prev_nic [TM_MAX_NICS];
	int            nprev_nic;
	StaticGpuInfo  gpus [TM_MAX_GPUS];
	int            ngpu;
	TmPerfMem      mem_info;
	PDH_HQUERY     pdh_query;
	PDH_HCOUNTER   gpu_counter;
	PDH_HCOUNTER   rt_counter;
	PDH_HCOUNTER   ded_counter;
	PDH_HCOUNTER   shared_counter;
	HANDLE         pdh_thread;
	volatile bool  pdh_ok;
	uint32_t       disk_info_tick;
} g_perf;

static void pdh_start(void);
static void pdh_stop(void);

static void w2u8(wchar_t const *ws, char *out, int cap) {
	if (!out || cap <= 0) return;
	out [0] = '\0';
	if (!ws || !ws [0]) return;
	WideCharToMultiByte(CP_UTF8, 0, ws, -1, out, cap, NULL, NULL);
}

static void hist_push(float *arr, float v) {
	memmove(arr, arr + 1, (TM_HIST_LEN - 1) * sizeof(float));
	arr [TM_HIST_LEN - 1] = v < 0.0f ? 0.0f : v > 100.0f ? 100.0f : v;
}

static void hist_push_raw(float *arr, float v) {
	memmove(arr, arr + 1, (TM_HIST_LEN - 1) * sizeof(float));
	arr [TM_HIST_LEN - 1] = v < 0.0f ? 0.0f : v;
}

static void read_cpu_reg_name(void) {
	HKEY key = NULL;
	if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &key)
	    != ERROR_SUCCESS)
		return;
	wchar_t name [128] = {0};
	DWORD   sz         = sizeof(name);
	if (RegQueryValueExW(key, L"ProcessorNameString", NULL, NULL, ( LPBYTE ) name, &sz) == ERROR_SUCCESS)
		w2u8(name, g_perf.cpu_name, sizeof(g_perf.cpu_name));
	DWORD mhz = 0;
	sz        = sizeof(mhz);
	if (RegQueryValueExW(key, L"~MHz", NULL, NULL, ( LPBYTE ) &mhz, &sz) == ERROR_SUCCESS && mhz > 0)
		g_perf.base_ghz = ( double ) mhz / 1000.0;
	RegCloseKey(key);
}

static void tally_cpu_topology(PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX it) {
	if (it->Relationship == RelationProcessorPackage) g_perf.sockets++;
	if (it->Relationship == RelationProcessorCore) g_perf.cores++;
	if (it->Relationship != RelationCache) return;
	uint32_t kb = it->Cache.CacheSize / 1024u;
	switch (it->Cache.Level) {
	case 1  : g_perf.l1_kb += kb; break;
	case 2  : g_perf.l2_kb += kb; break;
	case 3  : g_perf.l3_kb += kb; break;
	default : break;
	}
}

static void tally_cpu_relations(void) {
	DWORD len = 0;
	GetLogicalProcessorInformationEx(RelationAll, NULL, &len);
	uint8_t *buf = len ? malloc(len) : NULL;
	bool     ok
	  = buf && GetLogicalProcessorInformationEx(RelationAll, ( PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX ) buf, &len);
	for (DWORD off = 0; ok && off < len;) {
		PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX it = ( PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX ) (buf + off);
		tally_cpu_topology(it);
		off += it->Size;
	}
	free(buf);
}

static void query_cpu_static_info(void) {
	read_cpu_reg_name();
	if (!g_perf.cpu_name [0]) snprintf(g_perf.cpu_name, sizeof(g_perf.cpu_name), "Processor");
	tally_cpu_relations();
	SYSTEM_INFO si;
	GetSystemInfo(&si);
	g_perf.logical = si.dwNumberOfProcessors > TM_MAX_CORES ? TM_MAX_CORES : si.dwNumberOfProcessors;
	if (!g_perf.sockets) g_perf.sockets = 1;
	if (!g_perf.cores) g_perf.cores = g_perf.logical;
	int regs [4] = {0};
	__cpuid(regs, 1);
	g_perf.virtualized = (regs [2] >> 31 & 1) || IsProcessorFeaturePresent(PF_VIRT_FIRMWARE_ENABLED);
}

static void sort_gpus(void);

static void init_dxgi_gpus(void) {
	IDXGIFactory1 *fac = NULL;
	if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory1, ( void ** ) &fac)) || !fac) return;
	for (UINT i = 0; g_perf.ngpu < TM_MAX_GPUS; i++) {
		IDXGIAdapter1 *ad = NULL;
		if (IDXGIFactory1_EnumAdapters1(fac, i, &ad) == DXGI_ERROR_NOT_FOUND || !ad) break;
		DXGI_ADAPTER_DESC1 desc = {0};
		if (SUCCEEDED(IDXGIAdapter1_GetDesc1(ad, &desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
			StaticGpuInfo *g        = &g_perf.gpus [g_perf.ngpu++];
			g->luid                 = desc.AdapterLuid;
			g->info.ded_total_gb    = ( double ) desc.DedicatedVideoMemory / (1024.0 * 1024.0 * 1024.0);
			g->info.shared_total_gb = ( double ) desc.SharedSystemMemory / (1024.0 * 1024.0 * 1024.0);
			w2u8(desc.Description, g->info.name, sizeof(g->info.name));
			tm_info_gpu(ad, desc.AdapterLuid, desc.VendorId, desc.DeviceId, &g->info);
		}
		IDXGIAdapter1_Release(ad);
	}
	IDXGIFactory1_Release(fac);
	sort_gpus();
}

static void sort_gpus(void) {
	for (int i = 1; i < g_perf.ngpu; i++) {
		StaticGpuInfo g = g_perf.gpus [i];
		int           j = i;
		for (; j > 0 && tm_gpu_order(g_perf.gpus [j - 1].luid) > tm_gpu_order(g.luid); j--)
			g_perf.gpus [j] = g_perf.gpus [j - 1];
		g_perf.gpus [j] = g;
	}
}

static void init_pdh(void) {
	if (PdhOpenQueryW(NULL, 0, &g_perf.pdh_query) != ERROR_SUCCESS) return;
	if (PdhAddEnglishCounterW(g_perf.pdh_query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &g_perf.gpu_counter)
	    == ERROR_SUCCESS)
	{
		PdhAddEnglishCounterW(g_perf.pdh_query, L"\\GPU Engine(*)\\Running Time", 0, &g_perf.rt_counter);
		PdhAddEnglishCounterW(g_perf.pdh_query, L"\\GPU Adapter Memory(*)\\Dedicated Usage", 0, &g_perf.ded_counter);
		PdhAddEnglishCounterW(g_perf.pdh_query, L"\\GPU Adapter Memory(*)\\Shared Usage", 0, &g_perf.shared_counter);
		PdhCollectQueryData(g_perf.pdh_query);
		MemoryBarrier();
		g_perf.pdh_ok = true;
	}
}

void tm_perf_init(void) {
	if (g_perf.inited) return;
	g_perf.inited = true;
	query_cpu_static_info();
	tm_info_memory(&g_perf.mem_info);
	init_dxgi_gpus();
	pdh_start();
}

void tm_perf_shutdown(void) {
	pdh_stop();
	if (g_perf.pdh_query) PdhCloseQuery(g_perf.pdh_query);
	memset(&g_perf, 0, sizeof(g_perf));
}

typedef struct CpuTimes {
	double idle, kernel, user, intr;
} CpuTimes;

static CpuTimes cpu_times(LocalCpuPerf const *v) {
	CpuTimes t = {0};
	for (uint32_t i = 0; i < g_perf.logical; i++) {
		t.idle   += ( double ) v [i].IdleTime.QuadPart;
		t.kernel += ( double ) v [i].KernelTime.QuadPart;
		t.user   += ( double ) v [i].UserTime.QuadPart;
		t.intr   += ( double ) v [i].DpcTime.QuadPart + ( double ) v [i].InterruptTime.QuadPart;
	}
	return t;
}

static double cpu_busy(CpuTimes const *t) { return fmax(t->kernel - t->idle, 0.0) + t->user; }

static void   cpu_shares(TmPerfCpu *c, LocalCpuPerf const *cur) {
	CpuTimes now = cpu_times(cur), old = cpu_times(g_perf.prev_cpu);
	c->busy_time = fmax(cpu_busy(&now) - cpu_busy(&old), 0.0);
	c->idle_time = fmax(now.idle - old.idle, 0.0);
	c->intr_time = fmax(now.intr - old.intr, 0.0);
}

static void compute_cpu_cores_util(TmPerfCpu *c, LocalCpuPerf const *cur) {
	cpu_shares(c, cur);
	for (uint32_t i = 0; i < g_perf.logical; i++) {
		uint64_t di  = ( uint64_t ) (cur [i].IdleTime.QuadPart - g_perf.prev_cpu [i].IdleTime.QuadPart);
		uint64_t dk  = ( uint64_t ) (cur [i].KernelTime.QuadPart - g_perf.prev_cpu [i].KernelTime.QuadPart);
		uint64_t du  = ( uint64_t ) (cur [i].UserTime.QuadPart - g_perf.prev_cpu [i].UserTime.QuadPart);
		uint64_t tot = dk + du;
		double   pct = (tot > di && tot > 0) ? (( double ) (tot - di) / ( double ) tot) * 100.0 : 0.0;
		if (pct > 100.0) pct = 100.0;
		c->core_pct [i] = ( float ) pct;
		hist_push(c->core_hist [i], ( float ) pct);
	}
	double total = c->busy_time + c->idle_time;
	c->util_pct  = total > 0.0 ? fmin(100.0, ceil(c->busy_time / total * 100.0)) : 0.0;
	hist_push(c->hist, ( float ) c->util_pct);
}

static void sample_cpu_cores(TmPerfCpu *c) {
	LocalCpuPerf cur [TM_MAX_CORES] = {0};
	ULONG        ret                = 0;
	if (NtQuerySystemInformation(SystemProcessorPerformanceInformation, cur, g_perf.logical * sizeof(cur [0]), &ret)
	    < 0)
		return;
	if (g_perf.has_prev_cpu) compute_cpu_cores_util(c, cur);
	memcpy(g_perf.prev_cpu, cur, g_perf.logical * sizeof(cur [0]));
	g_perf.has_prev_cpu = true;
}

static double cpu_freq_ghz(void) {
	LocalProcPowerInfo ppi [TM_MAX_CORES] = {0};
	if (!g_perf.logical
	    || CallNtPowerInformation(ProcessorInformation, NULL, 0, ppi, g_perf.logical * sizeof(ppi [0])) != 0)
		return g_perf.base_ghz;
	double mhz = 0.0;
	for (uint32_t i = 0; i < g_perf.logical; i++) mhz += ( double ) ppi [i].CurrentMhz;
	return (mhz / ( double ) g_perf.logical) / 1000.0;
}

static void sample_cpu(TmSnapshot *out, TmSnapshot const *prev) {
	TmPerfCpu *c = &out->cpu;
	if (prev) *c = prev->cpu;
	snprintf(c->name, sizeof(c->name), "%s", g_perf.cpu_name);
	c->base_ghz = g_perf.base_ghz, c->sockets = g_perf.sockets, c->cores = g_perf.cores, c->logical = g_perf.logical;
	c->l1_kb = g_perf.l1_kb, c->l2_kb = g_perf.l2_kb, c->l3_kb = g_perf.l3_kb, c->virtualized = g_perf.virtualized;
	c->uptime_sec = GetTickCount64() / 1000ull;

	sample_cpu_cores(c);
	c->freq_ghz = cpu_freq_ghz();

	uint32_t th = 0, hd = 0;
	for (int i = 0; i < out->nproc; i++) th += out->procs [i].threads, hd += out->procs [i].handles;
	c->procs = ( uint32_t ) out->nproc, c->threads = th, c->handles = hd;
	out->total_cpu = c->util_pct;
}

static double standby_modified_gb(void) {
	LocalMemList ml  = {0};
	ULONG        ret = 0;
	if (NtQuerySystemInformation(( SYSTEM_INFORMATION_CLASS ) 80, &ml, sizeof(ml), &ret) < 0) return -1.0;
	ULONG_PTR pages = ml.modified;
	for (int i = 0; i < 8; i++) pages += ml.standby [i];
	return ( double ) pages * 4096.0 / (1024.0 * 1024.0 * 1024.0);
}

static double compressed_gb(TmSnapshot const *out) {
	for (int i = 0; i < out->nproc; i++)
		if (!out->procs [i].exe_path [0] && strcmp(out->procs [i].name, "Memory Compression") == 0)
			return ( double ) out->procs [i].mem_ws / (1024.0 * 1024.0 * 1024.0);
	return 0.0;
}

static void copy_mem_info(TmPerfMem *m) {
	TmPerfMem const *s = &g_perf.mem_info;
	m->installed_gb = s->installed_gb, m->reserved_mb = s->reserved_mb, m->speed_mts = s->speed_mts;
	m->slots_used = s->slots_used, m->slots_total = s->slots_total;
	memcpy(m->form_factor, s->form_factor, sizeof(m->form_factor));
	memcpy(m->mem_type, s->mem_type, sizeof(m->mem_type));
}

static void sample_mem(TmSnapshot *out, TmSnapshot const *prev) {
	TmPerfMem *m = &out->mem;
	if (prev) *m = prev->mem;
	copy_mem_info(m);
	m->compressed_gb  = compressed_gb(out);
	MEMORYSTATUSEX ms = {.dwLength = sizeof(ms)};
	if (GlobalMemoryStatusEx(&ms)) {
		double gb    = 1024.0 * 1024.0 * 1024.0;
		m->total_gb  = ( double ) ms.ullTotalPhys / gb;
		m->avail_gb  = ( double ) ms.ullAvailPhys / gb;
		m->in_use_gb = m->total_gb - m->avail_gb;
		m->pct       = m->total_gb > 0.0 ? (m->in_use_gb / m->total_gb) * 100.0 : ( double ) ms.dwMemoryLoad;
		hist_push(m->hist, ( float ) m->pct);
		out->total_mem = m->pct;
	}
	PERFORMANCE_INFORMATION pi = {.cb = sizeof(pi)};
	if (GetPerformanceInfo(&pi, sizeof(pi))) {
		double ps = ( double ) pi.PageSize, gb = 1024.0 * 1024.0 * 1024.0, mb = 1024.0 * 1024.0;
		m->committed_gb    = (( double ) pi.CommitTotal * ps) / gb,
		m->commit_limit_gb = (( double ) pi.CommitLimit * ps) / gb;
		double sm          = standby_modified_gb();
		m->cached_gb       = sm >= 0.0 ? sm : (( double ) pi.SystemCache * ps) / gb;
		m->paged_mb = (( double ) pi.KernelPaged * ps) / mb, m->nonpaged_mb = (( double ) pi.KernelNonpaged * ps) / mb;
	}
}

static void disk_descriptor(HANDLE h, TmPerfDisk *d) {
	STORAGE_PROPERTY_QUERY spq       = {.PropertyId = StorageDeviceProperty, .QueryType = PropertyStandardQuery};
	uint8_t                buf [512] = {0};
	DWORD                  ret       = 0;
	if (!DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &spq, sizeof(spq), buf, sizeof(buf), &ret, NULL)) return;
	STORAGE_DEVICE_DESCRIPTOR *sd = ( STORAGE_DEVICE_DESCRIPTOR * ) buf;
	if (sd->ProductIdOffset && sd->ProductIdOffset < ret)
		snprintf(d->model, sizeof(d->model), "%s", ( char const * ) (buf + sd->ProductIdOffset));
	if (sd->BusType == BusTypeNvme) {
		snprintf(d->kind, sizeof(d->kind), "SSD (NVMe)");
		return;
	}
	spq.PropertyId                    = StorageDeviceSeekPenaltyProperty;
	DEVICE_SEEK_PENALTY_DESCRIPTOR sp = {0};
	if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &spq, sizeof(spq), &sp, sizeof(sp), &ret, NULL))
		snprintf(d->kind, sizeof(d->kind), sp.IncursSeekPenalty ? "HDD" : "SSD");
}

static void query_disk_meta(HANDLE h, int idx, TmPerfDisk *d) {
	DISK_GEOMETRY_EX geom = {0};
	DWORD            ret  = 0;
	if (DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, NULL, 0, &geom, sizeof(geom), &ret, NULL))
		d->cap_gb = ( double ) geom.DiskSize.QuadPart / (1024.0 * 1024.0 * 1024.0);
	disk_descriptor(h, d);
	if (!d->model [0]) snprintf(d->model, sizeof(d->model), "PhysicalDrive%d", idx);
	if (!d->kind [0]) snprintf(d->kind, sizeof(d->kind), "Disk");
	if (g_perf.disk_info_tick % 10 == 0) tm_info_disk(idx, d);
	snprintf(d->title, sizeof(d->title), d->letters [0] ? "Disk %d (%s)" : "Disk %d", idx, d->letters);
}

static void update_disk_resp(PrevDiskSample const *ps, uint64_t io, uint64_t ic, TmPerfDisk *d) {
	if (!ps->valid || ic <= ps->io_count || io < ps->io_time) return;
	d->avg_resp_ms = ( double ) (io - ps->io_time) / ( double ) (ic - ps->io_count) / 10000.0;
}

static void update_disk_perf(int idx, DISK_PERFORMANCE const *dp, TmPerfDisk *d) {
	PrevDiskSample *ps = &g_perf.prev_disk [idx];
	uint64_t        rb = ( uint64_t ) dp->BytesRead.QuadPart, wb = ( uint64_t ) dp->BytesWritten.QuadPart;
	uint64_t        it = ( uint64_t ) dp->IdleTime.QuadPart, qt = ( uint64_t ) dp->QueryTime.QuadPart;
	uint64_t        io = ( uint64_t ) (dp->ReadTime.QuadPart + dp->WriteTime.QuadPart);
	uint64_t        ic = ( uint64_t ) dp->ReadCount + dp->WriteCount;
	update_disk_resp(ps, io, ic, d);
	if (ps->valid && qt > ps->query_time) {
		double dt     = ( double ) (qt - ps->query_time) / 10000000.0;
		double mb     = 1024.0 * 1024.0;
		d->read_mb_s  = rb >= ps->read_bytes ? (( double ) (rb - ps->read_bytes) / dt) / mb : 0.0;
		d->write_mb_s = wb >= ps->write_bytes ? (( double ) (wb - ps->write_bytes) / dt) / mb : 0.0;
		uint64_t di   = it >= ps->idle_time ? (it - ps->idle_time) : 0;
		uint64_t dq   = qt - ps->query_time;
		double   act  = dq > di ? (( double ) (dq - di) / ( double ) dq) * 100.0 : 0.0;
		d->active_pct = act > 100.0 ? 100.0 : act;
		hist_push(d->hist, ( float ) d->active_pct);
		hist_push_raw(d->read_hist, ( float ) d->read_mb_s);
		hist_push_raw(d->write_hist, ( float ) d->write_mb_s);
	}
	ps->read_bytes = rb, ps->write_bytes = wb, ps->idle_time = it, ps->query_time = qt, ps->valid = true;
	ps->io_time = io, ps->io_count = ic;
}

static bool sample_one_disk(int idx, int slot, TmSnapshot const *prev, TmPerfDisk *d) {
	wchar_t path [64];
	swprintf(path, 64, L"\\\\.\\PhysicalDrive%d", idx);
	HANDLE h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
	if (h == INVALID_HANDLE_VALUE) return false;
	if (prev && slot < prev->ndisk) *d = prev->disks [slot];
	d->index = ( uint32_t ) idx;
	query_disk_meta(h, idx, d);
	DISK_PERFORMANCE dp  = {0};
	DWORD            ret = 0;
	if (DeviceIoControl(h, IOCTL_DISK_PERFORMANCE, NULL, 0, &dp, sizeof(dp), &ret, NULL)) update_disk_perf(idx, &dp, d);
	CloseHandle(h);
	return true;
}

static void sample_disks(TmSnapshot *out, TmSnapshot const *prev) {
	int    nd      = 0;
	double max_pct = 0.0;
	for (int idx = 0; idx < TM_MAX_DISKS; idx++) {
		TmPerfDisk *d = &out->disks [nd];
		if (!sample_one_disk(idx, nd, prev, d)) continue;
		if (d->active_pct > max_pct) max_pct = d->active_pct;
		nd++;
	}
	out->ndisk = nd, out->total_disk = max_pct;
	g_perf.disk_info_tick++;
}

static bool find_prev_nic(uint64_t luid, PrevNicSample *out) {
	for (int i = 0; i < g_perf.nprev_nic; i++) {
		if (g_perf.prev_nic [i].luid == luid) {
			*out = g_perf.prev_nic [i];
			return true;
		}
	}
	return false;
}

static bool nic_row_usable(MIB_IF_ROW2 const *r) {
	if (r->InterfaceAndOperStatusFlags.FilterInterface || r->OperStatus != IfOperStatusUp) return false;
	switch (r->PhysicalMediumType) {
	case NdisPhysicalMedium802_3        :
	case NdisPhysicalMediumNative802_11 :
	case NdisPhysicalMediumBluetooth    :
	case NdisPhysicalMediumWirelessWan  : return true;
	default                             : return false;
	}
}

static double update_one_nic(MIB_IF_ROW2 const *r, double dt_sec, TmPerfNic *n) {
	n->wifi      = (r->PhysicalMediumType == NdisPhysicalMediumNative802_11);
	n->link_mbps = ( double ) r->ReceiveLinkSpeed / 1000000.0;
	w2u8(r->Alias, n->name, sizeof(n->name));
	w2u8(r->Description, n->desc, sizeof(n->desc));
	tm_info_nic(r->InterfaceLuid.Value, n);
	PrevNicSample ps = {0};
	if (dt_sec <= 0.05 || !find_prev_nic(r->InterfaceLuid.Value, &ps)) return 0.0;
	double din   = r->InOctets >= ps.in_octets ? ( double ) (r->InOctets - ps.in_octets) : 0.0;
	double dout  = r->OutOctets >= ps.out_octets ? ( double ) (r->OutOctets - ps.out_octets) : 0.0;
	n->recv_kbps = (din * 8.0 / dt_sec) / 1000.0;
	n->send_kbps = (dout * 8.0 / dt_sec) / 1000.0;
	hist_push_raw(n->recv_hist, ( float ) n->recv_kbps);
	hist_push_raw(n->send_hist, ( float ) n->send_kbps);
	return n->link_mbps > 0.0 ? ((n->recv_kbps + n->send_kbps) / (n->link_mbps * 1000.0)) * 100.0 : 0.0;
}

static void sample_nics(TmSnapshot *out, double dt_sec, TmSnapshot const *prev) {
	PMIB_IF_TABLE2 tbl = NULL;
	if (GetIfTable2(&tbl) != NO_ERROR || !tbl) return;
	tm_info_nic_begin();
	PrevNicSample next_prev [TM_MAX_NICS];
	int           nnext = 0, nn = 0;
	double        max_pct = 0.0;
	for (ULONG i = 0; i < tbl->NumEntries && nn < TM_MAX_NICS; i++) {
		MIB_IF_ROW2 const *r = &tbl->Table [i];
		if (!nic_row_usable(r)) continue;
		TmPerfNic *n = &out->nics [nn];
		if (prev && nn < prev->nnic) *n = prev->nics [nn];
		max_pct             = fmax(max_pct, update_one_nic(r, dt_sec, n));
		next_prev [nnext++] = (PrevNicSample) {r->InterfaceLuid.Value, r->InOctets, r->OutOctets};
		nn++;
	}
	FreeMibTable(tbl);
	memcpy(g_perf.prev_nic, next_prev, ( size_t ) nnext * sizeof(next_prev [0]));
	g_perf.nprev_nic = nnext, out->nnic = nn, out->total_net = fmin(100.0, max_pct);
}

static void spaced_engine_name(wchar_t const *type, char *out, size_t n) {
	char raw [24];
	w2u8(type, raw, sizeof(raw));
	size_t k = 0;
	for (size_t i = 0; raw [i] && k + 2 < n; i++) {
		if (i > 0 && isupper(( unsigned char ) raw [i]) && islower(( unsigned char ) raw [i - 1])) out [k++] = ' ';
		out [k++] = raw [i];
	}
	out [k] = 0;
}

static void gpu_engine_label(wchar_t const *inst, int phys, char *buf, size_t n) {
	wchar_t const *e = wcsstr(inst, L"engtype_");
	char           spaced [40];
	spaced_engine_name(e ? e + 8 : L"", spaced, sizeof(spaced));
	snprintf(buf, n, "GPU %d - %s", phys, spaced);
}

static int instance_kind(wchar_t const *inst) {
	wchar_t const *l    = wcsstr(inst, L"luid_0x");
	unsigned long  high = 0, low = 0;
	if (!l || swscanf(l, L"luid_0x%lx_0x%lx", &high, &low) != 2) return TM_GPU_KIND_GPU;
	return tm_gpu_adapter_kind((LUID) {.LowPart = low, .HighPart = ( LONG ) high});
}

static int gpu_index(wchar_t const *inst) {
	wchar_t const *l    = wcsstr(inst, L"luid_0x");
	unsigned long  high = 0, low = 0;
	if (!l || swscanf(l, L"luid_0x%lx_0x%lx", &high, &low) != 2) return -1;
	for (int i = 0; i < g_perf.ngpu; i++)
		if (g_perf.gpus [i].luid.LowPart == low && ( unsigned long ) g_perf.gpus [i].luid.HighPart == high) return i;
	return -1;
}

static TmProcInfo *find_proc(TmSnapshot *out, uint32_t pid) {
	for (int i = 0; i < out->nproc; i++)
		if (out->procs [i].pid == pid) return &out->procs [i];
	return NULL;
}

static void accum_gpu_proc(TmSnapshot *out, wchar_t const *inst, int phys, double v) {
	wchar_t const *p = wcsstr(inst, L"pid_");
	if (!p) return;
	uint32_t pid = ( uint32_t ) _wtoi(p + 4);
	if (pid <= 4) return;
	TmProcInfo *pi = find_proc(out, pid);
	if (!pi) return;
	double *slot = instance_kind(inst) == TM_GPU_KIND_NPU ? &pi->gpu_npu : &pi->gpu_main;
	*slot        = fmax(*slot, fmin(100.0, v));
	if (phys >= 0 && v > 0.0 && v > pi->gpu_pct) gpu_engine_label(inst, phys, pi->gpu_engine, sizeof(pi->gpu_engine));
	pi->gpu_pct = fmax(pi->gpu_pct, fmin(100.0, v));
}

static void accum_gpu_pdh_items(PDH_FMT_COUNTERVALUE_ITEM_W const *items, DWORD cnt, TmSnapshot *out) {
	for (DWORD i = 0; i < cnt; i++)
		accum_gpu_proc(out, items [i].szName, gpu_index(items [i].szName), items [i].FmtValue.doubleValue);
}

enum
{
	MAX_ENGINES = 256,
};

typedef struct {
	wchar_t key [64];
	wchar_t type [24];
	int     gpu, eng, kind;
	bool    seen, primed;
	int64_t rt, ts, prev_rt, prev_ts;
	double  util;
} Engine;

static Engine g_eng [MAX_ENGINES];
static int    g_neng;

static bool   engine_key(wchar_t const *inst, wchar_t key [64]) {
	wchar_t const *l = wcsstr(inst, L"luid_");
	wchar_t const *t = l ? wcsstr(l, L"_engtype_") : NULL;
	if (!t || t - l >= 64) return false;
	wmemset(key, 0, 64);
	wmemcpy(key, l, ( size_t ) (t - l));
	return true;
}

static Engine *engine_for(wchar_t const *inst) {
	wchar_t key [64];
	if (!engine_key(inst, key)) return NULL;
	for (int i = 0; i < g_neng; i++)
		if (!wcscmp(g_eng [i].key, key)) return &g_eng [i];
	if (g_neng == MAX_ENGINES) return NULL;
	Engine        *e = &g_eng [g_neng++];
	wchar_t const *n = wcsstr(key, L"_eng_");
	*e               = (Engine) {.gpu = gpu_index(inst), .eng = n ? _wtoi(n + 5) : 0, .kind = instance_kind(inst)};
	wcscpy(e->key, key);
	wcsncpy(e->type, wcsstr(inst, L"_engtype_") + 9, 23);
	return e;
}

static void engine_step(Engine *e) {
	if (!e->seen) return;
	if (e->primed && e->rt >= e->prev_rt && e->ts > e->prev_ts)
		e->util = ( double ) (e->rt - e->prev_rt) / ( double ) (e->ts - e->prev_ts) * 100.0;
	e->prev_rt = e->rt, e->prev_ts = e->ts, e->primed = true;
}

static void accum_running(PDH_RAW_COUNTER_ITEM_W const *items, DWORD cnt) {
	for (int i = 0; i < g_neng; i++) g_eng [i].seen = false, g_eng [i].rt = 0;
	for (DWORD i = 0; i < cnt; i++) {
		Engine *e = engine_for(items [i].szName);
		if (!e || items [i].RawValue.CStatus > PDH_CSTATUS_NEW_DATA) continue;
		e->seen = true, e->rt += items [i].RawValue.FirstValue;
		e->ts = (( int64_t ) items [i].RawValue.TimeStamp.dwHighDateTime << 32)
		      | items [i].RawValue.TimeStamp.dwLowDateTime;
	}
	for (int i = 0; i < g_neng; i++) engine_step(&g_eng [i]);
}

static double header_gpu(void) {
	double v = 0.0;
	for (int i = 0; i < g_neng; i++)
		if (g_eng [i].seen && g_eng [i].kind != TM_GPU_KIND_NPU) v = fmax(v, g_eng [i].util);
	return fmin(100.0, v);
}

static bool engine_taken(Engine const *e, Engine const *const *taken, int ntaken) {
	for (int k = 0; k < ntaken; k++)
		if (!wcscmp(taken [k]->type, e->type)) return true;
	return false;
}

static bool engine_eligible(Engine const *e, int gpu, wchar_t const *type) {
	return e->gpu == gpu && e->seen && e->type [0] && (!type || !wcscmp(e->type, type));
}

static Engine const *first_engine(int gpu, wchar_t const *type, Engine const *const *taken, int ntaken) {
	Engine const *best = NULL;
	for (int i = 0; i < g_neng; i++) {
		Engine const *e = &g_eng [i];
		if (!engine_eligible(e, gpu, type) || engine_taken(e, taken, ntaken)) continue;
		if (!best || e->eng < best->eng) best = e;
	}
	return best;
}

static int pick_engines(int gpu, Engine const *out [4]) {
	static wchar_t const *const pref [] = {L"3D", L"Copy", L"VideoEncode", L"VideoDecode"};
	int                         n       = 0;
	for (int i = 0; i < 4; i++) {
		Engine const *e = first_engine(gpu, pref [i], out, n);
		if (e) out [n++] = e;
	}
	for (Engine const *e; n < 4 && (e = first_engine(gpu, NULL, out, n)) != NULL;) out [n++] = e;
	return n;
}

static void gpu_engines(TmPerfGpu *g, int gpu) {
	Engine const *pick [4];
	g->neng = pick_engines(gpu, pick);
	for (int k = 0; k < g->neng; k++) {
		spaced_engine_name(pick [k]->type, g->eng_name [k], sizeof(g->eng_name [k]));
		g->eng_pct [k] = fmin(100.0, pick [k]->util);
		hist_push(g->eng_hist [k], ( float ) g->eng_pct [k]);
	}
	double v = 0.0;
	for (int i = 0; i < g_neng; i++)
		if (g_eng [i].gpu == gpu && g_eng [i].seen) v = fmax(v, g_eng [i].util);
	g->util_pct = fmin(100.0, v);
}

static void sample_running(TmSnapshot *out) {
	DWORD buf_sz = 0, cnt = 0;
	if (!g_perf.rt_counter
	    || PdhGetRawCounterArrayW(g_perf.rt_counter, &buf_sz, &cnt, NULL) != PDH_MORE_DATA
	    || !buf_sz)
		return;
	PDH_RAW_COUNTER_ITEM_W *items = malloc(buf_sz);
	if (!items) return;
	if (PdhGetRawCounterArrayW(g_perf.rt_counter, &buf_sz, &cnt, items) == ERROR_SUCCESS) accum_running(items, cnt);
	free(items);
	out->hdr_gpu = header_gpu();
	for (int i = 0; i < out->ngpu; i++) gpu_engines(&out->gpus [i], i);
}

static PDH_FMT_COUNTERVALUE_ITEM_W *fmt_items(PDH_HCOUNTER c, DWORD *cnt) {
	DWORD buf_sz = 0;
	*cnt         = 0;
	if (!c || PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &buf_sz, cnt, NULL) != PDH_MORE_DATA || !buf_sz)
		return NULL;
	PDH_FMT_COUNTERVALUE_ITEM_W *items = malloc(buf_sz);
	if (items && PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &buf_sz, cnt, items) == ERROR_SUCCESS) return items;
	free(items);
	return NULL;
}

static void adapter_memory(PDH_HCOUNTER c, TmSnapshot *out, bool shared) {
	DWORD                        cnt   = 0;
	PDH_FMT_COUNTERVALUE_ITEM_W *items = fmt_items(c, &cnt);
	if (!items) return;
	double sum [TM_MAX_GPUS] = {0};
	for (DWORD i = 0; i < cnt; i++) {
		int idx = gpu_index(items [i].szName);
		if (idx >= 0 && idx < out->ngpu) sum [idx] += items [i].FmtValue.doubleValue;
	}
	free(items);
	for (int g = 0; g < out->ngpu; g++) {
		double gb                                                              = sum [g] / (1024.0 * 1024.0 * 1024.0);
		*(shared ? &out->gpus [g].shared_used_gb : &out->gpus [g].ded_used_gb) = gb;
	}
}

static void sample_gpu_pdh(TmSnapshot *out) {
	if (!g_perf.pdh_ok || PdhCollectQueryData(g_perf.pdh_query) != ERROR_SUCCESS) return;
	DWORD                        cnt   = 0;
	PDH_FMT_COUNTERVALUE_ITEM_W *items = fmt_items(g_perf.gpu_counter, &cnt);
	if (items) accum_gpu_pdh_items(items, cnt, out);
	free(items);
	adapter_memory(g_perf.ded_counter, out, false);
	adapter_memory(g_perf.shared_counter, out, true);
	sample_running(out);
}

static DWORD WINAPI pdh_thread(LPVOID arg) {
	( void ) arg;
	init_pdh();
	return 0;
}

static void pdh_start(void) {
	if (g_perf.ngpu) g_perf.pdh_thread = CreateThread(NULL, 0, pdh_thread, NULL, 0, NULL);
}

static void pdh_stop(void) {
	if (!g_perf.pdh_thread) return;
	WaitForSingleObject(g_perf.pdh_thread, 5000);
	CloseHandle(g_perf.pdh_thread);
	g_perf.pdh_thread = NULL;
}

static void copy_gpu_info(TmPerfGpu *g, TmPerfGpu const *s) {
	memcpy(g->name, s->name, sizeof(g->name));
	memcpy(g->driver_ver, s->driver_ver, sizeof(g->driver_ver));
	memcpy(g->driver_date, s->driver_date, sizeof(g->driver_date));
	memcpy(g->dx_ver, s->dx_ver, sizeof(g->dx_ver));
	memcpy(g->location, s->location, sizeof(g->location));
	g->ded_total_gb = s->ded_total_gb, g->shared_total_gb = s->shared_total_gb;
	g->reserved_mb = s->reserved_mb, g->dedicated = s->dedicated;
}

static void sample_gpus(TmSnapshot *out, TmSnapshot const *prev) {
	out->ngpu = g_perf.ngpu;
	for (int i = 0; i < g_perf.ngpu; i++) {
		TmPerfGpu *g = &out->gpus [i];
		if (prev && i < prev->ngpu) *g = prev->gpus [i];
		copy_gpu_info(g, &g_perf.gpus [i].info);
		g->has_temp = tm_info_gpu_temp(g_perf.gpus [i].luid, &g->temp_c);
	}
	sample_gpu_pdh(out);
	for (int i = 0; i < out->ngpu; i++) {
		TmPerfGpu *g = &out->gpus [i];
		hist_push(g->hist, ( float ) g->util_pct);
		hist_push_raw(g->ded_hist, ( float ) g->ded_used_gb);
		hist_push_raw(g->shared_hist, ( float ) g->shared_used_gb);
	}
}

void tm_perf_sample(TmSnapshot *out, double dt_sec, TmSnapshot const *prev) {
	sample_cpu(out, prev);
	sample_mem(out, prev);
	sample_disks(out, prev);
	sample_nics(out, dt_sec, prev);
	sample_gpus(out, prev);
}
