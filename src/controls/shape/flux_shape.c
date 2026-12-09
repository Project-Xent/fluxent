#include "controls/shape/flux_shape_internal.h"
#include "host/flux_host_internal.h"
#include "render/flux_render_snap.h"
#include "runtime/flux_str.h"
#include "store/flux_node_rec.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct ShapeStretchXform {
	float ox, oy;
	float sx, sy;
	float dx, dy;
} ShapeStretchXform;

static bool      shape_has_fill(FluxShapeState const *d) { return d->fill.a > 0u || d->has_fill_grad; }

static bool      shape_has_stroke(FluxShapeState const *d) { return d->stroke.a > 0u || d->has_stroke_grad; }

static float     shape_stroke_w(FluxShapeState const *d) { return shape_has_stroke(d) ? fabsf(d->stroke_width) : 0.0f; }

static XentColor shape_color(XtkColor c) {
	return xent_color_rgba(
	  ( uint8_t ) ((c.rgba >> 24) & 0xffu), ( uint8_t ) ((c.rgba >> 16) & 0xffu), ( uint8_t ) ((c.rgba >> 8) & 0xffu),
	  ( uint8_t ) (c.rgba & 0xffu)
	);
}

static void bbox_point(float *minx, float *miny, float *maxx, float *maxy, float x, float y) {
	if (x < *minx) *minx = x;
	if (y < *miny) *miny = y;
	if (x > *maxx) *maxx = x;
	if (y > *maxy) *maxy = y;
}

static void bbox_path_cmd(FluxPathCmd const *c, float *minx, float *miny, float *maxx, float *maxy) {
	if (c->verb == XENT_PATH_MOVE || c->verb == XENT_PATH_LINE) bbox_point(minx, miny, maxx, maxy, c->f [0], c->f [1]);
	else if (c->verb == XENT_PATH_QUAD) {
		bbox_point(minx, miny, maxx, maxy, c->f [0], c->f [1]);
		bbox_point(minx, miny, maxx, maxy, c->f [2], c->f [3]);
	}
	else if (c->verb == XENT_PATH_CUBIC) {
		bbox_point(minx, miny, maxx, maxy, c->f [0], c->f [1]);
		bbox_point(minx, miny, maxx, maxy, c->f [2], c->f [3]);
		bbox_point(minx, miny, maxx, maxy, c->f [4], c->f [5]);
	}
	else if (c->verb == XENT_PATH_ARC) { bbox_point(minx, miny, maxx, maxy, c->f [5], c->f [6]); }
}

static bool bbox_shape_items(FluxShapeState const *d, float *minx, float *miny, float *maxx, float *maxy) {
	if (d->type == FLUX_CONTROL_LINE) {
		bbox_point(minx, miny, maxx, maxy, d->x1, d->y1);
		bbox_point(minx, miny, maxx, maxy, d->x2, d->y2);
		return true;
	}
	if (d->type == FLUX_CONTROL_POLYLINE || d->type == FLUX_CONTROL_POLYGON) {
		if (d->npoint == 0u) return false;
		for (uint32_t i = 0u; i < d->npoint; i++) bbox_point(minx, miny, maxx, maxy, d->points [i].x, d->points [i].y);
		return true;
	}
	if (d->type != FLUX_CONTROL_PATH || d->parsed.ncmd == 0u) return false;
	for (uint32_t i = 0u; i < d->parsed.ncmd; i++) bbox_path_cmd(&d->parsed.cmds [i], minx, miny, maxx, maxy);
	return true;
}

static bool shape_natural_bounds(FluxShapeState const *d, XentRect *out) {
	float minx = FLT_MAX, miny = FLT_MAX, maxx = -FLT_MAX, maxy = -FLT_MAX;
	if (!bbox_shape_items(d, &minx, &miny, &maxx, &maxy)) return false;
	if (minx > maxx || miny > maxy) return false;
	*out = (XentRect) {minx, miny, maxx - minx, maxy - miny};
	return true;
}

static void shape_scale_pair(
  XtkStretch mode, float nat_w, float nat_h, float bw, float bh, bool bx, bool by, float *sx, float *sy
) {
	*sx = (bx && nat_w > 1e-6f) ? bw / nat_w : 1.0f;
	*sy = (by && nat_h > 1e-6f) ? bh / nat_h : 1.0f;
	if (mode == XTK_STRETCH_FILL) return;
	if (bx && by) {
		float s = mode == XTK_STRETCH_UNIFORM ? fminf(*sx, *sy) : fmaxf(*sx, *sy);
		*sx = *sy = s;
		return;
	}
	if (bx) *sy = *sx;
	else if (by) *sx = *sy;
}

static bool shape_measure(void *userdata, XentExtMeasureReq const *rq, XentSize *out) {
	FluxShapeState const *d  = ( FluxShapeState const * ) userdata;
	float                 sw = shape_stroke_w(d);
	bool                  bx = rq->width_mode != XENT_MEASURE_UNDEFINED && isfinite(rq->available_w);
	bool                  by = rq->height_mode != XENT_MEASURE_UNDEFINED && isfinite(rq->available_h);
	if (d->type == FLUX_CONTROL_RECTANGLE || d->type == FLUX_CONTROL_ELLIPSE) {
		if (d->stretch == XTK_STRETCH_UNIFORM_TO_FILL && bx && by) {
			float m = fmaxf(rq->available_w, rq->available_h);
			*out    = (XentSize) {m, m};
		}
		else { *out = (XentSize) {0.0f, 0.0f}; }
		return true;
	}
	XentRect nat = {0};
	if (!shape_natural_bounds(d, &nat)) {
		*out = (XentSize) {0.0f, 0.0f};
		return true;
	}
	if (d->stretch == XTK_STRETCH_NONE) {
		*out = (XentSize) {fmaxf(0.0f, nat.x + nat.w + sw * 0.5f), fmaxf(0.0f, nat.y + nat.h + sw * 0.5f)};
		return true;
	}
	float bw = bx ? fmaxf(0.0f, rq->available_w - sw) : nat.w;
	float bh = by ? fmaxf(0.0f, rq->available_h - sw) : nat.h;
	float sx = 1.0f, sy = 1.0f;
	shape_scale_pair(d->stretch, nat.w, nat.h, bw, bh, bx, by, &sx, &sy);
	*out = (XentSize) {nat.w * sx + sw, nat.h * sy + sw};
	return true;
}

static void shape_destroy(void *component_data) {
	FluxShapeState *d = ( FluxShapeState * ) component_data;
	if (!d) return;
	free(d->dashes);
	free(d->points);
	flux_str_free(d->path_str);
	flux_path_free(&d->parsed);
	free(d);
}

static bool
shape_shell(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlType type, XtkStretch default_stretch) {
	FluxNodeRec *nd = flux_store_ensure(store, node);
	if (!nd) return false;
	FluxShapeState *d = ( FluxShapeState * ) calloc(1, sizeof(*d));
	if (!d) return false;
	d->type                    = type;
	d->stroke_width            = 1.0f;
	d->miter_limit             = 10.0f;
	d->stretch                 = default_stretch;
	nd->component_data         = d;
	nd->destroy_component_data = shape_destroy;
	xent_node_setmeasure(ctx, node, shape_measure, d);
	return true;
}

bool flux_shape_shellrect(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env) {
	( void ) env;
	return shape_shell(ctx, store, node, FLUX_CONTROL_RECTANGLE, XTK_STRETCH_FILL);
}

bool flux_shape_shellellipse(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env) {
	( void ) env;
	return shape_shell(ctx, store, node, FLUX_CONTROL_ELLIPSE, XTK_STRETCH_FILL);
}

bool flux_shape_shellline(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env) {
	( void ) env;
	return shape_shell(ctx, store, node, FLUX_CONTROL_LINE, XTK_STRETCH_NONE);
}

bool flux_shape_shellpolyline(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env) {
	( void ) env;
	return shape_shell(ctx, store, node, FLUX_CONTROL_POLYLINE, XTK_STRETCH_NONE);
}

bool flux_shape_shellpolygon(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env) {
	( void ) env;
	return shape_shell(ctx, store, node, FLUX_CONTROL_POLYGON, XTK_STRETCH_NONE);
}

bool flux_shape_shellpath(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxControlEnv const *env) {
	( void ) env;
	return shape_shell(ctx, store, node, FLUX_CONTROL_PATH, XTK_STRETCH_NONE);
}

void flux_shape_retarget(XentCtx *ctx, FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (nd && nd->component_data) xent_node_setmeasure(ctx, node, shape_measure, nd->component_data);
}

void flux_snap_shape(FluxSnapCtx const *ctx) {
	FluxShapeState const *d = ( FluxShapeState const * ) ctx->data;
	ctx->snap->u.shape.data = d;
	ctx->snap->u.shape.rev  = d ? d->rev : 0u;
}

static XentLinearGrad resolve_grad(XentLinearGrad g, XentRect box) {
	g.x0 = box.x + g.x0 * box.w;
	g.y0 = box.y + g.y0 * box.h;
	g.x1 = box.x + g.x1 * box.w;
	g.y1 = box.y + g.y1 * box.h;
	return g;
}

static XentStrokeStyle shape_stroke_style(FluxShapeState const *d, float sw) {
	return (XentStrokeStyle) {
	  .width       = sw,
	  .miter_limit = d->miter_limit >= 1.0f ? d->miter_limit : 1.0f,
	  .dash_offset = d->dash_offset,
	  .start_cap   = ( XentStrokeCap ) d->start_cap,
	  .end_cap     = ( XentStrokeCap ) d->end_cap,
	  .dash_cap    = ( XentStrokeCap ) d->dash_cap,
	  .join        = ( XentStrokeJoin ) d->line_join,
	  .dashes      = d->dashes,
	  .ndash       = d->ndash,
	};
}

static void record_path_paint(
  XentDlBuilder *b, uint32_t path_idx, FluxShapeState const *d, XentFillRule rule, XentRect grad_box, float sw
) {
	if (shape_has_fill(d) && d->type != FLUX_CONTROL_LINE) {
		if (d->has_fill_grad) {
			XentLinearGrad g = resolve_grad(d->fill_grad, grad_box);
			xent_dl_fillpathgrad(b, path_idx, rule, &g);
		}
		else { xent_dl_fillpath(b, path_idx, rule, d->fill); }
	}
	if (sw <= 0.0f || !shape_has_stroke(d)) return;
	XentStrokeStyle ss = shape_stroke_style(d, sw);
	if (d->has_stroke_grad) {
		XentLinearGrad g = resolve_grad(d->stroke_grad, grad_box);
		xent_dl_strokepathgrad(b, path_idx, &ss, &g);
	}
	else { xent_dl_strokepath(b, path_idx, &ss, d->stroke); }
}

static bool has_custom_stroke(FluxShapeState const *d) {
	return d->ndash > 0u
	    || d->start_cap != XTK_CAP_FLAT
	    || d->end_cap != XTK_CAP_FLAT
	    || d->line_join != XTK_JOIN_MITER
	    || d->miter_limit != 10.0f;
}

static void add_roundrect_path(XentDlBuilder *b, XentRect r, float rx, float ry) {
	float k  = 0.5522847498f;
	rx       = fminf(fabsf(rx), r.w * 0.5f);
	ry       = fminf(fabsf(ry), r.h * 0.5f);
	float x0 = r.x, y0 = r.y, x1 = r.x + r.w, y1 = r.y + r.h;
	xent_dl_pathmove(b, x0 + rx, y0);
	xent_dl_pathline(b, x1 - rx, y0);
	if (rx > 0.0f || ry > 0.0f) xent_dl_pathcubic(b, x1 - rx * (1.0f - k), y0, x1, y0 + ry * (1.0f - k), x1, y0 + ry);
	xent_dl_pathline(b, x1, y1 - ry);
	if (rx > 0.0f || ry > 0.0f) xent_dl_pathcubic(b, x1, y1 - ry * (1.0f - k), x1 - rx * (1.0f - k), y1, x1 - rx, y1);
	xent_dl_pathline(b, x0 + rx, y1);
	if (rx > 0.0f || ry > 0.0f) xent_dl_pathcubic(b, x0 + rx * (1.0f - k), y1, x0, y1 - ry * (1.0f - k), x0, y1 - ry);
	xent_dl_pathline(b, x0, y0 + ry);
	if (rx > 0.0f || ry > 0.0f) xent_dl_pathcubic(b, x0, y0 + ry * (1.0f - k), x0 + rx * (1.0f - k), y0, x0 + rx, y0);
	xent_dl_pathclose(b);
}

static void add_ellipse_path(XentDlBuilder *b, XentRect r) {
	float k  = 0.5522847498f;
	float rx = r.w * 0.5f, ry = r.h * 0.5f;
	float cx = r.x + rx, cy = r.y + ry;
	xent_dl_pathmove(b, cx, cy - ry);
	xent_dl_pathcubic(b, cx + rx * k, cy - ry, cx + rx, cy - ry * k, cx + rx, cy);
	xent_dl_pathcubic(b, cx + rx, cy + ry * k, cx + rx * k, cy + ry, cx, cy + ry);
	xent_dl_pathcubic(b, cx - rx * k, cy + ry, cx - rx, cy + ry * k, cx - rx, cy);
	xent_dl_pathcubic(b, cx - rx, cy - ry * k, cx - rx * k, cy - ry, cx, cy - ry);
	xent_dl_pathclose(b);
}

static void adjust_rect_stretch(XtkStretch mode, XentRect *r) {
	if (mode == XTK_STRETCH_NONE) { r->w = r->h = 0.0f; }
	else if (mode == XTK_STRETCH_UNIFORM) {
		float m = fminf(r->w, r->h);
		r->w = r->h = m;
	}
	else if (mode == XTK_STRETCH_UNIFORM_TO_FILL) {
		float m = fmaxf(r->w, r->h);
		r->w = r->h = m;
	}
}

static void record_fast_rect_ellipse(XentDlBuilder *b, FluxShapeState const *d, XentRect r, float sw, bool is_rect) {
	if (!is_rect) {
		if (shape_has_fill(d)) xent_dl_fillellipse(b, r, d->fill);
		if (sw > 0.0f) xent_dl_strokeellipse(b, r, d->stroke, sw, XENT_STROKE_CAP_FLAT);
		return;
	}
	if (d->rx > 0.0f || d->ry > 0.0f) {
		if (shape_has_fill(d)) xent_dl_fillrrectxy(b, r, d->rx, d->ry, d->fill);
		if (sw > 0.0f) xent_dl_strokerrectxy(b, r, d->rx, d->ry, d->stroke, sw);
		return;
	}
	if (shape_has_fill(d)) xent_dl_fillrect(b, r, d->fill);
	if (sw > 0.0f) xent_dl_strokerect(b, r, d->stroke, sw);
}

static void record_rect_or_ellipse(XentDlBuilder *b, FluxShapeState const *d, float w, float h) {
	bool  is_rect = d->type == FLUX_CONTROL_RECTANGLE;
	float sw      = shape_stroke_w(d);
	if (is_rect && (sw >= w || sw >= h)) sw = 0.0f;
	XentRect r = {sw * 0.5f, sw * 0.5f, fmaxf(0.0f, w - sw), fmaxf(0.0f, h - sw)};
	adjust_rect_stretch(d->stretch, &r);
	if (r.w <= 0.0f || r.h <= 0.0f) return;
	bool clipped = d->stretch == XTK_STRETCH_UNIFORM_TO_FILL && (r.w > w || r.h > h);
	if (clipped) xent_dl_pushcliprect(b, (XentRect) {0.0f, 0.0f, w, h});
	if (!d->has_fill_grad && !d->has_stroke_grad && !has_custom_stroke(d)) {
		record_fast_rect_ellipse(b, d, r, sw, is_rect);
	}
	else {
		uint32_t pi = xent_dl_pathbegin(b);
		if (is_rect) add_roundrect_path(b, r, d->rx, d->ry);
		else add_ellipse_path(b, r);
		record_path_paint(b, pi, d, XENT_FILL_EVENODD, r, sw);
	}
	if (clipped) xent_dl_popclip(b);
}

static ShapeStretchXform
compute_xform(FluxShapeState const *d, XentRect nat, float w, float h, float sw, XentRect *box) {
	if (d->stretch == XTK_STRETCH_NONE) {
		*box = (XentRect) {nat.x, nat.y, fmaxf(nat.w, 1.0f), fmaxf(nat.h, 1.0f)};
		return (ShapeStretchXform) {0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f};
	}
	float rw = fmaxf(0.0f, w - sw), rh = fmaxf(0.0f, h - sw);
	float nw = nat.w > 0.0f ? nat.w : 1.0f;
	float nh = nat.h > 0.0f ? nat.h : 1.0f;
	float sx = rw / nw, sy = rh / nh, dx = 0.0f, dy = 0.0f;
	if (d->stretch == XTK_STRETCH_UNIFORM) {
		if (sx > sy) {
			sx = sy;
			dx = (rw - nw * sx) * 0.5f;
		}
		else {
			sy = sx;
			dy = (rh - nh * sy) * 0.5f;
		}
	}
	else if (d->stretch == XTK_STRETCH_UNIFORM_TO_FILL) {
		float s = fmaxf(sx, sy);
		sx = sy = s;
	}
	*box = (XentRect) {sw * 0.5f + dx, sw * 0.5f + dy, nw * sx, nh * sy};
	return (ShapeStretchXform) {nat.x, nat.y, sx, sy, sw * 0.5f + dx, sw * 0.5f + dy};
}

static XentPoint xform_pt(ShapeStretchXform const *xf, float x, float y) {
	return (XentPoint) {(x - xf->ox) * xf->sx + xf->dx, (y - xf->oy) * xf->sy + xf->dy};
}

static void emit_one_path_cmd(XentDlBuilder *b, FluxPathCmd const *c, ShapeStretchXform const *xf) {
	switch (( XentPathVerb ) c->verb) {
	case XENT_PATH_MOVE : {
		XentPoint q = xform_pt(xf, c->f [0], c->f [1]);
		xent_dl_pathmove(b, q.x, q.y);
		break;
	}
	case XENT_PATH_LINE : {
		XentPoint q = xform_pt(xf, c->f [0], c->f [1]);
		xent_dl_pathline(b, q.x, q.y);
		break;
	}
	case XENT_PATH_QUAD : {
		XentPoint q0 = xform_pt(xf, c->f [0], c->f [1]), q1 = xform_pt(xf, c->f [2], c->f [3]);
		xent_dl_pathquad(b, q0.x, q0.y, q1.x, q1.y);
		break;
	}
	case XENT_PATH_CUBIC : {
		XentPoint q0 = xform_pt(xf, c->f [0], c->f [1]);
		XentPoint q1 = xform_pt(xf, c->f [2], c->f [3]);
		XentPoint q2 = xform_pt(xf, c->f [4], c->f [5]);
		xent_dl_pathcubic(b, q0.x, q0.y, q1.x, q1.y, q2.x, q2.y);
		break;
	}
	case XENT_PATH_ARC : {
		XentPoint q = xform_pt(xf, c->f [5], c->f [6]);
		xent_dl_patharc(
		  b, c->f [0] * xf->sx, c->f [1] * xf->sy, c->f [2], c->f [3] != 0.0f, c->f [4] != 0.0f, q.x, q.y
		);
		break;
	}
	case XENT_PATH_CLOSE : xent_dl_pathclose(b); break;
	}
}

static void emit_path_cmds(XentDlBuilder *b, FluxParsedPath const *p, ShapeStretchXform const *xf) {
	for (uint32_t i = 0u; i < p->ncmd; i++) emit_one_path_cmd(b, &p->cmds [i], xf);
}

static void emit_poly_cmds(XentDlBuilder *b, FluxShapeState const *d, ShapeStretchXform const *xf) {
	XentPoint p0 = xform_pt(xf, d->points [0].x, d->points [0].y);
	xent_dl_pathmove(b, p0.x, p0.y);
	for (uint32_t i = 1u; i < d->npoint; i++) {
		XentPoint q = xform_pt(xf, d->points [i].x, d->points [i].y);
		xent_dl_pathline(b, q.x, q.y);
	}
	if (d->type == FLUX_CONTROL_POLYGON) xent_dl_pathclose(b);
}

static void record_vector_shape(XentDlBuilder *b, FluxShapeState const *d, float w, float h) {
	XentRect nat = {0};
	if (!shape_natural_bounds(d, &nat)) return;
	float             sw       = shape_stroke_w(d);
	XentRect          grad_box = {0};
	ShapeStretchXform xf       = compute_xform(d, nat, w, h, sw, &grad_box);
	bool              clipped  = d->stretch == XTK_STRETCH_UNIFORM_TO_FILL;
	if (clipped) xent_dl_pushcliprect(b, (XentRect) {0.0f, 0.0f, w, h});
	uint32_t pi = xent_dl_pathbegin(b);
	if (d->type == FLUX_CONTROL_LINE) {
		XentPoint p0 = xform_pt(&xf, d->x1, d->y1), p1 = xform_pt(&xf, d->x2, d->y2);
		xent_dl_pathmove(b, p0.x, p0.y);
		xent_dl_pathline(b, p1.x, p1.y);
	}
	else if (d->type == FLUX_CONTROL_POLYLINE || d->type == FLUX_CONTROL_POLYGON) emit_poly_cmds(b, d, &xf);
	else if (d->type == FLUX_CONTROL_PATH) emit_path_cmds(b, &d->parsed, &xf);
	XentFillRule rule
	  = (d->type == FLUX_CONTROL_PATH && d->parsed.has_fill_rule) ? d->parsed.fill_rule : ( XentFillRule ) d->fill_rule;
	record_path_paint(b, pi, d, rule, grad_box, sw);
	if (clipped) xent_dl_popclip(b);
}

XentDl *flux_shape_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *local_bounds, FluxControlState const *state
) {
	( void ) rc;
	( void ) state;
	FluxShapeState const *d = snap->u.shape.data;
	XentDlBuilder        *b = xent_dl_begin();
	if (!b) return NULL;
	if (d && local_bounds->w > 0.0f && local_bounds->h > 0.0f) {
		if (d->type == FLUX_CONTROL_RECTANGLE || d->type == FLUX_CONTROL_ELLIPSE)
			record_rect_or_ellipse(b, d, local_bounds->w, local_bounds->h);
		else record_vector_shape(b, d, local_bounds->w, local_bounds->h);
	}
	return xent_dl_end(b);
}

static FluxShapeState *shape_get(FluxHostState *R, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(R->store, node);
	if (!nd) return NULL;
	FluxControlType t = nd->component_type;
	if (t < FLUX_CONTROL_RECTANGLE || t > FLUX_CONTROL_PATH) return NULL;
	return ( FluxShapeState * ) nd->component_data;
}

static bool prop_shape_fill(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->fill = shape_color(v->u.color);
	d->rev++;
	return true;
}

static bool prop_shape_stroke(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->stroke = shape_color(v->u.color);
	d->rev++;
	return true;
}

static bool prop_grad(FluxShapeState *d, XtkValue const *v, XentLinearGrad *dst, bool *flag) {
	if (v->u.bytes.len == 0u) {
		*flag = false;
		d->rev++;
		return true;
	}
	if (v->u.bytes.len != sizeof(XentLinearGrad) || !v->u.bytes.data) return false;
	memcpy(dst, v->u.bytes.data, sizeof(XentLinearGrad));
	*flag = true;
	d->rev++;
	return true;
}

static bool prop_shape_fill_grad(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	return d && prop_grad(d, v, &d->fill_grad, &d->has_fill_grad);
}

static bool prop_shape_stroke_grad(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	return d && prop_grad(d, v, &d->stroke_grad, &d->has_stroke_grad);
}

static bool prop_stroke_width(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->stroke_width = v->u.f32;
	d->rev++;
	return true;
}

static bool prop_miter_limit(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->miter_limit = v->u.f32 >= 1.0f ? v->u.f32 : 1.0f;
	d->rev++;
	return true;
}

static bool prop_start_cap(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->start_cap = ( XtkLineCap ) v->u.u32;
	d->rev++;
	return true;
}

static bool prop_end_cap(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->end_cap = ( XtkLineCap ) v->u.u32;
	d->rev++;
	return true;
}

static bool prop_dash_cap(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->dash_cap = ( XtkLineCap ) v->u.u32;
	d->rev++;
	return true;
}

static bool prop_line_join(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->line_join = ( XtkLineJoin ) v->u.u32;
	d->rev++;
	return true;
}

static bool prop_dash_offset(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->dash_offset = v->u.f32;
	d->rev++;
	return true;
}

static bool prop_dash_array(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d || (v->u.bytes.len % ( uint32_t ) sizeof(float)) != 0u) return false;
	uint32_t n   = v->u.bytes.len / ( uint32_t ) sizeof(float);
	float   *buf = n > 0u ? ( float * ) malloc(v->u.bytes.len) : NULL;
	if (n > 0u && !buf) return false;
	if (n > 0u) memcpy(buf, v->u.bytes.data, v->u.bytes.len);
	free(d->dashes);
	d->dashes = buf;
	d->ndash  = n;
	d->rev++;
	return true;
}

static bool prop_stretch(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->stretch = ( XtkStretch ) v->u.u32;
	d->rev++;
	return true;
}

static bool prop_rx(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->rx = v->u.f32;
	d->rev++;
	return true;
}

static bool prop_ry(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->ry = v->u.f32;
	d->rev++;
	return true;
}

static bool prop_x1(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->x1 = v->u.f32;
	d->rev++;
	return true;
}

static bool prop_y1(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->y1 = v->u.f32;
	d->rev++;
	return true;
}

static bool prop_x2(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->x2 = v->u.f32;
	d->rev++;
	return true;
}

static bool prop_y2(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->y2 = v->u.f32;
	d->rev++;
	return true;
}

static bool prop_points(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d || (v->u.bytes.len % ( uint32_t ) sizeof(XentPoint)) != 0u) return false;
	uint32_t   n   = v->u.bytes.len / ( uint32_t ) sizeof(XentPoint);
	XentPoint *buf = n > 0u ? ( XentPoint * ) malloc(v->u.bytes.len) : NULL;
	if (n > 0u && !buf) return false;
	if (n > 0u) memcpy(buf, v->u.bytes.data, v->u.bytes.len);
	free(d->points);
	d->points = buf;
	d->npoint = n;
	d->rev++;
	return true;
}

static bool prop_fill_rule(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	d->fill_rule = ( XtkFillRule ) v->u.u32;
	d->rev++;
	return true;
}

static bool prop_path_data(FluxHostState *R, XtkCtrl control, XentNodeId node, XtkValue const *v) {
	( void ) control;
	FluxShapeState *d = shape_get(R, node);
	if (!d) return false;
	char const    *s = v->u.string.data ? v->u.string.data : "";
	FluxParsedPath parsed;
	if (!flux_path_parse(&parsed, s)) return false;
	flux_path_free(&d->parsed);
	d->parsed = parsed;
	flux_str_replace(&d->path_str, s);
	d->rev++;
	return true;
}

#define SHAPE_BASE_PROPS                                                     \
	{XTK_PROP_SHAPE_FILL, XTK_VALUE_COLOR, prop_shape_fill},                 \
	  {XTK_PROP_SHAPE_FILL_GRAD, XTK_VALUE_BYTES, prop_shape_fill_grad},     \
	  {XTK_PROP_SHAPE_STROKE, XTK_VALUE_COLOR, prop_shape_stroke},           \
	  {XTK_PROP_SHAPE_STROKE_GRAD, XTK_VALUE_BYTES, prop_shape_stroke_grad}, \
	  {XTK_PROP_STROKE_WIDTH, XTK_VALUE_F32, prop_stroke_width},             \
	  {XTK_PROP_STROKE_MITER_LIMIT, XTK_VALUE_F32, prop_miter_limit},        \
	  {XTK_PROP_STROKE_START_CAP, XTK_VALUE_ENUM, prop_start_cap},           \
	  {XTK_PROP_STROKE_END_CAP, XTK_VALUE_ENUM, prop_end_cap},               \
	  {XTK_PROP_STROKE_DASH_CAP, XTK_VALUE_ENUM, prop_dash_cap},             \
	  {XTK_PROP_STROKE_JOIN, XTK_VALUE_ENUM, prop_line_join},                \
	  {XTK_PROP_STROKE_DASH_OFFSET, XTK_VALUE_F32, prop_dash_offset},        \
	  {XTK_PROP_STROKE_DASH_ARRAY, XTK_VALUE_BYTES, prop_dash_array}, {      \
		XTK_PROP_SHAPE_STRETCH, XTK_VALUE_ENUM, prop_stretch                 \
	}

FluxPropHandler const flux_props_shape [] = {
  SHAPE_BASE_PROPS,
  {0, XTK_VALUE_NONE, NULL},
};

FluxPropHandler const flux_props_rectangle [] = {
  SHAPE_BASE_PROPS,
  {XTK_PROP_RADIUS_X, XTK_VALUE_F32,  prop_rx},
  {XTK_PROP_RADIUS_Y, XTK_VALUE_F32,  prop_ry},
  {0,                 XTK_VALUE_NONE, NULL   },
};

FluxPropHandler const flux_props_line [] = {
  SHAPE_BASE_PROPS,
  {XTK_PROP_LINE_X1, XTK_VALUE_F32,  prop_x1},
  {XTK_PROP_LINE_Y1, XTK_VALUE_F32,  prop_y1},
  {XTK_PROP_LINE_X2, XTK_VALUE_F32,  prop_x2},
  {XTK_PROP_LINE_Y2, XTK_VALUE_F32,  prop_y2},
  {0,                XTK_VALUE_NONE, NULL   },
};

FluxPropHandler const flux_props_poly [] = {
  SHAPE_BASE_PROPS,
  {XTK_PROP_SHAPE_POINTS, XTK_VALUE_BYTES, prop_points   },
  {XTK_PROP_FILL_RULE,    XTK_VALUE_ENUM,  prop_fill_rule},
  {0,                     XTK_VALUE_NONE,  NULL          },
};

FluxPropHandler const flux_props_path [] = {
  SHAPE_BASE_PROPS,
  {XTK_PROP_PATH_DATA, XTK_VALUE_STRING, prop_path_data},
  {0,                  XTK_VALUE_NONE,   NULL          },
};
