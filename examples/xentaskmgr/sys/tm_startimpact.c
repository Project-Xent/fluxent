#include "tm_app.h"

#include <windows.h>
#include <sddl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SI_MAX_PROCS 512

typedef struct SiProc {
	char     name [260];
	char     start [40];
	char     parent_start [40];
	uint32_t pid;
	uint32_t ppid;
	double   cpu_us;
	double   disk_bytes;
} SiProc;

typedef struct SiData {
	SiProc *procs;
	int     n;
} SiData;

static bool user_sid(wchar_t *out, int cap) {
	HANDLE tok = NULL;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
	BYTE  buf [256];
	DWORD len = 0;
	bool  ok  = GetTokenInformation(tok, TokenUser, buf, sizeof(buf), &len);
	CloseHandle(tok);
	wchar_t *s = NULL;
	if (!ok || !ConvertSidToStringSidW((( TOKEN_USER * ) buf)->User.Sid, &s)) return false;
	wcsncpy(out, s, ( size_t ) cap - 1);
	out [cap - 1] = L'\0';
	LocalFree(s);
	return true;
}

static bool newest_file(wchar_t *out, int cap) {
	wchar_t sid [128], path [MAX_PATH], win [MAX_PATH];
	if (!user_sid(sid, 128) || !GetWindowsDirectoryW(win, MAX_PATH)) return false;
	FILETIME best  = {0};
	bool     found = false;
	for (int i = 1; i <= 5; i++) {
		WIN32_FILE_ATTRIBUTE_DATA fa;
		swprintf(path, MAX_PATH, L"%ls\\system32\\WDI\\LogFiles\\StartupInfo\\%ls_StartupInfo%d.xml", win, sid, i);
		if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fa)) continue;
		if (found && CompareFileTime(&fa.ftLastWriteTime, &best) <= 0) continue;
		best  = fa.ftLastWriteTime;
		found = true;
		wcsncpy(out, path, ( size_t ) cap - 1);
		out [cap - 1] = L'\0';
	}
	return found;
}

static char *read_utf16_file(wchar_t const *path) {
	HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (f == INVALID_HANDLE_VALUE) return NULL;
	DWORD    sz = GetFileSize(f, NULL), got = 0;
	wchar_t *w = sz >= 2 && sz < (8u << 20) ? calloc(sz / 2 + 1, sizeof(wchar_t)) : NULL;
	if (w && !ReadFile(f, w, sz, &got, NULL)) got = 0;
	CloseHandle(f);
	if (!w) return NULL;
	int   n   = WideCharToMultiByte(CP_UTF8, 0, w, ( int ) (got / 2), NULL, 0, NULL, NULL);
	char *out = n > 0 ? malloc(( size_t ) n + 1) : NULL;
	if (out) out [WideCharToMultiByte(CP_UTF8, 0, w, ( int ) (got / 2), out, n, NULL, NULL)] = '\0';
	free(w);
	return out;
}

static void copy_between(char const *p, char const *end, char const *open, char close, char *out, int cap) {
	out [0]       = '\0';
	char const *a = strstr(p, open);
	if (!a || a >= end) return;
	a             += strlen(open);
	char const *b  = strchr(a, close);
	if (!b || b > end) return;
	int n = ( int ) (b - a) < cap - 1 ? ( int ) (b - a) : cap - 1;
	memcpy(out, a, ( size_t ) n);
	out [n] = '\0';
}

static double number_after(char const *p, char const *end, char const *open) {
	char buf [40];
	copy_between(p, end, open, '<', buf, sizeof(buf));
	char const *gt = strchr(buf, '>');
	return strtod(gt ? gt + 1 : buf, NULL);
}

static void parse_proc(char const *p, char const *end, SiProc *sp) {
	char num [24];
	copy_between(p, end, "Name=\"", '"', sp->name, sizeof(sp->name));
	copy_between(p, end, "PID=\"", '"', num, sizeof(num));
	sp->pid = ( uint32_t ) strtoul(num, NULL, 10);
	copy_between(p, end, "<StartTime>", '<', sp->start, sizeof(sp->start));
	copy_between(p, end, "<ParentStartTime>", '<', sp->parent_start, sizeof(sp->parent_start));
	copy_between(p, end, "<ParentPID>", '<', num, sizeof(num));
	sp->ppid       = ( uint32_t ) strtoul(num, NULL, 10);
	sp->disk_bytes = number_after(p, end, "<DiskUsage");
	sp->cpu_us     = number_after(p, end, "<CpuUsage");
}

static SiData load_startup_info(void) {
	SiData  d = {0};
	wchar_t path [MAX_PATH];
	char   *xml = newest_file(path, MAX_PATH) ? read_utf16_file(path) : NULL;
	if (!xml) return d;
	d.procs = calloc(SI_MAX_PROCS, sizeof(SiProc));
	for (char const *p = xml; d.procs && d.n < SI_MAX_PROCS && (p = strstr(p, "<Process ")) != NULL;) {
		char const *end = strstr(p, "</Process>");
		if (!end) break;
		parse_proc(p, end, &d.procs [d.n++]);
		p = end;
	}
	free(xml);
	return d;
}

static bool is_child(SiProc const *c, SiProc const *parent) {
	return c->ppid == parent->pid && !strcmp(c->parent_start, parent->start);
}

static void add_tree(SiData const *d, int idx, int depth, double *cpu, double *disk) {
	*cpu  += d->procs [idx].cpu_us;
	*disk += d->procs [idx].disk_bytes;
	if (depth >= 8) return;
	for (int i = 0; i < d->n; i++)
		if (i != idx && is_child(&d->procs [i], &d->procs [idx])) add_tree(d, i, depth + 1, cpu, disk);
}

static char const *impact_level(double cpu_us, double disk_bytes) {
	double ms = cpu_us / 1000.0, mb = disk_bytes / (1024.0 * 1024.0);
	if (ms > 1000.0 || mb > 3.0) return "High";
	if (ms < 300.0 && mb < 0.292) return "Low";
	return "Medium";
}

static void apply_entry(SiData const *d, TmStartupInfo *s) {
	double cpu = 0.0, disk = 0.0;
	bool   hit = false;
	for (int i = 0; i < d->n; i++) {
		if (_stricmp(d->procs [i].name, s->exe_path)) continue;
		add_tree(d, i, 0, &cpu, &disk);
		hit = true;
	}
	if (hit) snprintf(s->impact, sizeof(s->impact), "%s", impact_level(cpu, disk));
}

void tm_startup_impacts(TmSnapshot *out) {
	SiData d = load_startup_info();
	for (int i = 0; d.procs && i < out->nstartup; i++)
		if (out->startups [i].enabled && out->startups [i].exe_path [0]) apply_entry(&d, &out->startups [i]);
	free(d.procs);
}
