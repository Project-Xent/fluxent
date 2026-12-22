#include "flux_dl_replay.h"
#include "bridge/flux_internal.h"
#include "render/flux_fluent.h"
#include "render/flux_icon.h"
#include "render/flux_image.h"
#include "render/flux_render_internal.h"
#include "render/flux_resource_intern.h"
#include "render/flux_shape_resource.h"

#include <fluxent/flux_text.h>
#include <controls/state/flux_text_state.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FLUX_XTK_BACKEND_ABI  1u
#define FLUX_XTK_RESOURCE_CAP 64u
#define FLUX_XTK_CLIP_CAP     32u

typedef struct FluxBackendResource {
	XentResourceId id;
	char const    *image_path;
} FluxBackendResource;

typedef enum FluxXtkClipKind
{
	FLUX_XTK_CLIP_RECT    = 0,
	FLUX_XTK_CLIP_ELLIPSE = 1,
	FLUX_XTK_CLIP_ROUNDED = 2,
} FluxXtkClipKind;

typedef struct FluxBackendXtkState {
	FluxBackendCtx       bctx;
	XtkHost             *host;
	FluxRenderCtx const *rc;
	FluxBackendResource  resources [FLUX_XTK_RESOURCE_CAP];
	uint32_t             resource_count;
	D2D1_MATRIX_3X2_F    xform_stack [32];
	uint32_t             xform_depth;
	uint8_t              clip_kind [FLUX_XTK_CLIP_CAP];
	bool                 clip_owned [FLUX_XTK_CLIP_CAP];
	ID2D1Geometry       *clip_geometry [FLUX_XTK_CLIP_CAP];
	uint32_t             clip_depth;
	ID2D1PathGeometry   *cached_path;
	uint32_t             cached_path_idx;
	uint8_t              cached_fill_rule;
	XtkBackend           backend;
} FluxBackendXtkState;

#define FLUX_REPLAY_GRAD_CAP  32
#define FLUX_REPLAY_RRECT_CAP 64

typedef struct ReplayGradEntry {
	uint32_t                  s0_bits;
	uint32_t                  s1_bits;
	XentColor                 c0;
	XentColor                 c1;
	uint64_t                  last_tick;
	ID2D1LinearGradientBrush *brush;
} ReplayGradEntry;

typedef struct ReplayRRectEntry {
	uint32_t                       x_bits;
	uint32_t                       y_bits;
	uint32_t                       w_bits;
	uint32_t                       h_bits;
	uint32_t                       r_bits;
	uint64_t                       last_tick;
	ID2D1RoundedRectangleGeometry *geo;
} ReplayRRectEntry;

static struct {
	ID2D1Factory     *factory;
	ID2D1Device      *grad_device;
	ID2D1StrokeStyle *strokes [3];
	ReplayGradEntry   grads [FLUX_REPLAY_GRAD_CAP];
	ReplayRRectEntry  rrects [FLUX_REPLAY_RRECT_CAP];
	uint64_t          tick;
} g_rcache;

static uint32_t replay_fbits(float v) {
	uint32_t b;
	memcpy(&b, &v, sizeof(b));
	return b;
}

static void rcache_sync_factory(ID2D1Factory *factory) {
	if (g_rcache.factory == factory) return;
	for (int i = 0; i < 3; i++) {
		if (g_rcache.strokes [i]) ID2D1StrokeStyle_Release(g_rcache.strokes [i]);
		g_rcache.strokes [i] = NULL;
	}
	for (int i = 0; i < FLUX_REPLAY_RRECT_CAP; i++) {
		if (g_rcache.rrects [i].geo) ID2D1RoundedRectangleGeometry_Release(g_rcache.rrects [i].geo);
		g_rcache.rrects [i].geo = NULL;
	}
	g_rcache.factory = factory;
}

static void rcache_sync_device(ID2D1DeviceContext *dc) {
	ID2D1Device *dev = NULL;
	if (dc) ID2D1DeviceContext_GetDevice(dc, &dev);
	if (dev) ID2D1Device_Release(dev);
	if (g_rcache.grad_device == dev) return;
	for (int i = 0; i < FLUX_REPLAY_GRAD_CAP; i++) {
		if (g_rcache.grads [i].brush) ID2D1LinearGradientBrush_Release(g_rcache.grads [i].brush);
		g_rcache.grads [i].brush = NULL;
	}
	g_rcache.grad_device = dev;
}

static FluxBackendXtkState *xtk_state(XtkBackend *backend) {
	return backend ? ( FluxBackendXtkState * ) backend->impl : NULL;
}

static FluxColor   xtk_color_to_flux(XentColor c) { return flux_color_rgba(c.r, c.g, c.b, c.a); }

static char const *xtk_resolve_image(FluxBackendXtkState *S, XentResourceId id) {
	if (id == XENT_RESOURCE_INVALID) return NULL;
	for (uint32_t i = 0; i < S->resource_count; ++i)
		if (S->resources [i].id == id) return S->resources [i].image_path;
	return flux_resource_path(id);
}

static FluxRect xent_rect_to_flux(XentRect r) { return (FluxRect) {r.x, r.y, r.w, r.h}; }

static void     xtk_draw_image(FluxBackendXtkState *S, XentDlCmd const *cmd) {
	char const *path = S->rc && S->rc->d2d ? xtk_resolve_image(S, cmd->u.image.image) : NULL;
	if (!path) return;
	flux_image_draw(
	  S->rc->d2d, path, cmd->u.image.frame, xent_rect_to_flux(cmd->u.image.bounds), cmd->u.image.stretch,
	  cmd->u.image.nine
	);
}

static void xtk_draw_text(FluxBackendXtkState *S, XentDl const *list, XentDlCmd const *cmd) {
	if (!S->rc || !S->rc->d2d || !S->rc->text) return;
	char const *text = xent_dl_text(list, cmd->u.text.text_offset, cmd->u.text.text_len);
	if (!text || !text [0]) return;

	FluxRect      bounds = xent_rect_to_flux(cmd->u.text.bounds);
	FluxTextStyle style;
	memset(&style, 0, sizeof(style));
	style.font_size   = cmd->u.text.font_size > 0.0f ? cmd->u.text.font_size : 14.0f;
	style.font_weight = cmd->u.text.font_weight;
	style.text_align  = ( FluxTextAlign ) cmd->u.text.h_align;
	style.vert_align  = ( FluxTextVAlign ) cmd->u.text.v_align;
	style.word_wrap   = (cmd->u.text.flags & XENT_DL_TEXT_WRAP) != 0u;
	style.rtl         = (cmd->u.text.flags & XENT_DL_TEXT_RTL) != 0u;
	style.max_lines   = cmd->u.text.max_lines;
	style.trim        = ( XentTextTrim ) cmd->u.text.trim;
	style.slant       = ( XentFontSlant ) (cmd->u.text.style & 3u);
	style.decorations = ( uint8_t ) ((cmd->u.text.style >> 2) & 3u);
	style.color       = xtk_color_to_flux(cmd->u.text.color);
	if ((cmd->u.text.flags & XENT_DL_TEXT_ICON) && !flux_icon_isglyph(text)) style.font_family = NULL;
	else if (cmd->u.text.font_len > 0u)
		style.font_family = xent_dl_text(list, cmd->u.text.font_offset, cmd->u.text.font_len);
	else if (cmd->u.text.flags & XENT_DL_TEXT_ICON) style.font_family = flux_icon_fontfamily();
	if (cmd->u.text.locale_len > 0u)
		style.locale = xent_dl_text(list, cmd->u.text.locale_offset, cmd->u.text.locale_len);
	else style.locale = S->rc->node_locale;
	if (!(cmd->u.text.flags & XENT_DL_TEXT_FLIP)) {
		flux_text_draw(S->rc->text, FLUX_RT(S->rc), text, &bounds, &style);
		return;
	}
	D2D1_MATRIX_3X2_F t;
	ID2D1RenderTarget_GetTransform(FLUX_RT(S->rc), &t);
	float             cx2     = 2.0f * bounds.x + bounds.w;
	D2D1_MATRIX_3X2_F flipped = {
	  ._11 = -t._11, ._12 = -t._12, ._21 = t._21, ._22 = t._22, ._31 = cx2 * t._11 + t._31, ._32 = cx2 * t._12 + t._32};
	ID2D1RenderTarget_SetTransform(FLUX_RT(S->rc), &flipped);
	flux_text_draw(S->rc->text, FLUX_RT(S->rc), text, &bounds, &style);
	ID2D1RenderTarget_SetTransform(FLUX_RT(S->rc), &t);
}

static bool xtk_fill_triangle(FluxBackendXtkState *S, XentDlCmd const *cmd) {
	ID2D1Factory *factory = NULL;
	ID2D1RenderTarget_GetFactory(FLUX_RT(S->rc), &factory);
	if (!factory) return false;
	ID2D1PathGeometry *geo = NULL;
	ID2D1Factory_CreatePathGeometry(factory, &geo);
	ID2D1Factory_Release(factory);
	if (!geo) return false;

	ID2D1GeometrySink *sink = NULL;
	ID2D1PathGeometry_Open(geo, &sink);
	if (!sink) {
		ID2D1PathGeometry_Release(geo);
		return false;
	}
	ID2D1GeometrySink_BeginFigure(sink, flux_point(cmd->u.tri.x0, cmd->u.tri.y0), D2D1_FIGURE_BEGIN_FILLED);
	ID2D1GeometrySink_AddLine(sink, flux_point(cmd->u.tri.x1, cmd->u.tri.y1));
	ID2D1GeometrySink_AddLine(sink, flux_point(cmd->u.tri.x2, cmd->u.tri.y2));
	ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
	ID2D1GeometrySink_Close(sink);
	ID2D1GeometrySink_Release(sink);

	flux_setbrush(S->rc, xtk_color_to_flux(cmd->u.tri.color));
	ID2D1RenderTarget_FillGeometry(FLUX_RT(S->rc), ( ID2D1Geometry * ) geo, ( ID2D1Brush * ) S->rc->brush, NULL);
	ID2D1PathGeometry_Release(geo);
	return true;
}

static bool             color_eq(XentColor a, XentColor b) { return memcmp(&a, &b, sizeof(a)) == 0; }

static ReplayGradEntry *rcache_find_or_evict_grad(uint32_t s0b, uint32_t s1b, XentColor c0, XentColor c1) {
	int      slot   = 0;
	uint64_t oldest = UINT64_MAX;
	for (int i = 0; i < FLUX_REPLAY_GRAD_CAP; i++) {
		ReplayGradEntry *e = &g_rcache.grads [i];
		if (e->brush && e->s0_bits == s0b && e->s1_bits == s1b && color_eq(e->c0, c0) && color_eq(e->c1, c1)) return e;
		if (!e->brush) {
			slot = i;
			break;
		}
		if (e->last_tick < oldest) {
			oldest = e->last_tick;
			slot   = i;
		}
	}
	if (g_rcache.grads [slot].brush) {
		ID2D1LinearGradientBrush_Release(g_rcache.grads [slot].brush);
		g_rcache.grads [slot].brush = NULL;
	}
	return &g_rcache.grads [slot];
}

static ID2D1LinearGradientBrush *xtk_get_linear_brush(
  FluxRenderCtx const *rc, float x0, float y0, float x1, float y1, float s0, float s1, XentColor c0, XentColor c1
) {
	rcache_sync_device(rc->d2d);
	uint32_t         s0b = replay_fbits(s0);
	uint32_t         s1b = replay_fbits(s1);
	ReplayGradEntry *e   = rcache_find_or_evict_grad(s0b, s1b, c0, c1);
	if (e->brush) {
		e->last_tick = ++g_rcache.tick;
		ID2D1LinearGradientBrush_SetStartPoint(e->brush, flux_point(x0, y0));
		ID2D1LinearGradientBrush_SetEndPoint(e->brush, flux_point(x1, y1));
		return e->brush;
	}
	D2D1_GRADIENT_STOP stops [2];
	stops [0].position                      = s0;
	stops [0].color                         = flux_d2d_color(xtk_color_to_flux(c0));
	stops [1].position                      = s1;
	stops [1].color                         = flux_d2d_color(xtk_color_to_flux(c1));

	ID2D1GradientStopCollection *collection = NULL;
	ID2D1RenderTarget_CreateGradientStopCollection(
	  FLUX_RT(rc), stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &collection
	);
	if (!collection) return NULL;

	D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES gp;
	gp.startPoint                  = flux_point(x0, y0);
	gp.endPoint                    = flux_point(x1, y1);
	D2D1_BRUSH_PROPERTIES     bp   = flux_default_brushprops();
	ID2D1LinearGradientBrush *grad = NULL;
	ID2D1RenderTarget_CreateLinearGradientBrush(FLUX_RT(rc), &gp, &bp, collection, &grad);
	ID2D1GradientStopCollection_Release(collection);
	if (grad) *e = (ReplayGradEntry) {s0b, s1b, c0, c1, ++g_rcache.tick, grad};
	return grad;
}

static bool xtk_stroke_rounded_linear(FluxBackendXtkState *S, XentDlCmd const *cmd) {
	if (cmd->u.linear.stroke_width <= 0.0f) return true;
	ID2D1LinearGradientBrush *grad = xtk_get_linear_brush(
	  S->rc, cmd->u.linear.x0, cmd->u.linear.y0, cmd->u.linear.x1, cmd->u.linear.y1, cmd->u.linear.s0, cmd->u.linear.s1,
	  cmd->u.linear.c0, cmd->u.linear.c1
	);
	if (!grad) return false;
	D2D1_ROUNDED_RECT rr;
	rr.rect.left   = cmd->u.linear.rect.x;
	rr.rect.top    = cmd->u.linear.rect.y;
	rr.rect.right  = cmd->u.linear.rect.x + cmd->u.linear.rect.w;
	rr.rect.bottom = cmd->u.linear.rect.y + cmd->u.linear.rect.h;
	rr.radiusX     = cmd->u.linear.radius;
	rr.radiusY     = cmd->u.linear.radius;
	ID2D1RenderTarget_DrawRoundedRectangle(
	  FLUX_RT(S->rc), &rr, ( ID2D1Brush * ) grad, cmd->u.linear.stroke_width, NULL
	);
	return true;
}

static bool xtk_fill_rect_linear(FluxBackendXtkState *S, XentDlCmd const *cmd) {
	ID2D1LinearGradientBrush *grad = xtk_get_linear_brush(
	  S->rc, cmd->u.linear.x0, cmd->u.linear.y0, cmd->u.linear.x1, cmd->u.linear.y1, cmd->u.linear.s0, cmd->u.linear.s1,
	  cmd->u.linear.c0, cmd->u.linear.c1
	);
	if (!grad) return false;
	D2D1_RECT_F r = {
	  cmd->u.linear.rect.x, cmd->u.linear.rect.y, cmd->u.linear.rect.x + cmd->u.linear.rect.w,
	  cmd->u.linear.rect.y + cmd->u.linear.rect.h};
	ID2D1RenderTarget_FillRectangle(FLUX_RT(S->rc), &r, ( ID2D1Brush * ) grad);
	return true;
}

static D2D1_ELLIPSE d2d_ellipse(XentRect bounds) {
	return (D2D1_ELLIPSE) {
	  {bounds.x + bounds.w * 0.5f, bounds.y + bounds.h * 0.5f},
      bounds.w * 0.5f, bounds.h * 0.5f
    };
}

static D2D1_LAYER_PARAMETERS xtk_layer_parameters(void) {
	D2D1_LAYER_PARAMETERS lp = {0};
	lp.contentBounds         = (D2D1_RECT_F) {-1.0e9f, -1.0e9f, 1.0e9f, 1.0e9f};
	lp.maskAntialiasMode     = D2D1_ANTIALIAS_MODE_PER_PRIMITIVE;
	lp.maskTransform         = (D2D1_MATRIX_3X2_F) {._11 = 1.0f, ._22 = 1.0f};
	lp.opacity               = 1.0f;
	return lp;
}

static D2D1_MATRIX_3X2_F xtk_affine_to_d2d(XentAffine2 const *m) {
	return (D2D1_MATRIX_3X2_F) {
	  ._11 = m->m00, ._12 = m->m10, ._21 = m->m01, ._22 = m->m11, ._31 = m->m02, ._32 = m->m12};
}

static D2D1_MATRIX_3X2_F xtk_mul_affine(D2D1_MATRIX_3X2_F a, D2D1_MATRIX_3X2_F b) {
	D2D1_MATRIX_3X2_F o;
	o._11 = a._11 * b._11 + a._12 * b._21;
	o._12 = a._11 * b._12 + a._12 * b._22;
	o._21 = a._21 * b._11 + a._22 * b._21;
	o._22 = a._21 * b._12 + a._22 * b._22;
	o._31 = a._31 * b._11 + a._32 * b._21 + b._31;
	o._32 = a._31 * b._12 + a._32 * b._22 + b._32;
	return o;
}

static bool xtk_push_clip_rect(FluxBackendXtkState *S, XentRect rect) {
	if (S->clip_depth >= FLUX_XTK_CLIP_CAP) return false;
	D2D1_RECT_F clip = flux_d2d_rect(&(FluxRect) {rect.x, rect.y, rect.w, rect.h});
	ID2D1RenderTarget_PushAxisAlignedClip(FLUX_RT(S->rc), &clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
	S->clip_kind [S->clip_depth]      = ( uint8_t ) FLUX_XTK_CLIP_RECT;
	S->clip_owned [S->clip_depth]     = false;
	S->clip_geometry [S->clip_depth]  = NULL;
	S->clip_depth                    += 1u;
	return true;
}

static bool xtk_push_clip_ellipse(FluxBackendXtkState *S, XentRect bounds) {
	if (S->clip_depth >= FLUX_XTK_CLIP_CAP) return false;
	ID2D1Factory *factory = NULL;
	ID2D1RenderTarget_GetFactory(FLUX_RT(S->rc), &factory);
	if (!factory) return false;
	D2D1_ELLIPSE          e   = d2d_ellipse(bounds);
	ID2D1EllipseGeometry *geo = NULL;
	HRESULT               hr  = ID2D1Factory_CreateEllipseGeometry(factory, &e, &geo);
	ID2D1Factory_Release(factory);
	if (FAILED(hr) || !geo) return false;
	D2D1_LAYER_PARAMETERS lp = xtk_layer_parameters();
	lp.geometricMask         = ( ID2D1Geometry * ) geo;
	ID2D1RenderTarget_PushLayer(FLUX_RT(S->rc), &lp, NULL);
	S->clip_kind [S->clip_depth]      = ( uint8_t ) FLUX_XTK_CLIP_ELLIPSE;
	S->clip_owned [S->clip_depth]     = true;
	S->clip_geometry [S->clip_depth]  = ( ID2D1Geometry * ) geo;
	S->clip_depth                    += 1u;
	return true;
}

static ID2D1RoundedRectangleGeometry *xtk_get_rrect_geo(ID2D1Factory *factory, XentRect rect, float radius) {
	rcache_sync_factory(factory);
	uint32_t xb = replay_fbits(rect.x), yb = replay_fbits(rect.y);
	uint32_t wb = replay_fbits(rect.w), hb = replay_fbits(rect.h), rb = replay_fbits(radius);
	int      slot   = 0;
	uint64_t oldest = UINT64_MAX;
	for (int i = 0; i < FLUX_REPLAY_RRECT_CAP; i++) {
		ReplayRRectEntry *e = &g_rcache.rrects [i];
		if (e->geo && e->x_bits == xb && e->y_bits == yb && e->w_bits == wb && e->h_bits == hb && e->r_bits == rb) {
			e->last_tick = ++g_rcache.tick;
			return e->geo;
		}
		if (!e->geo) {
			slot = i;
			break;
		}
		if (e->last_tick < oldest) {
			oldest = e->last_tick;
			slot   = i;
		}
	}
	if (g_rcache.rrects [slot].geo) {
		ID2D1RoundedRectangleGeometry_Release(g_rcache.rrects [slot].geo);
		g_rcache.rrects [slot].geo = NULL;
	}
	D2D1_ROUNDED_RECT rr = {
	  {rect.x, rect.y, rect.x + rect.w, rect.y + rect.h},
      radius, radius
    };
	ID2D1RoundedRectangleGeometry *geo = NULL;
	if (FAILED(ID2D1Factory_CreateRoundedRectangleGeometry(factory, &rr, &geo)) || !geo) return NULL;
	g_rcache.rrects [slot] = (ReplayRRectEntry) {xb, yb, wb, hb, rb, ++g_rcache.tick, geo};
	return geo;
}

ID2D1Geometry *flux_dl_pushround(ID2D1RenderTarget *target, XentRect rect, float radius) {
	ID2D1Factory *factory = NULL;
	ID2D1RenderTarget_GetFactory(target, &factory);
	if (!factory) return NULL;
	ID2D1RoundedRectangleGeometry *geo = xtk_get_rrect_geo(factory, rect, radius);
	ID2D1Factory_Release(factory);
	if (!geo) return NULL;
	D2D1_LAYER_PARAMETERS lp = xtk_layer_parameters();
	lp.geometricMask         = ( ID2D1Geometry * ) geo;
	ID2D1RenderTarget_PushLayer(target, &lp, NULL);
	return ( ID2D1Geometry * ) geo;
}

static bool xtk_push_clip_rounded(FluxBackendXtkState *S, XentRect rect, float radius) {
	if (S->clip_depth >= FLUX_XTK_CLIP_CAP) return false;
	ID2D1Geometry *geo = flux_dl_pushround(FLUX_RT(S->rc), rect, radius);
	if (!geo) return false;
	S->clip_kind [S->clip_depth]      = ( uint8_t ) FLUX_XTK_CLIP_ROUNDED;
	S->clip_owned [S->clip_depth]     = false;
	S->clip_geometry [S->clip_depth]  = geo;
	S->clip_depth                    += 1u;
	return true;
}

static bool xtk_pop_clip(FluxBackendXtkState *S) {
	if (S->clip_depth == 0u) return false;
	S->clip_depth                    -= 1u;
	uint8_t        kind               = S->clip_kind [S->clip_depth];
	bool           owned              = S->clip_owned [S->clip_depth];
	ID2D1Geometry *geometry           = S->clip_geometry [S->clip_depth];
	S->clip_geometry [S->clip_depth]  = NULL;
	if (kind == FLUX_XTK_CLIP_RECT) ID2D1RenderTarget_PopAxisAlignedClip(FLUX_RT(S->rc));
	else {
		ID2D1RenderTarget_PopLayer(FLUX_RT(S->rc));
		if (owned && geometry) ID2D1Geometry_Release(geometry);
	}
	return true;
}

static bool xtk_push_transform(FluxBackendXtkState *S, XentAffine2 const *m) {
	if (S->xform_depth >= 32u) return false;
	ID2D1RenderTarget_GetTransform(FLUX_RT(S->rc), &S->xform_stack [S->xform_depth++]);
	D2D1_MATRIX_3X2_F current;
	ID2D1RenderTarget_GetTransform(FLUX_RT(S->rc), &current);
	D2D1_MATRIX_3X2_F local    = xtk_affine_to_d2d(m);
	D2D1_MATRIX_3X2_F combined = xtk_mul_affine(local, current);
	ID2D1RenderTarget_SetTransform(FLUX_RT(S->rc), &combined);
	return true;
}

static ID2D1StrokeStyle *xtk_stroke_style_for_cap(ID2D1Factory *factory, XentStrokeCap cap) {
	rcache_sync_factory(factory);
	int idx = (cap == XENT_STROKE_CAP_ROUND) ? 1 : (cap == XENT_STROKE_CAP_SQUARE ? 2 : 0);
	if (g_rcache.strokes [idx]) return g_rcache.strokes [idx];
	D2D1_STROKE_STYLE_PROPERTIES ssp;
	memset(&ssp, 0, sizeof(ssp));
	D2D1_CAP_STYLE cap_style
	  = idx == 1 ? D2D1_CAP_STYLE_ROUND : (idx == 2 ? D2D1_CAP_STYLE_SQUARE : D2D1_CAP_STYLE_FLAT);
	ssp.startCap   = cap_style;
	ssp.endCap     = cap_style;
	ssp.dashCap    = cap_style;
	ssp.lineJoin   = D2D1_LINE_JOIN_ROUND;
	ssp.miterLimit = 1.0f;
	ssp.dashStyle  = D2D1_DASH_STYLE_SOLID;
	ssp.dashOffset = 0.0f;
	ID2D1Factory_CreateStrokeStyle(factory, &ssp, NULL, 0, &g_rcache.strokes [idx]);
	return g_rcache.strokes [idx];
}

static bool xtk_stroke_arc(FluxBackendXtkState *S, XentDlCmd const *cmd) {
	if (cmd->u.arc.stroke_width <= 0.0f || cmd->u.arc.sweep_deg == 0.0f) return true;
	XentRect bounds = cmd->u.arc.bounds;
	float    cx = bounds.x + bounds.w * 0.5f, cy = bounds.y + bounds.h * 0.5f;
	float    rx = bounds.w * 0.5f, ry = bounds.h * 0.5f;
	if (rx <= 0.0f || ry <= 0.0f) return true;
	float         start   = cmd->u.arc.start_deg * (3.14159265f / 180.0f);
	float         sweep   = cmd->u.arc.sweep_deg * (3.14159265f / 180.0f);
	float         end     = start + sweep;
	D2D1_POINT_2F p0      = {cx + rx * cosf(start), cy + ry * sinf(start)};
	D2D1_POINT_2F p1      = {cx + rx * cosf(end), cy + ry * sinf(end)};

	ID2D1Factory *factory = NULL;
	ID2D1RenderTarget_GetFactory(FLUX_RT(S->rc), &factory);
	if (!factory) return false;
	ID2D1PathGeometry *path = NULL;
	if (FAILED(ID2D1Factory_CreatePathGeometry(factory, &path)) || !path) {
		ID2D1Factory_Release(factory);
		return false;
	}
	ID2D1GeometrySink *sink = NULL;
	if (FAILED(ID2D1PathGeometry_Open(path, &sink)) || !sink) {
		ID2D1PathGeometry_Release(path);
		ID2D1Factory_Release(factory);
		return false;
	}
	float                abs_sweep = sweep < 0.0f ? -sweep : sweep;
	D2D1_SWEEP_DIRECTION dir = sweep >= 0.0f ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE;
	D2D1_ARC_SIZE        arc_size = abs_sweep > 3.14159265f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;
	D2D1_ARC_SEGMENT     arc      = {
	  p1, {rx, ry},
       0.0f, dir, arc_size
    };
	ID2D1GeometrySink_BeginFigure(sink, p0, D2D1_FIGURE_BEGIN_HOLLOW);
	ID2D1GeometrySink_AddArc(sink, &arc);
	ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_OPEN);
	ID2D1GeometrySink_Close(sink);
	ID2D1GeometrySink_Release(sink);
	flux_setbrush(S->rc, xtk_color_to_flux(cmd->u.arc.color));
	ID2D1StrokeStyle *stroke_style = xtk_stroke_style_for_cap(factory, cmd->u.arc.cap);
	ID2D1RenderTarget_DrawGeometry(
	  FLUX_RT(S->rc), ( ID2D1Geometry * ) path, ( ID2D1Brush * ) S->rc->brush, cmd->u.arc.stroke_width, stroke_style
	);
	ID2D1PathGeometry_Release(path);
	ID2D1Factory_Release(factory);
	return true;
}

static ID2D1PathGeometry *xtk_open_shape_path(FluxBackendXtkState *S, ID2D1GeometrySink **sink) {
	ID2D1Factory *factory = NULL;
	ID2D1RenderTarget_GetFactory(FLUX_RT(S->rc), &factory);
	if (!factory) return NULL;
	ID2D1PathGeometry *geo = NULL;
	HRESULT            hr  = ID2D1Factory_CreatePathGeometry(factory, &geo);
	ID2D1Factory_Release(factory);
	if (FAILED(hr) || !geo) return NULL;
	if (FAILED(ID2D1PathGeometry_Open(geo, sink)) || !*sink) {
		ID2D1PathGeometry_Release(geo);
		return NULL;
	}
	return geo;
}

static ID2D1PathGeometry *xtk_tab_selected_path(FluxBackendXtkState *S, XentRect bounds) {
	if (bounds.w < 2.0f * FLUX_TAB_SELECTED_CORNER || bounds.h < FLUX_TAB_SELECTED_CORNER + FLUX_TAB_SELECTED_FLARE)
		return NULL;
	ID2D1GeometrySink *sink = NULL;
	ID2D1PathGeometry *geo  = xtk_open_shape_path(S, &sink);
	if (!geo) return NULL;
	float            f = FLUX_TAB_SELECTED_FLARE, c = FLUX_TAB_SELECTED_CORNER;
	float            x0 = bounds.x, x1 = bounds.x + bounds.w, y0 = bounds.y, y1 = bounds.y + bounds.h;
	D2D1_ARC_SEGMENT arc = {
	  {x0, y1 - f},
      {f,  f     },
      0.0f, D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE, D2D1_ARC_SIZE_SMALL
    };
	ID2D1GeometrySink_SetFillMode(sink, D2D1_FILL_MODE_WINDING);
	ID2D1GeometrySink_BeginFigure(sink, flux_point(x0 - f, y1), D2D1_FIGURE_BEGIN_FILLED);
	ID2D1GeometrySink_AddArc(sink, &arc);
	ID2D1GeometrySink_AddLine(sink, flux_point(x0, y0 + c));
	arc = (D2D1_ARC_SEGMENT) {
	  {x0 + c, y0},
      {c,      c },
      0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL
    };
	ID2D1GeometrySink_AddArc(sink, &arc);
	ID2D1GeometrySink_AddLine(sink, flux_point(x1 - c, y0));
	arc = (D2D1_ARC_SEGMENT) {
	  {x1, y0 + c},
      {c,  c     },
      0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL
    };
	ID2D1GeometrySink_AddArc(sink, &arc);
	ID2D1GeometrySink_AddLine(sink, flux_point(x1, y1 - f));
	arc = (D2D1_ARC_SEGMENT) {
	  {x1 + f, y1},
      {f,      f },
      0.0f, D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE, D2D1_ARC_SIZE_SMALL
    };
	ID2D1GeometrySink_AddArc(sink, &arc);
	ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
	ID2D1GeometrySink_Close(sink);
	ID2D1GeometrySink_Release(sink);
	return geo;
}

static void xtk_tab_selected_arc(ID2D1GeometrySink *sink, float x, float y, float dir) {
	ID2D1GeometrySink_BeginFigure(sink, flux_point(x, y), D2D1_FIGURE_BEGIN_FILLED);
	ID2D1GeometrySink_AddBezier(
	  sink, &(D2D1_BEZIER_SEGMENT) {
			  {x,                  y + 1.19469f},
              {x + dir * 0.52376f, y + 2.26706f},
              {x + dir * 1.35418f, y + 3.0f    }
    }
	);
	ID2D1GeometrySink_AddLine(sink, flux_point(x + dir * 4.0f, y + 3.0f));
	ID2D1GeometrySink_AddBezier(
	  sink, &(D2D1_BEZIER_SEGMENT) {
			  {x + dir * 2.34315f, y + 3.0f    },
              {x + dir,            y + 1.65685f},
              {x + dir,            y           }
    }
	);
	ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
}

static ID2D1PathGeometry *xtk_tab_selected_arcs(FluxBackendXtkState *S, XentRect bounds) {
	ID2D1GeometrySink *sink = NULL;
	ID2D1PathGeometry *geo  = xtk_open_shape_path(S, &sink);
	if (!geo) return NULL;
	float y = bounds.y + bounds.h - FLUX_TAB_SELECTED_FLARE;
	xtk_tab_selected_arc(sink, bounds.x, y, -1.0f);
	xtk_tab_selected_arc(sink, bounds.x + bounds.w, y, 1.0f);
	ID2D1GeometrySink_Close(sink);
	ID2D1GeometrySink_Release(sink);
	return geo;
}

static void xtk_down_chevron_outline(ID2D1GeometrySink *sink, float x, float y) {
	ID2D1GeometrySink_SetFillMode(sink, D2D1_FILL_MODE_WINDING);
	ID2D1GeometrySink_BeginFigure(sink, flux_point(x - 3.854f, y - 2.104f), D2D1_FIGURE_BEGIN_FILLED);
	ID2D1GeometrySink_AddBezier(
	  sink, &(D2D1_BEZIER_SEGMENT) {
			  {x - 3.659f, y - 2.299f},
              {x - 3.341f, y - 2.299f},
              {x - 3.146f, y - 2.104f}
    }
	);
	ID2D1GeometrySink_AddLine(sink, flux_point(x, y + 1.043f));
	ID2D1GeometrySink_AddLine(sink, flux_point(x + 3.146f, y - 2.104f));
	ID2D1GeometrySink_AddBezier(
	  sink, &(D2D1_BEZIER_SEGMENT) {
			  {x + 3.341f, y - 2.299f},
              {x + 3.659f, y - 2.299f},
              {x + 3.854f, y - 2.104f}
    }
	);
	ID2D1GeometrySink_AddBezier(
	  sink, &(D2D1_BEZIER_SEGMENT) {
			  {x + 4.049f, y - 1.909f},
              {x + 4.049f, y - 1.591f},
              {x + 3.854f, y - 1.396f}
    }
	);
	ID2D1GeometrySink_AddLine(sink, flux_point(x + 0.354f, y + 2.104f));
	ID2D1GeometrySink_AddBezier(
	  sink, &(D2D1_BEZIER_SEGMENT) {
			  {x + 0.159f, y + 2.299f},
              {x - 0.159f, y + 2.299f},
              {x - 0.354f, y + 2.104f}
    }
	);
	ID2D1GeometrySink_AddLine(sink, flux_point(x - 3.854f, y - 1.396f));
	ID2D1GeometrySink_AddBezier(
	  sink, &(D2D1_BEZIER_SEGMENT) {
			  {x - 4.049f, y - 1.591f},
              {x - 4.049f, y - 1.909f},
              {x - 3.854f, y - 2.104f}
    }
	);
	ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
}

static ID2D1PathGeometry *xtk_down_chevron_path(FluxBackendXtkState *S, XentRect bounds) {
	ID2D1GeometrySink *sink = NULL;
	ID2D1PathGeometry *geo  = xtk_open_shape_path(S, &sink);
	if (!geo) return NULL;
	xtk_down_chevron_outline(sink, bounds.x + bounds.w * 0.5f, bounds.y + bounds.h * 0.5f);
	HRESULT hr = ID2D1GeometrySink_Close(sink);
	ID2D1GeometrySink_Release(sink);
	if (SUCCEEDED(hr)) return geo;
	ID2D1PathGeometry_Release(geo);
	return NULL;
}

static D2D1_CAP_STYLE xtk_d2d_cap(uint8_t c) {
	switch (( XentStrokeCap ) c) {
	case XENT_STROKE_CAP_ROUND    : return D2D1_CAP_STYLE_ROUND;
	case XENT_STROKE_CAP_SQUARE   : return D2D1_CAP_STYLE_SQUARE;
	case XENT_STROKE_CAP_TRIANGLE : return D2D1_CAP_STYLE_TRIANGLE;
	default                       : return D2D1_CAP_STYLE_FLAT;
	}
}

static D2D1_LINE_JOIN xtk_d2d_join(uint8_t j) {
	switch (( XentStrokeJoin ) j) {
	case XENT_STROKE_JOIN_BEVEL : return D2D1_LINE_JOIN_BEVEL;
	case XENT_STROKE_JOIN_ROUND : return D2D1_LINE_JOIN_ROUND;
	default                     : return D2D1_LINE_JOIN_MITER_OR_BEVEL;
	}
}

static ID2D1StrokeStyle *xtk_create_path_stroke(ID2D1Factory *factory, XentDl const *list, XentDlCmd const *cmd) {
	D2D1_STROKE_STYLE_PROPERTIES ssp = {0};
	ssp.startCap                     = xtk_d2d_cap(cmd->u.path.start_cap);
	ssp.endCap                       = xtk_d2d_cap(cmd->u.path.end_cap);
	ssp.dashCap                      = xtk_d2d_cap(cmd->u.path.dash_cap);
	ssp.lineJoin                     = xtk_d2d_join(cmd->u.path.join);
	ssp.miterLimit                   = cmd->u.path.miter_limit >= 1.0f ? cmd->u.path.miter_limit : 1.0f;
	ssp.dashStyle                    = cmd->u.path.ndash > 0u ? D2D1_DASH_STYLE_CUSTOM : D2D1_DASH_STYLE_SOLID;
	ssp.dashOffset                   = cmd->u.path.dash_offset;
	float const *dashes = cmd->u.path.ndash > 0u ? xent_dl_floats(list, cmd->u.path.dash_off, cmd->u.path.ndash) : NULL;
	if (cmd->u.path.ndash > 0u && !dashes) return NULL;
	ID2D1StrokeStyle *ss = NULL;
	if (FAILED(ID2D1Factory_CreateStrokeStyle(factory, &ssp, dashes, cmd->u.path.ndash, &ss))) return NULL;
	return ss;
}

static bool add_path_arc(ID2D1GeometrySink *sink, float const *f, D2D1_POINT_2F *cur) {
	float rx = fabsf(f [0]), ry = fabsf(f [1]);
	*cur = (D2D1_POINT_2F) {f [5], f [6]};
	if (rx == 0.0f || ry == 0.0f) {
		ID2D1GeometrySink_AddLine(sink, *cur);
		return true;
	}
	D2D1_ARC_SEGMENT arc = {
	  .point          = *cur,
	  .size           = {rx, ry},
	  .rotationAngle  = f [2],
	  .sweepDirection = f [4] != 0.0f ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
	  .arcSize        = f [3] != 0.0f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL,
	};
	ID2D1GeometrySink_AddArc(sink, &arc);
	return true;
}

static bool add_path_curve(ID2D1GeometrySink *sink, uint8_t verb, float const *f, D2D1_POINT_2F *cur) {
	if (verb == XENT_PATH_QUAD) {
		D2D1_POINT_2F p1 = {cur->x + (2.0f / 3.0f) * (f [0] - cur->x), cur->y + (2.0f / 3.0f) * (f [1] - cur->y)};
		D2D1_POINT_2F p2 = {f [2] + (2.0f / 3.0f) * (f [0] - f [2]), f [3] + (2.0f / 3.0f) * (f [1] - f [3])};
		*cur             = (D2D1_POINT_2F) {f [2], f [3]};
		ID2D1GeometrySink_AddBezier(sink, &(D2D1_BEZIER_SEGMENT) {p1, p2, *cur});
		return true;
	}
	*cur                    = (D2D1_POINT_2F) {f [4], f [5]};
	D2D1_BEZIER_SEGMENT bez = {
	  {f [0], f [1]},
      {f [2], f [3]},
      *cur
    };
	ID2D1GeometrySink_AddBezier(sink, &bez);
	return true;
}

static bool add_path_verb(
  ID2D1GeometrySink *sink, uint8_t verb, float const *f, bool *in_fig, D2D1_POINT_2F *cur, D2D1_POINT_2F *fig_start
) {
	if (verb == XENT_PATH_MOVE) {
		if (*in_fig) ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_OPEN);
		*cur       = (D2D1_POINT_2F) {f [0], f [1]};
		*fig_start = *cur;
		*in_fig    = true;
		ID2D1GeometrySink_BeginFigure(sink, *cur, D2D1_FIGURE_BEGIN_FILLED);
		return true;
	}
	if (verb == XENT_PATH_CLOSE) {
		if (*in_fig) {
			ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
			*in_fig = false;
			*cur    = *fig_start;
		}
		return true;
	}
	if (!*in_fig) return false;
	if (verb == XENT_PATH_LINE) {
		*cur = (D2D1_POINT_2F) {f [0], f [1]};
		ID2D1GeometrySink_AddLine(sink, *cur);
		return true;
	}
	if (verb == XENT_PATH_QUAD || verb == XENT_PATH_CUBIC) return add_path_curve(sink, verb, f, cur);
	return verb == XENT_PATH_ARC && add_path_arc(sink, f, cur);
}

static bool fill_path_sink(
  ID2D1GeometrySink *sink, uint8_t const *verbs, uint32_t nverb, float const *floats, uint32_t nfloat, uint8_t fill_rule
) {
	static uint8_t const kFloats [] = {0, 2, 2, 4, 6, 7, 0};
	ID2D1GeometrySink_SetFillMode(
	  sink, fill_rule == XENT_FILL_NONZERO ? D2D1_FILL_MODE_WINDING : D2D1_FILL_MODE_ALTERNATE
	);
	bool          in_fig = false;
	D2D1_POINT_2F cur = {0.0f, 0.0f}, fig_start = {0.0f, 0.0f};
	uint32_t      foff = 0u;
	for (uint32_t i = 0u; i < nverb; i++) {
		uint8_t  v  = verbs [i];
		uint32_t nf = v <= XENT_PATH_CLOSE ? kFloats [v] : 0u;
		if (nf > nfloat - foff || !add_path_verb(sink, v, floats + foff, &in_fig, &cur, &fig_start)) return false;
		foff += nf;
	}
	if (in_fig) ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_OPEN);
	return true;
}

static ID2D1PathGeometry *
get_path_geometry(FluxBackendXtkState *S, XentDl const *list, uint32_t path_idx, uint8_t fill_rule) {
	if (S->cached_path && S->cached_path_idx == path_idx && S->cached_fill_rule == fill_rule) return S->cached_path;
	if (S->cached_path) {
		ID2D1PathGeometry_Release(S->cached_path);
		S->cached_path = NULL;
	}
	uint8_t const *verbs  = NULL;
	float const   *floats = NULL;
	uint32_t       nverb = 0u, nfloat = 0u;
	if (!xent_dl_pathdata(list, path_idx, &verbs, &nverb, &floats, &nfloat)) return NULL;
	ID2D1GeometrySink *sink = NULL;
	ID2D1PathGeometry *geo  = xtk_open_shape_path(S, &sink);
	if (!geo) return NULL;
	bool    ok = fill_path_sink(sink, verbs, nverb, floats, nfloat, fill_rule);
	HRESULT hr = ok ? ID2D1GeometrySink_Close(sink) : E_FAIL;
	ID2D1GeometrySink_Release(sink);
	if (FAILED(hr)) {
		ID2D1PathGeometry_Release(geo);
		return NULL;
	}
	S->cached_path      = geo;
	S->cached_path_idx  = path_idx;
	S->cached_fill_rule = fill_rule;
	return geo;
}

static ID2D1Brush *xtk_path_brush(FluxBackendXtkState *S, XentDl const *list, XentDlCmd const *cmd, bool is_grad) {
	if (!is_grad) {
		flux_setbrush(S->rc, xtk_color_to_flux(cmd->u.path.color));
		return ( ID2D1Brush * ) S->rc->brush;
	}
	float const *gv = xent_dl_floats(list, cmd->u.path.grad_off, 6u);
	if (!gv) return NULL;
	return ( ID2D1Brush * ) xtk_get_linear_brush(
	  S->rc, gv [0], gv [1], gv [2], gv [3], gv [4], gv [5], cmd->u.path.color, cmd->u.path.color2
	);
}

static bool xtk_replay_path(FluxBackendXtkState *S, XentDl const *list, XentDlCmd const *cmd) {
	bool is_fill = cmd->op == XENT_DL_FILLPATH || cmd->op == XENT_DL_FILLPATH_GRAD;
	bool is_grad = cmd->op == XENT_DL_FILLPATH_GRAD || cmd->op == XENT_DL_STROKEPATH_GRAD;
	if (!is_fill && cmd->u.path.stroke_width <= 0.0f) return true;
	ID2D1PathGeometry *geo = get_path_geometry(S, list, cmd->u.path.path_idx, cmd->u.path.fill_rule);
	if (!geo) return false;
	ID2D1Brush *brush = xtk_path_brush(S, list, cmd, is_grad);
	if (!brush) return false;
	if (is_fill) {
		ID2D1RenderTarget_FillGeometry(FLUX_RT(S->rc), ( ID2D1Geometry * ) geo, brush, NULL);
		return true;
	}
	ID2D1Factory *factory = NULL;
	ID2D1RenderTarget_GetFactory(FLUX_RT(S->rc), &factory);
	if (!factory) return false;
	ID2D1StrokeStyle *ss = xtk_create_path_stroke(factory, list, cmd);
	ID2D1Factory_Release(factory);
	if (!ss) return false;
	ID2D1RenderTarget_DrawGeometry(FLUX_RT(S->rc), ( ID2D1Geometry * ) geo, brush, cmd->u.path.stroke_width, ss);
	ID2D1StrokeStyle_Release(ss);
	return true;
}

static bool xtk_replay_rrect_xy(FluxBackendXtkState *S, XentDlCmd const *cmd, bool stroke) {
	if (stroke && cmd->u.geom.stroke_width <= 0.0f) return true;
	flux_setbrush(S->rc, xtk_color_to_flux(cmd->u.geom.color));
	D2D1_ROUNDED_RECT rr = {
	  .rect    = {cmd->u.geom.rect.x, cmd->u.geom.rect.y, cmd->u.geom.rect.x + cmd->u.geom.rect.w,
	              cmd->u.geom.rect.y + cmd->u.geom.rect.h},
	  .radiusX = cmd->u.geom.radius,
	  .radiusY = cmd->u.geom.radius_y,
	};
	if (stroke)
		ID2D1RenderTarget_DrawRoundedRectangle(
		  FLUX_RT(S->rc), &rr, ( ID2D1Brush * ) S->rc->brush, cmd->u.geom.stroke_width, NULL
		);
	else ID2D1RenderTarget_FillRoundedRectangle(FLUX_RT(S->rc), &rr, ( ID2D1Brush * ) S->rc->brush);
	return true;
}

static bool xtk_fill_shape(FluxBackendXtkState *S, XentDlCmd const *cmd) {
	ID2D1PathGeometry *geo;
	switch (cmd->u.shape.shape) {
	case FLUX_SHAPE_TAB_SELECTED_FRAME : geo = xtk_tab_selected_path(S, cmd->u.shape.bounds); break;
	case FLUX_SHAPE_TAB_SELECTED_ARCS  : geo = xtk_tab_selected_arcs(S, cmd->u.shape.bounds); break;
	case FLUX_SHAPE_DOWN_CHEVRON       : geo = xtk_down_chevron_path(S, cmd->u.shape.bounds); break;
	default                            : return true;
	}
	if (!geo) return false;
	flux_setbrush(S->rc, xtk_color_to_flux(cmd->u.shape.color));
	ID2D1RenderTarget_FillGeometry(FLUX_RT(S->rc), ( ID2D1Geometry * ) geo, ( ID2D1Brush * ) S->rc->brush, NULL);
	ID2D1PathGeometry_Release(geo);
	return true;
}

static bool replay_rect_xy_or_grad(FluxBackendXtkState *S, XentDlCmd const *cmd, bool *handled) {
	*handled = true;
	switch (cmd->op) {
	case XENT_DL_FILLRRECT_XY     : return xtk_replay_rrect_xy(S, cmd, false);
	case XENT_DL_STROKERRECT_XY   : return xtk_replay_rrect_xy(S, cmd, true);
	case XENT_DL_FILLRECT_GRAD    : return xtk_fill_rect_linear(S, cmd);
	case XENT_DL_STROKERRECT_GRAD : return xtk_stroke_rounded_linear(S, cmd);
	default                       : *handled = false; return true;
	}
}

static bool replay_rect_cmd(FluxBackendXtkState *S, XentDlCmd const *cmd, bool *handled) {
	*handled   = true;
	FluxRect r = {cmd->u.geom.rect.x, cmd->u.geom.rect.y, cmd->u.geom.rect.w, cmd->u.geom.rect.h};
	switch (cmd->op) {
	case XENT_DL_FILLRECT : flux_fill_rect(S->rc, &r, xtk_color_to_flux(cmd->u.geom.color)); return true;
	case XENT_DL_STROKERECT :
		if (cmd->u.geom.stroke_width <= 0.0f) return true;
		flux_setbrush(S->rc, xtk_color_to_flux(cmd->u.geom.color));
		D2D1_RECT_F dr = flux_d2d_rect(&r);
		ID2D1RenderTarget_DrawRectangle(
		  FLUX_RT(S->rc), &dr, ( ID2D1Brush * ) S->rc->brush, cmd->u.geom.stroke_width, NULL
		);
		return true;
	case XENT_DL_FILLRRECT :
		flux_fill_roundedrect(S->rc, &r, cmd->u.geom.radius, xtk_color_to_flux(cmd->u.geom.color));
		return true;
	case XENT_DL_STROKERRECT :
		if (cmd->u.geom.stroke_width <= 0.0f) return true;
		flux_draw_roundedrect(
		  S->rc, &r, cmd->u.geom.radius, xtk_color_to_flux(cmd->u.geom.color), cmd->u.geom.stroke_width
		);
		return true;
	default : return replay_rect_xy_or_grad(S, cmd, handled);
	}
}

static bool replay_state_cmd(FluxBackendXtkState *S, XentDlCmd const *cmd, bool *handled) {
	*handled = true;
	switch (cmd->op) {
	case XENT_DL_PUSHCLIP_RECT    : return xtk_push_clip_rect(S, cmd->u.geom.rect);
	case XENT_DL_PUSHCLIP_ELLIPSE : return xtk_push_clip_ellipse(S, cmd->u.ellipse.bounds);
	case XENT_DL_PUSHCLIP_RRECT   : return xtk_push_clip_rounded(S, cmd->u.geom.rect, cmd->u.geom.radius);
	case XENT_DL_POPCLIP          : return xtk_pop_clip(S);
	case XENT_DL_PUSHTRANSFORM    : return xtk_push_transform(S, &cmd->u.transform.m);
	case XENT_DL_POPTRANSFORM :
		if (S->xform_depth == 0u) return false;
		ID2D1RenderTarget_SetTransform(FLUX_RT(S->rc), &S->xform_stack [--S->xform_depth]);
		return true;
	default : *handled = false; return true;
	}
}

static bool replay_ellipse_cmd(FluxBackendXtkState *S, XentDlCmd const *cmd, bool stroke) {
	if (stroke && cmd->u.ellipse.stroke_width <= 0.0f) return true;
	D2D1_ELLIPSE    e    = d2d_ellipse(cmd->u.ellipse.bounds);
	FluxEllipseSpec spec = {e.point.x, e.point.y, e.radiusX, e.radiusY};
	FluxColor       col  = xtk_color_to_flux(cmd->u.ellipse.color);
	if (stroke) flux_stroke_ellipse(S->rc, &spec, col, cmd->u.ellipse.stroke_width);
	else flux_fill_ellipse(S->rc, &spec, col);
	return true;
}

static bool replay_vector_cmd(FluxBackendXtkState *S, XentDl const *list, XentDlCmd const *cmd) {
	if (cmd->op >= XENT_DL_FILLPATH && cmd->op <= XENT_DL_STROKEPATH_GRAD) return xtk_replay_path(S, list, cmd);
	switch (cmd->op) {
	case XENT_DL_FILLELLIPSE   : return replay_ellipse_cmd(S, cmd, false);
	case XENT_DL_STROKEELLIPSE : return replay_ellipse_cmd(S, cmd, true);
	case XENT_DL_STROKEARC     : return xtk_stroke_arc(S, cmd);
	case XENT_DL_STROKELINE :
		if (cmd->u.line.stroke_width <= 0.0f) return true;
		flux_draw_line(
		  S->rc, &(FluxLineSpec) {cmd->u.line.x0, cmd->u.line.y0, cmd->u.line.x1, cmd->u.line.y1},
		  xtk_color_to_flux(cmd->u.line.color), cmd->u.line.stroke_width
		);
		return true;
	case XENT_DL_FILLSHAPE : return xtk_fill_shape(S, cmd);
	case XENT_DL_FILLTRI   : return xtk_fill_triangle(S, cmd);
	default                : return true;
	}
}

static bool replay_cmd(FluxBackendXtkState *S, XentDl const *list, XentDlCmd const *cmd) {
	if (!S->rc || !S->rc->d2d || !S->rc->brush) return false;
	bool handled = false;
	bool ok      = replay_rect_cmd(S, cmd, &handled);
	if (handled) return ok;
	ok = replay_state_cmd(S, cmd, &handled);
	if (handled) return ok;
	if (cmd->op == XENT_DL_PUSHOPACITY) {
		D2D1_LAYER_PARAMETERS lp = xtk_layer_parameters();
		lp.opacity               = cmd->u.opacity.opacity;
		ID2D1RenderTarget_PushLayer(FLUX_RT(S->rc), &lp, NULL);
		return true;
	}
	if (cmd->op == XENT_DL_POPOPACITY) {
		ID2D1RenderTarget_PopLayer(FLUX_RT(S->rc));
		return true;
	}
	if (cmd->op == XENT_DL_DRAWTEXT) {
		xtk_draw_text(S, list, cmd);
		return true;
	}
	if (cmd->op == XENT_DL_DRAWIMG) {
		xtk_draw_image(S, cmd);
		return true;
	}
	return replay_vector_cmd(S, list, cmd);
}

static bool replay_state(FluxBackendXtkState *S, XentDl const *list) {
	if (!S || !S->rc || !S->rc->d2d || !S->rc->brush || !list) return false;
	S->xform_depth      = 0u;
	S->clip_depth       = 0u;
	S->cached_path      = NULL;
	S->cached_path_idx  = 0u;
	S->cached_fill_rule = 0u;

	uint32_t count      = xent_dl_ncmd(list);
	bool     ok         = true;
	for (uint32_t i = 0; i < count; ++i) {
		XentDlCmd const *cmd = xent_dl_cmd(list, i);
		if (cmd && !replay_cmd(S, list, cmd)) ok = false;
	}
	if (S->cached_path) {
		ID2D1PathGeometry_Release(S->cached_path);
		S->cached_path = NULL;
	}
	while (S->clip_depth > 0u) {
		( void ) xtk_pop_clip(S);
		ok = false;
	}
	while (S->xform_depth > 0u) {
		ID2D1RenderTarget_SetTransform(FLUX_RT(S->rc), &S->xform_stack [--S->xform_depth]);
		ok = false;
	}
	return ok;
}

static bool xtk_replay_display_list(XtkBackend *backend, XentDl const *list) {
	return replay_state(xtk_state(backend), list);
}

bool flux_xtk_replayrc(FluxRenderCtx const *rc, XentDl const *list) {
	FluxBackendXtkState S;
	memset(&S, 0, sizeof(S));
	S.rc = rc;
	return replay_state(&S, list);
}

static void const *xtk_query_capability(XtkBackend *backend, XtkCapabilityId id) {
	( void ) backend;
	( void ) id;
	return NULL;
}

static XtkHost *xtk_backend_host(XtkBackend *backend) {
	FluxBackendXtkState *S = xtk_state(backend);
	return S ? S->host : NULL;
}

static XtkBackendVtable const flux_xtk_backend_vtable = {
  .abi_version         = FLUX_XTK_BACKEND_ABI,
  .replay_display_list = xtk_replay_display_list,
  .query_capability    = xtk_query_capability,
  .host                = xtk_backend_host,
};

XtkBackend *flux_xtk_backendcreate(FluxBackendCtx *bctx, XtkHost *host) {
	if (!bctx || !host) return NULL;
	FluxBackendXtkState *S = ( FluxBackendXtkState * ) calloc(1, sizeof(*S));
	if (!S) return NULL;
	S->bctx         = *bctx;
	S->host         = host;
	S->backend.vt   = &flux_xtk_backend_vtable;
	S->backend.impl = S;
	return &S->backend;
}

FluxBackendCtx *flux_xtk_backendctx(XtkBackend *backend) {
	FluxBackendXtkState *S = xtk_state(backend);
	return S ? &S->bctx : NULL;
}

void flux_xtk_backenddestroy(XtkBackend *backend) {
	FluxBackendXtkState *S = xtk_state(backend);
	free(S);
}

void flux_xtk_setrc(XtkBackend *backend, FluxRenderCtx const *rc) {
	FluxBackendXtkState *S = xtk_state(backend);
	if (S) S->rc = rc;
}
