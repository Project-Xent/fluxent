#include "tm_app.h"
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <appmodel.h>
#include <stdlib.h>
#include <wchar.h>
#include <stdio.h>
#include <string.h>

typedef struct AppName {
	char aumid [128];
	char path [260];
	char name [128];
	bool has_args;
} AppName;

static AppName    g_apps [1024];
static int        g_napps;
static ULONGLONG  g_built;
static bool       g_com;

static GUID const k_apps_folder = {
  0x1e87508d, 0x89c2, 0x42f0, {0x8a, 0x7e, 0x64, 0x5a, 0x0f, 0x50, 0xca, 0x58}
};
static GUID const k_bhid_enum = {
  0x94f60519, 0x2850, 0x4924, {0xaa, 0x5a, 0xd1, 0x5e, 0x84, 0x86, 0x80, 0x39}
};
static IID const k_iid_item2 = {
  0x7e9fb0d3, 0x919f, 0x4307, {0xab, 0x2e, 0x9b, 0x18, 0x60, 0x31, 0x0c, 0x93}
};
static IID const k_iid_item = {
  0x43826d1e, 0xe718, 0x42ee, {0xbc, 0x55, 0xa1, 0xe2, 0x61, 0xc3, 0x7b, 0xfe}
};
static IID const k_iid_enum = {
  0x70629033, 0xe363, 0x4a28, {0xa5, 0x67, 0x0d, 0xb7, 0x80, 0x06, 0xe6, 0xd7}
};
static PROPERTYKEY const k_aumid = {
  {0x9f4c2855, 0x9f79, 0x4b39, {0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3}},
  5
};
static PROPERTYKEY const k_target = {
  {0xb9b4b3fc, 0x2b51, 0x4a42, {0xb5, 0xd8, 0x32, 0x41, 0x46, 0xaf, 0xcf, 0x25}},
  2
};
static PROPERTYKEY const k_args = {
  {0x436f2667, 0x14e2, 0x4feb, {0xb3, 0x0a, 0x14, 0x6c, 0x53, 0xb5, 0xb6, 0x74}},
  100
};

static void wide_out(LPWSTR w, char *out, int cap) {
	out [0] = 0;
	if (!w) return;
	WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, NULL, NULL);
	CoTaskMemFree(w);
}

static void prop_utf8(IShellItem2 *it, PROPERTYKEY const *k, char *out, int cap) {
	LPWSTR w = NULL;
	if (FAILED(IShellItem2_GetString(it, k, &w))) w = NULL;
	wide_out(w, out, cap);
}

static void add_app(IShellItem2 *it, void *ctx) {
	( void ) ctx;
	if (g_napps >= ( int ) (sizeof(g_apps) / sizeof(g_apps [0]))) return;
	AppName *a = &g_apps [g_napps];
	LPWSTR   w = NULL;
	if (FAILED(IShellItem2_GetDisplayName(it, SIGDN_NORMALDISPLAY, &w))) return;
	wide_out(w, a->name, sizeof(a->name));
	char args [8];
	prop_utf8(it, &k_aumid, a->aumid, sizeof(a->aumid));
	prop_utf8(it, &k_target, a->path, sizeof(a->path));
	prop_utf8(it, &k_args, args, sizeof(args));
	a->has_args = args [0] != 0;
	g_napps++;
}

typedef void (*AppVisit)(IShellItem2 *it, void *ctx);

static void  enum_apps(IEnumShellItems *en, AppVisit fn, void *ctx) {
	IShellItem *child = NULL;
	while (IEnumShellItems_Next(en, 1, &child, NULL) == S_OK) {
		IShellItem2 *it2 = NULL;
		if (SUCCEEDED(IShellItem_QueryInterface(child, &k_iid_item2, ( void ** ) &it2))) {
			fn(it2, ctx);
			IShellItem2_Release(it2);
		}
		IShellItem_Release(child);
	}
}

static bool walk_apps(AppVisit fn, void *ctx) {
	IShellItem      *folder = NULL;
	IEnumShellItems *en     = NULL;
	if (FAILED(SHGetKnownFolderItem(&k_apps_folder, KF_FLAG_DEFAULT, NULL, &k_iid_item, ( void ** ) &folder)))
		return false;
	bool ok = SUCCEEDED(IShellItem_BindToHandler(folder, NULL, &k_bhid_enum, &k_iid_enum, ( void ** ) &en));
	if (ok) enum_apps(en, fn, ctx);
	if (ok) IEnumShellItems_Release(en);
	IShellItem_Release(folder);
	return ok;
}

void tm_appnames_refresh(void) {
	ULONGLONG now = GetTickCount64();
	if (g_built && now - g_built < 60000) return;
	g_built = now;
	if (!g_com) g_com = SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED));
	g_napps = 0;
	walk_apps(add_app, NULL);
}

typedef struct PkgWalk {
	TmPkgApp *out;
	int       cap;
	int       n;
} PkgWalk;

static TmPkgApp *pkg_slot(PkgWalk *w, wchar_t const *family) {
	for (int i = 0; i < w->n; i++)
		if (!_wcsicmp(w->out [i].family, family)) return &w->out [i];
	if (w->n >= w->cap) return NULL;
	TmPkgApp *p = &w->out [w->n++];
	memset(p, 0, sizeof(*p));
	wcsncpy(p->family, family, 127);
	return p;
}

static void add_pkg(IShellItem2 *it, void *ctx) {
	LPWSTR aumid = NULL, name = NULL;
	if (FAILED(IShellItem2_GetString(it, &k_aumid, &aumid))) return;
	wchar_t *bang = wcschr(aumid, L'!');
	if (bang) *bang = L'\0';
	TmPkgApp *p = bang ? pkg_slot(ctx, aumid) : NULL;
	if (p && !p->napps++ && SUCCEEDED(IShellItem2_GetDisplayName(it, SIGDN_NORMALDISPLAY, &name)))
		wide_out(name, p->name, sizeof(p->name));
	CoTaskMemFree(aumid);
}

int tm_appnames_packages(TmPkgApp *out, int cap) {
	PkgWalk w = {out, cap, 0};
	walk_apps(add_pkg, &w);
	char pkg [128];
	for (int i = 0; i < w.n; i++)
		if (out [i].napps > 1 && tm_pkg_family_display(out [i].family, pkg, sizeof(pkg)))
			snprintf(out [i].name, sizeof(out [i].name), "%s", pkg);
	return w.n;
}

static AppName const *find_by_aumid(char const *aumid) {
	for (int i = 0; i < g_napps; i++)
		if (_stricmp(g_apps [i].aumid, aumid) == 0) return &g_apps [i];
	return NULL;
}

static AppName const *find_by_path(char const *exe) {
	AppName const *best = NULL;
	for (int i = 0; i < g_napps; i++) {
		AppName const *a = &g_apps [i];
		if (!a->path [0] || _stricmp(a->path, exe) != 0) continue;
		if (!best || (best->has_args && !a->has_args)) best = a;
	}
	return best;
}

void tm_appname_find(char const *aumid, char const *exe, char *out, int cap) {
	AppName const *a = aumid [0] ? find_by_aumid(aumid) : (exe [0] ? find_by_path(exe) : NULL);
	snprintf(out, ( size_t ) cap, "%s", a ? a->name : "");
}

typedef struct ManifestName {
	char aumid [128];
	char name [128];
} ManifestName;

static ManifestName g_man [128];
static int          g_nman;

static char        *read_small_file(wchar_t const *path) {
	HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (f == INVALID_HANDLE_VALUE) return NULL;
	DWORD size = GetFileSize(f, NULL), got = 0;
	char *buf = size < (1u << 20) ? malloc(size + 1) : NULL;
	if (buf && ReadFile(f, buf, size, &got, NULL)) buf [got] = 0;
	else free(buf), buf = NULL;
	CloseHandle(f);
	return buf;
}

static bool app_display_attr(char const *xml, char const *app_id, char *out, size_t cap) {
	char want [160];
	snprintf(want, sizeof(want), " Id=\"%s\"", app_id);
	for (char const *t = strstr(xml, "<Application "); t; t = strstr(t + 1, "<Application ")) {
		char const *end = strchr(t, '>');
		char const *id  = strstr(t, want);
		if (!end || !id || id > end) continue;
		char const *d = strstr(end, "DisplayName=\"");
		char const *q = d ? strchr(d + 13, '"') : NULL;
		if (!q) return false;
		snprintf(out, cap, "%.*s", ( int ) (q - d - 13), d + 13);
		return true;
	}
	return false;
}

static bool load_indirect(wchar_t const *full, wchar_t const *uri, char *out, int cap) {
	wchar_t src [512], res [256];
	swprintf(src, 512, L"@{%ls?%ls}", full, uri);
	if (FAILED(SHLoadIndirectString(src, res, 256, NULL))) return false;
	WideCharToMultiByte(CP_UTF8, 0, res, -1, out, cap, NULL, NULL);
	return true;
}

static void resource_uri(wchar_t const *pkg, wchar_t const *rest, wchar_t *uri) {
	if (rest [0] == L'/' && rest [1] == L'/') swprintf(uri, 512, L"ms-resource:%ls", rest);
	else if (rest [0] == L'/') swprintf(uri, 512, L"ms-resource://%ls%ls", pkg, rest);
	else swprintf(uri, 512, L"ms-resource://%ls/resources/%ls", pkg, rest);
}

static void resolve_display(wchar_t const *full, char const *val, char *out, int cap) {
	if (_strnicmp(val, "ms-resource:", 12) != 0) {
		snprintf(out, ( size_t ) cap, "%s", val);
		return;
	}
	wchar_t pkg [128], rest [256], uri [512];
	swprintf(pkg, 128, L"%ls", full);
	wchar_t *us = wcschr(pkg, L'_');
	if (us) *us = 0;
	MultiByteToWideChar(CP_UTF8, 0, val + 12, -1, rest, 256);
	resource_uri(pkg, rest, uri);
	if (load_indirect(full, uri, out, cap)) return;
	swprintf(uri, 512, L"ms-resource://%ls/%ls", pkg, rest);
	if (!load_indirect(full, uri, out, cap)) out [0] = 0;
}

static void manifest_lookup(HANDLE h, char const *aumid, char *out, int cap) {
	wchar_t full [256], path [MAX_PATH + 32];
	UINT32  fl = 256, pl = MAX_PATH;
	char    val [256];
	out [0]          = 0;
	char const *bang = strchr(aumid, '!');
	if (!bang || GetPackageFullName(h, &fl, full) != ERROR_SUCCESS) return;
	if (GetPackagePathByFullName(full, &pl, path) != ERROR_SUCCESS) return;
	wcscat(path, L"\\AppxManifest.xml");
	char *xml = read_small_file(path);
	if (xml && app_display_attr(xml, bang + 1, val, sizeof(val))) resolve_display(full, val, out, cap);
	free(xml);
}

typedef struct PkgPublisher {
	wchar_t full [128];
	char    name [96];
} PkgPublisher;

static PkgPublisher g_pub [64];
static int          g_npub;

static void         publisher_lookup(wchar_t const *full, char *out, int cap) {
	wchar_t path [MAX_PATH + 32];
	UINT32  pl = MAX_PATH;
	char    val [256];
	out [0] = 0;
	if (GetPackagePathByFullName(full, &pl, path) != ERROR_SUCCESS) return;
	wcscat(path, L"\\AppxManifest.xml");
	char       *xml = read_small_file(path);
	char const *d   = xml ? strstr(xml, "<PublisherDisplayName>") : NULL;
	char const *e   = d ? strstr(d, "</PublisherDisplayName>") : NULL;
	if (e) {
		snprintf(val, sizeof(val), "%.*s", ( int ) (e - d - 22), d + 22);
		resolve_display(full, val, out, cap);
	}
	free(xml);
}

void tm_package_publisher(void *h, char *out, int cap) {
	wchar_t full [128];
	UINT32  fl = 128;
	out [0]    = 0;
	if (GetPackageFullName(h, &fl, full) != ERROR_SUCCESS) return;
	for (int i = 0; i < g_npub; i++) {
		if (wcscmp(g_pub [i].full, full) != 0) continue;
		snprintf(out, ( size_t ) cap, "%s", g_pub [i].name);
		return;
	}
	publisher_lookup(full, out, cap);
	if (g_npub >= ( int ) (sizeof(g_pub) / sizeof(g_pub [0]))) return;
	wcscpy(g_pub [g_npub].full, full);
	snprintf(g_pub [g_npub].name, sizeof(g_pub [0].name), "%s", out);
	g_npub++;
}

void tm_appname_manifest(void *h, char const *aumid, char *out, int cap) {
	for (int i = 0; i < g_nman; i++) {
		if (strcmp(g_man [i].aumid, aumid) != 0) continue;
		snprintf(out, ( size_t ) cap, "%s", g_man [i].name);
		return;
	}
	manifest_lookup(h, aumid, out, cap);
	if (g_nman >= ( int ) (sizeof(g_man) / sizeof(g_man [0]))) return;
	snprintf(g_man [g_nman].aumid, sizeof(g_man [0].aumid), "%s", aumid);
	snprintf(g_man [g_nman].name, sizeof(g_man [0].name), "%s", out);
	g_nman++;
}
