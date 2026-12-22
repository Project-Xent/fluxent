#include "tm_app.h"

#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <appmodel.h>
#include <sddl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define FILE_CACHE_CAP 512
#define SID_CACHE_CAP  64
#define WIN_PID_CAP    256

typedef struct FileCacheEntry {
	uint64_t hash;
	char     path [260];
	char     disp [128];
	char     pub [96];
} FileCacheEntry;

typedef struct IconCacheEntry {
	uint64_t    hash;
	char        path [260];
	XtkResource res;
} IconCacheEntry;

typedef struct SidCacheEntry {
	uint8_t sid_bytes [68];
	DWORD   sid_len;
	char    short_name [64];
	char    full_name [64];
} SidCacheEntry;

#define PIC_CACHE_CAP 16

typedef struct PicCacheEntry {
	char        user [64];
	XtkResource res;
} PicCacheEntry;

static PicCacheEntry   g_pic_cache [PIC_CACHE_CAP];
static int             g_pic_count;
static FileCacheEntry *g_file_cache;
static int             g_file_count;
static IconCacheEntry *g_icon_cache;
static int             g_icon_count;
static XtkResource     g_def_icon;
static bool            g_def_icon_tried;
static SidCacheEntry  *g_sid_cache;
static int             g_sid_count;
static uint32_t        g_win_pids [WIN_PID_CAP];
static char            g_win_titles [WIN_PID_CAP][128];
static TmWindowInfo    g_wins [TM_MAX_WINDOWS];
static int             g_nwins;
static uint32_t        g_vis_pids [1024];
static int             g_vis_count;
static int             g_win_pid_count;

static uint64_t        fnv1a_str(char const *s) {
	uint64_t h = 14695981039346656037ull;
	for (; s && *s; s++) {
		h ^= ( unsigned char ) *s;
		h *= 1099511628211ull;
	}
	return h;
}

static void wide_to_utf8(wchar_t const *ws, char *out, int cap) {
	if (!out || cap <= 0) return;
	out [0] = '\0';
	if (!ws || !ws [0]) return;
	WideCharToMultiByte(CP_UTF8, 0, ws, -1, out, cap, NULL, NULL);
}

static void utf8_to_wide(char const *s, wchar_t *out, int cap) {
	if (!out || cap <= 0) return;
	out [0] = L'\0';
	if (!s || !s [0]) return;
	MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
}

static bool is_app_window(HWND hwnd) {
	if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != NULL) return false;
	LONG ex = GetWindowLongW(hwnd, GWL_EXSTYLE);
	if ((ex & WS_EX_TOOLWINDOW) && !(ex & WS_EX_APPWINDOW)) return false;
	DWORD cloaked = 0;
	if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) return false;
	RECT rc;
	return GetWindowRect(hwnd, &rc) && rc.right > rc.left && rc.bottom > rc.top;
}

static BOOL CALLBACK enum_win_cb(HWND hwnd, LPARAM lp) {
	( void ) lp;
	DWORD pid = 0;
	GetWindowThreadProcessId(hwnd, &pid);
	if (pid && IsWindowVisible(hwnd) && g_vis_count < ( int ) (sizeof(g_vis_pids) / sizeof(g_vis_pids [0])))
		g_vis_pids [g_vis_count++] = pid;
	if (!is_app_window(hwnd) || !pid) return TRUE;
	wchar_t wt [128] = {0};
	InternalGetWindowText(hwnd, wt, 128);
	if (wt [0] && g_nwins < TM_MAX_WINDOWS) {
		g_wins [g_nwins].pid = pid;
		wide_to_utf8(wt, g_wins [g_nwins++].title, 128);
	}
	if (g_win_pid_count >= WIN_PID_CAP) return TRUE;
	for (int i = 0; i < g_win_pid_count; i++)
		if (g_win_pids [i] == pid) return TRUE;
	int slot               = g_win_pid_count++;
	g_win_pids [slot]      = pid;
	g_win_titles [slot][0] = '\0';
	wide_to_utf8(wt, g_win_titles [slot], 128);
	return TRUE;
}

void tm_cache_init(void) {
	if (!g_file_cache) g_file_cache = calloc(FILE_CACHE_CAP, sizeof(*g_file_cache));
	if (!g_icon_cache) g_icon_cache = calloc(FILE_CACHE_CAP, sizeof(*g_icon_cache));
	if (!g_sid_cache) g_sid_cache = calloc(SID_CACHE_CAP, sizeof(*g_sid_cache));
	g_file_count     = 0;
	g_icon_count     = 0;
	g_def_icon       = 0;
	g_def_icon_tried = false;
	g_sid_count      = 0;
}

void tm_cache_shutdown(void) {
	for (int i = 0; i < g_pic_count; i++)
		if (g_pic_cache [i].res) flux_image_resfree(g_pic_cache [i].res);
	g_pic_count = 0;
	for (int i = 0; i < g_icon_count; i++)
		if (g_icon_cache [i].res) flux_image_resfree(g_icon_cache [i].res);
	if (g_def_icon) flux_image_resfree(g_def_icon);
	free(g_file_cache);
	free(g_icon_cache);
	free(g_sid_cache);
	g_file_cache     = NULL;
	g_icon_cache     = NULL;
	g_sid_cache      = NULL;
	g_file_count     = 0;
	g_icon_count     = 0;
	g_def_icon       = 0;
	g_def_icon_tried = false;
	g_sid_count      = 0;
}

void tm_cache_begin_frame(void) {
	g_win_pid_count = 0;
	g_vis_count     = 0;
	g_nwins         = 0;
	EnumWindows(enum_win_cb, 0);
}

int tm_cache_windows(TmWindowInfo *out, int cap) {
	int n = g_nwins < cap ? g_nwins : cap;
	memcpy(out, g_wins, ( size_t ) n * sizeof(*out));
	return n;
}

bool tm_cache_pid_visible(uint32_t pid) {
	for (int i = 0; i < g_vis_count; i++)
		if (g_vis_pids [i] == pid) return true;
	return false;
}

bool tm_cache_pid_has_window(uint32_t pid) {
	for (int i = 0; i < g_win_pid_count; i++)
		if (g_win_pids [i] == pid) return true;
	return false;
}

bool tm_cache_pid_window(uint32_t pid, char *title, int cap) {
	if (title && cap > 0) title [0] = '\0';
	for (int i = 0; i < g_win_pid_count; i++) {
		if (g_win_pids [i] != pid) continue;
		if (title && cap > 0 && g_win_titles [i][0]) snprintf(title, ( size_t ) cap, "%s", g_win_titles [i]);
		return true;
	}
	return false;
}

static bool icon_bitmap_info(HBITMAP bmp, BITMAPINFO *bi, int *w, int *h) {
	BITMAP bm = {0};
	if (!bmp || !GetObjectW(bmp, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) return false;
	*w                          = bm.bmWidth > 64 ? 64 : bm.bmWidth;
	*h                          = bm.bmHeight > 64 ? 64 : bm.bmHeight;
	bi->bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
	bi->bmiHeader.biWidth       = *w;
	bi->bmiHeader.biHeight      = -*h;
	bi->bmiHeader.biPlanes      = 1;
	bi->bmiHeader.biBitCount    = 32;
	bi->bmiHeader.biCompression = BI_RGB;
	return true;
}

static bool pixels_have_alpha(uint8_t const *px, int count) {
	for (int i = 0; i < count; i++)
		if (px [i * 4 + 3] != 0u) return true;
	return false;
}

static void apply_icon_mask(HDC dc, HBITMAP mask, BITMAPINFO *bi, uint8_t *px, int w, int h) {
	if (!mask) return;
	uint8_t *m = calloc(( size_t ) w * ( size_t ) h, 4u);
	if (!m) return;
	if (GetDIBits(dc, mask, 0, ( UINT ) h, m, bi, DIB_RGB_COLORS)) {
		int total = w * h;
		for (int i = 0; i < total; i++) px [i * 4 + 3] = m [i * 4] == 0u ? 255u : 0u;
	}
	free(m);
}

static XtkResource upload_hicon_color(ICONINFO const *ii) {
	BITMAPINFO bi = {0};
	int        w = 0, h = 0;
	if (!icon_bitmap_info(ii->hbmColor, &bi, &w, &h)) return 0;
	HDC         dc  = GetDC(NULL);
	uint8_t    *px  = dc ? calloc(( size_t ) w * ( size_t ) h, 4u) : NULL;
	XtkResource res = 0;
	if (px && GetDIBits(dc, ii->hbmColor, 0, ( UINT ) h, px, &bi, DIB_RGB_COLORS)) {
		if (!pixels_have_alpha(px, w * h)) apply_icon_mask(dc, ii->hbmMask, &bi, px, w, h);
		res = flux_image_respixels(px, ( uint32_t ) w, ( uint32_t ) h, ( uint32_t ) w * 4u, FLUX_PIXEL_BGRA8);
	}
	free(px);
	if (dc) ReleaseDC(NULL, dc);
	return res;
}

static XtkResource upload_hicon(HICON icon) {
	ICONINFO ii = {0};
	if (!icon || !GetIconInfo(icon, &ii)) return 0;
	XtkResource res = upload_hicon_color(&ii);
	if (ii.hbmColor) DeleteObject(ii.hbmColor);
	if (ii.hbmMask) DeleteObject(ii.hbmMask);
	return res;
}

XtkResource tm_cache_app_icon(void) {
	static XtkResource res;
	static bool        tried;
	if (tried) return res;
	tried      = true;
	HICON icon = LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, 0);
	res        = upload_hicon(icon);
	if (icon) DestroyIcon(icon);
	return res;
}

static XtkResource fallback_exe_icon(void) {
	if (g_def_icon_tried) return g_def_icon;
	g_def_icon_tried = true;
	SHFILEINFOW sfi  = {0};
	UINT        fl   = SHGFI_ICON | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES;
	if (SHGetFileInfoW(L".exe", FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi), fl) && sfi.hIcon) {
		g_def_icon = upload_hicon(sfi.hIcon);
		DestroyIcon(sfi.hIcon);
	}
	return g_def_icon;
}

static int find_icon_cache(uint64_t h, char const *path) {
	for (int i = 0; i < g_icon_count; i++)
		if (g_icon_cache [i].hash == h && strcmp(g_icon_cache [i].path, path) == 0) return i;
	return -1;
}

static wchar_t *user_sid_string(wchar_t const *user) {
	BYTE         sid [SECURITY_MAX_SID_SIZE];
	wchar_t      dom [256];
	DWORD        sid_len = sizeof(sid), dom_len = 256;
	SID_NAME_USE use;
	wchar_t     *text = NULL;
	if (!LookupAccountNameW(NULL, user, sid, &sid_len, dom, &dom_len, &use)) return NULL;
	return ConvertSidToStringSidW(sid, &text) ? text : NULL;
}

static bool account_picture_path(wchar_t const *sid_text, char *out, int cap) {
	static wchar_t const *const sizes [] = {L"Image96", L"Image64", L"Image48", L"Image448"};
	wchar_t                     key [256];
	swprintf(key, 256, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\AccountPicture\\Users\\%ls", sid_text);
	wchar_t path [260];
	for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes [0]); i++) {
		DWORD len = sizeof(path);
		if (RegGetValueW(HKEY_LOCAL_MACHINE, key, sizes [i], RRF_RT_REG_SZ, NULL, path, &len) != ERROR_SUCCESS)
			continue;
		wide_to_utf8(path, out, cap);
		return out [0] != '\0';
	}
	return false;
}

static XtkResource load_user_picture(char const *user) {
	wchar_t wuser [64];
	char    path [260];
	utf8_to_wide(user, wuser, 64);
	wchar_t *sid = user_sid_string(wuser);
	if (!sid) return 0;
	bool found = account_picture_path(sid, path, sizeof(path));
	LocalFree(sid);
	return found ? flux_image_respath(path) : 0;
}

XtkResource tm_cache_user_picture(char const *user) {
	if (!user || !user [0]) return 0;
	for (int i = 0; i < g_pic_count; i++)
		if (strcmp(g_pic_cache [i].user, user) == 0) return g_pic_cache [i].res;
	XtkResource res = load_user_picture(user);
	if (g_pic_count < PIC_CACHE_CAP) {
		snprintf(g_pic_cache [g_pic_count].user, sizeof(g_pic_cache [0].user), "%s", user);
		g_pic_cache [g_pic_count++].res = res;
	}
	return res;
}

static IID const k_iid_image_factory = {
  0xbcc18b79, 0xba16, 0x442f, {0x80, 0xc4, 0x8a, 0x59, 0xc3, 0x0c, 0x46, 0x3b}
};

static char *read_all(wchar_t const *path) {
	HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (f == INVALID_HANDLE_VALUE) return NULL;
	DWORD sz = GetFileSize(f, NULL), got = 0;
	char *buf = sz != INVALID_FILE_SIZE && sz < (8u << 20) ? malloc(( size_t ) sz + 1) : NULL;
	if (buf && !ReadFile(f, buf, sz, &got, NULL)) got = 0;
	CloseHandle(f);
	if (buf) buf [got] = '\0';
	return buf;
}

static bool xml_attr(char const *tag, char const *end, char const *name, char *out, int cap) {
	char key [32];
	snprintf(key, sizeof(key), " %s=\"", name);
	char const *p = strstr(tag, key);
	if (!p || p > end) return false;
	p             += strlen(key);
	char const *q  = strchr(p, '"');
	if (!q || q > end || q - p >= cap) return false;
	memcpy(out, p, ( size_t ) (q - p));
	out [q - p] = '\0';
	return true;
}

static bool app_matches(char const *tag, char const *rel, char *id, int cap) {
	char const *end = strchr(tag, '>');
	char        exe [260];
	return end
	    && xml_attr(tag, end, "Executable", exe, sizeof(exe))
	    && _stricmp(exe, rel) == 0
	    && xml_attr(tag, end, "Id", id, cap);
}

static bool manifest_app_id(wchar_t const *dir, char const *rel, char *id, int cap) {
	wchar_t mpath [MAX_PATH + 24];
	swprintf(mpath, MAX_PATH + 24, L"%ls\\AppxManifest.xml", dir);
	char *xml   = read_all(mpath);
	bool  found = false;
	for (char const *t = xml ? strstr(xml, "<Application ") : NULL; t && !found; t = strstr(t + 1, "<Application "))
		found = app_matches(t, rel, id, cap);
	free(xml);
	return found;
}

static bool packaged_aumid(wchar_t const *path, wchar_t *aumid, int cap) {
	wchar_t const *p     = StrStrIW(path, L"\\WindowsApps\\");
	wchar_t const *slash = p ? wcschr(p + 13, L'\\') : NULL;
	if (!slash || slash - (p + 13) >= 128 || slash - path >= MAX_PATH) return false;
	wchar_t full [128], dir [MAX_PATH], fam [128], wid [128];
	wmemcpy(full, p + 13, ( size_t ) (slash - (p + 13)));
	full [slash - (p + 13)] = L'\0';
	wmemcpy(dir, path, ( size_t ) (slash - path));
	dir [slash - path] = L'\0';
	UINT32 n           = 128;
	char   rel [260], id [128];
	if (PackageFamilyNameFromFullName(full, &n, fam) != ERROR_SUCCESS) return false;
	WideCharToMultiByte(CP_UTF8, 0, slash + 1, -1, rel, sizeof(rel), NULL, NULL);
	if (!manifest_app_id(dir, rel, id, sizeof(id))) return false;
	MultiByteToWideChar(CP_UTF8, 0, id, -1, wid, 128);
	swprintf(aumid, ( size_t ) cap, L"%ls!%ls", fam, wid);
	return true;
}

static FluxPixelFormat hbitmap_format(uint8_t const *px, size_t count) {
	for (size_t i = 0; i < count; i++, px += 4)
		if (px [0] > px [3] || px [1] > px [3] || px [2] > px [3]) return FLUX_PIXEL_BGRA8;
	return FLUX_PIXEL_BGRA8_PREMUL;
}

static XtkResource upload_hbitmap(HBITMAP bmp) {
	BITMAP bm = {0};
	if (!GetObjectW(bmp, sizeof(bm), &bm) || bm.bmBitsPixel != 32) return 0;
	int        w = bm.bmWidth, h = abs(bm.bmHeight);
	BITMAPINFO bi = {
	  .bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = w, .biHeight = -h, .biPlanes = 1, .biBitCount = 32}
    };
	HDC         dc  = GetDC(NULL);
	uint8_t    *px  = dc ? calloc(( size_t ) w * ( size_t ) h, 4u) : NULL;
	XtkResource res = 0;
	if (px && GetDIBits(dc, bmp, 0, ( UINT ) h, px, &bi, DIB_RGB_COLORS) == h)
		res = flux_image_respixels(
		  px, ( uint32_t ) w, ( uint32_t ) h, ( uint32_t ) w * 4u, hbitmap_format(px, ( size_t ) w * ( size_t ) h)
		);
	free(px);
	if (dc) ReleaseDC(NULL, dc);
	return res;
}

static XtkResource aumid_icon(wchar_t const *aumid) {
	wchar_t parse [320];
	swprintf(parse, 320, L"shell:AppsFolder\\%ls", aumid);
	HRESULT                 co  = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	IShellItemImageFactory *fac = NULL;
	HBITMAP                 bmp = NULL;
	XtkResource             res = 0;
	if (SUCCEEDED(SHCreateItemFromParsingName(parse, NULL, &k_iid_image_factory, ( void ** ) &fac))) {
		if (SUCCEEDED(fac->lpVtbl->GetImage(fac, (SIZE) {32, 32}, SIIGBF_ICONONLY, &bmp)) && bmp)
			res = upload_hbitmap(bmp);
		fac->lpVtbl->Release(fac);
	}
	if (bmp) DeleteObject(bmp);
	if (SUCCEEDED(co)) CoUninitialize();
	return res;
}

static XtkResource packaged_icon(wchar_t const *path) {
	wchar_t aumid [300];
	return packaged_aumid(path, aumid, 300) ? aumid_icon(aumid) : 0;
}

typedef struct AumidIcon {
	char        aumid [160];
	XtkResource res;
} AumidIcon;

static AumidIcon   g_aumid_icons [64];
static int         g_aumid_count;

static XtkResource lookup_aumid_icon(char const *aumid) {
	for (int i = 0; i < g_aumid_count; i++)
		if (_stricmp(g_aumid_icons [i].aumid, aumid) == 0) return g_aumid_icons [i].res;
	wchar_t w [160];
	utf8_to_wide(aumid, w, 160);
	XtkResource res = aumid_icon(w);
	if (g_aumid_count < 64) {
		snprintf(g_aumid_icons [g_aumid_count].aumid, sizeof(g_aumid_icons [0].aumid), "%s", aumid);
		g_aumid_icons [g_aumid_count++].res = res;
	}
	return res;
}

XtkResource tm_cache_proc_icon(char const *aumid, char const *exe_path) {
	XtkResource res = aumid && aumid [0] ? lookup_aumid_icon(aumid) : 0;
	return res ? res : tm_cache_icon(exe_path);
}

static XtkResource file_icon(wchar_t const *wpath) {
	XtkResource res = packaged_icon(wpath);
	SHFILEINFOW sfi = {0};
	if (res || GetFileAttributesW(wpath) == INVALID_FILE_ATTRIBUTES) return res;
	if (!SHGetFileInfoW(wpath, 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON) || !sfi.hIcon) return 0;
	res = upload_hicon(sfi.hIcon);
	DestroyIcon(sfi.hIcon);
	return res;
}

XtkResource tm_cache_icon(char const *exe_path) {
	if (!exe_path || !exe_path [0] || !g_icon_cache) return fallback_exe_icon();
	uint64_t h   = fnv1a_str(exe_path);
	int      hit = find_icon_cache(h, exe_path);
	if (hit >= 0) return g_icon_cache [hit].res ? g_icon_cache [hit].res : fallback_exe_icon();

	wchar_t wpath [260];
	utf8_to_wide(exe_path, wpath, 260);
	XtkResource res = file_icon(wpath);
	if (g_icon_count < FILE_CACHE_CAP) {
		IconCacheEntry *e = &g_icon_cache [g_icon_count++];
		e->hash           = h;
		snprintf(e->path, sizeof(e->path), "%s", exe_path);
		e->res = res;
	}
	return res ? res : fallback_exe_icon();
}

static bool ver_query_field(void const *buf, DWORD lang_cp, wchar_t const *key, char *out, int cap) {
	wchar_t  sub [128];
	wchar_t *val = NULL;
	UINT     len = 0;
	swprintf(
	  sub, 128, L"\\StringFileInfo\\%04x%04x\\%ls", ( unsigned ) (lang_cp & 0xffffu), ( unsigned ) (lang_cp >> 16), key
	);
	if (!VerQueryValueW(buf, sub, ( void ** ) &val, &len) || !val || !len) return false;
	wide_to_utf8(val, out, cap);
	return out [0] != '\0';
}

static bool ver_query_chain(void const *buf, DWORD lang_cp, wchar_t const *key, char *out, int cap) {
	static DWORD const fallback [] = {0x04b00409u, 0x04e40409u, 0x00000409u};
	if (lang_cp && ver_query_field(buf, lang_cp, key, out, cap)) return true;
	for (size_t i = 0; i < sizeof(fallback) / sizeof(fallback [0]); i++)
		if (ver_query_field(buf, fallback [i], key, out, cap)) return true;
	return false;
}

static void read_file_version_strings(wchar_t const *wpath, char *disp, int disp_cap, char *pub, int pub_cap) {
	DWORD handle = 0;
	DWORD sz     = GetFileVersionInfoSizeW(wpath, &handle);
	if (!sz || sz > 1048576u) return;
	void *buf = malloc(sz);
	if (!buf) return;

	struct LangCp {
		WORD lang;
		WORD cp;
	}    *trans   = NULL;

	UINT  tlen    = 0;
	bool  queried = GetFileVersionInfoW(wpath, 0, sz, buf)
	             && VerQueryValueW(buf, L"\\VarFileInfo\\Translation", ( void ** ) &trans, &tlen);
	DWORD lcp     = queried && tlen >= 4 ? (( DWORD ) trans [0].cp << 16) | trans [0].lang : 0;
	ver_query_chain(buf, lcp, L"FileDescription", disp, disp_cap);
	ver_query_chain(buf, lcp, L"CompanyName", pub, pub_cap);
	free(buf);
}

static int find_file_cache(uint64_t h, char const *path) {
	for (int i = 0; i < g_file_count; i++)
		if (g_file_cache [i].hash == h && strcmp(g_file_cache [i].path, path) == 0) return i;
	return -1;
}

static void copy_out_str(char *dst, int cap, char const *src) {
	if (dst && cap > 0) snprintf(dst, ( size_t ) cap, "%s", src);
}

void tm_cache_query_file(char const *path, char *disp, int disp_cap, char *pub, int pub_cap) {
	copy_out_str(disp, disp_cap, "");
	copy_out_str(pub, pub_cap, "");
	if (!path || !path [0] || !g_file_cache) return;
	uint64_t h   = fnv1a_str(path);
	int      hit = find_file_cache(h, path);
	if (hit >= 0) {
		copy_out_str(disp, disp_cap, g_file_cache [hit].disp);
		copy_out_str(pub, pub_cap, g_file_cache [hit].pub);
		return;
	}
	wchar_t wpath [260];
	utf8_to_wide(path, wpath, 260);
	char d [128] = {0}, p [96] = {0};
	read_file_version_strings(wpath, d, sizeof(d), p, sizeof(p));
	if (g_file_count < FILE_CACHE_CAP) {
		FileCacheEntry *e = &g_file_cache [g_file_count++];
		e->hash           = h;
		snprintf(e->path, sizeof(e->path), "%s", path);
		snprintf(e->disp, sizeof(e->disp), "%s", d);
		snprintf(e->pub, sizeof(e->pub), "%s", p);
	}
	copy_out_str(disp, disp_cap, d);
	copy_out_str(pub, pub_cap, p);
}

static void resolve_sid_names(PSID sid, char *short_out, char *full_out, int cap) {
	wchar_t      name [64] = {0}, dom [64] = {0};
	DWORD        nl = 64, dl = 64;
	SID_NAME_USE use = SidTypeUnknown;
	if (!LookupAccountSidW(NULL, sid, name, &nl, dom, &dl, &use)) {
		snprintf(short_out, ( size_t ) cap, "SYSTEM");
		snprintf(full_out, ( size_t ) cap, "NT AUTHORITY\\SYSTEM");
		return;
	}
	wide_to_utf8(name, short_out, cap);
	char dom8 [64] = {0};
	wide_to_utf8(dom, dom8, sizeof(dom8));
	if (dom8 [0]) snprintf(full_out, ( size_t ) cap, "%s\\%s", dom8, short_out);
	else snprintf(full_out, ( size_t ) cap, "%s", short_out);
}

static int find_sid_cache(PSID sid, DWORD slen) {
	for (int i = 0; i < g_sid_count; i++)
		if (g_sid_cache [i].sid_len == slen && memcmp(g_sid_cache [i].sid_bytes, sid, slen) == 0) return i;
	return -1;
}

void tm_cache_sid_name(void *sid_ptr, bool full_account, char *out, int cap) {
	copy_out_str(out, cap, "");
	PSID sid = ( PSID ) sid_ptr;
	if (!sid || !IsValidSid(sid) || !g_sid_cache) return;
	DWORD slen = GetLengthSid(sid);
	if (slen > sizeof(g_sid_cache [0].sid_bytes)) return;
	int hit = find_sid_cache(sid, slen);
	if (hit >= 0) {
		copy_out_str(out, cap, full_account ? g_sid_cache [hit].full_name : g_sid_cache [hit].short_name);
		return;
	}
	char sname [64] = {0}, fname [64] = {0};
	resolve_sid_names(sid, sname, fname, 64);
	if (g_sid_count < SID_CACHE_CAP) {
		SidCacheEntry *e = &g_sid_cache [g_sid_count++];
		e->sid_len       = slen;
		memcpy(e->sid_bytes, sid, slen);
		snprintf(e->short_name, sizeof(e->short_name), "%s", sname);
		snprintf(e->full_name, sizeof(e->full_name), "%s", fname);
	}
	copy_out_str(out, cap, full_account ? fname : sname);
}
