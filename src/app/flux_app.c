#include "render/flux_image.h"
#include "fluxent/fluxent.h"
#include "controls/flux_module.h"
#include "store/flux_node_rec.h"
#include "fluxent/flux_window.h"
#include "fluxent/flux_gfx.h"
#include "fluxent/flux_input.h"
#include "input/flux_input_internal.h"
#include "input/flux_access_keys.h"
#include "window/flux_window_internal.h"
#include "fluxent/flux_text.h"
#include "fluxent/flux_host.h"
#include "input/flux_dmanip.h"
#include "render/flux_render_internal.h"
#include "fluxent/flux_theme.h"
#include "fluxent/flux_popup.h"
#include "fluxent/flux_tooltip.h"
#include "popup/flux_menu_internal.h"
#include "popup/flux_popup_tree.h"
#include "app/flux_scene.h"
#include "shell/flux_dragdrop.h"
#include "runtime/flux_time.h"
#include "app/flux_post.h"
#include "input/flux_dmanip_sync.h"
#include "controls/behavior/flux_control_cursor.h"
#include "controls/behavior/flux_flyout_binding.h"
#include "controls/factory/flux_factory.h"
#include "compose/flux_compose_render.h"
#include "a11y/flux_uia.h"
#include "graphics/flux_graphics_compose.h"
#include "render/flux_dl_replay.h"
#include "render/flux_lift.h"
#include "motion/flux_motion_internal.h"
#include "fluxent/flux_motion.h"
#include "theme/flux_theme_ripple.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FLUX_APP_DISABLE_DMANIP_ENV_CAP 8
#define FLUX_APP_DEFAULT_WIDTH          800
#define FLUX_APP_DEFAULT_HEIGHT         600
#define FLUX_APP_RENDER_CACHE_CAPACITY  512
#define FLUX_APP_SCENE_INITIAL_CAPACITY 512
#define FLUX_APP_TOOLTIP_ANCHOR_H       20.0f

static bool const                kFluxAppPresentUseVsync = true;

typedef struct FluxRenderBackend FluxRenderBackend;

struct FluxApp {
	FluxWindow              *window;
	FluxEngine              *engine;
	FluxInput               *input;
	FluxDragDrop            *dragdrop;
	FluxText                *text;
	FluxRenderCache         *cache;
	FluxTheme               *theme;
	FluxScene               *scene;

	ID2D1SolidColorBrush    *shared_brush;
	uint32_t                 shared_brush_gen;
	int64_t                  last_frame_ticks;
	XentNodeId               last_uia_focus;
	int                      last_uia_sub;
	FluxUiaWatch            *uia_watch;
	int                      last_cursor;

	FluxTooltip             *tooltip;
	FluxTooltip             *auto_tooltip;
	bool                     auto_tip_open;
	bool                     motion_was_active;
	FluxThemeRipple          theme_ripple;
	float                    last_pointer_x;
	float                    last_pointer_y;
	bool                     has_last_pointer;

	FluxDManip              *dmanip;

	FluxComposeRender       *compose;
	FluxRenderBackend const *backend;
	XtkHost                 *host;
	XtkBackend              *xtk_backend;
	FluxPostSink            *post_sink;
	XtkRt                   *post_rt;

	void                     (*frame_cb)(void *ctx);
	void                    *frame_cb_ctx;
	XtkCtrl                  focus_request;
	XentNodeId              *deferred;
	uint32_t                 deferred_count;
	uint32_t                 deferred_cap;
};

static XentCtx       *app_ctx(FluxApp const *app) { return app ? flux_scene_context(app->scene) : NULL; }

static FluxStore     *app_store(FluxApp const *app) { return app ? flux_scene_store(app->scene) : NULL; }

static XentNodeId     app_root(FluxApp const *app) { return app ? flux_scene_root(app->scene) : XENT_NODE_INVALID; }

static FluxUiaContext app_uia_context(FluxApp *app) {
	return (FluxUiaContext) {app_ctx(app), app_root(app), flux_app_hwnd(app), app_store(app), flux_app_text(app)};
}

static FluxUiaContext app_access_context(FluxApp *app) {
	FluxMenu *menu = flux_app_menu(app);
	if (flux_menu_visible(menu) && menu->presenter)
		return (FluxUiaContext) {menu->ctx, menu->presenter, flux_popup_hwnd(menu->popup), menu->store, menu->text};
	FluxUiaContext info;
	if (flux_popup_commandbaraccessscope(flux_app_hwnd(app), &info)) return info;
	return app_uia_context(app);
}

static void app_access_redraw(FluxApp *app, HWND hwnd) {
	if (hwnd && hwnd != flux_app_hwnd(app)) InvalidateRect(hwnd, NULL, FALSE);
	flux_app_redraw(app);
}

static void app_cancel_access_keys(void *ctx) {
	FluxApp *app = ctx;
	if (!app->input) return;
	FluxAccessKeys *keys = &app->input->access_keys;
	if (keys->visible) app_access_redraw(app, keys->surface);
	*keys = (FluxAccessKeys) {0};
}

static void app_ensure_shared_brush(FluxApp *app, FluxGfx *gfx) {
	uint32_t gen = flux_gfx_generation(gfx);
	if (app->shared_brush && app->shared_brush_gen == gen) return;
	if (app->shared_brush) {
		ID2D1SolidColorBrush_Release(app->shared_brush);
		app->shared_brush = NULL;
	}
	ID2D1DeviceContext *d2d = flux_gfx_d2d(gfx);
	if (!d2d) return;
	D2D1_COLOR_F          black = {0, 0, 0, 1};
	D2D1_BRUSH_PROPERTIES bp;
	bp.opacity       = 1.0f;
	bp.transform._11 = 1;
	bp.transform._12 = 0;
	bp.transform._21 = 0;
	bp.transform._22 = 1;
	bp.transform._31 = 0;
	bp.transform._32 = 0;
	if (SUCCEEDED(
		  ID2D1RenderTarget_CreateSolidColorBrush(( ID2D1RenderTarget * ) d2d, &black, &bp, &app->shared_brush)
		))
		app->shared_brush_gen = gen;
}

static void app_try_dmanip_handoff(FluxApp *app, FluxPointerEvent const *ev) {
	if (flux_dmanip_panhandoff(app->dmanip, app->input, app_store(app), ev->pointer_id))
		flux_window_abandonpointer(app->window, ev->pointer_id);
}

static void app_try_interaction_handoff(FluxApp *app, FluxPointerEvent const *ev) {
	if (!app->compose || !flux_input_takepan(app->input)) return;
	XentNodeId target = flux_input_pantarget(app->input);
	if (target == XENT_NODE_INVALID) return;
	if (flux_compose_redirectscroll(app->compose, target, ev->pointer_id)) {
		flux_input_clearpan(app->input);
		flux_window_abandonpointer(app->window, ev->pointer_id);
	}
}

static void app_init_dmanip(FluxApp *app) {
	char  val [FLUX_APP_DISABLE_DMANIP_ENV_CAP] = {0};
	DWORD n                                     = GetEnvironmentVariableA("FLUXENT_DISABLE_DMANIP", val, sizeof(val));
	if (n > 0 && val [0] == '1') return;
	HWND hwnd = flux_window_hwnd(app->window);
	if (hwnd) ( void ) flux_dmanip_create(hwnd, &app->dmanip);
}

static bool app_focused_accepts_command(FluxApp *app) {
	XentNodeId focused = flux_input_focus(app->input);
	if (focused == XENT_NODE_INVALID || !app_ctx(app)) return false;

	FluxControlType ct = flux_node_type(app_store(app), focused);
	return ct != FLUX_CONTROL_TEXT_INPUT && ct != FLUX_CONTROL_PASSWORD_BOX && ct != FLUX_CONTROL_NUMBER_BOX;
}

static void app_request_render(void *ctx) {
	FluxApp *app = ( FluxApp * ) ctx;
	if (app) flux_app_redraw(app);
}

static void app_image_wake(void *ctx) {
	FluxApp *app = ( FluxApp * ) ctx;
	flux_app_invoke(app, app_request_render, app);
}

static float    app_dpi_scale(FluxDpi dpi) { return dpi.dpi_x / FLUX_DPI_BASE; }

static FluxSize app_client_dips(FluxApp const *app, FluxDpi dpi) {
	FluxSize px    = flux_window_size(app->window);
	float    scale = app_dpi_scale(dpi);
	return (FluxSize) {px.w / scale, px.h / scale};
}

static bool app_mode_dark(FluxThemeMode mode) {
	return mode == FLUX_THEME_DARK || (mode == FLUX_THEME_SYSTEM && flux_theme_systemdark());
}

static bool app_theme_is_dark(FluxTheme *theme) { return theme && app_mode_dark(flux_theme_mode(theme)); }

static bool app_defer(FluxApp *app, XentNodeId node) {
	if (app->deferred_count == app->deferred_cap) {
		if (app->deferred_cap > UINT32_MAX / 2u) return false;
		uint32_t    next_cap = app->deferred_cap ? app->deferred_cap * 2u : 16u;
		XentNodeId *next     = ( XentNodeId * ) realloc(app->deferred, sizeof(*next) * next_cap);
		if (!next) return false;
		app->deferred     = next;
		app->deferred_cap = next_cap;
	}
	app->deferred [app->deferred_count++] = node;
	return true;
}

static void app_sync_layout_control(FluxApp *app, XentCtx *ctx, XentNodeId node, FluxNodeRec *nd) {
	if (!nd || !nd->component_data) return;
	FluxControlModule const *m = flux_module_get(nd->component_type);
	uint32_t flags             = m && m->tree && m->tree->frame ? m->tree->frame(ctx, app_store(app), node, nd) : 0u;
	if (flags & FLUX_FRAME_DEFER) ( void ) app_defer(app, node);
	if (flags & FLUX_FRAME_REDRAW) flux_window_redraw(app->window);
}

typedef struct AppFrameNode {
	XentNodeId node;
	int        depth;
} AppFrameNode;

static int node_depth_under_root(XentCtx const *ctx, XentNodeId node, XentNodeId root) {
	int depth = 0;
	while (node != XENT_NODE_INVALID) {
		if (xent_collapsed(ctx, node)) return -1;
		if (node == root) return depth;
		node = xent_node_parent(ctx, node);
		depth++;
	}
	return -1;
}

static void frame_sort_by_depth(AppFrameNode *items, uint32_t count) {
	for (uint32_t i = 1u; i < count; i++) {
		AppFrameNode cur = items [i];
		uint32_t     j   = i;
		while (j > 0u && items [j - 1u].depth > cur.depth) {
			items [j] = items [j - 1u];
			j--;
		}
		items [j] = cur;
	}
}

static void app_sync_layout_controls(FluxApp *app, XentCtx *ctx, FluxStore *store, XentNodeId root) {
	uint32_t n = flux_store_nframe(store);
	if (n == 0u) return;
	AppFrameNode  stack [64];
	AppFrameNode *items = stack;
	if (n > 64u) {
		items = ( AppFrameNode * ) malloc(sizeof(*items) * n);
		if (!items) return;
	}
	uint32_t count = 0u;
	for (uint32_t i = 0u; i < n; i++) {
		XentNodeId node  = flux_store_frame(store, i);
		int        depth = xent_node_valid(ctx, node) ? node_depth_under_root(ctx, node, root) : -1;
		if (depth >= 0) items [count++] = (AppFrameNode) {node, depth};
	}
	frame_sort_by_depth(items, count);
	for (uint32_t i = 0u; i < count; i++)
		app_sync_layout_control(app, ctx, items [i].node, flux_store_find(store, items [i].node));
	if (items != stack) free(items);
}

static XentNodeId app_drop_stale_focus(FluxInput *input, XentCtx *ctx, FluxStore *store) {
	XentNodeId focus = flux_input_focus(input);
	if (focus == XENT_NODE_INVALID) return XENT_NODE_INVALID;
	FluxNodeRec *fnd = flux_store_find(store, focus);
	bool         ok  = xent_node_valid(ctx, focus) && xent_focusable(ctx, focus) && (!fnd || fnd->tab_stop >= 0);
	if (ok) return focus;
	flux_input_setfocus(input, XENT_NODE_INVALID, true);
	return XENT_NODE_INVALID;
}

static void app_prepare_layout_tree(FluxApp *app, FluxDpi dpi) {
	FluxSize   dips  = app_client_dips(app, dpi);
	XentCtx   *ctx   = app_ctx(app);
	FluxStore *store = app_store(app);
	XentNodeId root  = app_root(app);
	float      scale = app_dpi_scale(dpi);

	if (app->dmanip && flux_dmanip_tick(app->dmanip)) flux_app_redraw(app);
	xent_layout(ctx, root, dips.w, dips.h);
	app_sync_layout_controls(app, ctx, store, root);
	if (xent_layout_dirty(ctx, root)) xent_layout(ctx, root, dips.w, dips.h);
	bool   anim_en       = app->theme ? flux_theme_animated(app->theme) : flux_animations_enabled();
	double now_s         = flux_perf_seconds(flux_perf_now());
	bool   motion_active = flux_motion_tick(store, ctx, now_s, anim_en);
	if (motion_active) {
		flux_engine_invalidatefull(app->engine);
		flux_app_redraw(app);
	}
	else if (app->motion_was_active) { flux_engine_invalidatefull(app->engine); }
	app->motion_was_active = motion_active;
	if (app->dmanip) flux_dmanip_synctree(app->dmanip, ctx, store, root, scale);
	if (app->focus_request != XTK_CTRL_INVALID) {
		XentNodeId target  = ( XentNodeId ) app->focus_request;
		app->focus_request = XTK_CTRL_INVALID;
		( void ) flux_input_focuswithin(app->input, target, true);
	}
	XentNodeId           focus = app_drop_stale_focus(app->input, ctx, store);
	FluxTreeHooks const *t     = flux_module_tree(store, focus);
	if (t && t->focus) t->focus(store, focus);
}

static FluxRenderCtx app_render_context(FluxApp *app, FluxGfx *gfx, FluxDpi dpi, int64_t now_ticks) {
	FluxRenderCtx rc;
	memset(&rc, 0, sizeof(rc));
	rc.d2d                = flux_gfx_d2d(gfx);
	rc.brush              = app->shared_brush;
	rc.cache              = app->cache;
	rc.text               = app->text;
	rc.dpi                = dpi;
	rc.theme              = app->theme ? flux_theme_colors(app->theme) : NULL;
	rc.now                = flux_perf_seconds(now_ticks);
	rc.dt                 = flux_compute_dt(app->last_frame_ticks, now_ticks);
	rc.is_dark            = app_theme_is_dark(app->theme);
	rc.animations_enabled = app->theme ? flux_theme_animated(app->theme) : flux_animations_enabled();
	return rc;
}

static FluxColor app_clear_color(FluxApp const *app) {
	FluxThemeColors const *t = app->theme ? flux_theme_colors(app->theme) : flux_theme_defaults();
	if (!t->contrast.active && app->window && flux_window_backdrop(app->window) != FLUX_BACKDROP_NONE)
		return flux_color_rgba(0, 0, 0, 0);
	return t->solid_background;
}

static void app_sync_tooltip_theme(FluxApp *app, FluxRenderCtx const *rc) {
	if (app->tooltip) {
		flux_tooltip_settext(app->tooltip, app->text);
		flux_tooltip_settheme(app->tooltip, rc->theme, rc->is_dark);
	}
	if (app->auto_tooltip) {
		flux_tooltip_settext(app->auto_tooltip, app->text);
		flux_tooltip_settheme(app->auto_tooltip, rc->theme, rc->is_dark);
	}
}

static void app_sync_auto_tooltip(FluxApp *app) {
	XentNodeId    node = app->input ? flux_input_focus(app->input) : XENT_NODE_INVALID;
	FluxNodeRec  *nd   = node != XENT_NODE_INVALID ? flux_store_find(app_store(app), node) : NULL;
	char          text [64];
	FluxRect      local     = {0};
	FluxPlacement placement = FLUX_PLACEMENT_TOP;
	bool open               = nd
	                       && nd->behavior.auto_tooltip
	                       && nd->behavior.auto_tooltip(nd->behavior.auto_tooltip_ctx, text, sizeof(text), &local, &placement);
	if (!open) {
		if (app->auto_tip_open) flux_tooltip_dismiss(app->auto_tooltip);
		app->auto_tip_open = false;
		return;
	}
	FluxRect r = flux_binding_windowrect(app_ctx(app), app_store(app), node);
	if (xent_resolved_dir(app_ctx(app), node) == XENT_DIRECTION_RTL) local.x = r.w - local.x - local.w;
	float scale = flux_window_dpi(app->window).dpi_x / FLUX_DPI_BASE;
	POINT pt    = {( LONG ) ((r.x + local.x) * scale), ( LONG ) ((r.y + local.y) * scale)};
	ClientToScreen(flux_window_hwnd(app->window), &pt);
	FluxRect anchor = {( float ) pt.x, ( float ) pt.y, local.w * scale, local.h * scale};
	flux_tooltip_setrtl(app->auto_tooltip, xent_resolved_dir(app_ctx(app), node) == XENT_DIRECTION_RTL);
	flux_tooltip_showat(app->auto_tooltip, text, anchor, placement);
	app->auto_tip_open = true;
}

static void app_ensure_compose(FluxApp *app, FluxGfx *gfx) {
	if (app->compose) return;
	FluxCompositor                *c    = flux_graphics_compositor(gfx);
	WUC_CompositionGraphicsDevice *gdev = flux_graphics_graphicsdevice(gfx);
	WUC_Visual                    *root = flux_graphics_compositionroot(gfx);
	if (c && gdev && root) app->compose = flux_compose_rendercreate(c, gdev, root, app->engine);
}

static void app_render_composition(FluxApp *app, FluxGfx *gfx, FluxDpi dpi) {
	app_prepare_layout_tree(app, dpi);
	if (app->cache) flux_rcache_begin(app->cache);
	app_ensure_compose(app, gfx);
	if (!app->compose) return;

	int64_t       now_ticks = flux_perf_now();
	FluxRenderCtx rc        = app_render_context(app, gfx, dpi, now_ticks);
	app->last_frame_ticks   = now_ticks;

	bool anims_active       = false;
	rc.animations_active    = &anims_active;
	double next_redraw      = 0.0;
	rc.next_redraw          = &next_redraw;
	app_sync_tooltip_theme(app, &rc);
	if (app->auto_tooltip) app_sync_auto_tooltip(app);

	flux_compose_renderframe(
	  app->compose, app_ctx(app), app_store(app), app_root(app), &rc, app_clear_color(app), &app->theme_ripple
	);

	if (anims_active) flux_app_redraw(app);
	if (next_redraw > 0.0) flux_window_redrawafter(app->window, next_redraw);
}

static uint64_t app_env_hash(FluxApp const *app, FluxDpi dpi, FluxRenderCtx const *rc, FluxSize dips) {
	uint64_t h     = UINT64_C(0xcbf29ce484222325);
	float    f [3] = {dips.w, dips.h, dpi.dpi_x};
	uint32_t b [3];
	memcpy(b, f, sizeof(b));
	uint32_t flags = (rc->is_dark ? 1u : 0u)
	               | ((rc->theme && rc->theme->contrast.active) ? 2u : 0u)
	               | (app->input && app->input->access_keys.visible ? 4u : 0u)
	               | (app->window && flux_window_backdrop(app->window) != FLUX_BACKDROP_NONE ? 8u : 0u);
	for (int i = 0; i < 3; i++) h = (h ^ b [i]) * UINT64_C(0x100000001b3);
	h = (h ^ flags) * UINT64_C(0x100000001b3);
	return h ^ ( uint64_t ) ( uintptr_t ) rc->theme;
}

static void
app_clear_clipped_rect(ID2D1DeviceContext *d2d, ID2D1SolidColorBrush *brush, D2D1_RECT_F const *clip, FluxColor clear) {
	D2D1_COLOR_F cf = flux_d2d_color(clear);
	ID2D1SolidColorBrush_SetColor(brush, &cf);
	ID2D1DeviceContext_SetPrimitiveBlend(d2d, D2D1_PRIMITIVE_BLEND_COPY);
	ID2D1RenderTarget_FillRectangle(( ID2D1RenderTarget * ) d2d, clip, ( ID2D1Brush * ) brush);
	ID2D1DeviceContext_SetPrimitiveBlend(d2d, D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
}

static void app_render_classic(FluxApp *app, FluxGfx *gfx, FluxDpi dpi) {
	app_prepare_layout_tree(app, dpi);
	if (app->cache) flux_rcache_begin(app->cache);

	flux_engine_collect(app->engine, app_ctx(app), app_root(app));
	app_ensure_shared_brush(app, gfx);

	int64_t       now_ticks = flux_perf_now();
	FluxRenderCtx rc        = app_render_context(app, gfx, dpi, now_ticks);
	app->last_frame_ticks   = now_ticks;

	bool anims_active       = false;
	rc.animations_active    = &anims_active;
	double next_redraw      = 0.0;
	rc.next_redraw          = &next_redraw;
	app_sync_tooltip_theme(app, &rc);
	if (app->auto_tooltip) app_sync_auto_tooltip(app);

	FluxSize  dips          = app_client_dips(app, dpi);
	float     scale         = app_dpi_scale(dpi);
	uint64_t  env_hash      = app_env_hash(app, dpi, &rc, dips);
	FluxColor clear         = app_clear_color(app);
	FluxRect  dirty         = {0};
	bool      ripple_active = flux_themeripple_active(&app->theme_ripple);
	bool      partial       = !ripple_active
	                       && flux_gfx_haspresented(gfx)
	                       && flux_engine_dirtyrect(app->engine, env_hash, dips.w, dips.h, true, &dirty);

	flux_gfx_begin(gfx);
	if (app->xtk_backend) flux_xtk_setrc(app->xtk_backend, &rc);
	FluxUiaContext info = app_uia_context(app);
	if (partial) {
		if (dirty.w > 0.0f && dirty.h > 0.0f) {
			D2D1_RECT_F clip = {dirty.x, dirty.y, dirty.x + dirty.w, dirty.y + dirty.h};
			ID2D1RenderTarget_PushAxisAlignedClip(( ID2D1RenderTarget * ) rc.d2d, &clip, D2D1_ANTIALIAS_MODE_ALIASED);
			app_clear_clipped_rect(rc.d2d, app->shared_brush, &clip, clear);
			flux_engine_executeclipped(app->engine, &rc, &dirty);
			flux_accesskeys_paint(&app->input->access_keys, &info, app->input, &rc);
			ID2D1RenderTarget_PopAxisAlignedClip(( ID2D1RenderTarget * ) rc.d2d);
		}
		RECT dirty_px = {
		  ( LONG ) floorf(dirty.x * scale), ( LONG ) floorf(dirty.y * scale),
		  ( LONG ) ceilf((dirty.x + dirty.w) * scale), ( LONG ) ceilf((dirty.y + dirty.h) * scale)};
		flux_gfx_end(gfx);
		flux_gfx_presentdirty(gfx, kFluxAppPresentUseVsync, &dirty_px);
	}
	else {
		flux_gfx_clear(gfx, clear);
		flux_engine_execute(app->engine, &rc);
		flux_accesskeys_paint(&app->input->access_keys, &info, app->input, &rc);
		if (ripple_active
		    && flux_themeripple_paint(
			  &app->theme_ripple, rc.d2d, app->shared_brush, dips.w, dips.h, rc.now, rc.animations_enabled
			))
			anims_active = true;
		flux_gfx_end(gfx);
		flux_gfx_present(gfx, kFluxAppPresentUseVsync);
	}
	flux_engine_finishframe(app->engine, env_hash);

	if (anims_active) flux_app_redraw(app);
	if (next_redraw > 0.0) flux_window_redrawafter(app->window, next_redraw);
}

struct FluxRenderBackend {
	char const *name;
	void        (*render_frame)(FluxApp *app, FluxGfx *gfx, FluxDpi dpi);
};

static FluxRenderBackend const  g_backend_d2d         = {"d2d", app_render_classic};
static FluxRenderBackend const  g_backend_composition = {"composition", app_render_composition};

static FluxRenderBackend const *app_select_backend(FluxGfx *gfx) {
	if (!flux_graphics_compositionenabled(gfx)) return &g_backend_d2d;
	if (GetSystemMetrics(SM_REMOTESESSION)) return &g_backend_d2d;
	return &g_backend_composition;
}

static void app_pump_uia_focus(FluxApp *app) {
	XentNodeId     focused = flux_input_focus(app->input);
	FluxUiaContext info    = {app_ctx(app), app_root(app), flux_app_hwnd(app), app_store(app), flux_app_text(app)};
	int            sub     = flux_uia_focussub(&info, focused);
	if (focused == app->last_uia_focus && sub == app->last_uia_sub) return;
	app->last_uia_focus = focused;
	app->last_uia_sub   = sub;
	flux_uia_raisefocus(&info, focused, sub);
}

static void app_flush_uia_notes(FluxApp *app) {
	FluxUiaContext info = {app_ctx(app), app_root(app), flux_app_hwnd(app), app_store(app), flux_app_text(app)};
	flux_uiawatch_flush(&info);
}

static void app_pump_uia_events(FluxApp *app) {
	if (!app->uia_watch) app->uia_watch = flux_uiawatch_create();
	FluxUiaContext info = {app_ctx(app), app_root(app), flux_app_hwnd(app), app_store(app), flux_app_text(app)};
	flux_uiawatch_pump(app->uia_watch, &info);
}

static void app_render(void *ctx) {
	FluxApp *app = ( FluxApp * ) ctx;
	if (!app || !app_ctx(app) || app_root(app) == XENT_NODE_INVALID) return;

	app_flush_uia_notes(app);
	if (app->frame_cb) app->frame_cb(app->frame_cb_ctx);
	app_pump_uia_focus(app);

	FluxGfx *gfx = flux_app_gfx(app);
	FluxDpi  dpi = flux_window_dpi(app->window);

	if (!app->backend) app->backend = app_select_backend(gfx);
	app->backend->render_frame(app, gfx, dpi);
	for (uint32_t i = 0; i < app->deferred_count; i++) {
		FluxTreeHooks const *t = flux_module_tree(app_store(app), app->deferred [i]);
		if (t && t->deferred) t->deferred(app_store(app), app->deferred [i]);
	}
	app->deferred_count = 0;
	app_pump_uia_events(app);
}

static bool app_update_cursor_and_tooltip(FluxApp *app, float x, float y, bool is_touch) {
	XentNodeId hovered = flux_input_hover(app->input);
	int        cursor  = flux_control_cursorfor(app_ctx(app), app_store(app), hovered);
	int        eff     = is_touch ? FLUX_CURSOR_ARROW : cursor;
	bool       changed = eff != app->last_cursor;
	app->last_cursor   = eff;
	flux_window_setcursor(app->window, eff);

	if (!app->tooltip) return changed;
	if (is_touch) {
		flux_tooltip_hover(app->tooltip, XENT_NODE_INVALID, NULL, NULL);
		return changed;
	}

	FluxNodeRec *hover_nd      = (hovered != XENT_NODE_INVALID) ? flux_store_find(app_store(app), hovered) : NULL;
	FluxRect     screen_bounds = {0};
	if (hovered != XENT_NODE_INVALID) {
		HWND    hwnd   = flux_window_hwnd(app->window);
		FluxDpi tdpi   = flux_window_dpi(app->window);
		float   tscale = tdpi.dpi_x / FLUX_DPI_BASE;
		POINT   pt     = {( LONG ) (x * tscale), ( LONG ) (y * tscale)};
		ClientToScreen(hwnd, &pt);
		screen_bounds.x = ( float ) pt.x;
		screen_bounds.y = ( float ) pt.y;
		screen_bounds.h = FLUX_APP_TOOLTIP_ANCHOR_H;
	}
	if (hovered != XENT_NODE_INVALID)
		flux_tooltip_setrtl(app->tooltip, xent_resolved_dir(app_ctx(app), hovered) == XENT_DIRECTION_RTL);
	flux_tooltip_hover(app->tooltip, hovered, hover_nd, &screen_bounds);
	return changed;
}

static bool app_active_menu_visible(FluxApp *app, FluxMenu **out_menu) {
	FluxMenu *menu = flux_app_menu(app);
	if (out_menu) *out_menu = menu;
	return menu && flux_menu_visible(menu);
}

static bool app_pointer_move(FluxApp *app, FluxPointerEvent const *ev, bool is_touch) {
	bool dirty = flux_input_dispatchdirty(app->input, app_root(app), ev);
	if (is_touch && app->compose) app_try_interaction_handoff(app, ev);
	else if (is_touch) app_try_dmanip_handoff(app, ev);
	if (app_update_cursor_and_tooltip(app, ev->x, ev->y, is_touch)) dirty = true;
	return dirty;
}

static bool app_lightdismiss_popups(FluxApp *app, FluxPointerEvent const *ev) {
	HWND hwnd = flux_app_hwnd(app);
	if (!flux_popup_lightdismissvisible(hwnd)) return false;
	FluxHitResult hit = flux_input_hittest(app->input, app_root(app), ev->x, ev->y);
	if (flux_lift_within(app_ctx(app), app_store(app), hit.node)) return false;
	if (ev->kind == FLUX_POINTER_DOWN && flux_popup_ownerpresspasses(hwnd, hit.node)) return false;
	FluxMenu *menu;
	if (app_active_menu_visible(app, &menu)) flux_menu_dismissall(menu);
	flux_popup_dismissowner(hwnd);
	return true;
}

static bool app_pointer_down(FluxApp *app, FluxPointerEvent const *ev) {
	if (app->tooltip) flux_tooltip_dismiss(app->tooltip);
	if (app_lightdismiss_popups(app, ev)) return true;
	return flux_input_dispatchdirty(app->input, app_root(app), ev);
}

static bool app_pointer_wheel(FluxApp *app, FluxPointerEvent const *ev) {
	if (app_lightdismiss_popups(app, ev)) return true;
	return flux_input_dispatchdirty(app->input, app_root(app), ev);
}

static void app_pointer_hittest(FluxApp *app, FluxPointerEvent const *ev) {
	XentNodeId target = flux_input_scrollat(app->input, app_root(app), ev->x, ev->y);
	if (target == XENT_NODE_INVALID) return;
	if (app->compose && flux_compose_redirectscroll(app->compose, target, ev->pointer_id)) return;
	if (app->dmanip) ( void ) flux_dmanip_contact(app_store(app), target, ev->pointer_id);
}

static bool app_pointer_default(FluxApp *app, FluxPointerEvent const *ev) {
	return flux_input_dispatchdirty(app->input, app_root(app), ev);
}

static bool app_pointer_leave(FluxApp *app, FluxPointerEvent const *ev) {
	bool had_tip = app->tooltip != NULL;
	if (app->tooltip) flux_tooltip_dismiss(app->tooltip);
	bool dirty = flux_input_dispatchdirty(app->input, app_root(app), ev);
	( void ) had_tip;
	return dirty;
}

static bool app_pointer_route(FluxApp *app, FluxPointerEvent const *ev, bool is_touch) {
	switch (ev->kind) {
	case FLUX_POINTER_MOVE         : return app_pointer_move(app, ev, is_touch);
	case FLUX_POINTER_DOWN         : return app_pointer_down(app, ev);
	case FLUX_POINTER_WHEEL        : return app_pointer_wheel(app, ev);
	case FLUX_POINTER_HITTEST      : app_pointer_hittest(app, ev); return false;
	case FLUX_POINTER_LEAVE        : return app_pointer_leave(app, ev);
	case FLUX_POINTER_UP           :
	case FLUX_POINTER_HOLD         :
	case FLUX_POINTER_CONTEXT_MENU :
	case FLUX_POINTER_CANCEL       : return app_pointer_default(app, ev);
	}
	return false;
}

static void app_pointer(void *ctx, FluxPointerEvent const *ev) {
	FluxApp *app = ( FluxApp * ) ctx;
	if (!app || !app->input || app_root(app) == XENT_NODE_INVALID || !ev) return;

	if (ev->kind == FLUX_POINTER_DOWN || ev->kind == FLUX_POINTER_UP || ev->kind == FLUX_POINTER_MOVE) {
		app->last_pointer_x   = ev->x;
		app->last_pointer_y   = ev->y;
		app->has_last_pointer = true;
	}
	if (ev->kind == FLUX_POINTER_DOWN) app_cancel_access_keys(app);
	bool const is_touch = (ev->device == FLUX_POINTER_TOUCH);
	if (app_pointer_route(app, ev, is_touch)) flux_app_redraw(app);
}

static void app_setting_changed(void *ctx) {
	FluxApp *app = ( FluxApp * ) ctx;
	if (!app) return;
	flux_themeripple_reset(&app->theme_ripple);
	if (app->theme) {
		FluxThemeMode mode = flux_theme_mode(app->theme);
		flux_theme_setmode(app->theme, mode);
		flux_window_setdark(app->window, app_mode_dark(mode));
	}
	flux_app_redraw(app);
}

static bool app_handle_arrow_key(FluxApp *app, FluxKey key) {
	if (key != FLUX_KEY_LEFT && key != FLUX_KEY_UP && key != FLUX_KEY_RIGHT && key != FLUX_KEY_DOWN) return false;
	if (!app_focused_accepts_command(app)) return false;

	flux_input_arrow(app->input, app_root(app), key);
	return true;
}

static bool app_handle_activation_key(FluxApp *app, FluxKey key) {
	if (key != FLUX_KEY_ENTER && key != FLUX_KEY_SPACE) return false;
	if (!app_focused_accepts_command(app)) return false;
	FluxControlType ct = flux_node_type(app_store(app), flux_input_focus(app->input));
	if (ct == FLUX_CONTROL_CHECKBOX || ct == FLUX_CONTROL_RADIO) return false;

	flux_input_activate(app->input);
	return true;
}

static FluxKey app_flow_key(FluxApp *app, FluxKey key) {
	if (key != FLUX_KEY_LEFT && key != FLUX_KEY_RIGHT) return key;
	XentNodeId focus = flux_input_focus(app->input);
	if (focus == XENT_NODE_INVALID || xent_resolved_dir(app_ctx(app), focus) != XENT_DIRECTION_RTL) return key;
	return key == FLUX_KEY_LEFT ? FLUX_KEY_RIGHT : FLUX_KEY_LEFT;
}

static bool app_handle_key_command(FluxApp *app, FluxKey key) {
	key = app_flow_key(app, key);
	if (key == FLUX_KEY_TAB) {
		flux_input_tab(app->input, app_root(app), flux_key_held(FLUX_KEY_SHIFT));
		return true;
	}
	if (flux_input_keydown(app->input, key)) return true;
	if (flux_input_buttonkey(app->input, key, true)) return true;
	if (key == FLUX_KEY_ENTER && flux_input_modalenter(app->input)) return true;
	if (app_handle_arrow_key(app, key)) return true;
	if (app_handle_activation_key(app, key)) return true;
	if (key != FLUX_KEY_ESCAPE) return false;

	flux_input_escape(app->input);
	return true;
}

static void app_handle_key_up(FluxApp *app, FluxKey key) {
	if (!flux_input_buttonkey(app->input, key, false)) flux_input_keyup(app->input, app_flow_key(app, key));
}

static bool app_access_key_event(FluxApp *app, FluxKey key, bool down) {
	FluxAccessKeys *keys        = &app->input->access_keys;
	bool            was_visible = keys->visible;
	bool            handled     = flux_accesskeys_key(keys, key, down, app->window->key_repeated);
	if (!was_visible && keys->visible) {
		FluxUiaContext info = app_access_context(app);
		flux_accesskeys_show(keys, &info, app->input);
	}
	if (was_visible || keys->visible) app_access_redraw(app, keys->surface);
	return handled;
}

static uint32_t app_key_mods(FluxApp const *app, bool down) {
	uint32_t mods = XTK_KEY_MOD_NONE;
	if (flux_key_held(FLUX_KEY_SHIFT)) mods |= XTK_KEY_MOD_SHIFT;
	if (flux_key_held(FLUX_KEY_CONTROL)) mods |= XTK_KEY_MOD_CTRL;
	if (flux_key_held(FLUX_KEY_ALT)) mods |= XTK_KEY_MOD_ALT;
	if (flux_key_held(FLUX_KEY_META)) mods |= XTK_KEY_MOD_META;
	if (down && app->window && app->window->key_repeated) mods |= XTK_KEY_MOD_REPEAT;
	return mods;
}

static bool app_node_live(XtkHost const *host, XentNodeId node) {
	return node != XENT_NODE_INVALID && host && host->vt && host->vt->live && host->vt->live(host, ( XtkCtrl ) node);
}

static XentNodeId app_key_target(FluxApp *app, XtkHost *host) {
	XentNodeId focused = flux_input_focus(app->input);
	if (app_node_live(host, focused)) return focused;
	if (app->input->modal_root != XENT_NODE_INVALID) return app->input->modal_root;
	return app_root(app);
}

static bool app_route_key_event(FluxApp *app, FluxKey key, bool down) {
	XtkHost *host = flux_store_host(app_store(app));
	if (!host) return false;
	XentNodeId target = app_key_target(app, host);
	if (!app_node_live(host, target)) return false;
	XtkEvent ev = {
	  .id      = down ? XTK_EVENT_KEY_DOWN : XTK_EVENT_KEY_UP,
	  .target  = ( XtkCtrl ) target,
	  .cause   = XTK_EVENT_CAUSE_USER,
	  .payload = {.kind = XTK_EVENT_PAYLOAD_KEY, .u.key = {.code = ( uint32_t ) key, .mods = app_key_mods(app, down)}},
	};
	return (flux_host_route(host, &ev) & XTK_EVENT_PREVENT_DEFAULT) != 0u;
}

static void app_dispatch_key(FluxApp *app, FluxKey key, bool down) {
	if (menu_key_event(flux_app_menu(app), key, down)) return;
	if (app_route_key_event(app, key, down)) {
		if (down) flux_window_suppresschar(app->window);
		else flux_input_cancelkeypress(app->input);
		return;
	}
	if (down) app_handle_key_command(app, key);
	else app_handle_key_up(app, key);
}

static void app_key(void *ctx, FluxKey key, bool down) {
	FluxApp *app = ctx;
	if (!app || !app->input) return;
	if (down && app->tooltip) flux_tooltip_dismiss(app->tooltip);
	if (app_access_key_event(app, key, down)) return;
	app_dispatch_key(app, key, down);
	flux_app_redraw(app);
}

static void app_access_next_scope(FluxApp *app, HWND previous) {
	FluxUiaContext next = app_access_context(app);
	if (previous == next.hwnd || next.hwnd == flux_app_hwnd(app)) return;
	flux_accesskeys_show(&app->input->access_keys, &next, app->input);
	app_access_redraw(app, next.hwnd);
}

static bool app_access_char(FluxApp *app, wchar_t ch, bool alt) {
	if (!app->input || !app_ctx(app)) return false;
	if (alt && flux_key_held(FLUX_KEY_CONTROL)) return false;
	FluxAccessKeys *keys        = &app->input->access_keys;
	bool            was_visible = keys->visible;
	if (!alt && !was_visible) return false;
	FluxUiaContext info    = app_access_context(app);
	bool           handled = flux_accesskeys_char(keys, &info, app->input, ch, alt);
	if (was_visible) app_access_redraw(app, info.hwnd);
	if (handled && was_visible) app_access_next_scope(app, info.hwnd);
	return handled;
}

static bool app_syschar(void *ctx, wchar_t ch) {
	FluxApp *app     = ctx;
	bool     handled = app_access_char(app, ch, true);
	flux_app_redraw(app);
	return handled;
}

static void app_char(void *ctx, wchar_t ch) {
	FluxApp *app = ( FluxApp * ) ctx;
	if (!app || !app->input) return;
	if (!app_access_char(app, ch, false)) flux_input_char(app->input, ch);
	flux_app_redraw(app);
}

static void app_ime_composition(void *ctx, wchar_t const *text, int cursor_pos) {
	FluxApp *app = ( FluxApp * ) ctx;
	if (!app || !app->input) return;
	if (text) flux_input_ime(app->input, text, ( uint32_t ) wcslen(text), ( uint32_t ) cursor_pos);
	else flux_input_imeend(app->input);
	flux_app_redraw(app);
}

static void app_cleanup_dmanip_tree(FluxApp *app) {
	if (app->dmanip && app_ctx(app) && app_store(app) && app_root(app) != XENT_NODE_INVALID)
		flux_dmanip_cleanuptree(app_ctx(app), app_store(app), app_root(app));
}

static void app_destroy_scene_runtime(FluxApp *app) {
	flux_dragdrop_destroy(app->dragdrop);
	app->dragdrop = NULL;
	if (app->engine) flux_engine_destroy(app->engine);
	if (app->input) flux_input_destroy(app->input);
	if (app->text) flux_text_destroy(app->text);
	app->engine = NULL;
	app->input  = NULL;
	app->text   = NULL;
}

static void app_on_node_removed(void *userdata, XentNodeId id) {
	FluxApp *app = ( FluxApp * ) userdata;
	flux_motion_onnoderemoved(app_store(app), id);
	if (app->engine) flux_engine_noteremoved(app->engine, id);
	flux_input_dropnode(app->input, id);
	if (app->cache) flux_rcache_remove(app->cache, id);
}

static bool app_bind_scene_runtime(FluxApp *app) {
	XentCtx   *ctx   = app_ctx(app);
	FluxStore *store = app_store(app);
	if (!ctx || !store || app_root(app) == XENT_NODE_INVALID) return false;

	app->engine = flux_engine_create(store);
	if (app->engine) flux_engine_bind(app->engine, app->xtk_backend);
	app->input = flux_input_create(ctx, store);
	flux_store_setinput(store, app->input);
	flux_input_setwindow(app->input, app->window);
	if (app->input) {
		FluxDragDropEnv env = {app, app->window, app->input, store, app_root(app)};
		app->dragdrop       = flux_dragdrop_create(&env);
	}
	app->text = flux_text_create();
	flux_window_settext(app->window, app->text);
	if (app->text) flux_text_register(app->text, ctx);

	flux_store_ondel(store, app_on_node_removed, app);
	flux_store_setmotion(store, flux_motion_systemcreate(store, ctx));
	if (app->tooltip && app->text) flux_tooltip_settext(app->tooltip, app->text);
	if (app->auto_tooltip && app->text) flux_tooltip_settext(app->auto_tooltip, app->text);

	return app->engine && app->input;
}

static bool app_replace_scene(FluxApp *app, FluxScene *scene) {
	if (!app || !scene) return false;

	app_cleanup_dmanip_tree(app);
	app_destroy_scene_runtime(app);
	flux_scene_destroy(app->scene);
	app->scene = scene;

	if (!app_bind_scene_runtime(app)) return false;
	flux_app_redraw(app);
	return true;
}

static FluxWindowCfg app_window_config(FluxAppCfg const *cfg) {
	FluxWindowCfg wcfg;
	memset(&wcfg, 0, sizeof(wcfg));
	wcfg.title     = cfg ? cfg->title : L"FluXent";
	wcfg.width     = cfg ? cfg->width : FLUX_APP_DEFAULT_WIDTH;
	wcfg.height    = cfg ? cfg->height : FLUX_APP_DEFAULT_HEIGHT;
	wcfg.dark_mode = app_mode_dark(cfg ? cfg->theme : FLUX_THEME_SYSTEM);
	wcfg.backdrop  = cfg ? ( int ) cfg->backdrop : 0;
	wcfg.resizable = true;
	return wcfg;
}

static bool app_create_window(FluxApp *app, FluxAppCfg const *cfg) {
	FluxWindowCfg wcfg = app_window_config(cfg);
	HRESULT       hr   = flux_window_create(&wcfg, &app->window);
	return SUCCEEDED(hr);
}

static void *app_uia_provider(void *ctx, void *hwnd) {
	FluxApp *app = ( FluxApp * ) ctx;
	if (!app || !app_ctx(app) || app_root(app) == XENT_NODE_INVALID) return NULL;

	FluxUiaContext info = {app_ctx(app), app_root(app), ( HWND ) hwnd, app_store(app), flux_app_text(app)};
	return flux_uia_providercreate(&info);
}

static void app_bind_window_callbacks(FluxApp *app) {
	flux_window_onrender(app->window, app_render, app);
	flux_window_onpointer(app->window, app_pointer, app);
	flux_window_onkey(app->window, app_key, app);
	flux_window_onchar(app->window, app_char, app);
	app->window->on_syschar    = app_syschar;
	app->window->on_key_cancel = app_cancel_access_keys;
	flux_window_onsettings(app->window, app_setting_changed, app);
	flux_window_onime(app->window, app_ime_composition, app);
	flux_window_onuia(app->window, app_uia_provider, app);
	flux_gfx_onredraw(flux_window_gfx(app->window), app_request_render, app);
}

static void app_create_runtime_services(FluxApp *app, FluxThemeMode mode) {
	app->cache = flux_rcache_create(FLUX_APP_RENDER_CACHE_CAPACITY);
	app->theme = flux_theme_create();
	if (app->theme) flux_theme_setmode(app->theme, mode);
	app->tooltip      = flux_tooltip_create(app->window);
	app->auto_tooltip = flux_tooltip_create(app->window);
	app_init_dmanip(app);
}

static bool app_create_scene(FluxApp *app) {
	app->scene = flux_scene_create(FLUX_APP_SCENE_INITIAL_CAPACITY);
	return app->scene && app_bind_scene_runtime(app);
}

FluxApp *flux_app_create(FluxAppCfg const *cfg) {
	FluxApp *app = ( FluxApp * ) calloc(1, sizeof(*app));
	if (!app) return NULL;

	if (!app_create_window(app, cfg)) {
		free(app);
		return NULL;
	}

	app_bind_window_callbacks(app);
	app_create_runtime_services(app, cfg ? cfg->theme : FLUX_THEME_SYSTEM);
	app->post_sink = flux_postsink_create();
	if (!app->post_sink || !app_create_scene(app)) {
		flux_app_destroy(app);
		return NULL;
	}
	flux_image_onwake(app_image_wake, app);
	return app;
}

static void app_cleanup_dmanip(FluxApp *app) {
	if (!app->dmanip) return;
	app_cleanup_dmanip_tree(app);
	flux_dmanip_destroy(app->dmanip);
	app->dmanip = NULL;
}

static void app_release_shared_brush(FluxApp *app) {
	if (!app->shared_brush) return;
	ID2D1SolidColorBrush_Release(app->shared_brush);
	app->shared_brush = NULL;
}

static void app_destroy_render_state(FluxApp *app) {
	flux_themeripple_reset(&app->theme_ripple);
	if (app->compose) flux_compose_renderdestroy(app->compose);
	app->compose = NULL;
	app_release_shared_brush(app);
	if (app->cache) flux_rcache_destroy(app->cache);
	if (app->theme) flux_theme_destroy(app->theme);
	if (app->engine) flux_engine_destroy(app->engine);
	if (app->xtk_backend) flux_xtk_backenddestroy(app->xtk_backend);
	app->xtk_backend = NULL;
	app->host        = NULL;
	if (app->text) flux_text_destroy(app->text);
}

static void app_destroy_input_state(FluxApp *app) {
	flux_dragdrop_destroy(app->dragdrop);
	if (app->tooltip) flux_tooltip_destroy(app->tooltip);
	if (app->auto_tooltip) flux_tooltip_destroy(app->auto_tooltip);
	flux_uiawatch_destroy(app->uia_watch);
	if (app->input) flux_input_destroy(app->input);
}

void flux_app_destroy(FluxApp *app) {
	if (!app) return;
	flux_image_onwake(NULL, NULL);
	flux_postsink_destroy(app->post_sink);
	app_cleanup_dmanip(app);
	app_destroy_input_state(app);
	app_destroy_render_state(app);
	flux_scene_destroy(app->scene);
	if (app->window) flux_window_destroy(app->window);
	free(app->deferred);
	free(app);
}

void flux_app_setroot(FluxApp *app, XentCtx *ctx, XentNodeId root, FluxStore *store) {
	if (!app) return;

	FluxScene *scene = flux_scene_borrow(ctx, store, root);
	if (!scene) return;
	( void ) app_replace_scene(app, scene);
}

int flux_app_run(FluxApp *app) {
	if (!app || !app->window) return -1;
	return flux_window_run(app->window);
}

FluxEngine  *flux_app_engine(FluxApp *app) { return app ? app->engine : NULL; }

FluxWindow  *flux_app_window(FluxApp *app) { return app ? app->window : NULL; }

FluxInput   *flux_app_input(FluxApp *app) { return app ? app->input : NULL; }

FluxTheme   *flux_app_theme(FluxApp *app) { return app ? app->theme : NULL; }

FluxTooltip *flux_app_tooltip(FluxApp *app) { return app ? app->tooltip : NULL; }

FluxText    *flux_app_text(FluxApp *app) { return app ? app->text : NULL; }

XentCtx     *flux_app_ctx(FluxApp *app) { return app ? app_ctx(app) : NULL; }

FluxStore   *flux_app_store(FluxApp *app) { return app ? app_store(app) : NULL; }

XentNodeId   flux_app_root(FluxApp *app) { return app ? flux_scene_content(app->scene) : XENT_NODE_INVALID; }

XentNodeId   flux_app_overlay(FluxApp *app) { return app ? flux_scene_overlay(app->scene) : XENT_NODE_INVALID; }

void         flux_app_redraw(FluxApp *app) {
	if (!app || !app->window) return;
	flux_window_redraw(app->window);
}

bool flux_app_settheme(FluxApp *app, FluxThemeMode mode) {
	if (!app || !app->theme) return false;
	FluxThemeMode prev_mode = flux_theme_mode(app->theme);
	bool          was_dark  = app_mode_dark(prev_mode);
	bool          next_dark = app_mode_dark(mode);
	if (prev_mode == mode && was_dark == next_dark) return false;

	flux_themeripple_reset(&app->theme_ripple);
	flux_theme_setmode(app->theme, mode);
	if (app->window) flux_window_setdark(app->window, next_dark);
	if (app->engine) flux_engine_invalidatefull(app->engine);
	flux_app_redraw(app);
	return true;
}

bool flux_app_setthemeripple(FluxApp *app, FluxThemeMode mode, FluxPoint const *origin) {
	if (!app || !app->theme) return false;
	FluxThemeMode prev_mode = flux_theme_mode(app->theme);
	bool          was_dark  = app_mode_dark(prev_mode);
	bool          next_dark = app_mode_dark(mode);
	if (prev_mode == mode && was_dark == next_dark) return false;

	bool anim_en = flux_theme_animated(app->theme);
	if (anim_en && was_dark != next_dark && app->window) {
		FluxDpi                dpi  = flux_window_dpi(app->window);
		FluxSize               dips = app_client_dips(app, dpi);
		float                  ox = origin ? origin->x : (app->has_last_pointer ? app->last_pointer_x : dips.w * 0.5f);
		float                  oy = origin ? origin->y : (app->has_last_pointer ? app->last_pointer_y : dips.h * 0.5f);
		FluxThemeColors const *cols = flux_theme_colors(app->theme);
		FluxColor              acc  = cols ? cols->accent_default : flux_color_rgb(0, 120, 215);
		double                 now  = flux_perf_seconds(flux_perf_now());
		flux_themeripple_start(&app->theme_ripple, flux_window_hwnd(app->window), dips, ox, oy, next_dark, acc, now);
	}
	else { flux_themeripple_reset(&app->theme_ripple); }

	flux_theme_setmode(app->theme, mode);
	if (app->window) flux_window_setdark(app->window, next_dark);
	if (app->engine) flux_engine_invalidatefull(app->engine);
	flux_app_redraw(app);
	return true;
}

void flux_app_onframe(FluxApp *app, void (*cb)(void *ctx), void *ctx) {
	if (!app) return;
	app->frame_cb     = cb;
	app->frame_cb_ctx = ctx;
}

FluxGfx  *flux_app_gfx(FluxApp *app) { return app && app->window ? flux_window_gfx(app->window) : NULL; }

FluxMenu *flux_app_menu(FluxApp *app) { return app && app->window ? flux_menu_active(app->window) : NULL; }

HWND      flux_app_hwnd(FluxApp *app) { return app && app->window ? flux_window_hwnd(app->window) : NULL; }

bool      flux_app_setfocus(FluxApp *app, XtkCtrl control) {
	XentCtx *ctx = app_ctx(app);
	if (!ctx || !app->input || control == XTK_CTRL_INVALID || !xent_node_valid(ctx, ( XentNodeId ) control))
		return false;
	app->focus_request = control;
	flux_app_redraw(app);
	return true;
}

static int const kAutomationEventIds [] = {
  20000,
  20001,
  20003,
  20007,
  20005,
  20009,
  20010,
  20011,
  20012,
  20013,
  20014,
  20015,
  20006,
  20004,
  20002,
  20026,
  20027,
  20028,
  20029,
  20030,
  20031,
  20024,
  20020,
  20021,
  20022,
  20017,
  20016,
  20033,
  20032,
  20008,
};

static XentNodeId app_automation_node(FluxApp *app, XtkCtrl control) {
	XentCtx *ctx = app_ctx(app);
	if (!ctx || control == XTK_CTRL_INVALID || !xent_node_valid(ctx, ( XentNodeId ) control)) return XENT_NODE_INVALID;
	return ( XentNodeId ) control;
}

bool flux_app_raiseevent(FluxApp *app, XtkCtrl control, FluxAutomationEvent event) {
	XentNodeId node = app_automation_node(app, control);
	if (node == XENT_NODE_INVALID || ( unsigned ) event >= sizeof(kAutomationEventIds) / sizeof(int)) return false;
	flux_uia_note(flux_app_store(app), node, -1, kAutomationEventIds [event]);
	flux_app_redraw(app);
	return true;
}

bool flux_app_raisenotification(
  FluxApp *app, XtkCtrl control, FluxNotificationKind kind, FluxNotificationProcessing processing, char const *text,
  char const *activity
) {
	XentNodeId node = app_automation_node(app, control);
	if (node == XENT_NODE_INVALID) return false;
	flux_uia_notify(flux_app_store(app), node, ( int ) kind, ( int ) processing, text, activity);
	flux_app_redraw(app);
	return true;
}

XtkCtrl flux_app_focus(FluxApp *app) {
	XentNodeId node = app ? flux_input_focus(app->input) : XENT_NODE_INVALID;
	return node == XENT_NODE_INVALID ? XTK_CTRL_INVALID : ( XtkCtrl ) node;
}

void flux_app_sethost(FluxApp *app, XtkHost *host, XtkBackend *backend) {
	if (!app) return;
	flux_host_bindapp(host, app);
	app->host        = host;
	app->xtk_backend = backend;
	if (app->engine) flux_engine_bind(app->engine, backend);
	FluxStore *store = app_store(app);
	if (store) flux_store_sethost(store, host);
}

XtkHost    *flux_app_host(FluxApp *app) { return app ? app->host : NULL; }

XtkBackend *flux_app_backend(FluxApp *app) { return app ? app->xtk_backend : NULL; }

bool        flux_app_bindruntime(FluxApp *app, XtkRt *rt) {
	if (!app || app->post_rt) return false;
	app->post_rt = rt;
	return true;
}

bool flux_app_invoke(FluxApp *app, void (*fn)(void *ctx), void *ctx) {
	return app && flux_postsink_invoke(app->post_sink, fn, ctx);
}

XtkPostStatus flux_app_post(FluxApp *app, XtkMsg msg) {
	return app ? flux_postsink_send(app->post_sink, app->post_rt, msg, NULL, 0u, false) : XTK_POST_INVALID_MESSAGE;
}

XtkPostStatus flux_app_poststring(FluxApp *app, XtkMsg msg, char const *data, uint32_t len) {
	return app ? flux_postsink_send(app->post_sink, app->post_rt, msg, data, len, true) : XTK_POST_INVALID_MESSAGE;
}
