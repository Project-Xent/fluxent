#include "fluxent/flux_tooltip.h"
#include "fluxent/flux_gfx.h"
#include "graphics/flux_graphics_compose.h"
#include "controls/draw/flux_control_record_internal.h"
#include "render/flux_dl_replay.h"
#include "render/flux_render_internal.h"
#include "runtime/flux_str.h"
#include "a11y/flux_uia.h"
#include "popup/flux_popup_tree.h"
#include "theme/flux_theme_contrast.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stddef.h>

#define TOOLTIP_RESHOW_WINDOW_MS 200
#define TOOLTIP_SAFE_ZONE_MS     1000
#define TOOLTIP_HOVER_MS         400u
#define TOOLTIP_KEYBOARD_GAP     12.0f
#define TOOLTIP_MOUSE_GAP        20.0f
#define TOOLTIP_CURSOR_DROP      11.0f
#define TOOLTIP_EDGE             2.0f

struct FluxTooltip {
	FluxPopup             *popup;
	FluxWindow            *owner;
	FluxText              *text;
	FluxThemeColors const *theme;
	bool                   is_dark;
	ID2D1SolidColorBrush  *brush;
	uint32_t               brush_gen;
	FluxTooltipRequest     request;
	char const            *tooltip_text;
	FluxRect               shown;
	POINT                  opened_at;
	UINT_PTR               timer_id;
	UINT_PTR               safe_timer_id;
	bool                   is_visible;
	ULONGLONG              last_dismiss_tick;
	FluxUiaTip            *uia;
};

static void  tooltip_show(FluxTooltip *tt);
static void  tooltip_hide(FluxTooltip *tt);
static void  tooltip_paint(void *ctx, FluxPopup *popup);
static void  tooltip_popup_gone(void *ctx);

FluxTooltip *flux_tooltip_create(FluxWindow *owner) {
	if (!owner) return NULL;

	FluxTooltip *tt = ( FluxTooltip * ) calloc(1, sizeof(*tt));
	if (!tt) return NULL;

	tt->owner         = owner;
	tt->request.owner = XENT_NODE_INVALID;

	tt->popup         = flux_popup_create(owner);
	if (!tt->popup) {
		free(tt);
		return NULL;
	}

	flux_popup_setdismissoutside(tt->popup, false);
	flux_popup_onpaint(tt->popup, tooltip_paint, tt);
	flux_popup_ondismiss(tt->popup, tooltip_popup_gone, tt);
	flux_popup_setanim(tt->popup, FLUX_POPUP_ANIM_TOOLTIP);
	tt->uia = flux_uiatip_create();
	if (tt->uia) flux_popup_onobject(tt->popup, flux_uiatip_object, tt->uia);

	return tt;
}

static void tooltip_kill_timer(FluxTooltip *tt, UINT_PTR *timer) {
	if (!*timer) return;
	HWND hwnd = flux_window_hwnd(tt->owner);
	if (hwnd) KillTimer(hwnd, *timer);
	*timer = 0;
}

void flux_tooltip_destroy(FluxTooltip *tt) {
	if (!tt) return;

	tooltip_kill_timer(tt, &tt->timer_id);
	tooltip_kill_timer(tt, &tt->safe_timer_id);
	if (tt->popup) flux_popup_ondismiss(tt->popup, NULL, NULL);

	if (tt->brush) {
		ID2D1SolidColorBrush_Release(tt->brush);
		tt->brush = NULL;
	}
	if (tt->popup) flux_popup_destroy(tt->popup);
	flux_uiatip_release(tt->uia);

	flux_str_free(tt->tooltip_text);
	free(tt);
}

void flux_tooltip_settext(FluxTooltip *tt, FluxText *tr) {
	if (tt) tt->text = tr;
}

void flux_tooltip_settheme(FluxTooltip *tt, FluxThemeColors const *theme, bool is_dark) {
	if (!tt) return;
	tt->theme   = theme;
	tt->is_dark = is_dark;
}

static bool tooltip_str_eq(char const *a, char const *b) {
	if (a == b) return true;
	if (!a || !b) return false;
	return strcmp(a, b) == 0;
}

static float tooltip_cross(POINT o, POINT a, POINT b) {
	return ( float ) (a.x - o.x) * ( float ) (b.y - o.y) - ( float ) (a.y - o.y) * ( float ) (b.x - o.x);
}

static bool tooltip_in_triangle(POINT p, POINT a, POINT b, POINT c) {
	float u = tooltip_cross(a, b, p), v = tooltip_cross(b, c, p), w = tooltip_cross(c, a, p);
	if (tooltip_cross(a, b, c) == 0.0f) return false;
	return (u >= 0.0f && v >= 0.0f && w >= 0.0f) || (u <= 0.0f && v <= 0.0f && w <= 0.0f);
}

static void tooltip_corners(FluxRect const *r, POINT out [4]) {
	LONG l = ( LONG ) r->x, t = ( LONG ) r->y, right = ( LONG ) (r->x + r->w), bottom = ( LONG ) (r->y + r->h);
	out [0] = (POINT) {l, t};
	out [1] = (POINT) {l, bottom};
	out [2] = (POINT) {right, bottom};
	out [3] = (POINT) {right, t};
}

static bool tooltip_in_safe_zone(FluxTooltip const *tt, POINT p) {
	POINT c [8];
	tooltip_corners(&tt->request.owner_rect, c);
	tooltip_corners(&tt->shown, c + 4);
	for (int i = 0; i < 8; i++)
		for (int j = i + 1; j < 8; j++)
			for (int k = j + 1; k < 8; k++)
				if (tooltip_in_triangle(p, c [i], c [j], c [k])) return true;
	return false;
}

static UINT tooltip_delay(FluxTooltip const *tt) {
	UINT hover = 0u;
	if (!SystemParametersInfoW(SPI_GETMOUSEHOVERTIME, 0, &hover, 0)) hover = TOOLTIP_HOVER_MS;
	bool again = tt->last_dismiss_tick != 0 && GetTickCount64() - tt->last_dismiss_tick < TOOLTIP_RESHOW_WINDOW_MS;
	return again && !tt->request.keyboard ? hover * 3u / 2u : hover * 2u;
}

static void CALLBACK tooltip_timer_proc(HWND hwnd, UINT msg, UINT_PTR id, DWORD elapsed) {
	( void ) hwnd;
	( void ) msg;
	( void ) elapsed;

	FluxTooltip *tt = ( FluxTooltip * ) id;
	if (!tt || tt->timer_id != id) return;
	tooltip_kill_timer(tt, &tt->timer_id);
	if (tt->tooltip_text && !tt->is_visible) tooltip_show(tt);
}

static void CALLBACK tooltip_safe_proc(HWND hwnd, UINT msg, UINT_PTR id, DWORD elapsed) {
	( void ) hwnd;
	( void ) msg;
	( void ) elapsed;

	FluxTooltip *tt = ( FluxTooltip * ) (id - offsetof(FluxTooltip, safe_timer_id));
	if (tt->safe_timer_id == id) flux_tooltip_checkpointer(tt);
}

static bool tooltip_same_request(FluxTooltip const *tt, FluxTooltipRequest const *r) {
	return r->owner == tt->request.owner
	    && tooltip_str_eq(r->text, tt->tooltip_text)
	    && r->placement == tt->request.placement
	    && r->offset_x == tt->request.offset_x
	    && r->offset_y == tt->request.offset_y;
}

void flux_tooltip_request(FluxTooltip *tt, FluxTooltipRequest const *request) {
	if (!tt || !request || request->owner == XENT_NODE_INVALID || !request->text || !request->text [0]) return;
	bool live = tt->is_visible || tt->timer_id;
	if ((live || !request->keyboard) && tooltip_same_request(tt, request)) return;
	if (tt->is_visible) tooltip_hide(tt);
	tooltip_kill_timer(tt, &tt->timer_id);
	tt->request      = *request;
	tt->request.text = NULL;
	flux_str_replace(&tt->tooltip_text, request->text);
	HWND hwnd = flux_window_hwnd(tt->owner);
	if (hwnd) tt->timer_id = SetTimer(hwnd, ( UINT_PTR ) tt, tooltip_delay(tt), tooltip_timer_proc);
}

static void tooltip_forget(FluxTooltip *tt) {
	tooltip_kill_timer(tt, &tt->timer_id);
	tt->request = (FluxTooltipRequest) {.owner = XENT_NODE_INVALID};
	flux_str_replace(&tt->tooltip_text, NULL);
}

void flux_tooltip_leave(FluxTooltip *tt) {
	if (!tt || tt->is_visible || (tt->timer_id && tt->request.keyboard)) return;
	tooltip_forget(tt);
}

void flux_tooltip_checkpointer(FluxTooltip *tt) {
	POINT p;
	if (!tt || !tt->is_visible || !tt->safe_timer_id || !GetCursorPos(&p)) return;
	if (p.x == tt->opened_at.x && p.y == tt->opened_at.y) return;
	if (tooltip_in_safe_zone(tt, p)) return;
	tooltip_hide(tt);
	tooltip_forget(tt);
}

void flux_tooltip_trackowner(FluxTooltip *tt, FluxRect r) {
	if (!tt || !tt->is_visible) return;
	FluxRect const *was   = &tt->request.owner_rect;
	bool            moved = fabsf(r.x - was->x) > 0.5f
	                     || fabsf(r.y - was->y) > 0.5f
	                     || fabsf(r.w - was->w) > 0.5f
	                     || fabsf(r.h - was->h) > 0.5f;
	if (!moved) return;
	tooltip_hide(tt);
	tooltip_forget(tt);
}

XentNodeId flux_tooltip_owner(FluxTooltip const *tt) { return tt ? tt->request.owner : XENT_NODE_INVALID; }

void       flux_tooltip_dismiss(FluxTooltip *tt) {
	if (!tt) return;
	tooltip_kill_timer(tt, &tt->timer_id);
	if (tt->is_visible) tooltip_hide(tt);
}

bool            flux_tooltip_visible(FluxTooltip const *tt) { return tt ? tt->is_visible : false; }

static FluxSize tooltip_measure_content(FluxTooltip *tt) {
	FluxSize size = {0.0f, 0.0f};
	if (!tt->text || !tt->tooltip_text) return size;

	FluxTextStyle ts;
	memset(&ts, 0, sizeof(ts));
	ts.font_family    = NULL;
	ts.font_size      = FLUX_TOOLTIP_FONT_SIZE;
	ts.font_weight    = FLUX_FONT_REGULAR;
	ts.text_align     = FLUX_TEXT_LEFT;
	ts.vert_align     = FLUX_TEXT_TOP;
	ts.color          = flux_color_rgba(0, 0, 0, 0xe4);
	ts.word_wrap      = true;

	float max_text_w  = FLUX_TOOLTIP_MAX_WIDTH - FLUX_TOOLTIP_PAD_LEFT - FLUX_TOOLTIP_PAD_RIGHT;
	size              = flux_text_measure(tt->text, tt->tooltip_text, &ts, max_text_w);

	size.w           += FLUX_TOOLTIP_PAD_LEFT + FLUX_TOOLTIP_PAD_RIGHT;
	size.h           += FLUX_TOOLTIP_PAD_TOP + FLUX_TOOLTIP_PAD_BOTTOM;
	if (size.w > FLUX_TOOLTIP_MAX_WIDTH) size.w = FLUX_TOOLTIP_MAX_WIDTH;

	return size;
}

static void tooltip_opened(FluxTooltip *tt) {
	tt->is_visible = true;
	flux_uiatip_update(tt->uia, flux_popup_hwnd(tt->popup), tt->tooltip_text);
	flux_uiatip_raise(tt->uia, true);
	if (tt->request.event) tt->request.event(tt->request.event_ctx, tt->request.owner, true);
}

typedef struct TooltipBox {
	float l, t, r, b;
} TooltipBox;

static bool tooltip_side_fits(TooltipBox const *dock, TooltipBox const *work, FluxSize size, FluxPlacement side) {
	switch (side) {
	case FLUX_PLACEMENT_LEFT  : return dock->l - work->l >= size.w;
	case FLUX_PLACEMENT_RIGHT : return work->r - dock->r >= size.w;
	case FLUX_PLACEMENT_TOP   : return dock->t - work->t >= size.h;
	default                   : return work->b - dock->b >= size.h;
	}
}

static FluxPlacement
tooltip_choose_side(TooltipBox const *dock, TooltipBox const *work, FluxSize size, FluxPlacement want) {
	FluxPlacement tries [4] = {want};
	if (want == FLUX_PLACEMENT_LEFT || want == FLUX_PLACEMENT_RIGHT) {
		tries [1] = want == FLUX_PLACEMENT_LEFT ? FLUX_PLACEMENT_RIGHT : FLUX_PLACEMENT_LEFT;
		tries [2] = FLUX_PLACEMENT_TOP;
		tries [3] = FLUX_PLACEMENT_BOTTOM;
	}
	else {
		BOOL right_aligned = TRUE;
		if (!SystemParametersInfoW(SPI_GETMENUDROPALIGNMENT, 0, &right_aligned, 0)) right_aligned = TRUE;
		tries [1] = want == FLUX_PLACEMENT_TOP ? FLUX_PLACEMENT_BOTTOM : FLUX_PLACEMENT_TOP;
		tries [2] = right_aligned ? FLUX_PLACEMENT_RIGHT : FLUX_PLACEMENT_LEFT;
		tries [3] = right_aligned ? FLUX_PLACEMENT_LEFT : FLUX_PLACEMENT_RIGHT;
	}
	for (int i = 0; i < 4; i++)
		if (tooltip_side_fits(dock, work, size, tries [i])) return tries [i];
	return want;
}

static FluxPoint tooltip_place_side(TooltipBox const *dock, TooltipBox const *work, FluxSize size, FluxPlacement want) {
	FluxPoint at = {(dock->l + dock->r - size.w) * 0.5f, (dock->t + dock->b - size.h) * 0.5f};
	switch (tooltip_choose_side(dock, work, size, want)) {
	case FLUX_PLACEMENT_LEFT  : at.x = dock->l - size.w; break;
	case FLUX_PLACEMENT_RIGHT : at.x = dock->r; break;
	case FLUX_PLACEMENT_TOP   : at.y = dock->t - size.h; break;
	default                   : at.y = dock->b; break;
	}
	return at;
}

static FluxPoint
tooltip_place_cursor(FluxTooltipRequest const *r, POINT cursor, TooltipBox const *work, FluxSize size, float scale) {
	float     dx = r->offset_x * scale;
	float     x  = ( float ) cursor.x;
	FluxPoint at
	  = {r->rtl ? x - dx - size.w : x + dx, ( float ) cursor.y + (TOOLTIP_CURSOR_DROP + r->offset_y) * scale};
	if (at.y + size.h > work->b) at.y = work->b - size.h - TOOLTIP_EDGE * scale;
	if (at.x + size.w > work->r) at.x = work->r - size.w - TOOLTIP_EDGE * scale;
	return at;
}

static FluxPlacement tooltip_wanted_side(FluxTooltipRequest const *r) {
	switch (r->placement) {
	case FLUX_PLACEMENT_BOTTOM            :
	case FLUX_PLACEMENT_BOTTOM_EDGE_LEFT  :
	case FLUX_PLACEMENT_BOTTOM_EDGE_RIGHT : return FLUX_PLACEMENT_BOTTOM;
	case FLUX_PLACEMENT_LEFT              :
	case FLUX_PLACEMENT_LEFT_EDGE_TOP     :
	case FLUX_PLACEMENT_LEFT_EDGE_BOTTOM  : return r->rtl ? FLUX_PLACEMENT_RIGHT : FLUX_PLACEMENT_LEFT;
	case FLUX_PLACEMENT_RIGHT             :
	case FLUX_PLACEMENT_RIGHT_EDGE_TOP    :
	case FLUX_PLACEMENT_RIGHT_EDGE_BOTTOM : return r->rtl ? FLUX_PLACEMENT_LEFT : FLUX_PLACEMENT_RIGHT;
	default                               : return FLUX_PLACEMENT_TOP;
	}
}

static FluxPoint tooltip_position(FluxTooltip const *tt, POINT cursor, FluxSize size, float scale) {
	FluxTooltipRequest const *r       = &tt->request;
	FluxRect const           *box     = &r->target_rect;
	POINT                     near_pt = r->keyboard ? (POINT) {( LONG ) box->x, ( LONG ) box->y} : cursor;
	MONITORINFO               mi      = {.cbSize = sizeof(mi)};
	GetMonitorInfoW(MonitorFromPoint(near_pt, MONITOR_DEFAULTTONEAREST), &mi);
	TooltipBox work
	  = {( float ) mi.rcWork.left, ( float ) mi.rcWork.top, ( float ) mi.rcWork.right, ( float ) mi.rcWork.bottom};
	if (r->placement == FLUX_PLACEMENT_AUTO && !r->keyboard) return tooltip_place_cursor(r, cursor, &work, size, scale);

	float      gap  = r->keyboard ? TOOLTIP_KEYBOARD_GAP : TOOLTIP_MOUSE_GAP;
	float      gx   = (r->offset_x != 0.0f ? r->offset_x : gap) * scale;
	float      gy   = (r->offset_y != 0.0f ? r->offset_y : gap) * scale;
	TooltipBox dock = {( float ) cursor.x, ( float ) cursor.y, ( float ) cursor.x, ( float ) cursor.y};
	if (r->keyboard) dock = (TooltipBox) {box->x, box->y, box->x + box->w, box->y + box->h};
	dock = (TooltipBox) {dock.l - gx, dock.t - gy, dock.r + gx, dock.b + gy};
	return tooltip_place_side(&dock, &work, size, tooltip_wanted_side(r));
}

static void tooltip_show(FluxTooltip *tt) {
	HWND hwnd = flux_window_hwnd(tt->owner);
	if (!tt->tooltip_text || !tt->popup || !hwnd || !GetCursorPos(&tt->opened_at)) return;
	if (tt->request.keyboard && GetActiveWindow() != hwnd) return;

	FluxSize content = tooltip_measure_content(tt);
	if (content.w < 1.0f || content.h < 1.0f) return;

	float     scale = flux_window_dpi(tt->owner).dpi_x / FLUX_DPI_BASE;
	FluxSize  size  = {content.w * scale, content.h * scale};
	FluxPoint at    = tooltip_position(tt, tt->opened_at, size, scale);
	flux_popup_setrtl(tt->popup, tt->request.rtl);
	flux_popup_setsize(tt->popup, content.w, content.h);
	flux_popup_show(tt->popup, (FluxRect) {at.x, at.y, 0.0f, 0.0f}, FLUX_PLACEMENT_BOTTOM);
	tt->shown         = (FluxRect) {at.x, at.y, size.w, size.h};
	tt->safe_timer_id = SetTimer(hwnd, ( UINT_PTR ) &tt->safe_timer_id, TOOLTIP_SAFE_ZONE_MS, tooltip_safe_proc);
	tooltip_opened(tt);
}

static void tooltip_popup_gone(void *ctx) {
	FluxTooltip *tt = ( FluxTooltip * ) ctx;
	if (!tt->is_visible) return;
	tt->is_visible        = false;
	tt->last_dismiss_tick = GetTickCount64();
	tooltip_kill_timer(tt, &tt->safe_timer_id);
	flux_uiatip_raise(tt->uia, false);
	if (tt->request.event) tt->request.event(tt->request.event_ctx, tt->request.owner, false);
}

static void tooltip_hide(FluxTooltip *tt) { flux_popup_dismiss(tt->popup); }

static void tooltip_ensure_brush(FluxTooltip *tt, FluxGfx *gfx, ID2D1DeviceContext *d2d) {
	uint32_t gen = flux_gfx_generation(gfx);
	if (tt->brush && tt->brush_gen == gen) return;
	if (tt->brush) {
		ID2D1SolidColorBrush_Release(tt->brush);
		tt->brush = NULL;
	}
	if (!d2d) return;
	D2D1_COLOR_F          black = {0.0f, 0.0f, 0.0f, 1.0f};
	D2D1_BRUSH_PROPERTIES bp;
	bp.opacity       = 1.0f;
	bp.transform._11 = 1;
	bp.transform._12 = 0;
	bp.transform._21 = 0;
	bp.transform._22 = 1;
	bp.transform._31 = 0;
	bp.transform._32 = 0;
	HRESULT hr       = ID2D1RenderTarget_CreateSolidColorBrush(( ID2D1RenderTarget * ) d2d, &black, &bp, &tt->brush);
	if (SUCCEEDED(hr)) tt->brush_gen = gen;
}

static void tooltip_resolve_colors(FluxTooltip const *tt, FluxColor *bg, FluxColor *border, FluxColor *text_color) {
	FluxThemeColors const *theme = tt->theme;
	if (flux_theme_systemcontrast()) {
		FluxContrastColors p = flux_theme_contrastcolors();
		*bg                  = p.window;
		*border              = p.window_text;
		*text_color          = p.window_text;
		return;
	}

	*bg = tt->is_dark ? flux_color_rgb(44, 44, 44) : flux_color_rgb(249, 249, 249);
	if (tt->is_dark) *border = flux_color_rgba(0, 0, 0, 0x33);
	else *border = flux_color_rgba(0, 0, 0, 0x0f);
	if (theme) *text_color = theme->text_primary;
	else if (tt->is_dark) *text_color = flux_color_rgba(255, 255, 255, 0xe4);
	else *text_color = flux_color_rgba(0, 0, 0, 0xe4);
}

static FluxRenderCtx tooltip_render_context(FluxTooltip *tt, ID2D1DeviceContext *d2d) {
	FluxRenderCtx rc;
	memset(&rc, 0, sizeof(rc));
	rc.d2d     = d2d;
	rc.brush   = tt->brush;
	rc.text    = tt->text;
	rc.theme   = tt->theme;
	rc.dpi     = flux_window_dpi(tt->owner);
	rc.is_dark = tt->is_dark;
	return rc;
}

static XentDl *
tooltip_record(FluxTooltip *tt, FluxRect const *bounds, FluxColor bg, FluxColor border, FluxColor text_color) {
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	bool     ok    = flux_rec_fillrounded(b, bounds, FLUX_TOOLTIP_CORNER_RADIUS, bg);
	float    half  = FLUX_TOOLTIP_BORDER_WIDTH * 0.5f;
	FluxRect inset = {bounds->x + half, bounds->y + half, bounds->w - half * 2.0f, bounds->h - half * 2.0f};
	if (ok) ok = flux_rec_strokerounded(b, &inset, FLUX_TOOLTIP_CORNER_RADIUS, border, FLUX_TOOLTIP_BORDER_WIDTH);
	if (ok && tt->tooltip_text) {
		FluxRect text_rect = {
		  FLUX_TOOLTIP_PAD_LEFT, FLUX_TOOLTIP_PAD_TOP, bounds->w - FLUX_TOOLTIP_PAD_LEFT - FLUX_TOOLTIP_PAD_RIGHT,
		  bounds->h - FLUX_TOOLTIP_PAD_TOP - FLUX_TOOLTIP_PAD_BOTTOM};
		XentTextStyle style = {
		  .font_size   = FLUX_TOOLTIP_FONT_SIZE,
		  .font_weight = FLUX_FONT_REGULAR,
		  .flags       = XENT_DL_TEXT_WRAP,
		};
		ok = flux_rec_textex(b, &text_rect, tt->tooltip_text, &style, text_color);
	}
	return flux_rec_finish(b, ok);
}

static void tooltip_paint(void *ctx, FluxPopup *popup) {
	FluxTooltip *tt = ( FluxTooltip * ) ctx;
	if (!tt || !tt->tooltip_text) return;

	FluxGfx *gfx = flux_popup_gfx(popup);
	if (!gfx) return;

	ID2D1DeviceContext *d2d = flux_gfx_d2d(gfx);
	if (!d2d) return;

	tooltip_ensure_brush(tt, gfx, d2d);
	if (!tt->brush) return;

	FluxColor bg         = {0};
	FluxColor border     = {0};
	FluxColor text_color = {0};
	tooltip_resolve_colors(tt, &bg, &border, &text_color);
	bg                       = flux_popup_acrylictint(popup, bg);

	FluxSize      popup_size = tooltip_measure_content(tt);
	FluxRect      bounds     = {0.0f, 0.0f, popup_size.w, popup_size.h};
	FluxRenderCtx rc         = tooltip_render_context(tt, d2d);
	XentDl       *list       = tooltip_record(tt, &bounds, bg, border, text_color);
	if (list && flux_popup_rtl(popup)) xent_dl_mirror(list, popup_size.w);
	if (list) {
		flux_xtk_replayrc(&rc, list);
		xent_dl_free(list);
	}
}

void flux_tooltip_setrtl(FluxTooltip *tt, bool rtl) {
	if (tt) flux_popup_setrtl(tt->popup, rtl);
}

void flux_tooltip_showat(FluxTooltip *tt, char const *text, FluxRect anchor, FluxPlacement placement) {
	if (!tt || !text || !tt->popup) return;
	tooltip_kill_timer(tt, &tt->timer_id);
	bool open = tt->is_visible;
	bool same = open && tooltip_str_eq(text, tt->tooltip_text);
	flux_str_replace(&tt->tooltip_text, text);
	tt->request.owner = XENT_NODE_INVALID;
	FluxSize size     = tooltip_measure_content(tt);
	if (size.w < 1.0f || size.h < 1.0f) return;
	flux_popup_setsize(tt->popup, size.w, size.h);
	if (open) {
		flux_popup_setanchor(tt->popup, anchor, placement);
		if (same) return;
		flux_uiatip_update(tt->uia, flux_popup_hwnd(tt->popup), tt->tooltip_text);
		InvalidateRect(flux_popup_hwnd(tt->popup), NULL, FALSE);
		return;
	}
	flux_popup_show(tt->popup, anchor, placement);
	tooltip_opened(tt);
	flux_popup_reposition(tt->popup);
}
