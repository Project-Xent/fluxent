#ifndef COBJMACROS
  #define COBJMACROS
#endif

#include "store/flux_node_rec.h"
#include "compose/flux_compose_render.h"
#include "compose/flux_surface.h"
#include "compose/flux_visual_tree.h"
#include "compose/flux_interaction.h"

#include "controls/state/flux_scroll_state.h"
#include "controls/factory/flux_init_container.h"
#include "fluxent/flux_control_type.h"
#include "render/flux_engine.h"
#include "fluxent/flux_node_store.h"
#include "render/flux_render_internal.h"
#include "theme/flux_theme_ripple.h"

#include <cwinrt/cast.h>
#include <cd2d.h>

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct ContentNode {
	XentNodeId       owner;
	FluxInteraction *tracker;
	bool             scroll_bound;
	uint32_t         seen;
	bool             in_use;
} ContentNode;

struct FluxComposeRender {
	FluxCompositor                *c;
	WUC_Comp                      *comp;
	WUC_CompositionGraphicsDevice *gdev;
	FluxEngine                    *engine;
	FluxVisualTree                *vt;
	WUC_Visual                    *root;
	ContentNode                   *nodes;
	uint32_t                       cap;
	uint32_t                       generation;
	FluxSurface                   *frame;
	WUC_Sprite                    *frame_sprite;
	WUC_Visual                    *frame_visual;
	ID2D1SolidColorBrush          *frame_brush;
	int                            frame_w;
	int                            frame_h;
};

FluxComposeRender *flux_compose_rendercreate(
  FluxCompositor *c, WUC_CompositionGraphicsDevice *gdev, WUC_Visual *root, FluxEngine *engine
) {
	if (!c || !gdev || !root || !engine) return NULL;
	FluxComposeRender *r = ( FluxComposeRender * ) calloc(1, sizeof(*r));
	if (!r) return NULL;
	r->c      = c;
	r->comp   = flux_compositor_comp(c);
	r->gdev   = gdev;
	r->engine = engine;
	r->root   = root;
	r->vt     = flux_visual_treecreate(c, root);
	if (!r->vt) {
		free(r);
		return NULL;
	}
	return r;
}

static WUC_VisualCollection *root_children(WUC_Visual *root) {
	WUC_Container        *container = NULL;
	WUC_VisualCollection *children  = NULL;
	if (FAILED(cwinrt_query(root, &CWINRT_IID_WUC_IContainerVisual, ( void ** ) &container))) return NULL;
	if (FAILED(wuc_container_get__children(container, &children))) children = NULL;
	(( IUnknown * ) container)->lpVtbl->Release(( IUnknown * ) container);
	return children;
}

static void frame_release(FluxComposeRender *r) {
	WUC_VisualCollection *children = r->frame_visual ? root_children(r->root) : NULL;
	if (children) {
		( void ) wuc_visual_collection_remove(children, r->frame_visual);
		(( IUnknown * ) children)->lpVtbl->Release(( IUnknown * ) children);
	}
	if (r->frame_visual) (( IUnknown * ) r->frame_visual)->lpVtbl->Release(( IUnknown * ) r->frame_visual);
	if (r->frame_sprite) (( IUnknown * ) r->frame_sprite)->lpVtbl->Release(( IUnknown * ) r->frame_sprite);
	if (r->frame_brush) ID2D1SolidColorBrush_Release(r->frame_brush);
	flux_surface_destroy(r->frame);
	r->frame        = NULL;
	r->frame_sprite = NULL;
	r->frame_visual = NULL;
	r->frame_brush  = NULL;
	r->frame_w      = 0;
	r->frame_h      = 0;
}

static bool frame_create(FluxComposeRender *r, int w, int h) {
	r->frame = flux_surface_create(r->c, r->gdev, w, h);
	if (!r->frame || FAILED(wuc_comp_create_sprite_visual(r->comp, &r->frame_sprite))) return false;
	r->frame_visual                = flux_compose_asvisual(r->frame_sprite);
	WUC_VisualCollection *children = r->frame_visual ? root_children(r->root) : NULL;
	if (!children) return false;

	WUC_Brush *brush = NULL;
	if (SUCCEEDED(cwinrt_query(flux_surface_brush(r->frame), &CWINRT_IID_WUC_ICompositionBrush, ( void ** ) &brush))) {
		( void ) wuc_sprite_put__brush(r->frame_sprite, brush);
		(( IUnknown * ) brush)->lpVtbl->Release(( IUnknown * ) brush);
	}
	( void ) wuc_visual_collection_insert_at_top(children, r->frame_visual);
	(( IUnknown * ) children)->lpVtbl->Release(( IUnknown * ) children);
	r->frame_w = w;
	r->frame_h = h;
	return true;
}

static bool frame_ensure(FluxComposeRender *r, int w, int h) {
	if (!r->frame && !frame_create(r, w, h)) {
		frame_release(r);
		return false;
	}
	if (r->frame_w != w || r->frame_h != h) {
		if (FAILED(flux_surface_resize(r->frame, w, h))) return false;
		r->frame_w = w;
		r->frame_h = h;
	}
	WFN_Vector_2 size = {( float ) w, ( float ) h};
	( void ) wuc_visual_put__size(r->frame_visual, size);
	return true;
}

static void content_release(ContentNode *cn) {
	if (cn->tracker) flux_interaction_destroy(cn->tracker);
	cn->tracker      = NULL;
	cn->scroll_bound = false;
	cn->in_use       = false;
	cn->owner        = XENT_NODE_INVALID;
}

void flux_compose_renderdestroy(FluxComposeRender *r) {
	if (!r) return;
	for (uint32_t i = 0; i < r->cap; i++)
		if (r->nodes [i].in_use) content_release(&r->nodes [i]);
	free(r->nodes);
	frame_release(r);
	flux_visual_treedestroy(r->vt);
	free(r);
}

static bool render_reserve(FluxComposeRender *r, XentNodeId node) {
	uint32_t idx = xent_node_index(node);
	if (idx < r->cap) return true;
	uint32_t new_cap = r->cap ? r->cap * 2 : 64;
	while (new_cap <= idx) {
		if (new_cap > UINT32_MAX / 2u) return false;
		new_cap *= 2;
	}
	ContentNode *n = ( ContentNode * ) realloc(r->nodes, ( size_t ) new_cap * sizeof(*n));
	if (!n) return false;
	memset(n + r->cap, 0, ( size_t ) (new_cap - r->cap) * sizeof(*n));
	r->nodes = n;
	r->cap   = new_cap;
	return true;
}

static ContentNode *content_slot(FluxComposeRender *r, XentNodeId node) {
	uint32_t idx = xent_node_index(node);
	if (!r || node == XENT_NODE_INVALID || idx == 0u) return NULL;
	if (!render_reserve(r, node)) return NULL;
	ContentNode *cn = &r->nodes [idx];
	if (cn->in_use && cn->owner != node) content_release(cn);
	return cn;
}

static ContentNode *content_owned(FluxComposeRender *r, XentNodeId node) {
	uint32_t idx = xent_node_index(node);
	if (!r || idx >= r->cap) return NULL;
	ContentNode *cn = &r->nodes [idx];
	return (cn->in_use && cn->owner == node) ? cn : NULL;
}

static bool content_ensure(FluxComposeRender *r, XentNodeId node) {
	ContentNode *cn = content_slot(r, node);
	if (!cn) return false;
	cn->owner  = node;
	cn->in_use = true;
	return true;
}

static void content_create_tracker(FluxComposeRender *r, ContentNode *cn, XentNodeId node) {
	WUC_Container *container = flux_vtree_visual(r->vt, node);
	WUC_Visual    *cv        = container ? flux_compose_asvisual(container) : NULL;
	if (!cv) return;
	cn->tracker = flux_interaction_create(r->c, cv);
	(( IUnknown * ) cv)->lpVtbl->Release(( IUnknown * ) cv);
}

static void content_bind_scroll_tracker(FluxComposeRender *r, XentNodeId node, WUC_Visual *holder) {
	ContentNode *cn = content_owned(r, node);
	if (!cn) return;
	if (!cn->tracker) content_create_tracker(r, cn, node);
	if (!cn->tracker || flux_vtree_trackerbound(r->vt, node)) return;
	HRESULT hr       = flux_interaction_bindoffset(cn->tracker, holder);
	cn->scroll_bound = SUCCEEDED(hr);
	flux_vtree_bindtracker(r->vt, node, cn->scroll_bound);
}

static bool content_scroll_poll(
  ContentNode *cn, FluxScrollState *sd, float scale, bool *anim_active, float *out_px, float *out_py
) {
	*out_px     = 0.0f;
	*out_py     = 0.0f;
	bool moved  = flux_interaction_poll(cn->tracker, out_px, out_py);
	bool active = flux_interaction_active(cn->tracker);
	if (active && anim_active) *anim_active = true;
	if (moved) {
		sd->scroll_x   = *out_px / scale;
		sd->scroll_y   = *out_py / scale;
		sd->user_moved = 1;
	}
	return active;
}

static void content_scroll_push(ContentNode *cn, FluxScrollState const *sd, float scale, float px, float py) {
	float tx = sd->scroll_x * scale;
	float ty = sd->scroll_y * scale;
	if (tx != px || ty != py) flux_interaction_scrollto(cn->tracker, tx, ty);
}

static void content_scroll_sync(
  FluxComposeRender *r, FluxStore *store, XentNodeId node, XentRect const *rect, float scale, bool *anim_active
) {
	ContentNode *cn     = content_owned(r, node);
	WUC_Visual  *holder = flux_vtree_scrollholder(r->vt, node);
	if (!cn || !holder) return;

	FluxNodeRec     *nd = flux_store_find(store, node);
	FluxScrollState *sd = nd ? ( FluxScrollState * ) nd->component_data : NULL;
	if (!sd || sd->virtualized) return;

	content_bind_scroll_tracker(r, node, holder);
	if (!cn->scroll_bound) return;

	flux_interaction_setextent(cn->tracker, (sd->content_w - rect->w) * scale, (sd->content_h - rect->h) * scale);
	float px = 0.0f, py = 0.0f;
	bool  active = content_scroll_poll(cn, sd, scale, anim_active, &px, &py);
	flux_interaction_setmanual(cn->tracker, !active, sd->scroll_x * scale, sd->scroll_y * scale);
	if (!active) content_scroll_push(cn, sd, scale, px, py);
}

bool flux_compose_redirectscroll(FluxComposeRender *r, XentNodeId node, uint32_t pointer_id) {
	ContentNode *cn = content_owned(r, node);
	if (!cn || !cn->tracker) return false;
	return SUCCEEDED(flux_interaction_redirectpid(cn->tracker, pointer_id));
}

static void content_sweep(FluxComposeRender *r) {
	for (uint32_t i = 0; i < r->cap; i++)
		if (r->nodes [i].in_use && r->nodes [i].seen != r->generation) content_release(&r->nodes [i]);
}

static void compose_render_node(
  FluxComposeRender *r, XentCtx *ctx, FluxStore *store, XentNodeId node, float scale, FluxRenderCtx const *rc_tmpl
) {
	XentRect rect = {0};
	xent_layout_rect(ctx, node, &rect);
	int x0 = ( int ) roundf(rect.x * scale);
	int y0 = ( int ) roundf(rect.y * scale);
	int x1 = ( int ) roundf((rect.x + rect.w) * scale);
	int y1 = ( int ) roundf((rect.y + rect.h) * scale);
	int w  = x1 - x0;
	int h  = y1 - y0;
	if (w < 1) w = 1;
	if (h < 1) h = 1;
	WUC_Container *container = flux_vtree_visual(r->vt, node);
	if (!container || w < 1 || h < 1 || !render_reserve(r, node) || !content_ensure(r, node)) return;

	FluxNodeRec *nd = flux_store_find(store, node);
	if (nd && nd->component_type == FLUX_CONTROL_SCROLL) {
		FluxScrollState *sd = ( FluxScrollState * ) nd->component_data;
		float            cw = sd ? sd->content_w : 0.0f;
		float            ch = sd ? sd->content_h : 0.0f;
		float            sx = sd ? sd->scroll_x : 0.0f;
		float            sy = sd ? sd->scroll_y : 0.0f;
		flux_scroll_measure(ctx, node, sd);
		if (sd && (sd->content_w != cw || sd->content_h != ch || sx != nd->prev_scroll_x || sy != nd->prev_scroll_y)) {
			flux_uia_markdirty(store, node, FLUX_UIA_DIRTY_PATTERN);
			nd->prev_scroll_x = sx;
			nd->prev_scroll_y = sy;
		}
		content_scroll_sync(r, store, node, &rect, scale, rc_tmpl->animations_active);
	}
	ContentNode *cn = content_owned(r, node);
	if (cn) cn->seen = r->generation;
}

static bool compose_stack_push(XentNodeId **stack, uint32_t *top, uint32_t *cap, XentNodeId node) {
	if (*top == *cap) {
		uint32_t    ncap = *cap * 2;
		XentNodeId *ns   = ( XentNodeId * ) realloc(*stack, sizeof(**stack) * ncap);
		if (!ns) return false;
		*stack = ns;
		*cap   = ncap;
	}
	(*stack) [(*top)++] = node;
	return true;
}

static bool compose_push_children(XentNodeId **stack, uint32_t *top, uint32_t *cap, XentCtx *ctx, XentNodeId parent) {
	for (XentNodeId child = xent_node_first(ctx, parent); child != XENT_NODE_INVALID;
	  child               = xent_node_next(ctx, child))
		if (!xent_collapsed(ctx, child) && !compose_stack_push(stack, top, cap, child)) return false;
	return true;
}

static void compose_walk(
  FluxComposeRender *r, XentCtx *ctx, FluxStore *store, XentNodeId root, float scale, FluxRenderCtx const *rc_tmpl
) {
	uint32_t    cap   = 64;
	uint32_t    top   = 0;
	XentNodeId *stack = ( XentNodeId * ) malloc(sizeof(*stack) * cap);
	if (!stack) return;
	stack [top++] = root;
	while (top > 0) {
		XentNodeId node = stack [--top];
		compose_render_node(r, ctx, store, node, scale, rc_tmpl);
		if (!compose_push_children(&stack, &top, &cap, ctx, node)) break;
	}
	free(stack);
}

static uint64_t compose_env_hash(int w, int h, float scale, FluxRenderCtx const *rc, FluxColor clear) {
	uint64_t hash = UINT64_C(0xcbf29ce484222325);
	uint32_t vals [6];
	vals [0] = ( uint32_t ) w;
	vals [1] = ( uint32_t ) h;
	memcpy(&vals [2], &scale, sizeof(scale));
	vals [3] = clear.rgba;
	vals [4] = rc->is_dark ? 1u : 0u;
	vals [5] = (rc->theme && rc->theme->contrast.active) ? 1u : 0u;
	for (int i = 0; i < 6; i++) {
		hash ^= vals [i];
		hash *= UINT64_C(0x100000001b3);
	}
	return hash ^ ( uint64_t ) ( uintptr_t ) rc->theme;
}

static void frame_paint(
  FluxComposeRender *r, XentCtx *ctx, XentNodeId root, FluxRenderCtx const *rc_tmpl, float scale, FluxColor clear,
  FluxThemeRipple *ripple
) {
	XentRect rect = {0};
	xent_layout_rect(ctx, root, &rect);
	int w = ( int ) ceilf(rect.w * scale);
	int h = ( int ) ceilf(rect.h * scale);
	if (w < 1 || h < 1 || !frame_ensure(r, w, h)) return;

	flux_engine_collect(r->engine, ctx, root);
	uint64_t env_hash      = compose_env_hash(w, h, scale, rc_tmpl, clear);
	FluxRect dirty_dip     = {0};
	bool     ripple_active = flux_themeripple_active(ripple);
	bool     partial = !ripple_active && flux_engine_dirtyrect(r->engine, env_hash, rect.w, rect.h, false, &dirty_dip);
	if (partial && (dirty_dip.w <= 0.0f || dirty_dip.h <= 0.0f)) {
		flux_engine_finishframe(r->engine, env_hash);
		return;
	}
	RECT req_px = {
	  ( LONG ) floorf(dirty_dip.x * scale), ( LONG ) floorf(dirty_dip.y * scale),
	  ( LONG ) ceilf((dirty_dip.x + dirty_dip.w) * scale), ( LONG ) ceilf((dirty_dip.y + dirty_dip.h) * scale)};
	POINT               offset = {0, 0};
	RECT                used   = {0, 0, w, h};
	ID2D1DeviceContext *dc     = flux_surface_begin(r->frame, partial ? &req_px : NULL, &offset, &used);
	if (!dc) return;
	ID2D1RenderTarget *rt = ( ID2D1RenderTarget * ) dc;

	ID2D1DeviceContext_SetDpi(dc, scale * FLUX_DPI_BASE, scale * FLUX_DPI_BASE);
	D2D1_MATRIX_3X2_F base = {
	  ._11 = 1.0f,
	  ._22 = 1.0f,
	  ._31 = ( float ) (offset.x - used.left) / scale,
	  ._32 = ( float ) (offset.y - used.top) / scale};
	D2D1_RECT_F clip = {
	  ( float ) used.left / scale, ( float ) used.top / scale, ( float ) used.right / scale,
	  ( float ) used.bottom / scale};
	D2D1_COLOR_F bg = {flux_color_rf(clear), flux_color_gf(clear), flux_color_bf(clear), flux_color_af(clear)};
	ID2D1RenderTarget_SetTransform(rt, &base);
	ID2D1RenderTarget_PushAxisAlignedClip(rt, &clip, D2D1_ANTIALIAS_MODE_ALIASED);

	if (!r->frame_brush) {
		D2D1_COLOR_F black = {0, 0, 0, 1};
		ID2D1RenderTarget_CreateSolidColorBrush(rt, &black, NULL, &r->frame_brush);
	}
	bool full_surface = used.left == 0 && used.top == 0 && used.right == w && used.bottom == h;
	if (full_surface || !r->frame_brush) ID2D1RenderTarget_Clear(rt, &bg);
	else {
		ID2D1SolidColorBrush_SetColor(r->frame_brush, &bg);
		ID2D1DeviceContext_SetPrimitiveBlend(dc, D2D1_PRIMITIVE_BLEND_COPY);
		ID2D1RenderTarget_FillRectangle(rt, &clip, ( ID2D1Brush * ) r->frame_brush);
		ID2D1DeviceContext_SetPrimitiveBlend(dc, D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
	}
	FluxRenderCtx rc  = *rc_tmpl;
	rc.d2d            = dc;
	rc.brush          = r->frame_brush;
	FluxRect clip_dip = {clip.left, clip.top, clip.right - clip.left, clip.bottom - clip.top};
	flux_engine_executeclipped(r->engine, &rc, full_surface ? NULL : &clip_dip);
	if (ripple_active
	    && flux_themeripple_paint(ripple, dc, r->frame_brush, rect.w, rect.h, rc.now, rc.animations_enabled)
	    && rc.animations_active)
		*rc.animations_active = true;
	flux_engine_finishframe(r->engine, env_hash);

	ID2D1RenderTarget_PopAxisAlignedClip(rt);
	flux_surface_end(r->frame);
}

void flux_compose_renderframe(
  FluxComposeRender *r, XentCtx *ctx, FluxStore *store, XentNodeId root, FluxRenderCtx const *rc_tmpl, FluxColor clear,
  FluxThemeRipple *ripple
) {
	if (!r || !ctx || !rc_tmpl || root == XENT_NODE_INVALID) return;

	float scale = rc_tmpl->dpi.dpi_x > 0.0f ? rc_tmpl->dpi.dpi_x / FLUX_DPI_BASE : 1.0f;

	flux_visual_treereconcile(r->vt, ctx, store, root, scale);
	r->generation++;
	compose_walk(r, ctx, store, root, scale, rc_tmpl);
	content_sweep(r);
	frame_paint(r, ctx, root, rc_tmpl, scale, clear, ripple);
}
