#include "tm_app.h"

#include <windows.h>
#include <appmodel.h>
#include <shlwapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TM_MAX_STARTUPS 256

static wchar_t const *const k_tasks_key
  = L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\SystemAppData";

static char *read_text(wchar_t const *path) {
	HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (f == INVALID_HANDLE_VALUE) return NULL;
	DWORD sz  = GetFileSize(f, NULL);
	char *buf = sz > 0 && sz < (4u << 20) ? malloc(( size_t ) sz + 1) : NULL;
	DWORD got = 0;
	if (buf && !ReadFile(f, buf, sz, &got, NULL)) got = 0;
	if (buf) buf [got] = '\0';
	CloseHandle(f);
	return buf;
}

static bool tag_attr(char const *tag, char const *end, char const *name, char *out, int cap) {
	char key [40];
	snprintf(key, sizeof(key), " %s=\"", name);
	char const *p = strstr(tag, key);
	if (!p || p >= end) return false;
	p             += strlen(key);
	char const *q  = strchr(p, '"');
	if (!q || q >= end) return false;
	int n = ( int ) (q - p) < cap - 1 ? ( int ) (q - p) : cap - 1;
	memcpy(out, p, ( size_t ) n);
	out [n] = '\0';
	return true;
}

static char const *tag_begin(char const *xml, char const *from) {
	for (char const *p = from; p > xml; p--)
		if (*p == '<') return p;
	return xml;
}

static char const *find_task_tag(char const *xml, char const *task_id) {
	char key [160];
	snprintf(key, sizeof(key), "TaskId=\"%s\"", task_id);
	char const *hit = strstr(xml, key);
	return hit ? tag_begin(xml, hit) : NULL;
}

static bool package_dir(wchar_t const *family, wchar_t *full, wchar_t *dir) {
	UINT32 n = 0, blen = 0;
	if (GetPackagesByPackageFamily(family, &n, NULL, &blen, NULL) != ERROR_INSUFFICIENT_BUFFER || n == 0) return false;
	PWSTR *names = malloc(n * sizeof(*names));
	WCHAR *buf   = malloc(blen * sizeof(WCHAR));
	bool   ok    = false;
	if (names && buf && GetPackagesByPackageFamily(family, &n, names, &blen, buf) == ERROR_SUCCESS && n > 0) {
		UINT32 dlen = MAX_PATH;
		wcsncpy(full, names [0], 127);
		full [127] = L'\0';
		ok         = GetPackagePathByFullName(names [0], &dlen, dir) == ERROR_SUCCESS;
	}
	free(names);
	free(buf);
	return ok;
}

static bool load_res(wchar_t const *full, wchar_t const *uri, char *out, int cap) {
	wchar_t req [600], res [200] = {0};
	swprintf(req, 600, L"@{%ls?%ls}", full, uri);
	if (FAILED(SHLoadIndirectString(req, res, 200, NULL)) || !res [0]) return false;
	WideCharToMultiByte(CP_UTF8, 0, res, -1, out, cap, NULL, NULL);
	return true;
}

static void resource_uri(wchar_t const *full, wchar_t const *key, wchar_t *uri, int cap) {
	wchar_t name [128];
	wcsncpy(name, full, 127);
	name [127]  = L'\0';
	wchar_t *us = wcschr(name, L'_');
	if (us) *us = L'\0';
	if (key [0] == L'/') swprintf(uri, ( size_t ) cap, L"ms-resource://%ls%ls", name, key);
	else if (wcschr(key, L'/')) swprintf(uri, ( size_t ) cap, L"ms-resource://%ls/%ls", name, key);
	else swprintf(uri, ( size_t ) cap, L"ms-resource://%ls/Resources/%ls", name, key);
}

static void resolve_name(wchar_t const *full, char const *raw, char *out, int cap) {
	out [0] = '\0';
	if (strncmp(raw, "ms-resource:", 12) != 0) {
		snprintf(out, ( size_t ) cap, "%s", raw);
		return;
	}
	wchar_t wraw [200], uri [400];
	MultiByteToWideChar(CP_UTF8, 0, raw, -1, wraw, 200);
	if (wcsncmp(wraw + 12, L"//", 2) == 0 && load_res(full, wraw, out, cap)) return;
	resource_uri(full, wraw + 12, uri, 400);
	if (!load_res(full, uri, out, cap)) load_res(full, wraw, out, cap);
}

static void element_text(char const *xml, char const *open, char *out, int cap) {
	char const *p = strstr(xml, open);
	char const *q = p ? strchr(p + strlen(open), '<') : NULL;
	out [0]       = '\0';
	if (!q) return;
	p     += strlen(open);
	int n  = ( int ) (q - p) < cap - 1 ? ( int ) (q - p) : cap - 1;
	memcpy(out, p, ( size_t ) n);
	out [n] = '\0';
}

static void manifest_names(wchar_t const *full, char const *xml, TmStartupInfo *s) {
	char raw [200];
	element_text(xml, "<PublisherDisplayName>", raw, sizeof(raw));
	resolve_name(full, raw, s->publisher, sizeof(s->publisher));
	if (s->name [0]) return;
	char const *props = strstr(xml, "<Properties>");
	if (props) element_text(props, "<DisplayName>", raw, sizeof(raw));
	if (props) resolve_name(full, raw, s->name, sizeof(s->name));
}

static void app_executable(char const *xml, char const *tag, char *exe, int cap) {
	char const *app = tag;
	while (app > xml && strncmp(app, "<Application ", 13) != 0) app--;
	char const *aend = strchr(app, '>');
	if (aend) tag_attr(app, aend, "Executable", exe, cap);
}

static void fill_from_manifest(wchar_t const *full, wchar_t const *dir, char const *task_id, TmStartupInfo *s) {
	wchar_t mpath [MAX_PATH + 24];
	swprintf(mpath, MAX_PATH + 24, L"%ls\\AppxManifest.xml", dir);
	char *xml = read_text(mpath);
	if (!xml) return;
	char const *tag = find_task_tag(xml, task_id);
	char const *end = tag ? strchr(tag, '>') : NULL;
	char        raw [200], exe [200] = {0};
	if (end && tag_attr(tag, end, "DisplayName", raw, sizeof(raw))) resolve_name(full, raw, s->name, sizeof(s->name));
	if (end && !tag_attr(tag, end, "Executable", exe, sizeof(exe))) app_executable(xml, tag, exe, sizeof(exe));
	manifest_names(full, xml, s);
	if (exe [0]) {
		char dir8 [MAX_PATH * 3];
		WideCharToMultiByte(CP_UTF8, 0, dir, -1, dir8, sizeof(dir8), NULL, NULL);
		snprintf(s->exe_path, sizeof(s->exe_path), "%s\\%s", dir8, exe);
	}
	free(xml);
}

static void add_task(HKEY tasks, wchar_t const *family, wchar_t const *task, TmSnapshot *out) {
	HKEY    hk = NULL;
	wchar_t sub [320];
	swprintf(sub, 320, L"%ls\\%ls", family, task);
	if (RegOpenKeyExW(tasks, sub, 0, KEY_READ, &hk) != ERROR_SUCCESS) return;
	DWORD state = 0, sz = sizeof(state), tp = 0;
	bool  has = RegQueryValueExW(hk, L"State", NULL, &tp, ( LPBYTE ) &state, &sz) == ERROR_SUCCESS && tp == REG_DWORD;
	RegCloseKey(hk);
	if (!has || out->nstartup >= TM_MAX_STARTUPS) return;
	TmStartupInfo *s = &out->startups [out->nstartup++];
	memset(s, 0, sizeof(*s));
	s->source  = TM_STARTUP_PACKAGED;
	s->enabled = state == 2 || state == 4;
	char t8 [128];
	WideCharToMultiByte(CP_UTF8, 0, task, -1, t8, sizeof(t8), NULL, NULL);
	snprintf(s->value_name, sizeof(s->value_name), "%ls|%s", family, t8);
	wchar_t full [128] = {0}, dir [MAX_PATH] = {0};
	if (package_dir(family, full, dir)) fill_from_manifest(full, dir, t8, s);
	if (!s->name [0]) snprintf(s->name, sizeof(s->name), "%s", t8);
	snprintf(s->impact, sizeof(s->impact), s->enabled ? "Not measured" : "None");
}

static void add_family(HKEY tasks, wchar_t const *family, TmSnapshot *out) {
	HKEY fk = NULL;
	if (RegOpenKeyExW(tasks, family, 0, KEY_READ, &fk) != ERROR_SUCCESS) return;
	for (DWORD i = 0;; i++) {
		wchar_t task [128];
		DWORD   n = 128;
		if (RegEnumKeyExW(fk, i, task, &n, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
		add_task(tasks, family, task, out);
	}
	RegCloseKey(fk);
}

bool tm_pkg_family_display(wchar_t const *family, char *out, int cap) {
	wchar_t full [128] = {0}, dir [MAX_PATH] = {0}, mpath [MAX_PATH + 24];
	out [0] = '\0';
	if (!package_dir(family, full, dir)) return false;
	swprintf(mpath, MAX_PATH + 24, L"%ls\\AppxManifest.xml", dir);
	char *xml = read_text(mpath);
	if (!xml) return false;
	char        raw [200];
	char const *props = strstr(xml, "<Properties>");
	if (props) element_text(props, "<DisplayName>", raw, sizeof(raw));
	if (props) resolve_name(full, raw, out, cap);
	free(xml);
	return out [0] != '\0';
}

void tm_pkg_startups(TmSnapshot *out) {
	HKEY tasks = NULL;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, k_tasks_key, 0, KEY_READ, &tasks) != ERROR_SUCCESS) return;
	for (DWORD i = 0;; i++) {
		wchar_t family [160];
		DWORD   n = 160;
		if (RegEnumKeyExW(tasks, i, family, &n, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
		add_family(tasks, family, out);
	}
	RegCloseKey(tasks);
}

bool tm_pkg_set_startup(char const *value_name, bool enable) {
	wchar_t wv [300], sub [400];
	MultiByteToWideChar(CP_UTF8, 0, value_name, -1, wv, 300);
	wchar_t *bar = wcschr(wv, L'|');
	if (!bar) return false;
	*bar = L'\\';
	swprintf(sub, 400, L"%ls\\%ls", k_tasks_key, wv);
	HKEY hk = NULL;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, KEY_SET_VALUE, &hk) != ERROR_SUCCESS) return false;
	DWORD state = enable ? 2 : 1, once = 1;
	bool  ok = RegSetValueExW(hk, L"State", 0, REG_DWORD, ( BYTE const * ) &state, sizeof(state)) == ERROR_SUCCESS;
	if (enable) RegSetValueExW(hk, L"UserEnabledStartupOnce", 0, REG_DWORD, ( BYTE const * ) &once, sizeof(once));
	RegCloseKey(hk);
	return ok;
}
