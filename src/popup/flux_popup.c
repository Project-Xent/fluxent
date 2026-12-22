#include "fluxent/flux_popup.h"
#include "graphics/flux_graphics_compose.h"
#include "render/flux_anim.h"
#include "runtime/flux_anim_driver.h"
#include "popup/flux_popup_tree.h"
#include "render/flux_dl_replay.h"
#include "render/flux_fluent.h"
#include "render/flux_render_internal.h"
#include "render/flux_scroll_geom.h"
#include "theme/flux_theme_contrast.h"
#include "store/flux_node_rec.h"
#include "fluxent/flux_input.h"
#include "input/flux_input_internal.h"
#include "a11y/flux_uia.h"

#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include <cd2d.h>
#include <windows.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct FluxPopupAnim {
	FluxPopupAnimStyle style;
	bool               active;
	bool               closing;
	bool               is_layered;
	float              progress;
	ULONGLONG          start_ms;
	DWORD              duration_ms;
	int                final_x, final_y, final_pw, final_ph;
	FluxPlacement      final_placement;
} FluxPopupAnim;

struct FluxPopup {
	FluxWindow           *owner;
	HWND                  owner_hwnd;
	HWND                  popup_hwnd;
	FluxGfx              *graphics;

	XentCtx              *ctx;
	FluxStore            *store;
	XentNodeId            content_root;
	FluxPopupTree        *tree;
	bool                  tree_busy;
	ULONGLONG             redraw_due;
	float                 tree_sx, tree_sy, tree_cx, tree_cy;
	bool                  rtl;

	FluxRect              anchor;
	FluxPlacement         placement;
	float                 content_w;
	float                 content_h;
	float                 offset_x;
	float                 offset_y;

	bool                  is_visible;
	uint64_t              show_seq;
	bool                  dismiss_on_outside;
	bool                  dismiss_on_move_away;

	FluxPopupClosingFn    closing_cb;
	void                 *closing_ctx;
	FluxPopupDismissFn    dismiss_cb;
	void                 *dismiss_ctx;
	FluxPopupOwnerPressFn owner_press;
	void                 *owner_press_ctx;
	FluxPopupOwnerKeyFn   owner_key;
	void                 *owner_key_ctx;

	FluxPopupPaintFn      paint_cb;
	void                 *paint_ctx;
	FluxPopupRecordFn     record_cb;
	void                 *record_ctx;
	FluxText             *record_text;
	ID2D1SolidColorBrush *record_brush;
	uint32_t              record_brush_gen;
	ID2D1CommandList     *shadow_caster;
	ID2D1Effect          *shadow_fx;
	FluxRect              shadow_band;
	float                 shadow_corner;
	bool                  shadow_dark;
	uint32_t              shadow_gen;

	FluxInput            *host_input;
	XentNodeId            host_owner;

	FluxPopupObjectFn     object_cb;
	void                 *object_ctx;
	FluxPopupMouseFn      mouse_cb;
	void                 *mouse_ctx;
	bool                  mouse_tracking;
	bool                  last_input_touch;

	float                 max_content_h;

	bool                  acrylic_active;
	bool                  shadow;
	float                 split_closed;
	float                 split_offset;
	float                 corner;

	FluxPopupAnim         anim;
};

static FluxPopup **g_popup_registry       = NULL;
static int         g_popup_registry_count = 0;
static int         g_popup_registry_cap   = 0;
static uint64_t    g_popup_show_seq       = 0;

static int         popup_registry_find(FluxPopup *p) {
	for (int i = 0; i < g_popup_registry_count; i++)
		if (g_popup_registry [i] == p) return i;
	return -1;
}

static void popup_registry_add(FluxPopup *p) {
	if (!p) return;
	if (popup_registry_find(p) >= 0) return;
	if (g_popup_registry_count >= g_popup_registry_cap) {
		int         new_cap = g_popup_registry_cap ? g_popup_registry_cap * 2 : 64;
		FluxPopup **items   = ( FluxPopup ** ) realloc(g_popup_registry, ( size_t ) new_cap * sizeof(*items));
		if (!items) return;
		g_popup_registry     = items;
		g_popup_registry_cap = new_cap;
	}
	g_popup_registry [g_popup_registry_count++] = p;
}

static void popup_registry_remove(FluxPopup *p) {
	int idx = popup_registry_find(p);
	if (idx < 0) return;
	g_popup_registry [idx] = g_popup_registry [--g_popup_registry_count];
	if (g_popup_registry_count == 0) {
		free(g_popup_registry);
		g_popup_registry     = NULL;
		g_popup_registry_cap = 0;
	}
}

#define POPUP_MENU_DURATION_MS   250
#define POPUP_MENU_FADE_MS       83
#define POPUP_MENU_CLOSED_SCALE  0.5f
#define POPUP_FLYOUT_DURATION_MS 167
#define POPUP_FLYOUT_OFFSET_DIP  50.0f
#define POPUP_ACRYLIC_BLUR       30.0f
#define FLUX_POPUP_REDRAW_TIMER  0xf3

static void             popup_stop_animation(FluxPopup *popup);
static LRESULT CALLBACK popup_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
static void             popup_position(FluxPopup *popup);
static wchar_t const   *POPUP_CLASS_NAME = L"FluxPopupClass";
static ATOM             s_popup_class    = 0;

static void             ensure_popup_class(void) {
	if (s_popup_class) return;
	WNDCLASSEXW wc   = {0};
	wc.cbSize        = sizeof(wc);
	wc.style         = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc   = popup_wnd_proc;
	wc.hInstance     = GetModuleHandleW(NULL);
	wc.hCursor       = LoadCursorW(NULL, IDC_ARROW);
	wc.hbrBackground = NULL;
	wc.lpszClassName = POPUP_CLASS_NAME;
	s_popup_class    = RegisterClassExW(&wc);
}

FluxPopup *flux_popup_create(FluxWindow *owner) {
	if (!owner) return NULL;

	ensure_popup_class();

	FluxPopup *popup = ( FluxPopup * ) calloc(1, sizeof(*popup));
	if (!popup) return NULL;

	popup->owner              = owner;
	popup->owner_hwnd         = flux_window_hwnd(owner);
	popup->dismiss_on_outside = true;
	popup->content_w          = 200.0f;
	popup->content_h          = 100.0f;
	popup->placement          = FLUX_PLACEMENT_BOTTOM;
	popup->content_root       = XENT_NODE_INVALID;
	popup->tree_sx            = 1.0f;
	popup->tree_sy            = 1.0f;

	popup->popup_hwnd         = CreateWindowExW(
	  WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP, POPUP_CLASS_NAME, L"",
	  WS_POPUP | WS_CLIPSIBLINGS, 0, 0, 1, 1, popup->owner_hwnd, NULL, GetModuleHandleW(NULL), popup
	);

	if (!popup->popup_hwnd) {
		free(popup);
		return NULL;
	}

	SetWindowLongPtrW(popup->popup_hwnd, GWLP_USERDATA, ( LONG_PTR ) popup);
	popup_registry_add(popup);

	popup->graphics = flux_gfx_create(NULL);
	if (!popup->graphics) {
		DestroyWindow(popup->popup_hwnd);
		free(popup);
		return NULL;
	}

	HRESULT hr = flux_gfx_attach(popup->graphics, popup->popup_hwnd);
	if (FAILED(hr)) {
		flux_gfx_destroy(popup->graphics);
		DestroyWindow(popup->popup_hwnd);
		free(popup);
		return NULL;
	}

	return popup;
}

static void popup_mark_uia_dirty(FluxPopup const *popup, XentNodeId owner) {
	if (!popup || !popup->store) return;
	flux_uia_markdirty(popup->store, owner, FLUX_UIA_DIRTY_TREE | FLUX_UIA_DIRTY_PATTERN);
	flux_uia_markdirty(popup->store, popup->content_root, FLUX_UIA_DIRTY_TREE);
}

static void popup_host_detach(FluxPopup *popup) {
	if (!popup->host_input) return;
	FluxNodeRec *root  = flux_store_find(popup->store, popup->content_root);
	FluxNodeRec *owner = flux_store_find(popup->store, popup->host_owner);
	if (root) root->popup = NULL;
	if (owner && owner->uia_popup == popup->content_root) owner->uia_popup = XENT_NODE_INVALID;
	popup_mark_uia_dirty(popup, popup->host_owner);
	popup->host_input = NULL;
}

void flux_popup_destroy(FluxPopup *popup) {
	if (!popup) return;
	popup_registry_remove(popup);
	flux_anim_unregister(&popup->anim);
	flux_anim_unregister(&popup->tree_busy);
	if (popup->popup_hwnd) {
		KillTimer(popup->popup_hwnd, FLUX_POPUP_REDRAW_TIMER);
		popup->redraw_due = 0;
		SetWindowLongPtrW(popup->popup_hwnd, GWLP_USERDATA, 0);
		DestroyWindow(popup->popup_hwnd);
	}
	popup_host_detach(popup);
	flux_popup_treedestroy(popup->tree);
	if (popup->record_brush) ID2D1SolidColorBrush_Release(popup->record_brush);
	if (popup->shadow_fx) (( IUnknown * ) popup->shadow_fx)->lpVtbl->Release(( IUnknown * ) popup->shadow_fx);
	if (popup->shadow_caster)
		(( IUnknown * ) popup->shadow_caster)->lpVtbl->Release(( IUnknown * ) popup->shadow_caster);
	if (popup->graphics) flux_gfx_destroy(popup->graphics);
	free(popup);
}

bool flux_popup_setcontent(FluxPopup *popup, XentCtx *ctx, FluxStore *store, XentNodeId content_root) {
	if (!popup || !ctx || !store || !xent_node_valid(ctx, content_root)) return false;
	FluxPopupTree *tree = flux_popup_treecreate(popup->owner, ctx, store, content_root);
	if (!tree) return false;
	flux_popup_treedestroy(popup->tree);
	popup->tree         = tree;
	popup->ctx          = ctx;
	popup->store        = store;
	popup->content_root = content_root;
	xent_setdir(ctx, content_root, popup->rtl ? XENT_DIRECTION_RTL : XENT_DIRECTION_LTR);
	return true;
}

void flux_popup_setrtl(FluxPopup *popup, bool rtl) {
	if (!popup) return;
	popup->rtl = rtl;
	if (popup->tree) xent_setdir(popup->ctx, popup->content_root, rtl ? XENT_DIRECTION_RTL : XENT_DIRECTION_LTR);
}

bool flux_popup_rtl(FluxPopup const *popup) { return popup && popup->rtl; }

void flux_popup_setsize(FluxPopup *popup, float width, float height) {
	if (!popup) return;
	popup->content_w = width;
	popup->content_h = height;
	if (popup->is_visible) popup_position(popup);
}

void flux_popup_setdismissoutside(FluxPopup *popup, bool dismiss) {
	if (!popup) return;
	popup->dismiss_on_outside = dismiss;
}

void flux_popup_ondismiss(FluxPopup *popup, FluxPopupDismissFn cb, void *ctx) {
	if (!popup) return;
	popup->dismiss_cb  = cb;
	popup->dismiss_ctx = ctx;
}

void flux_popup_onclosing(FluxPopup *popup, FluxPopupClosingFn cb, void *ctx) {
	if (!popup) return;
	popup->closing_cb  = cb;
	popup->closing_ctx = ctx;
}

void flux_popup_setanim(FluxPopup *popup, FluxPopupAnimStyle style) {
	if (!popup) return;
	popup->anim.style = style;
}

static float popup_scale_for_owner(FluxPopup const *popup) {
	UINT dpi = GetDpiForWindow(popup->owner_hwnd);
	return dpi / FLUX_DPI_BASE;
}

static RECT popup_owner_work_rect(FluxPopup const *popup) {
	HMONITOR    mon = MonitorFromWindow(popup->owner_hwnd, MONITOR_DEFAULTTONEAREST);
	MONITORINFO mi  = {.cbSize = sizeof(mi)};
	GetMonitorInfoW(mon, &mi);
	return mi.rcWork;
}

static void popup_clamp_content_height(FluxPopup const *popup, RECT const *work, float scale, float *content_h) {
	float const screen_margin = 8.0f;
	float       work_h_dip    = (( float ) (work->bottom - work->top)) / scale - 2.0f * screen_margin;

	if (work_h_dip < 64.0f) work_h_dip = 64.0f;
	if (popup->max_content_h > 0.0f && popup->max_content_h < work_h_dip) work_h_dip = popup->max_content_h;
	if (*content_h > work_h_dip) *content_h = work_h_dip;
}

float flux_popup_fitcontentheight(FluxPopup const *popup, float height) {
	RECT work = popup_owner_work_rect(popup);
	popup_clamp_content_height(popup, &work, popup_scale_for_owner(popup), &height);
	return height;
}

static bool popup_anchor_is_control(FluxRect const *anchor) { return anchor->w > 0.5f || anchor->h > 0.5f; }

static FluxPlacement const kPopupMirror [] = {
  [FLUX_PLACEMENT_BOTTOM]            = FLUX_PLACEMENT_BOTTOM,
  [FLUX_PLACEMENT_TOP]               = FLUX_PLACEMENT_TOP,
  [FLUX_PLACEMENT_LEFT]              = FLUX_PLACEMENT_RIGHT,
  [FLUX_PLACEMENT_RIGHT]             = FLUX_PLACEMENT_LEFT,
  [FLUX_PLACEMENT_AUTO]              = FLUX_PLACEMENT_BOTTOM,
  [FLUX_PLACEMENT_BOTTOM_EDGE_LEFT]  = FLUX_PLACEMENT_BOTTOM_EDGE_RIGHT,
  [FLUX_PLACEMENT_BOTTOM_EDGE_RIGHT] = FLUX_PLACEMENT_BOTTOM_EDGE_LEFT,
  [FLUX_PLACEMENT_TOP_EDGE_LEFT]     = FLUX_PLACEMENT_TOP_EDGE_RIGHT,
  [FLUX_PLACEMENT_TOP_EDGE_RIGHT]    = FLUX_PLACEMENT_TOP_EDGE_LEFT,
  [FLUX_PLACEMENT_RIGHT_EDGE_TOP]    = FLUX_PLACEMENT_LEFT_EDGE_TOP,
  [FLUX_PLACEMENT_LEFT_EDGE_TOP]     = FLUX_PLACEMENT_RIGHT_EDGE_TOP,
  [FLUX_PLACEMENT_RIGHT_EDGE_BOTTOM] = FLUX_PLACEMENT_LEFT_EDGE_BOTTOM,
  [FLUX_PLACEMENT_LEFT_EDGE_BOTTOM]  = FLUX_PLACEMENT_RIGHT_EDGE_BOTTOM,
  [FLUX_PLACEMENT_FULL]              = FLUX_PLACEMENT_FULL,
};

static FluxPlacement const kPopupFlip [] = {
  [FLUX_PLACEMENT_BOTTOM]            = FLUX_PLACEMENT_TOP,
  [FLUX_PLACEMENT_TOP]               = FLUX_PLACEMENT_BOTTOM,
  [FLUX_PLACEMENT_LEFT]              = FLUX_PLACEMENT_RIGHT,
  [FLUX_PLACEMENT_RIGHT]             = FLUX_PLACEMENT_LEFT,
  [FLUX_PLACEMENT_AUTO]              = FLUX_PLACEMENT_BOTTOM,
  [FLUX_PLACEMENT_BOTTOM_EDGE_LEFT]  = FLUX_PLACEMENT_TOP_EDGE_LEFT,
  [FLUX_PLACEMENT_BOTTOM_EDGE_RIGHT] = FLUX_PLACEMENT_TOP_EDGE_RIGHT,
  [FLUX_PLACEMENT_TOP_EDGE_LEFT]     = FLUX_PLACEMENT_BOTTOM_EDGE_LEFT,
  [FLUX_PLACEMENT_TOP_EDGE_RIGHT]    = FLUX_PLACEMENT_BOTTOM_EDGE_RIGHT,
  [FLUX_PLACEMENT_RIGHT_EDGE_TOP]    = FLUX_PLACEMENT_LEFT_EDGE_TOP,
  [FLUX_PLACEMENT_LEFT_EDGE_TOP]     = FLUX_PLACEMENT_RIGHT_EDGE_TOP,
  [FLUX_PLACEMENT_RIGHT_EDGE_BOTTOM] = FLUX_PLACEMENT_LEFT_EDGE_BOTTOM,
  [FLUX_PLACEMENT_LEFT_EDGE_BOTTOM]  = FLUX_PLACEMENT_RIGHT_EDGE_BOTTOM,
  [FLUX_PLACEMENT_FULL]              = FLUX_PLACEMENT_FULL,
};

static FluxPlacement const kPopupSide [] = {
  [FLUX_PLACEMENT_BOTTOM]            = FLUX_PLACEMENT_BOTTOM,
  [FLUX_PLACEMENT_TOP]               = FLUX_PLACEMENT_TOP,
  [FLUX_PLACEMENT_LEFT]              = FLUX_PLACEMENT_LEFT,
  [FLUX_PLACEMENT_RIGHT]             = FLUX_PLACEMENT_RIGHT,
  [FLUX_PLACEMENT_AUTO]              = FLUX_PLACEMENT_BOTTOM,
  [FLUX_PLACEMENT_BOTTOM_EDGE_LEFT]  = FLUX_PLACEMENT_BOTTOM,
  [FLUX_PLACEMENT_BOTTOM_EDGE_RIGHT] = FLUX_PLACEMENT_BOTTOM,
  [FLUX_PLACEMENT_TOP_EDGE_LEFT]     = FLUX_PLACEMENT_TOP,
  [FLUX_PLACEMENT_TOP_EDGE_RIGHT]    = FLUX_PLACEMENT_TOP,
  [FLUX_PLACEMENT_RIGHT_EDGE_TOP]    = FLUX_PLACEMENT_RIGHT,
  [FLUX_PLACEMENT_LEFT_EDGE_TOP]     = FLUX_PLACEMENT_LEFT,
  [FLUX_PLACEMENT_RIGHT_EDGE_BOTTOM] = FLUX_PLACEMENT_RIGHT,
  [FLUX_PLACEMENT_LEFT_EDGE_BOTTOM]  = FLUX_PLACEMENT_LEFT,
  [FLUX_PLACEMENT_FULL]              = FLUX_PLACEMENT_AUTO,
};

FluxPlacement flux_placement_fromxtk(uint32_t xtk_placement) {
	static FluxPlacement const kFromXtk [] = {
	  [XTK_FLYOUT_PLACE_TOP]               = FLUX_PLACEMENT_TOP,
	  [XTK_FLYOUT_PLACE_BOTTOM]            = FLUX_PLACEMENT_BOTTOM,
	  [XTK_FLYOUT_PLACE_LEFT]              = FLUX_PLACEMENT_LEFT,
	  [XTK_FLYOUT_PLACE_RIGHT]             = FLUX_PLACEMENT_RIGHT,
	  [XTK_FLYOUT_PLACE_FULL]              = FLUX_PLACEMENT_FULL,
	  [XTK_FLYOUT_PLACE_TOP_EDGE_LEFT]     = FLUX_PLACEMENT_TOP_EDGE_LEFT,
	  [XTK_FLYOUT_PLACE_TOP_EDGE_RIGHT]    = FLUX_PLACEMENT_TOP_EDGE_RIGHT,
	  [XTK_FLYOUT_PLACE_BOTTOM_EDGE_LEFT]  = FLUX_PLACEMENT_BOTTOM_EDGE_LEFT,
	  [XTK_FLYOUT_PLACE_BOTTOM_EDGE_RIGHT] = FLUX_PLACEMENT_BOTTOM_EDGE_RIGHT,
	  [XTK_FLYOUT_PLACE_LEFT_EDGE_TOP]     = FLUX_PLACEMENT_LEFT_EDGE_TOP,
	  [XTK_FLYOUT_PLACE_LEFT_EDGE_BOTTOM]  = FLUX_PLACEMENT_LEFT_EDGE_BOTTOM,
	  [XTK_FLYOUT_PLACE_RIGHT_EDGE_TOP]    = FLUX_PLACEMENT_RIGHT_EDGE_TOP,
	  [XTK_FLYOUT_PLACE_RIGHT_EDGE_BOTTOM] = FLUX_PLACEMENT_RIGHT_EDGE_BOTTOM,
	  [XTK_FLYOUT_PLACE_AUTO]              = FLUX_PLACEMENT_AUTO,
	};
	return xtk_placement < sizeof(kFromXtk) / sizeof(kFromXtk [0]) ? kFromXtk [xtk_placement] : FLUX_PLACEMENT_AUTO;
}

static FluxPlacement popup_side(FluxPlacement placement) {
	return ( unsigned ) placement <= FLUX_PLACEMENT_FULL ? kPopupSide [placement] : FLUX_PLACEMENT_BOTTOM;
}

static FluxPlacement popup_effective_placement(FluxPlacement placement, bool rtl) {
	if (( unsigned ) placement > FLUX_PLACEMENT_FULL) return FLUX_PLACEMENT_BOTTOM;
	if (placement == FLUX_PLACEMENT_AUTO) return FLUX_PLACEMENT_BOTTOM;
	return rtl ? kPopupMirror [placement] : placement;
}

static FluxPlacement popup_flip_placement(FluxPlacement placement) {
	return ( unsigned ) placement <= FLUX_PLACEMENT_FULL ? kPopupFlip [placement] : FLUX_PLACEMENT_BOTTOM;
}

typedef struct PopupPositionParams {
	FluxRect const *anchor;
	FluxPlacement   placement;
	float           aw;
	float           ah;
	float           scale;
	int             pw;
	int             ph;
} PopupPositionParams;

typedef struct PopupPoint {
	int x;
	int y;
} PopupPoint;

typedef struct PopupWindowMessage {
	HWND       hwnd;
	FluxPopup *popup;
	UINT       msg;
	WPARAM     wp;
	LPARAM     lp;
} PopupWindowMessage;

typedef struct PopupMouseCoord {
	float x;
	float y;
} PopupMouseCoord;

static PopupPoint popup_position_bottom(PopupPositionParams const *p, bool anchored) {
	return (PopupPoint) {
	  anchored ? ( int ) (p->anchor->x + (p->anchor->w - p->aw * p->scale) * 0.5f) : ( int ) p->anchor->x,
	  anchored ? ( int ) (p->anchor->y + p->anchor->h + 4 * p->scale) : ( int ) (p->anchor->y + p->anchor->h),
	};
}

static PopupPoint popup_position_top(PopupPositionParams const *p, bool anchored) {
	return (PopupPoint) {
	  anchored ? ( int ) (p->anchor->x + (p->anchor->w - p->aw * p->scale) * 0.5f) : ( int ) p->anchor->x,
	  anchored ? ( int ) (p->anchor->y - p->ph - 4 * p->scale) : ( int ) (p->anchor->y - p->ph),
	};
}

static PopupPoint popup_position_right(PopupPositionParams const *p, bool anchored) {
	return (PopupPoint) {
	  ( int ) (p->anchor->x + p->anchor->w + (anchored ? 4 * p->scale : 0)),
	  ( int ) (p->anchor->y + (p->anchor->h - p->ah * p->scale) * 0.5f),
	};
}

static PopupPoint popup_position_left(PopupPositionParams const *p, bool anchored) {
	return (PopupPoint) {
	  ( int ) (p->anchor->x - p->pw - (anchored ? 4 * p->scale : 0)),
	  ( int ) (p->anchor->y + (p->anchor->h - p->ah * p->scale) * 0.5f),
	};
}

static PopupPoint popup_position_edge(PopupPositionParams const *p, HWND owner_hwnd) {
	if (p->placement == FLUX_PLACEMENT_FULL) {
		RECT rc = {0};
		if (owner_hwnd && GetClientRect(owner_hwnd, &rc)) {
			POINT tl = {rc.left, rc.top};
			ClientToScreen(owner_hwnd, &tl);
			return (PopupPoint) {tl.x + ((rc.right - rc.left) - p->pw) / 2, tl.y + ((rc.bottom - rc.top) - p->ph) / 2};
		}
	}
	FluxRect const *a     = p->anchor;
	int             gap   = ( int ) (4 * p->scale + 0.5f);
	int             left  = ( int ) a->x;
	int             right = ( int ) (a->x + a->w) - p->pw;
	int             below = ( int ) (a->y + a->h) + gap;
	int             above = ( int ) a->y - p->ph - gap;
	int             bot   = ( int ) (a->y + a->h) - p->ph;
	switch (p->placement) {
	case FLUX_PLACEMENT_BOTTOM_EDGE_LEFT  : return (PopupPoint) {left, below};
	case FLUX_PLACEMENT_BOTTOM_EDGE_RIGHT : return (PopupPoint) {right, below};
	case FLUX_PLACEMENT_TOP_EDGE_LEFT     : return (PopupPoint) {left, above};
	case FLUX_PLACEMENT_TOP_EDGE_RIGHT    : return (PopupPoint) {right, above};
	case FLUX_PLACEMENT_RIGHT_EDGE_TOP    : return (PopupPoint) {( int ) (a->x + a->w) + gap, ( int ) a->y};
	case FLUX_PLACEMENT_RIGHT_EDGE_BOTTOM : return (PopupPoint) {( int ) (a->x + a->w) + gap, bot};
	case FLUX_PLACEMENT_LEFT_EDGE_BOTTOM  : return (PopupPoint) {( int ) a->x - p->pw - gap, bot};
	default                               : return (PopupPoint) {( int ) a->x - p->pw - gap, ( int ) a->y};
	}
}

static void popup_compute_position(PopupPositionParams const *p, HWND owner_hwnd, int *x, int *y) {
	if (p->placement >= FLUX_PLACEMENT_BOTTOM_EDGE_LEFT) {
		PopupPoint edge = popup_position_edge(p, owner_hwnd);
		*x              = edge.x;
		*y              = edge.y;
		return;
	}
	bool       anchored = popup_anchor_is_control(p->anchor);
	PopupPoint point    = {( int ) p->anchor->x, ( int ) (p->anchor->y + p->anchor->h)};

	switch (p->placement) {
	case FLUX_PLACEMENT_BOTTOM : point = popup_position_bottom(p, anchored); break;
	case FLUX_PLACEMENT_TOP    : point = popup_position_top(p, anchored); break;
	case FLUX_PLACEMENT_RIGHT  : point = popup_position_right(p, anchored); break;
	case FLUX_PLACEMENT_LEFT   : point = popup_position_left(p, anchored); break;
	case FLUX_PLACEMENT_AUTO   :
	default                    : break;
	}
	*x = point.x;
	*y = point.y;
}

static bool popup_needs_flip(PopupPositionParams const *p, RECT const *work, int x, int y) {
	switch (popup_side(p->placement)) {
	case FLUX_PLACEMENT_BOTTOM : return y + p->ph > work->bottom;
	case FLUX_PLACEMENT_TOP    : return y < work->top;
	case FLUX_PLACEMENT_RIGHT  : return x + p->pw > work->right;
	case FLUX_PLACEMENT_LEFT   : return x < work->left;
	case FLUX_PLACEMENT_AUTO   :
	default                    : return false;
	}
}

static void popup_clamp_window_rect(RECT const *work, int pw, int ph, int *x, int *y) {
	if (*x + pw > work->right) *x = work->right - pw;
	if (*x < work->left) *x = work->left;
	if (*y + ph > work->bottom) *y = work->bottom - ph;
	if (*y < work->top) *y = work->top;
}

static float popup_window_scale(HWND hwnd) {
	UINT dpi = GetDpiForWindow(hwnd);
	return dpi > 0 ? ( float ) dpi / FLUX_DPI_BASE : 1.0f;
}

typedef struct PopupInsets {
	float l, t, r, b;
} PopupInsets;

static PopupInsets popup_insets(FluxPopup const *popup) {
	if (!popup->shadow || !flux_graphics_compositionenabled(popup->graphics)) return (PopupInsets) {0};
	return (PopupInsets) {16.0f, 8.0f, 16.0f, 24.0f};
}

static FluxRect popup_split_band(FluxPopup const *popup);

static void     popup_release_shadow_cache(FluxPopup *popup) {
	if (popup->shadow_fx) {
		(( IUnknown * ) popup->shadow_fx)->lpVtbl->Release(( IUnknown * ) popup->shadow_fx);
		popup->shadow_fx = NULL;
	}
	if (popup->shadow_caster) {
		(( IUnknown * ) popup->shadow_caster)->lpVtbl->Release(( IUnknown * ) popup->shadow_caster);
		popup->shadow_caster = NULL;
	}
}

static bool popup_shadow_cache_valid(FluxPopup const *popup, FluxRect const *band, bool dark, uint32_t gen) {
	return popup->shadow_fx
	    && popup->shadow_caster
	    && popup->shadow_gen == gen
	    && popup->shadow_corner == popup->corner
	    && popup->shadow_dark == dark
	    && popup->shadow_band.x == band->x
	    && popup->shadow_band.y == band->y
	    && popup->shadow_band.w == band->w
	    && popup->shadow_band.h == band->h;
}

static bool popup_build_shadow_cache(
  FluxPopup *popup, ID2D1DeviceContext *d2d, PopupInsets in, FluxRect const *band, bool dark, uint32_t gen
) {
	popup_release_shadow_cache(popup);
	ID2D1CommandList *caster = NULL;
	ID2D1Effect      *fx     = NULL;
	ID2D1Image       *target = NULL;
	if (FAILED(ID2D1DeviceContext_CreateCommandList(d2d, &caster))) return false;
	ID2D1DeviceContext_GetTarget(d2d, &target);
	ID2D1DeviceContext_SetTarget(d2d, ( ID2D1Image * ) caster);
	D2D1_ROUNDED_RECT rr = {
	  {in.l + band->x, in.t + band->y, in.l + band->x + band->w, in.t + band->y + band->h},
      popup->corner,
	  popup->corner
    };
	ID2D1RenderTarget_FillRoundedRectangle(( ID2D1RenderTarget * ) d2d, &rr, ( ID2D1Brush * ) popup->record_brush);
	ID2D1CommandList_Close(caster);
	ID2D1DeviceContext_SetTarget(d2d, target);
	if (target) (( IUnknown * ) target)->lpVtbl->Release(( IUnknown * ) target);
	if (FAILED(ID2D1DeviceContext_CreateEffect(d2d, &CLSID_D2D1Shadow, &fx))) {
		(( IUnknown * ) caster)->lpVtbl->Release(( IUnknown * ) caster);
		return false;
	}
	float sigma     = 16.0f / 2.0f;
	float color [4] = {0.0f, 0.0f, 0.0f, dark ? 0.26f : 0.14f};
	ID2D1Effect_SetInput(fx, 0, ( ID2D1Image * ) caster, TRUE);
	ID2D1Effect_SetValue(
	  fx, D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION, D2D1_PROPERTY_TYPE_FLOAT, ( UINT8 const * ) &sigma, sizeof(sigma)
	);
	ID2D1Effect_SetValue(
	  fx, D2D1_SHADOW_PROP_COLOR, D2D1_PROPERTY_TYPE_VECTOR4, ( UINT8 const * ) color, sizeof(color)
	);
	popup->shadow_caster = caster;
	popup->shadow_fx     = fx;
	popup->shadow_band   = *band;
	popup->shadow_corner = popup->corner;
	popup->shadow_dark   = dark;
	popup->shadow_gen    = gen;
	return true;
}

static void popup_draw_shadow(FluxPopup *popup, ID2D1DeviceContext *d2d) {
	PopupInsets in = popup_insets(popup);
	if (in.b <= 0.0f) return;
	FluxRect band = popup_split_band(popup);
	bool     dark = flux_theme_systemdark();
	uint32_t gen  = flux_gfx_generation(popup->graphics);
	if (!popup_shadow_cache_valid(popup, &band, dark, gen)
	    && !popup_build_shadow_cache(popup, d2d, in, &band, dark, gen))
		return;
	ID2D1Image *out = NULL;
	ID2D1Effect_GetOutput(popup->shadow_fx, &out);
	if (!out) return;
	D2D_POINT_2F off = {0.0f, 8.0f};
	ID2D1DeviceContext_DrawImage(d2d, out, &off, NULL, D2D1_INTERPOLATION_MODE_LINEAR, D2D1_COMPOSITE_MODE_SOURCE_OVER);
	(( IUnknown * ) out)->lpVtbl->Release(( IUnknown * ) out);
}

void flux_popup_setsplit(FluxPopup *popup, float closed_length, float offset_from_center) {
	if (!popup) return;
	popup->split_closed = closed_length;
	popup->split_offset = offset_from_center;
}

static FluxRect popup_split_band(FluxPopup const *popup) {
	FluxRect full    = {0.0f, 0.0f, popup->content_w, popup->content_h};
	bool     clipped = popup->anim.style == FLUX_POPUP_ANIM_SPLIT || popup->anim.style == FLUX_POPUP_ANIM_PICKER;
	if (!clipped || !popup->anim.active || full.h <= 0.0f) return full;
	float t    = ( float ) (flux_anim_ms() - popup->anim.start_ms) / popup->anim.duration_ms;
	float e    = flux_cubic_bezier(t > 1.0f ? 1.0f : t, 0.0f, 0.0f, 0.0f, 1.0f);
	float off  = fabsf(popup->split_offset) / full.h;
	float from = popup->split_closed / full.h;
	float to   = (0.5f + off) * 2.0f;
	if (popup->anim.style == FLUX_POPUP_ANIM_PICKER) from = 0.5f + 2.0f * fmaxf(0.0f, off - 0.25f);
	if (popup->anim.closing) {
		from = to;
		to   = 0.15f + 2.0f * fmaxf(0.0f, off - 0.425f);
	}
	float h   = full.h * (from + (to - from) * e);
	float top = full.h * 0.5f + popup->split_offset - h * 0.5f;
	float y0  = top < 0.0f ? 0.0f : top;
	float y1  = top + h > full.h ? full.h : top + h;
	return (FluxRect) {0.0f, y0, full.w, y1 > y0 ? y1 - y0 : 0.0f};
}

void flux_popup_setshadow(FluxPopup *popup, bool shadow, float corner) {
	if (!popup) return;
	popup->shadow = shadow;
	popup->corner = corner;
}

FluxPoint flux_popup_contentorigin(FluxPopup const *popup) {
	RECT wr = {0};
	if (!popup || !popup->popup_hwnd || !GetWindowRect(popup->popup_hwnd, &wr)) return (FluxPoint) {0.0f, 0.0f};
	PopupInsets in    = popup_insets(popup);
	float       scale = popup_window_scale(popup->popup_hwnd);
	return (FluxPoint) {( float ) wr.left + in.l * scale, ( float ) wr.top + in.t * scale};
}

static void popup_position(FluxPopup *popup) {
	if (!popup || !popup->popup_hwnd) return;

	float         aw        = popup->content_w;
	float         ah        = popup->content_h;
	float         scale     = popup_scale_for_owner(popup);
	RECT          work      = popup_owner_work_rect(popup);
	int           x         = 0;
	int           y         = 0;
	FluxPlacement placement = popup_effective_placement(popup->placement, popup->rtl);

	popup_clamp_content_height(popup, &work, scale, &ah);

	int                 pw     = ( int ) (aw * scale + 0.5f);
	int                 ph     = ( int ) (ah * scale + 0.5f);

	PopupPositionParams params = {
	  .anchor    = &popup->anchor,
	  .placement = placement,
	  .aw        = aw,
	  .ah        = ah,
	  .scale     = scale,
	  .pw        = pw,
	  .ph        = ph,
	};

	popup_compute_position(&params, popup->owner_hwnd, &x, &y);
	if (popup_needs_flip(&params, &work, x, y)) {
		params.placement = popup_flip_placement(params.placement);
		popup_compute_position(&params, popup->owner_hwnd, &x, &y);
	}
	float dx  = popup->rtl ? -popup->offset_x : popup->offset_x;
	x        += ( int ) (dx * scale);
	y        += ( int ) (popup->offset_y * scale);
	popup_clamp_window_rect(&work, pw, ph, &x, &y);

	PopupInsets in               = popup_insets(popup);
	x                           -= ( int ) (in.l * scale + 0.5f);
	y                           -= ( int ) (in.t * scale + 0.5f);
	pw                          += ( int ) ((in.l + in.r) * scale + 0.5f);
	ph                          += ( int ) ((in.t + in.b) * scale + 0.5f);

	popup->anim.final_x          = x;
	popup->anim.final_y          = y;
	popup->anim.final_pw         = pw;
	popup->anim.final_ph         = ph;
	popup->anim.final_placement  = params.placement;

	SetWindowPos(popup->popup_hwnd, HWND_TOPMOST, x, y, pw, ph, SWP_NOACTIVATE);
	flux_gfx_resize(popup->graphics, pw, ph);
	if (popup->corner > 0.0f)
		flux_gfx_setplate(popup->graphics, in.l * scale, in.t * scale, aw * scale, ah * scale, popup->corner * scale);
}

static float popup_clampf(float v, float lo, float hi) {
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

static float popup_menu_ease(float t) { return flux_cubic_bezier(t, 0.0f, 0.0f, 0.0f, 1.0f); }

static float popup_flyout_ease(float t) { return flux_cubic_bezier(t, 0.0f, 0.0f, 0.0f, 1.0f); }

static void  popup_apply_menu_frame(FluxPopup *popup, float t) {
	if (!popup || !popup->popup_hwnd) return;
	popup->anim.progress = popup_clampf(t, 0.0f, 1.0f);
	SetWindowPos(
	  popup->popup_hwnd, HWND_TOPMOST, popup->anim.final_x, popup->anim.final_y, popup->anim.final_pw,
	  popup->anim.final_ph, SWP_NOACTIVATE | SWP_NOREDRAW
	);
}

static POINT popup_flyout_offset(FluxPlacement placement, int offset) {
	switch (popup_side(placement)) {
	case FLUX_PLACEMENT_BOTTOM : return (POINT) {0, -offset};
	case FLUX_PLACEMENT_TOP    : return (POINT) {0, offset};
	case FLUX_PLACEMENT_RIGHT  : return (POINT) {-offset, 0};
	case FLUX_PLACEMENT_LEFT   : return (POINT) {offset, 0};
	default                    : return (POINT) {0, 0};
	}
}

static void popup_apply_flyout_frame(FluxPopup *popup, float t) {
	if (!popup || !popup->popup_hwnd) return;

	UINT  dpi       = GetDpiForWindow(popup->owner_hwnd);
	float scale     = dpi > 0 ? dpi / FLUX_DPI_BASE : 1.0f;
	int   offset_px = ( int ) (POPUP_FLYOUT_OFFSET_DIP * scale + 0.5f);
	int   from      = ( int ) ((1.0f - t) * ( float ) offset_px + 0.5f);
	POINT delta     = popup_flyout_offset(popup->anim.final_placement, from);

	SetWindowPos(
	  popup->popup_hwnd, HWND_TOPMOST, popup->anim.final_x + delta.x, popup->anim.final_y + delta.y,
	  popup->anim.final_pw, popup->anim.final_ph, SWP_NOACTIVATE | SWP_NOREDRAW
	);

	BYTE alpha = ( BYTE ) (t * 255.0f + 0.5f);
	if (popup->anim.is_layered) SetLayeredWindowAttributes(popup->popup_hwnd, 0, alpha, LWA_ALPHA);
}

static void popup_apply_tooltip_frame(FluxPopup *popup, float t) {
	if (!popup || !popup->popup_hwnd || !popup->anim.is_layered) return;
	BYTE alpha = ( BYTE ) (t * 255.0f + 0.5f);
	SetLayeredWindowAttributes(popup->popup_hwnd, 0, alpha, LWA_ALPHA);
}

static void popup_apply_open_frame(FluxPopup *popup, float t) {
	switch (popup->anim.style) {
	case FLUX_POPUP_ANIM_MENU    :
	case FLUX_POPUP_ANIM_SPLIT   :
	case FLUX_POPUP_ANIM_PICKER  : popup_apply_menu_frame(popup, popup_menu_ease(t)); break;
	case FLUX_POPUP_ANIM_FLYOUT  : popup_apply_flyout_frame(popup, popup_flyout_ease(t)); break;
	case FLUX_POPUP_ANIM_TOOLTIP : popup_apply_tooltip_frame(popup, t); break;
	case FLUX_POPUP_ANIM_NONE    :
	default                      : break;
	}
}

static DWORD popup_open_duration(FluxPopupAnimStyle style) {
	switch (style) {
	case FLUX_POPUP_ANIM_MENU   :
	case FLUX_POPUP_ANIM_SPLIT  :
	case FLUX_POPUP_ANIM_PICKER : return POPUP_MENU_DURATION_MS;
	case FLUX_POPUP_ANIM_FLYOUT : return POPUP_FLYOUT_DURATION_MS;
	default                     : return 0;
	}
}

static bool popup_anim_step(void *ctx, unsigned long now) {
	( void ) now;
	FluxPopup *popup = ( FluxPopup * ) (( char * ) ctx - offsetof(FluxPopup, anim));
	if (!popup->anim.active || popup->anim.duration_ms == 0) {
		popup->anim.active   = false;
		popup->anim.progress = 1.0f;
		return false;
	}
	float t    = ( float ) (flux_anim_ms() - popup->anim.start_ms) / ( float ) popup->anim.duration_ms;
	bool  done = t >= 1.0f;
	if (!popup->anim.closing || popup->anim.style != FLUX_POPUP_ANIM_MENU)
		popup_apply_open_frame(popup, done ? 1.0f : t);
	if (done) {
		if (popup->anim.closing) ShowWindow(popup->popup_hwnd, SW_HIDE);
		popup->anim.active   = false;
		popup->anim.progress = 1.0f;
	}
	InvalidateRect(popup->popup_hwnd, NULL, FALSE);
	return !done;
}

static bool popup_tree_step(void *ctx, unsigned long now) {
	( void ) now;
	FluxPopup *popup = ( FluxPopup * ) (( char * ) ctx - offsetof(FluxPopup, tree_busy));
	if (popup->is_visible) InvalidateRect(popup->popup_hwnd, NULL, FALSE);
	return false;
}

static void popup_stop_animation(FluxPopup *popup) {
	if (!popup || !popup->popup_hwnd) return;
	flux_anim_unregister(&popup->anim);
	popup->anim.active   = false;
	popup->anim.progress = 1.0f;
}

static void popup_start_open_animation(FluxPopup *popup) {
	if (!popup || !popup->popup_hwnd) return;

	popup_stop_animation(popup);
	popup->anim.closing     = false;
	popup->anim.duration_ms = popup_open_duration(popup->anim.style);
	if (popup->anim.duration_ms == 0) {
		popup_apply_open_frame(popup, 1.0f);
		return;
	}

	popup->anim.active   = true;
	popup->anim.start_ms = flux_anim_ms();
	popup_apply_open_frame(popup, 0.0f);
	flux_anim_register(&popup->anim, popup_anim_step);
}

static void popup_repaint_host(FluxPopup const *popup) {
	if (popup->owner_hwnd && popup->host_owner != XENT_NODE_INVALID) InvalidateRect(popup->owner_hwnd, NULL, FALSE);
}

static void popup_paint_now(FluxPopup *popup);

void        flux_popup_show(FluxPopup *popup, FluxRect anchor, FluxPlacement placement) {
	if (!popup) return;

	popup->anchor    = anchor;
	popup->placement = placement;
	if (!popup->is_visible) popup->show_seq = ++g_popup_show_seq;
	popup->is_visible = true;

	popup_position(popup);

	popup_start_open_animation(popup);
	/* Seed the open-frame clip before ShowWindow so a prior full-size
	   swapchain frame is not revealed and then snapped back. */
	popup_paint_now(popup);
	ShowWindow(popup->popup_hwnd, SW_SHOWNOACTIVATE);
	InvalidateRect(popup->popup_hwnd, NULL, FALSE);
	popup_mark_uia_dirty(popup, popup->host_owner);
	popup_repaint_host(popup);
}

static bool popup_start_close_animation(FluxPopup *popup) {
	bool menu = popup->anim.style == FLUX_POPUP_ANIM_MENU;
	if (!menu && popup->anim.style != FLUX_POPUP_ANIM_PICKER) return false;
	float held = popup->anim.active && !popup->anim.closing ? popup->anim.progress : 1.0f;
	popup_stop_animation(popup);
	if (menu) popup->anim.progress = held;
	popup->anim.closing     = true;
	popup->anim.active      = true;
	popup->anim.start_ms    = flux_anim_ms();
	popup->anim.duration_ms = menu ? POPUP_MENU_FADE_MS : 167;
	flux_anim_register(&popup->anim, popup_anim_step);
	return true;
}

void flux_popup_dismiss(FluxPopup *popup) {
	if (!popup || !popup->is_visible) return;
	if (popup->closing_cb && !popup->closing_cb(popup->closing_ctx)) return;

	popup->is_visible = false;
	if (popup->popup_hwnd) KillTimer(popup->popup_hwnd, FLUX_POPUP_REDRAW_TIMER);
	popup->redraw_due = 0;
	flux_anim_unregister(&popup->tree_busy);
	if (!popup_start_close_animation(popup)) {
		popup_stop_animation(popup);
		ShowWindow(popup->popup_hwnd, SW_HIDE);
	}
	popup_mark_uia_dirty(popup, popup->host_owner);
	popup_repaint_host(popup);
	if (popup->dismiss_cb) popup->dismiss_cb(popup->dismiss_ctx);
}

void flux_popup_reposition(FluxPopup *popup) {
	if (!popup || !popup->is_visible) return;
	popup_position(popup);
}

void flux_popup_setanchor(FluxPopup *popup, FluxRect anchor, FluxPlacement placement) {
	if (!popup) return;
	popup->anchor    = anchor;
	popup->placement = placement;
	if (popup->is_visible) popup_position(popup);
}

bool                    flux_popup_visible(FluxPopup const *popup) { return popup ? popup->is_visible : false; }

FluxPopupMenuTransition flux_popup_menutransition(FluxPopup const *popup, float opened_length) {
	FluxPopupMenuTransition tr = {
	  .active              = false,
	  .border_scale_y      = 1.0f,
	  .border_center_y     = 0.0f,
	  .content_translate_y = 0.0f,
	  .clip_translate_y    = 0.0f,
	};
	if (!popup || !popup->anim.active || popup->anim.style != FLUX_POPUP_ANIM_MENU) return tr;
	FluxPlacement side = popup_side(popup->anim.final_placement);
	if (side != FLUX_PLACEMENT_TOP && side != FLUX_PLACEMENT_BOTTOM) return tr;

	float progress         = popup_clampf(popup->anim.progress, 0.0f, 1.0f);
	float remaining        = opened_length * POPUP_MENU_CLOSED_SCALE * (1.0f - progress);
	float direction        = side == FLUX_PLACEMENT_TOP ? 1.0f : -1.0f;

	tr.active              = true;
	tr.border_scale_y      = 1.0f - POPUP_MENU_CLOSED_SCALE * (1.0f - progress);
	tr.border_center_y     = side == FLUX_PLACEMENT_BOTTOM ? opened_length : 0.0f;
	tr.content_translate_y = direction * remaining;
	tr.clip_translate_y    = -tr.content_translate_y;
	return tr;
}

void flux_popup_onpaint(FluxPopup *popup, FluxPopupPaintFn cb, void *ctx) {
	if (!popup) return;
	popup->paint_cb    = cb;
	popup->paint_ctx   = ctx;
	popup->record_cb   = NULL;
	popup->record_ctx  = NULL;
	popup->record_text = NULL;
}

void flux_popup_onrecord(FluxPopup *popup, FluxPopupRecordFn cb, void *ctx, FluxText *text) {
	if (!popup) return;
	popup->record_cb   = cb;
	popup->record_ctx  = ctx;
	popup->record_text = text;
	popup->paint_cb    = NULL;
	popup->paint_ctx   = NULL;
}

void flux_popup_onobject(FluxPopup *popup, FluxPopupObjectFn cb, void *ctx) {
	if (!popup) return;
	popup->object_cb  = cb;
	popup->object_ctx = ctx;
}

void flux_popup_onmouse(FluxPopup *popup, FluxPopupMouseFn cb, void *ctx) {
	if (!popup) return;
	popup->mouse_cb  = cb;
	popup->mouse_ctx = ctx;
}

FluxGfx *flux_popup_gfx(FluxPopup *popup) { return popup ? popup->graphics : NULL; }

HWND     flux_popup_hwnd(FluxPopup *popup) { return popup ? popup->popup_hwnd : NULL; }

bool     flux_popup_lasttouch(FluxPopup const *popup) { return popup && popup->last_input_touch; }

bool     flux_popup_acrylicactive(FluxPopup const *popup) { return popup && popup->acrylic_active; }

#define POPUP_ACRYLIC_TINT_OPACITY 0.80f

FluxColor flux_popup_acrylictint(FluxPopup const *popup, FluxColor fill) {
	if (!popup || !popup->acrylic_active) return fill;
	uint32_t  a = ( uint32_t ) ((fill.rgba & 0xffu) * POPUP_ACRYLIC_TINT_OPACITY + 0.5f);
	FluxColor t = {(fill.rgba & 0xffffff00u) | (a & 0xffu)};
	return t;
}

void flux_popup_setmaxh(FluxPopup *popup, float max_h) {
	if (!popup) return;
	popup->max_content_h = (max_h > 0.0f) ? max_h : 0.0f;
	if (popup->is_visible) popup_position(popup);
}

void flux_popup_setoffset(FluxPopup *popup, float dx, float dy) {
	if (!popup) return;
	popup->offset_x = dx;
	popup->offset_y = dy;
	if (popup->is_visible) popup_position(popup);
}

void flux_popup_setmoveawaydismiss(FluxPopup *popup, bool enabled) {
	if (popup) popup->dismiss_on_move_away = enabled;
}

static bool popup_pointer_too_far(FluxPopup const *p, int sx, int sy) {
	FluxPoint origin = flux_popup_contentorigin(p);
	float     scale  = popup_scale_for_owner(p);
	float     left = origin.x, top = origin.y;
	float     right = left + p->content_w * scale, bottom = top + p->content_h * scale;
	float     dx    = ( float ) sx < left ? left - ( float ) sx : (( float ) sx > right ? ( float ) sx - right : 0.0f);
	float     dy    = ( float ) sy < top ? top - ( float ) sy : (( float ) sy > bottom ? ( float ) sy - bottom : 0.0f);
	float     limit = 80.0f * scale;
	return dx * dx + dy * dy > limit * limit;
}

void flux_popup_checkmoveaway(HWND owner_hwnd, int screen_x, int screen_y) {
	if (!owner_hwnd || g_popup_registry_count <= 0) return;
	FluxPopup *hit [16];
	int        n = 0;
	for (int i = 0; i < g_popup_registry_count && n < 16; i++) {
		FluxPopup *p = g_popup_registry [i];
		if (!p || !p->is_visible || !p->dismiss_on_move_away || p->owner_hwnd != owner_hwnd) continue;
		if (popup_pointer_too_far(p, screen_x, screen_y)) hit [n++] = p;
	}
	for (int i = 0; i < n; i++) flux_popup_dismiss(hit [i]);
}

bool flux_popup_lightdismissvisible(HWND owner_hwnd) {
	if (!owner_hwnd) return false;
	for (int i = 0; i < g_popup_registry_count; i++) {
		FluxPopup *p = g_popup_registry [i];
		if (p && p->is_visible && p->dismiss_on_outside && p->owner_hwnd == owner_hwnd) return true;
	}
	return false;
}

bool flux_popup_escape(HWND owner) {
	FluxPopup *top = NULL;
	for (int i = 0; i < g_popup_registry_count; i++) {
		FluxPopup *p = g_popup_registry [i];
		if (!p->is_visible || !p->dismiss_on_outside || p->owner_hwnd != owner) continue;
		if (!top || p->show_seq > top->show_seq) top = p;
	}
	flux_popup_dismiss(top);
	return top != NULL;
}

bool flux_popup_commandbaraccessscope(HWND owner, FluxUiaContext *info) {
	for (int i = 0; i < g_popup_registry_count; i++) {
		FluxPopup const *p = g_popup_registry [i];
		if (!p->is_visible || p->owner_hwnd != owner || !p->tree) continue;
		if (flux_node_type(p->store, p->content_root) != FLUX_CONTROL_CMDBAR_OVERFLOW) continue;
		*info = (FluxUiaContext) {p->ctx, p->content_root, p->popup_hwnd, p->store, NULL};
		return true;
	}
	return false;
}

void flux_popup_onownerpress(FluxPopup *popup, FluxPopupOwnerPressFn cb, void *ctx) {
	popup->owner_press     = cb;
	popup->owner_press_ctx = ctx;
}

void flux_popup_onownerkey(FluxPopup *popup, FluxPopupOwnerKeyFn cb, void *ctx) {
	popup->owner_key     = cb;
	popup->owner_key_ctx = ctx;
}

static FluxPopup *popup_keyed_before(HWND owner, uint64_t seq) {
	FluxPopup *top = NULL;
	for (int i = 0; i < g_popup_registry_count; i++) {
		FluxPopup *p = g_popup_registry [i];
		if (!p->is_visible || !p->owner_key || p->owner_hwnd != owner || p->show_seq >= seq) continue;
		if (!top || p->show_seq > top->show_seq) top = p;
	}
	return top;
}

bool flux_popup_ownerkey(HWND owner, FluxKey key) {
	uint64_t seq = UINT64_MAX;
	for (FluxPopup *p = popup_keyed_before(owner, seq); p; p = popup_keyed_before(owner, seq)) {
		seq = p->show_seq;
		if (p->owner_key(p->owner_key_ctx, key)) return true;
	}
	return false;
}

bool flux_popup_ownerpresspasses(HWND owner, XentNodeId node) {
	for (int i = 0; i < g_popup_registry_count; i++) {
		FluxPopup const *p = g_popup_registry [i];
		if (!p || !p->is_visible || !p->dismiss_on_outside || p->owner_hwnd != owner) continue;
		if (!p->owner_press || !p->owner_press(p->owner_press_ctx, node)) return false;
	}
	return true;
}

void flux_popup_dismissowner(HWND owner_hwnd) {
	if (!owner_hwnd) return;
	int         cap        = g_popup_registry_count;
	FluxPopup **to_dismiss = cap > 0 ? ( FluxPopup ** ) malloc(( size_t ) cap * sizeof(*to_dismiss)) : NULL;
	int         n          = 0;
	if (cap > 0 && !to_dismiss) return;

	for (int i = 0; i < g_popup_registry_count; i++) {
		FluxPopup *p = g_popup_registry [i];
		if (p && p->is_visible && p->owner_hwnd == owner_hwnd) to_dismiss [n++] = p;
	}
	for (int i = 0; i < n; i++) flux_popup_dismiss(to_dismiss [i]);
	free(to_dismiss);
}

static PopupMouseCoord popup_mouse_point(HWND hwnd, LPARAM lp) {
	float scale = popup_window_scale(hwnd);
	return (PopupMouseCoord) {
	  ( float ) ( short ) LOWORD(lp) / scale,
	  ( float ) ( short ) HIWORD(lp) / scale,
	};
}

static PopupMouseCoord popup_wheel_point(HWND hwnd, WPARAM wp, LPARAM lp) {
	float scale = popup_window_scale(hwnd);
	POINT pt    = {( short ) LOWORD(lp), ( short ) HIWORD(lp)};
	ScreenToClient(hwnd, &pt);
	return (PopupMouseCoord) {
	  ( float ) pt.x / scale,
	  (( float ) GET_WHEEL_DELTA_WPARAM(wp) / ( float ) WHEEL_DELTA) * FLUX_SCROLLBAR_SMALL_CHANGE,
	};
}

static void popup_begin_mouse_tracking(HWND hwnd, FluxPopup *popup) {
	if (popup->mouse_tracking) return;

	TRACKMOUSEEVENT tme;
	tme.cbSize      = sizeof(tme);
	tme.dwFlags     = TME_LEAVE;
	tme.hwndTrack   = hwnd;
	tme.dwHoverTime = 0;
	TrackMouseEvent(&tme);
	popup->mouse_tracking = true;
}

static float popup_logical_x(FluxPopup const *popup, float x) {
	return popup->rtl && !popup->tree ? popup->content_w - x : x;
}

static LRESULT popup_on_mouse_event(PopupWindowMessage const *m, FluxPopupMouseEvent ev) {
	FluxPopup *popup = m->popup;
	if (!popup || !popup->mouse_cb || !popup->is_visible) return 0;

	popup->last_input_touch = (GetMessageExtraInfo() & 0xffffff00) == 0xff515700;

	if (ev == FLUX_POPUP_MOUSE_MOVE) popup_begin_mouse_tracking(m->hwnd, popup);

	PopupMouseCoord point
	  = ev == FLUX_POPUP_MOUSE_WHEEL ? popup_wheel_point(m->hwnd, m->wp, m->lp) : popup_mouse_point(m->hwnd, m->lp);
	PopupInsets in  = popup_insets(popup);
	point.x        -= in.l;
	if (ev != FLUX_POPUP_MOUSE_WHEEL) point.y -= in.t;
	popup->mouse_cb(popup->mouse_ctx, popup, ev, popup_logical_x(popup, point.x), point.y);
	return 0;
}

static bool popup_on_pointer(PopupWindowMessage const *m) {
	UINT32             pid  = GET_POINTERID_WPARAM(m->wp);
	POINTER_INPUT_TYPE type = PT_POINTER;
	if (!GetPointerType(pid, &type) || type == PT_MOUSE || type == PT_TOUCHPAD) return false;
	FluxPopup *popup = m->popup;
	if (!popup || !popup->mouse_cb || !IS_POINTER_PRIMARY_WPARAM(m->wp)) return true;
	if (m->msg == WM_POINTERUPDATE && !IS_POINTER_INCONTACT_WPARAM(m->wp)) return true;
	FluxPopupMouseEvent ev = m->msg == WM_POINTERDOWN ? FLUX_POPUP_MOUSE_DOWN
	                       : m->msg == WM_POINTERUP   ? FLUX_POPUP_MOUSE_UP
	                                                  : FLUX_POPUP_MOUSE_MOVE;
	POINT               pt = {( short ) LOWORD(m->lp), ( short ) HIWORD(m->lp)};
	ScreenToClient(m->hwnd, &pt);
	float       scale       = popup_window_scale(m->hwnd);
	PopupInsets in          = popup_insets(popup);
	popup->last_input_touch = true;
	popup->mouse_cb(
	  popup->mouse_ctx, popup, ev, popup_logical_x(popup, ( float ) pt.x / scale - in.l), ( float ) pt.y / scale - in.t
	);
	return true;
}

static LRESULT popup_on_mouse_leave(FluxPopup *popup) {
	if (!popup) return 0;

	popup->mouse_tracking = false;
	if (popup->mouse_cb) popup->mouse_cb(popup->mouse_ctx, popup, FLUX_POPUP_MOUSE_LEAVE, -1.0f, -1.0f);
	return 0;
}

static bool popup_ensure_record_brush(FluxPopup *popup, ID2D1DeviceContext *d2d) {
	uint32_t gen = flux_gfx_generation(popup->graphics);
	if (popup->record_brush && popup->record_brush_gen == gen) return true;
	if (popup->record_brush) {
		ID2D1SolidColorBrush_Release(popup->record_brush);
		popup->record_brush = NULL;
	}
	D2D1_COLOR_F          black = {0.0f, 0.0f, 0.0f, 1.0f};
	D2D1_BRUSH_PROPERTIES props = flux_default_brushprops();
	HRESULT               hr
	  = ID2D1RenderTarget_CreateSolidColorBrush(( ID2D1RenderTarget * ) d2d, &black, &props, &popup->record_brush);
	if (SUCCEEDED(hr)) popup->record_brush_gen = gen;
	return SUCCEEDED(hr);
}

static void popup_replay_record(FluxPopup *popup) {
	ID2D1DeviceContext *d2d = flux_gfx_d2d(popup->graphics);
	if (!d2d || !popup_ensure_record_brush(popup, d2d)) return;
	XentDl *list = popup->record_cb(popup->record_ctx, popup);
	if (!list) return;
	if (popup->rtl) xent_dl_mirror(list, popup->content_w);
	FluxRenderCtx rc = {
	  .d2d   = d2d,
	  .brush = popup->record_brush,
	  .text  = popup->record_text,
	};
	( void ) flux_xtk_replayrc(&rc, list);
	xent_dl_free(list);
}

static void popup_split_plate(FluxPopup *popup, FluxRect const *band) {
	if (popup->corner <= 0.0f) return;
	PopupInsets in = popup_insets(popup);
	float       s  = popup_window_scale(popup->popup_hwnd);
	flux_gfx_setplate(
	  popup->graphics, (in.l + band->x) * s, (in.t + band->y) * s, band->w * s, band->h * s, popup->corner * s
	);
}

static void popup_redraw_after(FluxPopup *popup, double seconds) {
	if (!popup || !popup->popup_hwnd || seconds <= 0.0) return;
	UINT      delay = ( UINT ) (seconds * 1000.0 + 0.999);
	ULONGLONG due   = GetTickCount64() + delay;
	if (popup->redraw_due && popup->redraw_due <= due) return;
	if (SetTimer(popup->popup_hwnd, FLUX_POPUP_REDRAW_TIMER, delay, NULL)) popup->redraw_due = due;
}

static void popup_paint_tree(FluxPopup *popup) {
	ID2D1DeviceContext *d2d = flux_gfx_d2d(popup->graphics);
	popup->tree_busy        = false;
	double next_redraw      = 0.0;
	if (d2d && popup_ensure_record_brush(popup, d2d)) {
		FluxRenderCtx     rc = {.d2d = d2d, .brush = popup->record_brush};
		D2D1_MATRIX_3X2_F saved;
		ID2D1RenderTarget_GetTransform(( ID2D1RenderTarget * ) d2d, &saved);
		D2D1_MATRIX_3X2_F scaled = saved;
		scaled._11               = popup->tree_sx * saved._11;
		scaled._22               = popup->tree_sy * saved._22;
		scaled._31               = popup->tree_cx * (1.0f - popup->tree_sx) * saved._11 + saved._31;
		scaled._32               = popup->tree_cy * (1.0f - popup->tree_sy) * saved._22 + saved._32;
		ID2D1RenderTarget_SetTransform(( ID2D1RenderTarget * ) d2d, &scaled);
		popup->tree_busy = flux_popup_treepaint(popup->tree, popup, &rc, &next_redraw);
		ID2D1RenderTarget_SetTransform(( ID2D1RenderTarget * ) d2d, &saved);
	}
	if (popup->tree_busy && popup->is_visible) flux_anim_register(&popup->tree_busy, popup_tree_step);
	else flux_anim_unregister(&popup->tree_busy);
	if (next_redraw > 0.0 && popup->is_visible) popup_redraw_after(popup, next_redraw);
}

static void popup_run_paint(FluxPopup *popup) {
	if (popup->record_cb) {
		popup_replay_record(popup);
		return;
	}
	if (popup->paint_cb) {
		popup->paint_cb(popup->paint_ctx, popup);
		return;
	}
	if (popup->tree) popup_paint_tree(popup);
}

static void popup_paint_content(FluxPopup *popup) {
	ID2D1DeviceContext *d2d = flux_gfx_d2d(popup->graphics);
	if (d2d && popup_ensure_record_brush(popup, d2d)) popup_draw_shadow(popup, d2d);
	PopupInsets in    = popup_insets(popup);
	FluxRect    band  = popup_split_band(popup);
	bool        split = d2d && band.h < popup->content_h;
	if (popup->anim.style == FLUX_POPUP_ANIM_SPLIT || popup->anim.style == FLUX_POPUP_ANIM_PICKER)
		popup_split_plate(popup, &band);
	D2D1_MATRIX_3X2_F m = {._11 = 1.0f, ._22 = 1.0f, ._31 = in.l, ._32 = in.t};
	if (d2d) ID2D1RenderTarget_SetTransform(( ID2D1RenderTarget * ) d2d, &m);
	D2D1_RECT_F clip = {band.x, band.y, band.x + band.w, band.y + band.h};
	if (split) ID2D1RenderTarget_PushAxisAlignedClip(( ID2D1RenderTarget * ) d2d, &clip, D2D1_ANTIALIAS_MODE_ALIASED);
	popup_run_paint(popup);
	if (split) ID2D1RenderTarget_PopAxisAlignedClip(( ID2D1RenderTarget * ) d2d);
	m.dx = 0.0f;
	m.dy = 0.0f;
	if (d2d) ID2D1RenderTarget_SetTransform(( ID2D1RenderTarget * ) d2d, &m);
}

static float popup_close_opacity(FluxPopup const *popup) {
	if (!popup->anim.closing || !popup->anim.active) return 1.0f;
	float elapsed = ( float ) (flux_anim_ms() - popup->anim.start_ms);
	if (popup->anim.style == FLUX_POPUP_ANIM_MENU) return 1.0f - popup_clampf(elapsed / POPUP_MENU_FADE_MS, 0.0f, 1.0f);
	if (popup->anim.style != FLUX_POPUP_ANIM_PICKER) return 1.0f;
	return 1.0f - popup_clampf((elapsed - 84.0f) / 83.0f, 0.0f, 1.0f);
}

static void popup_paint_now(FluxPopup *popup) {
	if (!popup || !popup->graphics) return;
	if (!flux_gfx_current(popup->graphics)) ( void ) flux_gfx_devicechange(popup->graphics);

	float blur            = flux_theme_systemcontrast() ? 0.0f : POPUP_ACRYLIC_BLUR;
	popup->acrylic_active = flux_gfx_enableacrylic(popup->graphics, blur);

	flux_gfx_setopacity(popup->graphics, popup_close_opacity(popup));
	flux_gfx_begin(popup->graphics);
	flux_gfx_clear(popup->graphics, flux_color_rgba(0, 0, 0, 0));

	popup_paint_content(popup);

	flux_gfx_end(popup->graphics);
	flux_gfx_present(popup->graphics, true);
	flux_gfx_commit(popup->graphics);
}

static LRESULT popup_on_paint(HWND hwnd, FluxPopup *popup) {
	PAINTSTRUCT ps;
	BeginPaint(hwnd, &ps);
	popup_paint_now(popup);
	EndPaint(hwnd, &ps);
	return 0;
}

static LRESULT popup_on_activate(FluxPopup *popup, WPARAM wp) {
	if (popup && popup->dismiss_on_outside && LOWORD(wp) == WA_INACTIVE) flux_popup_dismiss(popup);
	return 0;
}

static LRESULT popup_on_size(FluxPopup *popup, LPARAM lp) {
	if (!popup || !popup->graphics) return 0;

	int w = LOWORD(lp);
	int h = HIWORD(lp);
	if (w > 0 && h > 0) flux_gfx_resize(popup->graphics, w, h);
	return 0;
}

static bool popup_handle_pointer_message(PopupWindowMessage const *m, LRESULT *result) {
	switch (m->msg) {
	case WM_POINTERDOWN     :
	case WM_POINTERUPDATE   :
	case WM_POINTERUP       : *result = 0; return popup_on_pointer(m);
	case WM_POINTERACTIVATE : *result = PA_NOACTIVATE; return true;
	default                 : return false;
	}
}

static bool popup_handle_mouse_message(PopupWindowMessage const *m, LRESULT *result) {
	switch (m->msg) {
	case WM_MOUSEMOVE   : *result = popup_on_mouse_event(m, FLUX_POPUP_MOUSE_MOVE); return true;
	case WM_LBUTTONDOWN : *result = popup_on_mouse_event(m, FLUX_POPUP_MOUSE_DOWN); return true;
	case WM_LBUTTONUP   : *result = popup_on_mouse_event(m, FLUX_POPUP_MOUSE_UP); return true;
	case WM_MOUSELEAVE  : *result = popup_on_mouse_leave(m->popup); return true;
	case WM_MOUSEWHEEL  : *result = popup_on_mouse_event(m, FLUX_POPUP_MOUSE_WHEEL); return true;
	default             : return popup_handle_pointer_message(m, result);
	}
}

static LRESULT popup_on_hittest(PopupWindowMessage const *m) {
	if (!m->popup) return HTCLIENT;
	if (!m->popup->is_visible) return HTTRANSPARENT;
	POINT pt = {( short ) LOWORD(m->lp), ( short ) HIWORD(m->lp)};
	ScreenToClient(m->hwnd, &pt);
	PopupInsets in    = popup_insets(m->popup);
	float       scale = popup_window_scale(m->hwnd);
	float       x = pt.x / scale - in.l, y = pt.y / scale - in.t;
	bool        inside = x >= 0.0f && y >= 0.0f && x < m->popup->content_w && y < m->popup->content_h;
	return inside ? HTCLIENT : HTTRANSPARENT;
}

static bool popup_on_object(PopupWindowMessage const *m, LRESULT *result) {
	if (!m->popup || !m->popup->object_cb) return false;
	*result = m->popup->object_cb(m->popup->object_ctx, m->hwnd, m->wp, m->lp);
	return *result != 0;
}

static bool popup_handle_system_message(PopupWindowMessage const *m, LRESULT *result) {
	switch (m->msg) {
	case WM_PAINT         : *result = popup_on_paint(m->hwnd, m->popup); return true;
	case WM_ACTIVATE      : *result = popup_on_activate(m->popup, m->wp); return true;
	case WM_MOUSEACTIVATE : *result = MA_NOACTIVATE; return true;
	case WM_SIZE          : *result = popup_on_size(m->popup, m->lp); return true;
	case WM_NCHITTEST     : *result = popup_on_hittest(m); return true;
	case WM_GETOBJECT     : return popup_on_object(m, result);
	case WM_TIMER :
		if (m->wp != FLUX_POPUP_REDRAW_TIMER) return false;
		KillTimer(m->hwnd, FLUX_POPUP_REDRAW_TIMER);
		if (m->popup) m->popup->redraw_due = 0;
		InvalidateRect(m->hwnd, NULL, FALSE);
		*result = 0;
		return true;
	default : return false;
	}
}

static bool popup_theme_changed(UINT msg) {
	return msg == WM_SYSCOLORCHANGE || msg == WM_SETTINGCHANGE || msg == WM_THEMECHANGED;
}

static LRESULT CALLBACK popup_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
	FluxPopup         *popup   = ( FluxPopup * ) ( LONG_PTR ) GetWindowLongPtrW(hwnd, GWLP_USERDATA);
	LRESULT            result  = 0;
	PopupWindowMessage message = {hwnd, popup, msg, wp, lp};

	if (popup_theme_changed(msg)) {
		InvalidateRect(hwnd, NULL, FALSE);
		return 0;
	}
	if (popup_handle_mouse_message(&message, &result)) return result;
	if (popup_handle_system_message(&message, &result)) return result;

	return DefWindowProcW(hwnd, msg, wp, lp);
}

static void popup_host_button(FluxPopup *popup, FluxPointerEvent *ev, bool down) {
	ev->kind           = down ? FLUX_POINTER_DOWN : FLUX_POINTER_UP;
	ev->changed_button = FLUX_POINTER_BUTTON_LEFT;
	ev->buttons        = down ? FLUX_POINTER_BUTTON_LEFT : 0;
	if (down) SetCapture(popup->popup_hwnd);
	else if (GetCapture() == popup->popup_hwnd) ReleaseCapture();
}

static void popup_host_wheel(FluxPopup *popup, FluxPointerEvent *ev, float delta) {
	POINT pt;
	GetCursorPos(&pt);
	FluxPoint origin = flux_popup_contentorigin(popup);
	ev->kind         = FLUX_POINTER_WHEEL;
	ev->wheel_dy     = delta / FLUX_SCROLLBAR_SMALL_CHANGE;
	ev->y            = (( float ) pt.y - origin.y) / popup_window_scale(popup->popup_hwnd);
}

static void popup_host_mouse(void *ctx, FluxPopup *popup, FluxPopupMouseEvent event, float x, float y) {
	( void ) ctx;
	if (!popup->is_visible || !popup->host_input) return;
	FluxPointerEvent ev = {
	  .x      = x,
	  .y      = y,
	  .kind   = FLUX_POINTER_MOVE,
	  .device = popup->last_input_touch ? FLUX_POINTER_TOUCH : FLUX_POINTER_MOUSE};
	switch (event) {
	case FLUX_POPUP_MOUSE_DOWN  : popup_host_button(popup, &ev, true); break;
	case FLUX_POPUP_MOUSE_UP    : popup_host_button(popup, &ev, false); break;
	case FLUX_POPUP_MOUSE_WHEEL : popup_host_wheel(popup, &ev, y); break;
	case FLUX_POPUP_MOUSE_LEAVE : ev.x = ev.y = -1.0f; break;
	default : ev.buttons = GetKeyState(VK_LBUTTON) < 0 || popup->last_input_touch ? FLUX_POINTER_BUTTON_LEFT : 0; break;
	}
	bool dirty = flux_input_dispatchdirty(popup->host_input, popup->content_root, &ev);
	if (dirty) InvalidateRect(popup->popup_hwnd, NULL, FALSE);
}

bool flux_popup_sethost(FluxPopup *popup, FluxInput *input, XentNodeId owner) {
	FluxNodeRec *root = popup && popup->tree && input ? flux_store_find(popup->store, popup->content_root) : NULL;
	if (!root) return false;
	popup_host_detach(popup);
	FluxNodeRec *nd   = flux_store_find(popup->store, owner);
	popup->host_input = input;
	popup->host_owner = owner;
	root->popup       = popup;
	root->uia_owner   = nd ? owner : XENT_NODE_INVALID;
	if (nd) nd->uia_popup = popup->content_root;
	if (nd) xent_setlang(popup->ctx, popup->content_root, xent_resolved_lang(popup->ctx, owner));
	popup_mark_uia_dirty(popup, owner);
	flux_popup_onmouse(popup, popup_host_mouse, NULL);
	return true;
}

void flux_popup_rebind(FluxPopup *popup, XentNodeId owner) {
	if (!popup || !popup->store || popup->content_root == XENT_NODE_INVALID) return;
	FluxNodeRec *root = flux_store_find(popup->store, popup->content_root);
	FluxNodeRec *nd   = flux_store_find(popup->store, owner);
	if (!root || !nd) return;
	XentNodeId   prev_owner = popup->host_owner;
	FluxNodeRec *old        = flux_store_find(popup->store, prev_owner);
	if (old && old != nd && old->uia_popup == popup->content_root) old->uia_popup = XENT_NODE_INVALID;
	popup->host_owner = owner;
	root->popup       = popup;
	root->uia_owner   = owner;
	nd->uia_popup     = popup->content_root;
	xent_setlang(popup->ctx, popup->content_root, xent_resolved_lang(popup->ctx, owner));
	popup_mark_uia_dirty(popup, prev_owner);
	popup_mark_uia_dirty(popup, owner);
}

void flux_popup_setscale(FluxPopup *popup, float sx, float sy, float cx, float cy) {
	if (!popup) return;
	popup->tree_sx = sx;
	popup->tree_sy = sy;
	popup->tree_cx = cx;
	popup->tree_cy = cy;
}
