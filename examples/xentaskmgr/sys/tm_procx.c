#include <windows.h>
#include <shellapi.h>
#include <wtsapi32.h>

#include "tm_app.h"

#include <stdio.h>
#include <wchar.h>

typedef struct WinFind {
	DWORD pid;
	HWND  found;
} WinFind;

static BOOL CALLBACK find_main_window(HWND hwnd, LPARAM lp) {
	WinFind *f   = ( WinFind * ) lp;
	DWORD    pid = 0;
	GetWindowThreadProcessId(hwnd, &pid);
	if (pid != f->pid || GetWindow(hwnd, GW_OWNER) || !IsWindowVisible(hwnd)) return TRUE;
	LONG ex = GetWindowLongW(hwnd, GWL_EXSTYLE);
	if ((ex & WS_EX_TOOLWINDOW) && !(ex & WS_EX_APPWINDOW)) return TRUE;
	f->found = hwnd;
	return FALSE;
}

static HWND proc_main_window(uint32_t pid) {
	WinFind f = {pid, NULL};
	EnumWindows(find_main_window, ( LPARAM ) &f);
	return f.found;
}

bool tm_proc_switch_to(uint32_t pid) {
	HWND h = proc_main_window(pid);
	if (!h) return false;
	if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
	return SetForegroundWindow(h) != FALSE;
}

bool tm_proc_window_cmd(uint32_t pid, int cmd) {
	HWND h = proc_main_window(pid);
	if (!h) return false;
	if (cmd == 0) return SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE) != FALSE;
	return ShowWindow(h, cmd == 1 ? SW_MINIMIZE : SW_MAXIMIZE) != FALSE;
}

static bool debugger_command(wchar_t *out, DWORD cap) {
	DWORD   bytes = cap * sizeof(wchar_t);
	LSTATUS st    = RegGetValueW(
	  HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\AeDebug", L"Debugger",
	  RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, NULL, out, &bytes
	);
	return st == ERROR_SUCCESS && out [0];
}

bool tm_proc_has_debugger(void) {
	static ULONGLONG checked;
	static bool      has;
	ULONGLONG        now = GetTickCount64();
	if (!checked || now - checked > 10000) {
		wchar_t cmd [512];
		has     = debugger_command(cmd, 512);
		checked = now;
	}
	return has;
}

bool tm_proc_debug(uint32_t pid) {
	wchar_t fmt [512], cmd [600];
	if (!debugger_command(fmt, 512)) return false;
	SECURITY_ATTRIBUTES sa  = {sizeof(sa), NULL, TRUE};
	HANDLE              evt = CreateEventW(&sa, TRUE, FALSE, NULL);
	if (!evt) return false;
	_snwprintf(cmd, 600, fmt, ( long ) pid, ( long ) ( intptr_t ) evt);
	cmd [599]              = 0;
	STARTUPINFOW        si = {.cb = sizeof(si)};
	PROCESS_INFORMATION pi = {0};
	bool                ok = CreateProcessW(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi) != FALSE;
	if (ok) {
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
	}
	CloseHandle(evt);
	return ok;
}

bool tm_proc_get_affinity(uint32_t pid, uint64_t *proc_mask, uint64_t *sys_mask) {
	HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (!h) return false;
	DWORD_PTR pm = 0, sm = 0;
	bool      ok = GetProcessAffinityMask(h, &pm, &sm) != FALSE;
	CloseHandle(h);
	*proc_mask = pm;
	*sys_mask  = sm;
	return ok;
}

bool tm_proc_set_affinity(uint32_t pid, uint64_t mask) {
	HANDLE h = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (!h) return false;
	bool ok = mask && SetProcessAffinityMask(h, ( DWORD_PTR ) mask) != FALSE;
	CloseHandle(h);
	return ok;
}

bool tm_proc_set_uac_virt(uint32_t pid, bool enable) {
	HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (!h) return false;
	HANDLE tok = NULL;
	bool   ok  = false;
	if (OpenProcessToken(h, TOKEN_ADJUST_DEFAULT | TOKEN_QUERY, &tok)) {
		DWORD v = enable ? 1u : 0u;
		ok      = SetTokenInformation(tok, TokenVirtualizationEnabled, &v, sizeof(v)) != FALSE;
		CloseHandle(tok);
	}
	CloseHandle(h);
	return ok;
}

bool tm_proc_feedback(void) {
	return ( INT_PTR ) ShellExecuteW(NULL, L"open", L"feedback-hub:", NULL, NULL, SW_SHOWNORMAL) > 32;
}

bool tm_session_logoff(uint32_t session_id) {
	return WTSLogoffSession(WTS_CURRENT_SERVER_HANDLE, session_id, FALSE) != FALSE;
}

bool tm_session_message(uint32_t session_id, char const *title, char const *text) {
	wchar_t wt [128], wx [1024];
	MultiByteToWideChar(CP_UTF8, 0, title && title [0] ? title : "Message", -1, wt, 128);
	MultiByteToWideChar(CP_UTF8, 0, text ? text : "", -1, wx, 1024);
	DWORD resp = 0;
	return WTSSendMessageW(
			 WTS_CURRENT_SERVER_HANDLE, session_id, wt, ( DWORD ) (wcslen(wt) * sizeof(wchar_t)), wx,
			 ( DWORD ) (wcslen(wx) * sizeof(wchar_t)), MB_OK, 0, &resp, FALSE
		   )
	    != FALSE;
}

bool tm_session_connect(uint32_t session_id) {
	return WTSConnectSessionW(session_id, WTSGetActiveConsoleSessionId(), L"", TRUE) != FALSE;
}
