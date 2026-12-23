#include "flux_window_internal.h"
#include "a11y/flux_uia_internal.h"
#include "fluxent/flux_gfx.h"
#include "fluxent/flux_popup.h"
#include "popup/flux_menu_internal.h"
#include "runtime/flux_anim_driver.h"
#include "theme/flux_theme_contrast.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <objbase.h>

#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include <dwmapi.h>
#include <windowsx.h>

#ifndef WINVER
  #define WINVER 0x0602
#endif
#include <winuser.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
  #define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_SYSTEMBACKDROP_TYPE
  #define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif
#ifndef DWMWA_USE_HOSTBACKDROPBRUSH
  #define DWMWA_USE_HOSTBACKDROPBRUSH 17
#endif
#ifndef WS_EX_NOREDIRECTIONBITMAP
  #define WS_EX_NOREDIRECTIONBITMAP 0x00200000l
#endif
#ifndef DM_POINTERHITTEST
  #define DM_POINTERHITTEST 0x0250
#endif
#ifndef PT_TOUCHPAD
  #define PT_TOUCHPAD 5
#endif

#define DWMSBT_NONE            0
#define DWMSBT_MAINWINDOW      2
#define DWMSBT_TRANSIENTWINDOW 3
#define DWMSBT_TABBEDWINDOW    4
#define FLUX_WINDOW_DEFAULT_W  800
#define FLUX_WINDOW_DEFAULT_H  600

static wchar_t const    FLUX_WND_CLASS [] = L"FluXentWindowClass";
static bool             class_registered  = false;

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

typedef struct WindowMessage {
	FluxWindow *win;
	HWND        hwnd;
	UINT        msg;
	WPARAM      wp;
	LPARAM      lp;
} WindowMessage;

typedef struct WindowContactPointer {
	FluxWindow       *win;
	HWND              hwnd;
	UINT              msg;
	UINT32            flags;
	UINT32            pid;
	FluxPointerEvent *ev;
} WindowContactPointer;

static DWORD os_build(void) {
	static DWORD build = 0;
	if (build) return build;
	OSVERSIONINFOW vi      = {0};
	vi.dwOSVersionInfoSize = sizeof(vi);
	HMODULE nt             = GetModuleHandleW(L"ntdll.dll");
	if (nt) {
		typedef LONG(WINAPI * rtl_get_version_t)(OSVERSIONINFOW *);
		rtl_get_version_t p = ( rtl_get_version_t ) GetProcAddress(nt, "RtlGetVersion");
		if (p) p(&vi);
	}
	build = vi.dwBuildNumber ? vi.dwBuildNumber : 1;
	return build;
}

static bool os_supports_backdrop(void) { return os_build() >= 22621; }

typedef enum MenuTheme
{
	MENU_THEME_DEFAULT = 0,
	MENU_THEME_DARK    = 2,
	MENU_THEME_LIGHT   = 3,
} MenuTheme;

typedef int(WINAPI *set_preferred_app_mode_t)(int);
typedef void(WINAPI *flush_menu_themes_t)(void);

static void menu_set_theme(MenuTheme theme) {
	static MenuTheme current = MENU_THEME_DEFAULT;
	/* uxtheme exports these by ordinal only. Before 1903, ordinal 135 is AllowDarkModeForApp, which takes a BOOL. */
	if (theme == current || os_build() < 18362) return;
	HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
	if (!ux) return;
	set_preferred_app_mode_t set   = ( set_preferred_app_mode_t ) ( void * ) GetProcAddress(ux, MAKEINTRESOURCEA(135));
	flush_menu_themes_t      flush = ( flush_menu_themes_t ) ( void * ) GetProcAddress(ux, MAKEINTRESOURCEA(136));
	if (!set || !flush) return;
	set(theme);
	flush();
	current = theme;
}

static void window_apply_menu_theme(FluxWindow const *win) {
	if (flux_theme_systemcontrast()) menu_set_theme(MENU_THEME_DEFAULT);
	else menu_set_theme(win->config.dark_mode ? MENU_THEME_DARK : MENU_THEME_LIGHT);
}

/* The menu theme is process-wide, so it follows the active window. */
void flux_window_syncmenutheme(FluxWindow const *win) {
	HWND  active = GetForegroundWindow();
	DWORD pid    = 0;
	if (active) GetWindowThreadProcessId(active, &pid);
	if (active == win->hwnd || pid != GetCurrentProcessId()) window_apply_menu_theme(win);
}

static void window_apply_backdrop(FluxWindow *win, int backdrop_type);

char const *flux_icon_fontfamily(void) { return os_build() >= 22000 ? "Segoe Fluent Icons" : "Segoe MDL2 Assets"; }

static void setup_dwm_backdrop(FluxWindow *win) {
	flux_window_setdark(win, win->config.dark_mode);
	flux_window_setbackdrop(win, win->config.backdrop);
}

static float window_dpi_scale(FluxWindow const *win) {
	float scale = win->dpi.dpi_x / FLUX_DPI_BASE;
	return scale > 0.0f ? scale : 1.0f;
}

static void window_emit_pointer(FluxWindow *win, FluxPointerEvent const *ev) {
	if (win->on_pointer) win->on_pointer(win->pointer_ctx, ev);
}

static HCURSOR window_cursor_handle(FluxWindow *win, int cursor_type) {
	switch (cursor_type) {
	case FLUX_CURSOR_IBEAM  : return win->cursor_ibeam;
	case FLUX_CURSOR_HAND   : return win->cursor_hand;
	case FLUX_CURSOR_SIZEWE : return win->cursor_sizewe;
	default                 : return win->cursor_arrow;
	}
}

static FluxPointerType window_pointer_device(POINTER_INPUT_TYPE type) {
	if (type == PT_TOUCH) return FLUX_POINTER_TOUCH;
	if (type == PT_PEN) return FLUX_POINTER_PEN;
	return FLUX_POINTER_MOUSE;
}

static uint32_t window_pointer_buttons(UINT32 flags) {
	uint32_t buttons = 0;
	if (flags & POINTER_FLAG_FIRSTBUTTON) buttons |= FLUX_POINTER_BUTTON_LEFT;
	if (flags & POINTER_FLAG_SECONDBUTTON) buttons |= FLUX_POINTER_BUTTON_RIGHT;
	if (flags & POINTER_FLAG_THIRDBUTTON) buttons |= FLUX_POINTER_BUTTON_MIDDLE;
	return buttons;
}

static void window_client_point_from_lparam(HWND hwnd, LPARAM lp, FluxWindow const *win, float *out_x, float *out_y) {
	POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
	ScreenToClient(hwnd, &pt);
	float scale = window_dpi_scale(win);
	*out_x      = ( float ) pt.x / scale;
	*out_y      = ( float ) pt.y / scale;
}

static void window_enable_pointer_input(HWND hwnd) {
	typedef BOOL(WINAPI * PFN_EnableMouseInPointer)(BOOL);

	HMODULE user32 = GetModuleHandleW(L"user32.dll");
	if (user32) {
		PFN_EnableMouseInPointer p_emip
		  = ( PFN_EnableMouseInPointer ) ( void * ) GetProcAddress(user32, "EnableMouseInPointer");
		if (p_emip) p_emip(TRUE);
	}

	GESTURECONFIG gc = {0, 0, GC_ALLGESTURES};
	SetGestureConfig(hwnd, 0, 1, &gc, sizeof(GESTURECONFIG));
}

static LRESULT window_on_set_cursor(FluxWindow *win, LPARAM lp) {
	if (LOWORD(lp) != HTCLIENT) return 0;
	SetCursor(window_cursor_handle(win, win->cursor_type));
	return TRUE;
}

static bool window_rect_contains_pt(FluxRect const *r, float x, float y) {
	return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h;
}

static LRESULT window_on_nccalcsize(FluxWindow *win, HWND hwnd, WPARAM wp, LPARAM lp) {
	if (!win->title_bar_extended || !wp) return DefWindowProcW(hwnd, WM_NCCALCSIZE, wp, lp);
	NCCALCSIZE_PARAMS *p       = ( NCCALCSIZE_PARAMS * ) lp;
	LONG               req_top = p->rgrc [0].top;
	LRESULT            ret     = DefWindowProcW(hwnd, WM_NCCALCSIZE, wp, lp);
	if (IsZoomed(hwnd)) {
		UINT dpi        = win->dpi.dpi_x > 0.0f ? ( UINT ) win->dpi.dpi_x : 96;
		int  fy         = GetSystemMetricsForDpi(SM_CYFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
		p->rgrc [0].top = req_top + fy;
	}
	else { p->rgrc [0].top = req_top; }
	return ret;
}

static LRESULT window_on_minmax(FluxWindow *win, HWND hwnd, WPARAM wp, LPARAM lp) {
	LRESULT     ret = DefWindowProcW(hwnd, WM_GETMINMAXINFO, wp, lp);
	MINMAXINFO *mm  = ( MINMAXINFO * ) lp;
	MONITORINFO mi  = {.cbSize = sizeof(mi)};
	if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) return ret;
	UINT dpi            = win->dpi.dpi_x > 0.0f ? ( UINT ) win->dpi.dpi_x : 96;
	int  pad            = GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
	int  fx             = GetSystemMetricsForDpi(SM_CXFRAME, dpi) + pad;
	int  fy             = GetSystemMetricsForDpi(SM_CYFRAME, dpi) + pad;
	mm->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left - fx;
	mm->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top - fy;
	mm->ptMaxSize.x     = mi.rcWork.right - mi.rcWork.left + 2 * fx;
	mm->ptMaxSize.y     = mi.rcWork.bottom - mi.rcWork.top + 2 * fy;
	return ret;
}

static bool window_hittest_top_border(FluxWindow *win, HWND hwnd, POINT pt, LRESULT *result) {
	UINT dpi = win->dpi.dpi_x > 0.0f ? ( UINT ) win->dpi.dpi_x : 96;
	int  rb  = GetSystemMetricsForDpi(SM_CYFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
	if (pt.y < 0 || pt.y >= rb) return false;
	RECT rc = {0};
	GetClientRect(hwnd, &rc);
	*result = pt.x < rb ? HTTOPLEFT : pt.x >= rc.right - rb ? HTTOPRIGHT : HTTOP;
	return true;
}

static bool window_hittest_drag(FluxWindow *win, float x, float y, LRESULT *result) {
	if (!window_rect_contains_pt(&win->title_bar_drag, x, y)) return false;
	for (int i = 0; i < win->title_bar_pass_count; i++)
		if (window_rect_contains_pt(&win->title_bar_pass [i], x, y)) {
			*result = HTCLIENT;
			return true;
		}
	*result = HTCAPTION;
	return true;
}

static bool window_on_nc_hittest(FluxWindow *win, HWND hwnd, LPARAM lp, LRESULT *result) {
	if (!win->title_bar_active && !win->title_bar_extended) return false;

	POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
	ScreenToClient(hwnd, &pt);
	float scale = window_dpi_scale(win);
	float x     = ( float ) pt.x / scale;
	float y     = ( float ) pt.y / scale;

	if (win->title_bar_extended
	    && win->config.resizable
	    && !IsZoomed(hwnd)
	    && window_hittest_top_border(win, hwnd, pt, result))
		return true;
	if (win->title_bar_active
	    && win->title_bar_extended
	    && !win->title_bar_native_buttons
	    && win->config.resizable
	    && window_rect_contains_pt(&win->title_bar_max, x, y))
	{
		*result = HTMAXBUTTON;
		return true;
	}
	if (win->title_bar_active && window_hittest_drag(win, x, y, result)) return true;
	return false;
}

static LRESULT window_on_size(FluxWindow *win, LPARAM lp) {
	int w = LOWORD(lp);
	int h = HIWORD(lp);
	if (w <= 0 || h <= 0) return 0;

	if (win->gfx) flux_gfx_resize(win->gfx, w, h);
	if (win->on_resize) win->on_resize(win->resize_ctx, w, h);
	for (int i = 0; i < win->resize_observer_count; i++) win->resize_observers [i](win->resize_observer_ctx [i], w, h);
	if (win->on_render) win->on_render(win->render_ctx);
	win->render_requested = false;
	return 0;
}

static LRESULT window_on_dpi_changed(FluxWindow *win, HWND hwnd, WPARAM wp, LPARAM lp) {
	UINT dpi       = HIWORD(wp);
	win->dpi.dpi_x = ( float ) dpi;
	win->dpi.dpi_y = ( float ) dpi;
	if (win->gfx) flux_gfx_setdpi(win->gfx, win->dpi);
	if (win->title_bar_extended) flux_window_applyframe(win, true);

	RECT *suggested = ( RECT * ) lp;
	if (suggested) {
		SetWindowPos(
		  hwnd, NULL, suggested->left, suggested->top, suggested->right - suggested->left,
		  suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE
		);
	}

	if (win->on_dpi_changed) win->on_dpi_changed(win->dpi_changed_ctx, win->dpi);
	return 0;
}

static LRESULT window_on_paint(FluxWindow *win, HWND hwnd) {
	PAINTSTRUCT ps;
	BeginPaint(hwnd, &ps);
	EndPaint(hwnd, &ps);
	win->render_requested = true;
	return 0;
}

static LRESULT window_on_capture_changed(FluxWindow *win, HWND hwnd, bool touch);

static bool window_accept_touch_pointer(FluxWindow *win, HWND hwnd, UINT msg, UINT32 pid, bool is_touch, bool primary) {
	if (!is_touch) return true;

	if (msg != WM_POINTERDOWN) return win->primary_touch_pid == pid;
	bool other = win->primary_touch_pid != 0 && win->primary_touch_pid != pid;
	if (other && !primary) return false;
	if (other) window_on_capture_changed(win, hwnd, true);
	win->primary_touch_pid = pid;
	return true;
}

static FluxPointerEvent
window_pointer_base_event(FluxWindow *win, HWND hwnd, LPARAM lp, POINTER_INPUT_TYPE ptype, UINT32 pid) {
	FluxPointerEvent ev = {0};
	ev.device           = window_pointer_device(ptype);
	ev.pointer_id       = pid;
	window_client_point_from_lparam(hwnd, lp, win, &ev.x, &ev.y);
	return ev;
}

static void window_emit_mouse_context_menu(FluxWindow *win, FluxPointerEvent *ev, uint32_t bit) {
	if (bit != FLUX_POINTER_BUTTON_RIGHT) return;
	ev->kind           = FLUX_POINTER_CONTEXT_MENU;
	ev->changed_button = 0;
	window_emit_pointer(win, ev);
}

static void
window_emit_mouse_pointer(FluxWindow *win, HWND hwnd, UINT msg, FluxPointerEvent *ev, uint32_t new_buttons) {
	uint32_t old_buttons = win->mouse_buttons;
	uint32_t pressed     = new_buttons & ~old_buttons;
	uint32_t released    = old_buttons & ~new_buttons;

	for (uint32_t b = pressed; b; b &= b - 1) {
		uint32_t bit       = b & (0u - b);
		ev->kind           = FLUX_POINTER_DOWN;
		ev->buttons        = old_buttons | bit;
		ev->changed_button = bit;
		if (bit == FLUX_POINTER_BUTTON_LEFT) SetCapture(hwnd);
		window_emit_pointer(win, ev);
		old_buttons |= bit;
	}

	for (uint32_t b = released; b; b &= b - 1) {
		uint32_t bit       = b & (0u - b);
		ev->kind           = FLUX_POINTER_UP;
		ev->buttons        = old_buttons & ~bit;
		ev->changed_button = bit;
		window_emit_pointer(win, ev);
		old_buttons &= ~bit;
		window_emit_mouse_context_menu(win, ev, bit);
		if (bit == FLUX_POINTER_BUTTON_LEFT && old_buttons == 0) ReleaseCapture();
	}

	win->mouse_buttons = new_buttons;
	if (msg != WM_POINTERUPDATE || pressed != 0 || released != 0) return;

	ev->kind           = FLUX_POINTER_MOVE;
	ev->buttons        = new_buttons;
	ev->changed_button = 0;
	window_emit_pointer(win, ev);
}

static void window_emit_contact_up(WindowContactPointer const *contact) {
	bool touch                  = contact->ev->device == FLUX_POINTER_TOUCH;
	contact->ev->kind           = FLUX_POINTER_UP;
	contact->ev->buttons        = 0;
	contact->ev->changed_button = FLUX_POINTER_BUTTON_LEFT;
	window_emit_pointer(contact->win, contact->ev);
	if (!touch) ReleaseCapture();
	if (touch && contact->win->primary_touch_pid == contact->pid) contact->win->primary_touch_pid = 0;
}

static void window_emit_contact_pointer(WindowContactPointer const *contact) {
	if (contact->msg == WM_POINTERDOWN) {
		if (contact->ev->device != FLUX_POINTER_TOUCH) SetCapture(contact->hwnd);
		contact->ev->kind           = FLUX_POINTER_DOWN;
		contact->ev->buttons        = FLUX_POINTER_BUTTON_LEFT;
		contact->ev->changed_button = FLUX_POINTER_BUTTON_LEFT;
		window_emit_pointer(contact->win, contact->ev);
		return;
	}

	if (contact->msg == WM_POINTERUP) {
		window_emit_contact_up(contact);
		return;
	}

	contact->ev->kind           = FLUX_POINTER_MOVE;
	contact->ev->buttons        = (contact->flags & POINTER_FLAG_INCONTACT) ? FLUX_POINTER_BUTTON_LEFT : 0;
	contact->ev->changed_button = 0;
	window_emit_pointer(contact->win, contact->ev);
}

#define WINDOW_TOUCH_HOLD_TIMER 0xf1
#define WINDOW_TOUCH_HOLD_MS    500
#define WINDOW_TOUCH_HOLD_SLOP  10.0f

static void window_track_touch_hold(FluxWindow *win, HWND hwnd, UINT msg, FluxPointerEvent const *ev) {
	if (msg == WM_POINTERDOWN) {
		win->touch_hold_x = ev->x;
		win->touch_hold_y = ev->y;
		SetTimer(hwnd, WINDOW_TOUCH_HOLD_TIMER, WINDOW_TOUCH_HOLD_MS, NULL);
		return;
	}
	if (msg == WM_POINTERUP
	    || fabsf(ev->x - win->touch_hold_x) > WINDOW_TOUCH_HOLD_SLOP
	    || fabsf(ev->y - win->touch_hold_y) > WINDOW_TOUCH_HOLD_SLOP)
		KillTimer(hwnd, WINDOW_TOUCH_HOLD_TIMER);
}

static LRESULT window_on_touch_hold_timer(FluxWindow *win, HWND hwnd) {
	KillTimer(hwnd, WINDOW_TOUCH_HOLD_TIMER);
	if (win->primary_touch_pid == 0) return 0;

	FluxPointerEvent ev = {0};
	ev.device           = FLUX_POINTER_TOUCH;
	ev.pointer_id       = win->primary_touch_pid;
	ev.x                = win->touch_hold_x;
	ev.y                = win->touch_hold_y;
	ev.kind             = FLUX_POINTER_HOLD;
	window_emit_pointer(win, &ev);
	return 0;
}

static bool window_touch_canceled(FluxWindow *win, HWND hwnd, WPARAM wp, bool is_touch) {
	if (!is_touch || !IS_POINTER_CANCELED_WPARAM(wp)) return false;
	if (win->primary_touch_pid == GET_POINTERID_WPARAM(wp)) window_on_capture_changed(win, hwnd, true);
	return true;
}

static LRESULT window_on_pointer_contact(FluxWindow *win, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
	UINT32             pid   = GET_POINTERID_WPARAM(wp);
	POINTER_INPUT_TYPE ptype = PT_POINTER;
	GetPointerType(pid, &ptype);
	if (ptype == PT_TOUCHPAD) return 0;

	bool is_touch = (ptype == PT_TOUCH);
	bool is_mouse = (ptype == PT_MOUSE);
	if (window_touch_canceled(win, hwnd, wp, is_touch)) return 0;
	if (!window_accept_touch_pointer(win, hwnd, msg, pid, is_touch, IS_POINTER_PRIMARY_WPARAM(wp))) return 0;

	POINTER_INFO pi = {0};
	if (!GetPointerInfo(pid, &pi)) return 0;
	UINT32 flags = pi.pointerFlags;
	if (!is_mouse && !(flags & POINTER_FLAG_INCONTACT) && msg == WM_POINTERUPDATE) return 0;

	FluxPointerEvent ev = window_pointer_base_event(win, hwnd, lp, ptype, pid);
	if (is_mouse) {
		window_emit_mouse_pointer(win, hwnd, msg, &ev, window_pointer_buttons(flags));
		return 0;
	}

	WindowContactPointer contact = {win, hwnd, msg, flags, pid, &ev};
	window_emit_contact_pointer(&contact);
	if (is_touch) window_track_touch_hold(win, hwnd, msg, &ev);
	return 0;
}

static LRESULT window_on_pointer_leave(FluxWindow *win, HWND hwnd, WPARAM wp, LPARAM lp) {
	UINT32             pid   = GET_POINTERID_WPARAM(wp);
	POINTER_INPUT_TYPE ptype = PT_POINTER;
	if (!GetPointerType(pid, &ptype) || ptype == PT_TOUCH || ptype == PT_TOUCHPAD) return 0;
	FluxPointerEvent ev = window_pointer_base_event(win, hwnd, lp, ptype, pid);
	ev.kind             = FLUX_POINTER_LEAVE;
	window_emit_pointer(win, &ev);
	return 0;
}

static LRESULT window_on_pointer_wheel(FluxWindow *win, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
	UINT32             pid   = GET_POINTERID_WPARAM(wp);
	POINTER_INPUT_TYPE ptype = PT_POINTER;
	GetPointerType(pid, &ptype);
	if (ptype == PT_TOUCHPAD) return 0;

	FluxPointerEvent ev = window_pointer_base_event(win, hwnd, lp, ptype, pid);
	float            d  = ( float ) GET_WHEEL_DELTA_WPARAM(wp) / ( float ) WHEEL_DELTA;
	ev.kind             = FLUX_POINTER_WHEEL;
	bool hwheel         = msg == WM_POINTERHWHEEL || (GetKeyState(VK_SHIFT) & 0x8000) != 0;
	if (msg == WM_POINTERHWHEEL) ev.wheel_dx = d;
	else if (hwheel) ev.wheel_dx = -d;
	else ev.wheel_dy = d;
	window_emit_pointer(win, &ev);
	return 0;
}

static LRESULT window_on_capture_changed(FluxWindow *win, HWND hwnd, bool touch) {
	FluxPointerEvent ev = {0};
	ev.kind             = FLUX_POINTER_CANCEL;
	ev.device           = touch ? FLUX_POINTER_TOUCH : FLUX_POINTER_MOUSE;
	ev.pointer_id       = touch ? win->primary_touch_pid : 0;

	POINT cur;
	GetCursorPos(&cur);
	ScreenToClient(hwnd, &cur);
	float scale = window_dpi_scale(win);
	ev.x        = ( float ) cur.x / scale;
	ev.y        = ( float ) cur.y / scale;
	if (touch) {
		win->primary_touch_pid = 0;
		KillTimer(hwnd, WINDOW_TOUCH_HOLD_TIMER);
	}
	else win->mouse_buttons = 0;
	window_emit_pointer(win, &ev);
	return 0;
}

static LRESULT window_on_context_menu(FluxWindow *win, HWND hwnd, LPARAM lp) {
	int              sx = GET_X_LPARAM(lp);
	int              sy = GET_Y_LPARAM(lp);
	FluxPointerEvent ev = {0};
	ev.kind             = FLUX_POINTER_CONTEXT_MENU;
	ev.device           = FLUX_POINTER_TOUCH;

	if (sx != -1 || sy != -1) {
		POINT scr;
		scr.x = sx;
		scr.y = sy;
		ScreenToClient(hwnd, &scr);
		float scale = window_dpi_scale(win);
		ev.x        = ( float ) scr.x / scale;
		ev.y        = ( float ) scr.y / scale;
	}
	else {
		ev.device = FLUX_POINTER_MOUSE;
		ev.x      = NAN;
		ev.y      = NAN;
	}

	window_emit_pointer(win, &ev);
	return 0;
}

static LRESULT window_on_mouse_wheel(FluxWindow *win, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
	FluxPointerEvent ev = {0};
	ev.kind             = FLUX_POINTER_WHEEL;
	ev.device           = FLUX_POINTER_MOUSE;
	window_client_point_from_lparam(hwnd, lp, win, &ev.x, &ev.y);

	float d      = ( float ) GET_WHEEL_DELTA_WPARAM(wp) / ( float ) WHEEL_DELTA;
	bool  hwheel = msg == WM_MOUSEHWHEEL || (GetKeyState(VK_SHIFT) & 0x8000) != 0;
	if (msg == WM_MOUSEHWHEEL) ev.wheel_dx = d;
	else if (hwheel) ev.wheel_dx = -d;
	else ev.wheel_dy = d;
	window_emit_pointer(win, &ev);
	return 0;
}

static LRESULT window_on_display_change(FluxWindow *win) {
	if (!win->gfx || flux_gfx_current(win->gfx)) return 0;

	flux_gfx_devicechange(win->gfx);
	win->render_requested = true;
	return 0;
}

static HRESULT window_register_class(HINSTANCE hinst) {
	if (class_registered) return S_OK;

	WNDCLASSEXW wc;
	memset(&wc, 0, sizeof(wc));
	wc.cbSize        = sizeof(wc);
	wc.style         = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc   = wnd_proc;
	wc.hInstance     = hinst;
	wc.hCursor       = LoadCursorW(NULL, IDC_ARROW);
	wc.lpszClassName = FLUX_WND_CLASS;

	if (!RegisterClassExW(&wc)) return HRESULT_FROM_WIN32(GetLastError());

	class_registered = true;
	return S_OK;
}

static bool window_translate_accelerator(FluxWindow *win, MSG *msg) {
	if (!win->accelerators || !msg->hwnd) return false;
	if (msg->message != WM_KEYDOWN && msg->message != WM_SYSKEYDOWN) return false;
	if (GetAncestor(msg->hwnd, GA_ROOTOWNER) != win->hwnd) return false;
	return TranslateAcceleratorW(win->hwnd, win->accelerators, msg) != 0;
}

static bool window_translate_access_key(FluxWindow *win, MSG const *msg) {
	if (!win->on_syschar || msg->message != WM_SYSKEYDOWN || !(msg->lParam & (1l << 29))) return false;
	if (GetAncestor(msg->hwnd, GA_ROOTOWNER) != win->hwnd) return false;
	WPARAM key          = msg->wParam;
	bool   alphanumeric = (key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z');
	return alphanumeric && win->on_syschar(win->char_ctx, ( wchar_t ) key);
}

static bool window_dispatch_message(FluxWindow *win, MSG *msg, int *exit_code) {
	if (msg->message == WM_QUIT) {
		*exit_code = ( int ) msg->wParam;
		return false;
	}

	if (window_translate_accelerator(win, msg)) {
		if (win->on_key_cancel) win->on_key_cancel(win->key_ctx);
		return true;
	}
	if (window_translate_access_key(win, msg)) return true;
	TranslateMessage(msg);
	DispatchMessageW(msg);
	return true;
}

static bool window_pump_messages(FluxWindow *win, int *exit_code) {
	MSG  msg;
	bool keep_running = true;
	while (keep_running && PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
		keep_running = window_dispatch_message(win, &msg, exit_code);
	return keep_running;
}

static void window_show_first(FluxWindow *win) {
	if (win->shown) return;
	win->shown = true;
	flux_window_applyframe(win, false);
	LONG_PTR ex   = GetWindowLongPtrW(win->hwnd, GWL_EXSTYLE);
	UINT     show = (ex & WS_EX_NOACTIVATE) ? SW_SHOWNOACTIVATE : SW_SHOW;
	ShowWindow(win->hwnd, show);
	UpdateWindow(win->hwnd);
}

static void window_render_if_requested(FluxWindow *win) {
	if (!win->render_requested) return;

	win->render_requested = false;
	if (win->gfx && !flux_gfx_current(win->gfx)) flux_gfx_devicechange(win->gfx);
	if (win->on_render) win->on_render(win->render_ctx);
	window_show_first(win);
}

static bool window_run_iteration(FluxWindow *win, int *exit_code) {
	if (!window_pump_messages(win, exit_code)) return false;

	bool animating = flux_anim_frame();
	window_render_if_requested(win);
	if (!animating && !win->render_requested)
		MsgWaitForMultipleObjectsEx(0, NULL, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
	else if (!flux_anim_takepresented()) DwmFlush();
	return true;
}

static FluxWindow *window_bind_or_get(HWND hwnd, UINT msg, LPARAM lp) {
	if (msg != WM_NCCREATE) return ( FluxWindow * ) GetWindowLongPtrW(hwnd, GWLP_USERDATA);

	CREATESTRUCTW *cs  = ( CREATESTRUCTW * ) lp;
	FluxWindow    *win = ( FluxWindow * ) cs->lpCreateParams;
	SetWindowLongPtrW(hwnd, GWLP_USERDATA, ( LONG_PTR ) win);
	win->hwnd = hwnd;
	return win;
}

static LRESULT window_on_create(FluxWindow *win, HWND hwnd) {
	win->taskbar_button_created = RegisterWindowMessageW(L"TaskbarButtonCreated");
	win->taskbar_created        = RegisterWindowMessageW(L"TaskbarCreated");
	win->cursor_arrow           = LoadCursorW(NULL, IDC_ARROW);
	win->cursor_ibeam           = LoadCursorW(NULL, IDC_IBEAM);
	win->cursor_hand            = LoadCursorW(NULL, IDC_HAND);
	win->cursor_sizewe          = LoadCursorW(NULL, IDC_SIZEWE);
	window_enable_pointer_input(hwnd);
	return 0;
}

typedef struct WindowKey {
	UINT    vk;
	FluxKey key;
} WindowKey;

static WindowKey const window_keys [] = {
  {VK_BACK,       FLUX_KEY_BACKSPACE    },
  {VK_TAB,        FLUX_KEY_TAB          },
  {VK_RETURN,     FLUX_KEY_ENTER        },
  {VK_SHIFT,      FLUX_KEY_SHIFT        },
  {VK_CONTROL,    FLUX_KEY_CONTROL      },
  {VK_MENU,       FLUX_KEY_ALT          },
  {VK_LWIN,       FLUX_KEY_META         },
  {VK_RWIN,       FLUX_KEY_META         },
  {VK_CAPITAL,    FLUX_KEY_CAPS_LOCK    },
  {VK_ESCAPE,     FLUX_KEY_ESCAPE       },
  {VK_SPACE,      FLUX_KEY_SPACE        },
  {VK_PRIOR,      FLUX_KEY_PAGE_UP      },
  {VK_NEXT,       FLUX_KEY_PAGE_DOWN    },
  {VK_END,        FLUX_KEY_END          },
  {VK_HOME,       FLUX_KEY_HOME         },
  {VK_LEFT,       FLUX_KEY_LEFT         },
  {VK_UP,         FLUX_KEY_UP           },
  {VK_RIGHT,      FLUX_KEY_RIGHT        },
  {VK_DOWN,       FLUX_KEY_DOWN         },
  {VK_INSERT,     FLUX_KEY_INSERT       },
  {VK_DELETE,     FLUX_KEY_DELETE       },
  {'0',           FLUX_KEY_D0           },
  {'1',           FLUX_KEY_D1           },
  {'2',           FLUX_KEY_D2           },
  {'3',           FLUX_KEY_D3           },
  {'4',           FLUX_KEY_D4           },
  {'5',           FLUX_KEY_D5           },
  {'6',           FLUX_KEY_D6           },
  {'7',           FLUX_KEY_D7           },
  {'8',           FLUX_KEY_D8           },
  {'9',           FLUX_KEY_D9           },
  {'A',           FLUX_KEY_A            },
  {'B',           FLUX_KEY_B            },
  {'C',           FLUX_KEY_C            },
  {'D',           FLUX_KEY_D            },
  {'E',           FLUX_KEY_E            },
  {'F',           FLUX_KEY_F            },
  {'G',           FLUX_KEY_G            },
  {'H',           FLUX_KEY_H            },
  {'I',           FLUX_KEY_I            },
  {'J',           FLUX_KEY_J            },
  {'K',           FLUX_KEY_K            },
  {'L',           FLUX_KEY_L            },
  {'M',           FLUX_KEY_M            },
  {'N',           FLUX_KEY_N            },
  {'O',           FLUX_KEY_O            },
  {'P',           FLUX_KEY_P            },
  {'Q',           FLUX_KEY_Q            },
  {'R',           FLUX_KEY_R            },
  {'S',           FLUX_KEY_S            },
  {'T',           FLUX_KEY_T            },
  {'U',           FLUX_KEY_U            },
  {'V',           FLUX_KEY_V            },
  {'W',           FLUX_KEY_W            },
  {'X',           FLUX_KEY_X            },
  {'Y',           FLUX_KEY_Y            },
  {'Z',           FLUX_KEY_Z            },
  {VK_NUMPAD0,    FLUX_KEY_NUMPAD0      },
  {VK_NUMPAD1,    FLUX_KEY_NUMPAD1      },
  {VK_NUMPAD2,    FLUX_KEY_NUMPAD2      },
  {VK_NUMPAD3,    FLUX_KEY_NUMPAD3      },
  {VK_NUMPAD4,    FLUX_KEY_NUMPAD4      },
  {VK_NUMPAD5,    FLUX_KEY_NUMPAD5      },
  {VK_NUMPAD6,    FLUX_KEY_NUMPAD6      },
  {VK_NUMPAD7,    FLUX_KEY_NUMPAD7      },
  {VK_NUMPAD8,    FLUX_KEY_NUMPAD8      },
  {VK_NUMPAD9,    FLUX_KEY_NUMPAD9      },
  {VK_MULTIPLY,   FLUX_KEY_MULTIPLY     },
  {VK_ADD,        FLUX_KEY_ADD          },
  {VK_SUBTRACT,   FLUX_KEY_SUBTRACT     },
  {VK_DECIMAL,    FLUX_KEY_DECIMAL      },
  {VK_DIVIDE,     FLUX_KEY_DIVIDE       },
  {VK_F1,         FLUX_KEY_F1           },
  {VK_F2,         FLUX_KEY_F2           },
  {VK_F3,         FLUX_KEY_F3           },
  {VK_F4,         FLUX_KEY_F4           },
  {VK_F5,         FLUX_KEY_F5           },
  {VK_F6,         FLUX_KEY_F6           },
  {VK_F7,         FLUX_KEY_F7           },
  {VK_F8,         FLUX_KEY_F8           },
  {VK_F9,         FLUX_KEY_F9           },
  {VK_F10,        FLUX_KEY_F10          },
  {VK_F11,        FLUX_KEY_F11          },
  {VK_F12,        FLUX_KEY_F12          },
  {VK_OEM_MINUS,  FLUX_KEY_MINUS        },
  {VK_OEM_PLUS,   FLUX_KEY_EQUAL        },
  {VK_OEM_4,      FLUX_KEY_BRACKET_LEFT },
  {VK_OEM_6,      FLUX_KEY_BRACKET_RIGHT},
  {VK_OEM_5,      FLUX_KEY_BACKSLASH    },
  {VK_OEM_1,      FLUX_KEY_SEMICOLON    },
  {VK_OEM_7,      FLUX_KEY_QUOTE        },
  {VK_OEM_COMMA,  FLUX_KEY_COMMA        },
  {VK_OEM_PERIOD, FLUX_KEY_PERIOD       },
  {VK_OEM_2,      FLUX_KEY_SLASH        },
  {VK_OEM_3,      FLUX_KEY_GRAVE        },
};

static FluxKey window_key(WPARAM wp) {
	for (size_t i = 0; i < sizeof(window_keys) / sizeof(window_keys [0]); i++)
		if (window_keys [i].vk == wp) return window_keys [i].key;
	return FLUX_KEY_NONE;
}

static int window_vk(FluxKey key) {
	for (size_t i = 0; i < sizeof(window_keys) / sizeof(window_keys [0]); i++)
		if (window_keys [i].key == key) return ( int ) window_keys [i].vk;
	return 0;
}

bool flux_key_held(FluxKey key) {
	if (key == FLUX_KEY_META) return ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) != 0;
	int vk = window_vk(key);
	return vk != 0 && (GetKeyState(vk) & 0x8000) != 0;
}

void flux_window_suppresschar(FluxWindow *win) {
	if (win) win->suppress_char = true;
}

static LRESULT window_on_key_message(FluxWindow *win, WPARAM wp, bool down, bool repeated) {
	FluxKey key        = window_key(wp);
	win->key_repeated  = repeated;
	win->suppress_char = false;
	if (key != FLUX_KEY_NONE && win->on_key) win->on_key(win->key_ctx, key, down);
	else if (key == FLUX_KEY_NONE && down && win->active_menu) menu_cancel_activation(win->active_menu);
	return 0;
}

static LRESULT window_on_setting_message(FluxWindow *win) {
	setup_dwm_backdrop(win);
	if (win->on_setting_changed) win->on_setting_changed(win->setting_changed_ctx);
	win->render_requested = true;
	return 0;
}

static bool window_handle_close_message(WindowMessage const *m, LRESULT *result) {
	if (m->msg == WM_DESTROY) {
		( void ) flux_window_setaccelerators(m->win, NULL, 0, NULL, NULL);
		flux_taskbar_destroy(m->win);
		flux_tray_destroywindow(m->win);
		PostQuitMessage(0);
		*result = 0;
		return true;
	}
	if (m->msg != WM_CLOSE) return false;

	DestroyWindow(m->hwnd);
	*result = 0;
	return true;
}

static void window_set_max_pressed(FluxWindow *win, bool pressed) {
	if (win->title_bar_max_pressed == pressed) return;
	win->title_bar_max_pressed = pressed;
	flux_window_redraw(win);
}

static void window_dismiss_popups(WindowMessage const *m) {
	if (m->win->on_key_cancel) m->win->on_key_cancel(m->win->key_ctx);
	if (!m->win->active_menu || flux_menu_dismissall(m->win->active_menu)) flux_popup_dismissowner(m->hwnd);
}

static bool window_handle_popup_lifecycle(WindowMessage const *m) {
	if (m->msg == WM_ACTIVATE) {
		InvalidateRect(m->hwnd, NULL, FALSE);
		if (LOWORD(m->wp) == WA_INACTIVE) {
			window_set_max_pressed(m->win, false);
			window_dismiss_popups(m);
		}
		else window_apply_menu_theme(m->win);
		return true;
	}
	if (m->msg != WM_MOVE && m->msg != WM_ENTERSIZEMOVE) return false;

	window_dismiss_popups(m);
	return true;
}

static bool window_handle_lifecycle(WindowMessage const *m, LRESULT *result) {
	if (m->msg == WM_CREATE) {
		*result = window_on_create(m->win, m->hwnd);
		return true;
	}
	if (m->msg == WM_SETCURSOR) return window_on_set_cursor(m->win, m->lp) ? (*result = TRUE, true) : false;
	if (m->msg == WM_NCACTIVATE
	    && m->win->config.backdrop != 0
	    && (GetWindowLongPtrW(m->hwnd, GWL_EXSTYLE) & WS_EX_NOACTIVATE))
	{
		/* Keep DWM backdrop active on WS_EX_NOACTIVATE windows instead of opaque fallback. */
		*result = DefWindowProcW(m->hwnd, WM_NCACTIVATE, TRUE, m->lp);
		return true;
	}
	if (m->msg == FLUX_WM_APPLY_FRAME) {
		SetWindowPos(
		  m->hwnd, NULL, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE
		);
		*result = 0;
		return true;
	}
	if (m->msg == WM_GETMINMAXINFO && m->win->title_bar_extended) {
		*result = window_on_minmax(m->win, m->hwnd, m->wp, m->lp);
		return true;
	}
	if (m->msg == WM_NCCALCSIZE && m->win->title_bar_extended) {
		*result = window_on_nccalcsize(m->win, m->hwnd, m->wp, m->lp);
		return true;
	}
	if (m->msg == WM_NCHITTEST && window_on_nc_hittest(m->win, m->hwnd, m->lp, result)) return true;
	if (window_handle_close_message(m, result)) return true;
	if (window_handle_popup_lifecycle(m)) return false;
	return false;
}

static bool window_handle_layout(WindowMessage const *m, LRESULT *result) {
	switch (m->msg) {
	case WM_SIZE       : *result = window_on_size(m->win, m->lp); return true;
	case WM_DPICHANGED : *result = window_on_dpi_changed(m->win, m->hwnd, m->wp, m->lp); return true;
	case WM_ERASEBKGND : *result = 1; return true;
	case WM_PAINT      : *result = window_on_paint(m->win, m->hwnd); return true;
	case WM_GETOBJECT  : {
		LRESULT uia = flux_uia_object(m->win, m->hwnd, m->wp, m->lp);
		if (uia) {
			*result = uia;
			return true;
		}
		return false;
	}
	default : return false;
	}
}

static bool window_is_pointer_contact(UINT msg) {
	return msg == WM_POINTERDOWN || msg == WM_POINTERUPDATE || msg == WM_POINTERUP;
}

static bool window_is_pointer_wheel(UINT msg) { return msg == WM_POINTERWHEEL || msg == WM_POINTERHWHEEL; }

static bool window_pointer_is_touch(UINT32 pid) {
	POINTER_INPUT_TYPE type = PT_POINTER;
	return !GetPointerType(pid, &type) || type == PT_TOUCH;
}

static bool window_handle_capture_change(WindowMessage const *m) {
	if (m->msg == WM_CAPTURECHANGED) {
		if (!m->win->primary_touch_pid) window_on_capture_changed(m->win, m->hwnd, false);
		return true;
	}
	if (m->msg != WM_POINTERCAPTURECHANGED) return false;
	UINT32 pid = GET_POINTERID_WPARAM(m->wp);
	if (pid == m->win->primary_touch_pid) window_on_capture_changed(m->win, m->hwnd, true);
	else if (!window_pointer_is_touch(pid)) window_on_capture_changed(m->win, m->hwnd, false);
	return true;
}

static bool window_is_mouse_wheel(UINT msg) { return msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL; }

static bool window_handle_max_button(WindowMessage const *m, LRESULT *result) {
	if (!m->win->title_bar_extended || m->win->title_bar_native_buttons) return false;
	if (m->msg == WM_CANCELMODE) window_set_max_pressed(m->win, false);
	if (m->msg == WM_NCLBUTTONDOWN && m->wp == HTMAXBUTTON) {
		window_set_max_pressed(m->win, true);
		*result = 0;
		return true;
	}
	if (m->msg != WM_NCLBUTTONUP || !m->win->title_bar_max_pressed) return false;
	window_set_max_pressed(m->win, false);
	LRESULT hit = HTNOWHERE;
	window_on_nc_hittest(m->win, m->hwnd, m->lp, &hit);
	if (hit == HTMAXBUTTON) PostMessageW(m->hwnd, WM_SYSCOMMAND, IsZoomed(m->hwnd) ? SC_RESTORE : SC_MAXIMIZE, 0);
	*result = 0;
	return true;
}

static void window_menu_enable(HMENU menu, UINT cmd, bool enabled) {
	EnableMenuItem(menu, cmd, MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED));
}

/* Opens the window's system menu, with its items set for the window's state as DefWindowProc would. */
static void window_open_system_menu(FluxWindow *win, HWND hwnd, int x, int y) {
	HMENU menu = win->system_menu;
	if (!menu) return;
	LONG_PTR style  = GetWindowLongPtrW(hwnd, GWL_STYLE);
	bool     zoomed = IsZoomed(hwnd) != FALSE;
	bool     iconic = IsIconic(hwnd) != FALSE;
	bool     normal = !zoomed && !iconic;
	window_menu_enable(menu, SC_RESTORE, !normal);
	window_menu_enable(menu, SC_MOVE, normal);
	window_menu_enable(menu, SC_SIZE, normal && (style & WS_THICKFRAME));
	window_menu_enable(menu, SC_MINIMIZE, !iconic && (style & WS_MINIMIZEBOX));
	window_menu_enable(menu, SC_MAXIMIZE, !zoomed && (style & WS_MAXIMIZEBOX));
	window_menu_enable(menu, SC_CLOSE, true);
	SetMenuDefaultItem(menu, SC_CLOSE, FALSE);
	UINT align = GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
	UINT cmd   = ( UINT ) TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | align, x, y, 0, hwnd, NULL);
	if (cmd) PostMessageW(hwnd, WM_SYSCOMMAND, cmd, 0);
}

static bool window_handle_system_menu(WindowMessage const *m, LRESULT *result) {
	/* Right-click on the caption: DefWindowProc would send WM_CONTEXTMENU, which goes to the controls instead. */
	if (m->msg == WM_NCRBUTTONUP && m->wp == HTCAPTION) {
		window_open_system_menu(m->win, m->hwnd, GET_X_LPARAM(m->lp), GET_Y_LPARAM(m->lp));
		*result = 0;
		return true;
	}
	/* Alt+Space arrives as SC_KEYMENU with a space. With WS_SYSMENU, DefWindowProc opens the menu itself; an extended
	 * title bar drops that style (see flux_window_applyframe), and then DefWindowProc does nothing. */
	if (m->msg != WM_SYSCOMMAND || (m->wp & 0xfff0) != SC_KEYMENU || m->lp != VK_SPACE) return false;
	if (GetWindowLongPtrW(m->hwnd, GWL_STYLE) & WS_SYSMENU) return false;
	POINT pt = {0, 0};
	if (m->win->title_bar_active) {
		FluxRect const *bar = &m->win->title_bar_drag;
		pt.y                = ( LONG ) ((bar->y + bar->h) * window_dpi_scale(m->win));
	}
	ClientToScreen(m->hwnd, &pt);
	window_open_system_menu(m->win, m->hwnd, pt.x, pt.y);
	*result = 0;
	return true;
}

static bool window_cursor_over_client(HWND hwnd) {
	POINT pt = {0};
	if (!GetCursorPos(&pt) || WindowFromPoint(pt) != hwnd) return false;
	return SendMessageW(hwnd, WM_NCHITTEST, 0, MAKELPARAM(pt.x, pt.y)) == HTCLIENT;
}

static void window_forward_nc_hover(WindowMessage const *m) {
	if (!m->win->title_bar_extended) return;
	if (m->msg != WM_NCMOUSEMOVE && m->msg != WM_NCMOUSELEAVE) return;
	bool over_max = m->msg == WM_NCMOUSEMOVE && m->wp == HTMAXBUTTON && !m->win->title_bar_native_buttons;
	if (!over_max) window_set_max_pressed(m->win, false);
	if (m->msg == WM_NCMOUSELEAVE && window_cursor_over_client(m->hwnd)) return;
	FluxPointerEvent ev = {.kind = FLUX_POINTER_MOVE, .device = FLUX_POINTER_MOUSE, .x = -1.0f, .y = -1.0f};
	if (over_max) window_client_point_from_lparam(m->hwnd, m->lp, m->win, &ev.x, &ev.y);
	window_emit_pointer(m->win, &ev);
}

static bool window_handle_hittest(WindowMessage const *m, LRESULT *result) {
	if (m->msg != DM_POINTERHITTEST) return false;
	UINT32             pid   = GET_POINTERID_WPARAM(m->wp);
	POINTER_INPUT_TYPE ptype = PT_POINTER;
	if (!GetPointerType(pid, &ptype) || ptype != PT_TOUCHPAD) return false;
	FluxPointerEvent ev = window_pointer_base_event(m->win, m->hwnd, m->lp, ptype, pid);
	ev.kind             = FLUX_POINTER_HITTEST;
	window_emit_pointer(m->win, &ev);
	*result = 0;
	return true;
}

static bool window_handle_pointer(WindowMessage const *m, LRESULT *result) {
	if (window_handle_hittest(m, result)) return true;
	if (window_handle_max_button(m, result)) return true;
	window_forward_nc_hover(m);
	if (window_is_pointer_contact(m->msg)) {
		*result = window_on_pointer_contact(m->win, m->hwnd, m->msg, m->wp, m->lp);
		return true;
	}
	if (window_is_pointer_wheel(m->msg)) {
		*result = window_on_pointer_wheel(m->win, m->hwnd, m->msg, m->wp, m->lp);
		return true;
	}
	if (m->msg == WM_POINTERLEAVE) {
		*result = window_on_pointer_leave(m->win, m->hwnd, m->wp, m->lp);
		return true;
	}
	if (window_handle_capture_change(m)) {
		*result = 0;
		return true;
	}
	if (m->msg == WM_CONTEXTMENU) {
		*result = window_on_context_menu(m->win, m->hwnd, m->lp);
		return true;
	}
	if (m->msg == WM_TIMER && m->wp == WINDOW_TOUCH_HOLD_TIMER) {
		*result = window_on_touch_hold_timer(m->win, m->hwnd);
		return true;
	}
	if (window_is_mouse_wheel(m->msg)) {
		*result = window_on_mouse_wheel(m->win, m->hwnd, m->msg, m->wp, m->lp);
		return true;
	}
	return false;
}

static bool window_is_key_down(UINT msg) { return msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN; }

static bool window_is_key_up(UINT msg) { return msg == WM_KEYUP || msg == WM_SYSKEYUP; }

static bool window_is_context_key(WPARAM vk) {
	return vk == VK_APPS || (vk == VK_F10 && (GetKeyState(VK_SHIFT) & 0x8000) != 0);
}

static bool window_handle_text_input(WindowMessage const *m, LRESULT *result) {
	if (window_is_key_down(m->msg)) {
		*result = window_on_key_message(m->win, m->wp, true, (m->lp & (1l << 30)) != 0);
		/* DefWindowProc turns Alt+F4 into SC_CLOSE; every other key stays with the app. */
		if (m->msg == WM_SYSKEYDOWN && m->wp == VK_F4) *result = DefWindowProcW(m->hwnd, m->msg, m->wp, m->lp);
		return true;
	}
	if (window_is_key_up(m->msg)) {
		*result = window_on_key_message(m->win, m->wp, false, false);
		if (window_is_context_key(m->wp)) window_on_context_menu(m->win, m->hwnd, MAKELPARAM(0xffff, 0xffff));
		return true;
	}
	if (m->msg == WM_CHAR) {
		if (!m->win->suppress_char && m->win->on_char) m->win->on_char(m->win->char_ctx, ( wchar_t ) m->wp);
		*result = 0;
		return true;
	}
	if (m->msg == WM_SYSCHAR && m->win->on_syschar && m->win->on_syschar(m->win->char_ctx, ( wchar_t ) m->wp)) {
		*result = 0;
		return true;
	}
	return flux_window_imemessage(m->win, m->hwnd, m->msg, m->wp, m->lp, result);
}

static bool window_handle_system(WindowMessage const *m, LRESULT *result) {
	if (flux_window_imemessage(m->win, m->hwnd, m->msg, m->wp, m->lp, result)) return true;

	switch (m->msg) {
	case WM_SYSCOLORCHANGE :
	case WM_SETTINGCHANGE  :
	case WM_THEMECHANGED   : *result = window_on_setting_message(m->win); return true;
	case WM_DISPLAYCHANGE  : *result = window_on_display_change(m->win); return true;
	default                : return false;
	}
}

static bool window_handle_backdrop_timer(WindowMessage const *m, LRESULT *result) {
	if (m->msg != WM_TIMER || m->wp != FLUX_WINDOW_BACKDROP_TIMER) return false;
	KillTimer(m->hwnd, FLUX_WINDOW_BACKDROP_TIMER);
	FluxWindow *win = m->win;
	if (win->backdrop_pending) {
		if (win->pending_backdrop != 0) win->config.backdrop = win->pending_backdrop;
		else window_apply_backdrop(win, 0);
		win->backdrop_pending = false;
		win->render_requested = true;
	}
	*result = 0;
	return true;
}

static bool window_handle_redraw_timer(WindowMessage const *m, LRESULT *result) {
	if (m->msg != WM_TIMER || m->wp != FLUX_WINDOW_REDRAW_TIMER) return false;
	KillTimer(m->hwnd, FLUX_WINDOW_REDRAW_TIMER);
	m->win->redraw_due       = 0;
	m->win->render_requested = true;
	*result                  = 0;
	return true;
}

static bool window_handle_accelerator_command(WindowMessage const *m) {
	if (m->msg != WM_COMMAND || m->lp != 0 || HIWORD(m->wp) != 1 || !m->win->on_accelerator) return false;
	m->win->on_accelerator(m->win->accelerator_ctx, LOWORD(m->wp));
	return true;
}

static bool window_handle_shell_message(WindowMessage const *m) {
	return window_handle_accelerator_command(m)
	    || flux_taskbar_message(m->win, m->msg, m->wp)
	    || flux_tray_message(m->win, m->msg, m->wp, m->lp);
}

static bool window_handle_message(WindowMessage const *m, LRESULT *result) {
	if (window_handle_shell_message(m)) return (*result = 0, true);
	if (window_handle_redraw_timer(m, result)) return true;
	if (window_handle_backdrop_timer(m, result)) return true;
	if (window_handle_lifecycle(m, result)) return true;
	if (window_handle_layout(m, result)) return true;
	if (window_handle_system_menu(m, result)) return true;
	if (window_handle_pointer(m, result)) return true;
	if (window_handle_text_input(m, result)) return true;
	return window_handle_system(m, result);
}

static bool window_is_native_caption_message(UINT msg) {
	switch (msg) {
	case WM_NCHITTEST       :
	case WM_NCMOUSEMOVE     :
	case WM_NCMOUSELEAVE    :
	case WM_NCLBUTTONDOWN   :
	case WM_NCLBUTTONUP     :
	case WM_NCLBUTTONDBLCLK : return true;
	default                 : return false;
	}
}

static bool window_handle_native_caption(WindowMessage const *m, LRESULT *result) {
	return m->win->title_bar_native_buttons
	    && window_is_native_caption_message(m->msg)
	    && DwmDefWindowProc(m->hwnd, m->msg, m->wp, m->lp, result);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
	FluxWindow *win = window_bind_or_get(hwnd, msg, lp);
	if (!win) return DefWindowProcW(hwnd, msg, wp, lp);

	LRESULT       result  = 0;
	WindowMessage message = {win, hwnd, msg, wp, lp};
	if (window_handle_native_caption(&message, &result)) return result;
	if (window_handle_message(&message, &result)) return result;
	return DefWindowProcW(hwnd, msg, wp, lp);
}

static void window_apply_config(FluxWindow *win, FluxWindowCfg const *cfg) {
	if (cfg) win->config = *cfg;
	if (!win->config.title) win->config.title = L"FluXent";
	if (win->config.width <= 0) win->config.width = FLUX_WINDOW_DEFAULT_W;
	if (win->config.height <= 0) win->config.height = FLUX_WINDOW_DEFAULT_H;
}

static HRESULT window_initialize_ole(FluxWindow *win) {
	HRESULT hr = OleInitialize(NULL);
	if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return hr;
	win->ole_initialized = (hr == S_OK || hr == S_FALSE);
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	return S_OK;
}

static HRESULT window_create_hwnd(FluxWindow *win, HINSTANCE hinst) {
	DWORD style    = WS_OVERLAPPEDWINDOW;
	DWORD ex_style = WS_EX_NOREDIRECTIONBITMAP;

	if (!win->config.resizable) style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);

	UINT  sys_dpi = GetDpiForSystem();
	float scale   = ( float ) sys_dpi / FLUX_DPI_BASE;

	int   cw      = ( int ) (win->config.width * scale + 0.5f);
	int   ch      = ( int ) (win->config.height * scale + 0.5f);

	RECT  rect    = {0, 0, cw, ch};
	AdjustWindowRectExForDpi(&rect, style, FALSE, ex_style, sys_dpi);

	int ww    = rect.right - rect.left;
	int wh    = rect.bottom - rect.top;

	win->hwnd = CreateWindowExW(
	  ex_style, FLUX_WND_CLASS, win->config.title, style, CW_USEDEFAULT, CW_USEDEFAULT, ww, wh, NULL, NULL, hinst, win
	);
	if (!win->hwnd) return HRESULT_FROM_WIN32(GetLastError());

	UINT dpi       = GetDpiForWindow(win->hwnd);
	win->dpi.dpi_x = ( float ) dpi;
	win->dpi.dpi_y = ( float ) dpi;

	setup_dwm_backdrop(win);
	/* Make the window's own copy of the system menu while it still has WS_SYSMENU: once an extended title bar drops the
	 * style, GetSystemMenu returns NULL for a window that never had one. The window destroys it. */
	win->system_menu = GetSystemMenu(win->hwnd, FALSE);
	return S_OK;
}

static HRESULT window_create_graphics(FluxWindow *win) {
	HRESULT hr = S_OK;
	win->gfx   = flux_gfx_create(&hr);
	if (!win->gfx) return hr;

	hr = flux_gfx_attach(win->gfx, win->hwnd);
	if (FAILED(hr)) return hr;

	flux_gfx_setdpi(win->gfx, win->dpi);
	return S_OK;
}

static void window_dispose_failed_create(FluxWindow *win) {
	if (win->gfx) flux_gfx_destroy(win->gfx);
	if (win->hwnd) DestroyWindow(win->hwnd);
	if (win->ole_initialized) OleUninitialize();
	free(win);
}

HRESULT flux_window_create(FluxWindowCfg const *cfg, FluxWindow **out) {
	if (!out) return E_INVALIDARG;
	*out            = NULL;

	FluxWindow *win = ( FluxWindow * ) calloc(1, sizeof(*win));
	if (!win) return E_OUTOFMEMORY;

	window_apply_config(win, cfg);

	HRESULT hr = window_initialize_ole(win);
	if (FAILED(hr)) {
		free(win);
		return hr;
	}

	HINSTANCE hinst = GetModuleHandleW(NULL);
	hr              = window_register_class(hinst);
	if (FAILED(hr)) {
		window_dispose_failed_create(win);
		return hr;
	}

	hr = window_create_hwnd(win, hinst);
	if (SUCCEEDED(hr)) hr = window_create_graphics(win);
	if (FAILED(hr)) {
		window_dispose_failed_create(win);
		return hr;
	}

	win->render_requested = true;
	*out                  = win;
	return S_OK;
}

static void window_apply_backdrop(FluxWindow *win, int backdrop_type) {
	bool  contrast = flux_theme_systemcontrast();
	DWORD bd       = DWMSBT_NONE;
	switch (contrast ? 0 : backdrop_type) {
	case 1  : bd = DWMSBT_MAINWINDOW; break;
	case 2  : bd = DWMSBT_TABBEDWINDOW; break;
	case 3  : bd = DWMSBT_TRANSIENTWINDOW; break;
	default : bd = DWMSBT_NONE; break;
	}
	bool material = bd != DWMSBT_NONE;
	if (flux_window_chromeless(win->hwnd)) flux_window_applymargins(win, material);
	/* Setting host backdrop brush with DWMSBT_NONE perturbs other NOACTIVATE windows in-process. */
	BOOL host = material;
	DwmSetWindowAttribute(win->hwnd, DWMWA_USE_HOSTBACKDROPBRUSH, &host, sizeof(host));
	DwmSetWindowAttribute(win->hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &bd, sizeof(bd));
}

/* A transparent surface without a DWM backdrop shows the windows behind it, so the two switch in opposite orders: a
 * material is applied first and the surface turns transparent later, a removed material leaves the surface opaque
 * first and is dropped from DWM later. */
void flux_window_setbackdrop(FluxWindow *win, int backdrop_type) {
	if (!win || !win->hwnd) return;
	if (backdrop_type != 0 && !os_supports_backdrop()) backdrop_type = 0;
	bool was = win->config.backdrop != 0;
	bool now = backdrop_type != 0;
	KillTimer(win->hwnd, FLUX_WINDOW_BACKDROP_TIMER);
	win->backdrop_pending = false;
	win->render_requested = true;
	if (!win->shown || was == now) {
		window_apply_backdrop(win, backdrop_type);
		win->config.backdrop = backdrop_type;
		return;
	}
	win->pending_backdrop = backdrop_type;
	win->backdrop_pending = true;
	if (now) window_apply_backdrop(win, backdrop_type);
	else win->config.backdrop = backdrop_type;
	SetTimer(win->hwnd, FLUX_WINDOW_BACKDROP_TIMER, FLUX_WINDOW_BACKDROP_DELAY_MS, NULL);
}

int  flux_window_backdrop(FluxWindow const *win) { return win ? win->config.backdrop : 0; }

void flux_window_setcursor(FluxWindow *win, int cursor_type) {
	if (!win) return;
	if (win->cursor_type == cursor_type) return;
	win->cursor_type = cursor_type;
	if (win->hwnd) SetCursor(window_cursor_handle(win, cursor_type));
}

int flux_window_run(FluxWindow *win) {
	if (!win) return -1;

	int exit_code = -1;
	while (window_run_iteration(win, &exit_code)) { }
	return exit_code;
}

void flux_window_close(FluxWindow *win) {
	if (win && win->hwnd) PostMessageW(win->hwnd, WM_CLOSE, 0, 0);
}
