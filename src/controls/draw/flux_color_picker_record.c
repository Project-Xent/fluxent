#include "controls/draw/flux_control_record_internal.h"
#include "render/flux_color_picker_geom.h"
#include <math.h>

static FluxColor cp_hsv(float h, float s, float v) { return flux_color_fromhsv(h, s, v, 1.0f); }

static FluxColor cp_uv_color(FluxColorPickerSnap const *c, float u, float y_frac) {
	float h, s, v;
	flux_cp_hsvfromuv(c, u, y_frac, &h, &s, &v);
	if (flux_cp_thirdchannel(c->spectrum) == 2) v = 1.0f;
	return cp_hsv(h, s, v);
}

static bool cp_hgrad(XentDlBuilder *b, FluxRect const *r, FluxColor left, FluxColor right) {
	XentLinearGrad g = {r->x, r->y, r->x + r->w, r->y, 0.0f, 1.0f, flux_rec_xcolor(left), flux_rec_xcolor(right)};
	return xent_dl_fillrectgrad(b, flux_rec_xrect(r), &g);
}

static bool
cp_axis_grad(XentDlBuilder *b, FluxRect const *sq, bool horizontal, float t0, float t1, FluxColor from, FluxColor to) {
	float          overlap = t1 < 1.0f ? 0.75f : 0.0f;
	FluxRect       seg     = {sq->x, sq->y + sq->h * t0, sq->w, sq->h * (t1 - t0) + overlap};
	XentLinearGrad g
	  = {sq->x, sq->y + sq->h * t0, sq->x, sq->y + sq->h * t1, 0.0f, 1.0f, flux_rec_xcolor(from), flux_rec_xcolor(to)};
	if (horizontal) {
		seg  = (FluxRect) {sq->x + sq->w * t0, sq->y, sq->w * (t1 - t0) + overlap, sq->h};
		g.x0 = sq->x + sq->w * t0, g.y0 = sq->y;
		g.x1 = sq->x + sq->w * t1, g.y1 = sq->y;
	}
	return xent_dl_fillrectgrad(b, flux_rec_xrect(&seg), &g);
}

static FluxColor cp_box_base(FluxColorPickerSnap const *c, bool horizontal, float t) {
	float h, s, v;
	flux_cp_hsvfromuv(c, horizontal ? t : 0.0f, horizontal ? 0.0f : t, &h, &s, &v);
	return cp_hsv(h, flux_cp_thirdchannel(c->spectrum) == 2 ? 1.0f : s, 1.0f);
}

static FluxColor cp_box_shade(FluxColorPickerSnap const *c, bool horizontal, float t) {
	bool  tint = flux_cp_thirdchannel(c->spectrum) == 2;
	float h, s, v;
	flux_cp_hsvfromuv(c, horizontal ? t : 0.0f, horizontal ? 0.0f : t, &h, &s, &v);
	uint8_t alpha = ( uint8_t ) lroundf((1.0f - (tint ? s : v)) * 255.0f);
	uint8_t ink   = tint ? 255 : 0;
	return flux_color_rgba(ink, ink, ink, alpha);
}

static bool cp_box_fill(XentDlBuilder *b, FluxColorPickerSnap const *c, FluxRect const *sq) {
	bool const  horizontal = c->spectrum == XTK_SPECTRUM_HUE_SATURATION
	                      || c->spectrum == XTK_SPECTRUM_HUE_VALUE
	                      || c->spectrum == XTK_SPECTRUM_SATURATION_VALUE;
	float const lo         = ( float ) c->min_hue;
	float const span       = flux_cp_thirdchannel(c->spectrum) != 0 ? ( float ) c->max_hue - lo : 0.0f;
	float       t0         = 0.0f;
	for (int edge = c->min_hue / 60 * 60 + 60; t0 < 1.0f; edge += 60) {
		float t1 = span > 0.0f ? fminf(1.0f, (( float ) edge - lo) / span) : 1.0f;
		if (!cp_axis_grad(b, sq, horizontal, t0, t1, cp_box_base(c, horizontal, t0), cp_box_base(c, horizontal, t1)))
			return false;
		t0 = t1;
	}
	return cp_axis_grad(
	  b, sq, !horizontal, 0.0f, 1.0f, cp_box_shade(c, !horizontal, 0.0f), cp_box_shade(c, !horizontal, 1.0f)
	);
}

static bool
cp_ring_quad(XentDlBuilder *b, float cx, float cy, float a0, float a1, float r0, float r1, FluxColor c0, FluxColor c1) {
	float          am   = 0.5f * (a0 + a1);
	uint32_t       path = xent_dl_pathbegin(b);
	XentLinearGrad grad = {
	  cx + cosf(am) * r0, cy + sinf(am) * r0, cx + cosf(am) * r1, cy + sinf(am) * r1, 0.0f, 1.0f, flux_rec_xcolor(c0),
	  flux_rec_xcolor(c1)};
	bool ok = r0 <= 0.0f ? (xent_dl_pathmove(b, cx, cy)
	                         && xent_dl_pathline(b, cx + cosf(a0) * r1, cy + sinf(a0) * r1)
	                         && xent_dl_pathline(b, cx + cosf(a1) * r1, cy + sinf(a1) * r1))
	                     : (xent_dl_pathmove(b, cx + cosf(a0) * r0, cy + sinf(a0) * r0)
	                         && xent_dl_pathline(b, cx + cosf(a0) * r1, cy + sinf(a0) * r1)
	                         && xent_dl_pathline(b, cx + cosf(a1) * r1, cy + sinf(a1) * r1)
	                         && xent_dl_pathline(b, cx + cosf(a1) * r0, cy + sinf(a1) * r0));
	return ok && xent_dl_pathclose(b) && xent_dl_fillpathgrad(b, path, XENT_FILL_NONZERO, &grad);
}

static bool cp_ring_fill(XentDlBuilder *b, FluxColorPickerSnap const *c, FluxRect const *sq) {
	float const cx    = sq->x + sq->w * 0.5f;
	float const cy    = sq->y + sq->h * 0.5f;
	float const r     = sq->w * 0.5f;
	bool const  rad_h = c->spectrum == XTK_SPECTRUM_VALUE_HUE || c->spectrum == XTK_SPECTRUM_SATURATION_HUE;
	int const   bands = rad_h ? 6 : 1;
	int const   sects = rad_h ? 72 : 360;
	for (int i = 0; i < sects; ++i) {
		float u0 = ( float ) i / ( float ) sects;
		float u1 = ( float ) (i + 1) / ( float ) sects;
		float um = 0.5f * (u0 + u1);
		float a0 = u0 * 6.2831853f;
		float a1 = u1 * 6.2831853f + 0.02f;
		for (int j = 0; j < bands; ++j) {
			float d0 = ( float ) j / ( float ) bands;
			float d1 = ( float ) (j + 1) / ( float ) bands;
			float r1 = j + 1 < bands ? r * d1 + 0.75f : r;
			if (!cp_ring_quad(
				  b, cx, cy, a0, a1, r * d0, r1, cp_uv_color(c, um, 1.0f - d0), cp_uv_color(c, um, 1.0f - d1)
				))
				return false;
		}
	}
	return true;
}

static bool cp_checkers(XentDlBuilder *b, FluxRenderCtx const *rc, FluxRect const *r, float radius) {
	FluxColor checker = rc && rc->is_dark ? flux_color_rgba(255, 255, 255, 0x19) : flux_color_rgba(0, 0, 0, 0x19);
	if (!xent_dl_pushcliprrect(b, flux_rec_xrect(r), radius)) return false;
	int cols = ( int ) ceilf(r->w / 4.0f), rows = ( int ) ceilf(r->h / 4.0f);
	for (int i = 0; i < cols * rows; ++i) {
		int x = i % cols, y = i / cols;
		if ((x + y) % 2 == 0) continue;
		FluxRect cell = {r->x + x * 4.0f, r->y + y * 4.0f, 4.0f, 4.0f};
		if (!flux_rec_fillrect(b, &cell, checker)) return false;
	}
	return xent_dl_popclip(b);
}

static bool cp_border(XentDlBuilder *b, FluxThemeColors const *t, FluxRect const *r) {
	FluxColor ink = t->contrast.active ? t->contrast.button_text : t->ctrl_stroke_default;
	return flux_rec_strokerounded(b, r, FLUX_CORNER_RADIUS - 1.0f, ink, 2.0f);
}

static bool cp_ellipse_light(FluxColorPickerSnap const *c) {
	FluxColor shown = flux_cp_thirdchannel(c->spectrum) == 2 ? cp_hsv(c->hue, c->saturation, 1.0f) : c->color;
	uint32_t  rgba  = shown.rgba;
	double    lum   = 0.0;
	double    k [3] = {0.2126, 0.7152, 0.0722};
	for (int i = 0; i < 3; ++i) {
		double ch  = ( double ) (rgba >> (24 - 8 * i) & 255u);
		lum       += k [i] * (ch <= 10.0 ? ch / 3294.0 : pow(ch / 269.0 + 0.0513, 2.4));
	}
	return lum <= 0.5;
}

static FluxPoint cp_ellipse_at(FluxColorPickerSnap const *c, FluxRect const *sq) {
	float u, y_frac;
	flux_cp_uvfromhsv(c, &u, &y_frac);
	if (c->shape == XTK_SPECTRUM_RING) {
		float r   = sq->w * 0.5f;
		float ang = u * 6.2831853f;
		float df  = 1.0f - y_frac;
		return (FluxPoint) {sq->x + r + cosf(ang) * r * df, sq->y + r + sinf(ang) * r * df};
	}
	return (FluxPoint) {sq->x + sq->w * u, sq->y + sq->h * y_frac};
}

static bool cp_selection(
  XentDlBuilder *b, FluxRenderSnap const *snap, FluxControlState const *state, FluxRect const *sq,
  FluxRect const *bounds
) {
	FluxColorPickerSnap const *c     = &snap->u.color_picker;
	FluxPoint                  at    = cp_ellipse_at(c, sq);
	bool                       light = cp_ellipse_light(c);
	float                      hx = snap->hover_local_x + bounds->x, hy = snap->hover_local_y + bounds->y;
	bool                       over = state->hovered && flux_rect_contains(sq, hx, hy);
	FluxColor                  ring = light ? flux_color_rgb(255, 255, 255) : flux_color_rgb(0, 0, 0);
	FluxColor                  halo = light ? flux_color_rgb(0, 0, 0) : flux_color_rgb(255, 255, 255);
	float                      size = c->large ? 48.0f : 16.0f;
	if (over && !c->large) ring.rgba = (ring.rgba & 0xffffff00u) | 204u;
	if (!xent_dl_pushcliprect(b, flux_rec_xrect(sq))) return false;
	bool ok = !state->focused || flux_rec_strokecircle(b, at.x, at.y, size + 2.0f, halo, 2.0f);
	ok      = ok && flux_rec_strokecircle(b, at.x, at.y, size - 2.0f, ring, 2.0f);
	return ok && xent_dl_popclip(b);
}

static bool cp_spectrum(
  XentDlBuilder *b, FluxThemeColors const *t, FluxRenderSnap const *snap, FluxControlState const *state,
  FluxRect const *bounds
) {
	FluxColorPickerSnap const *c = &snap->u.color_picker;
	if (!c->spectrum_vis) return true;
	FluxRect  sq   = {bounds->x, bounds->y + FLUX_CP_PAD, FLUX_CP_SPECTRUM, FLUX_CP_SPECTRUM};
	bool      ring = c->shape == XTK_SPECTRUM_RING;
	FluxColor ink  = t->contrast.active ? t->contrast.button_text : t->ctrl_stroke_default;
	bool      ok   = ring ? xent_dl_pushclipellipse(b, flux_rec_xrect(&sq))
	                      : xent_dl_pushcliprrect(b, flux_rec_xrect(&sq), FLUX_CORNER_RADIUS);
	ok             = ok && (ring ? cp_ring_fill(b, c, &sq) : cp_box_fill(b, c, &sq)) && xent_dl_popclip(b);
	if (ring) {
		FluxRect br = {sq.x + 1.0f, sq.y + 1.0f, sq.w - 2.0f, sq.h - 2.0f};
		ok = ok && xent_dl_strokeellipse(b, flux_rec_xrect(&br), flux_rec_xcolor(ink), 2.0f, XENT_STROKE_CAP_FLAT);
	}
	else ok = ok && cp_border(b, t, &sq);
	return ok && cp_selection(b, snap, state, &sq, bounds);
}

static bool cp_preview(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxThemeColors const *t, FluxColorPickerSnap const *c,
  FluxRect const *bounds
) {
	if (!c->preview_vis) return true;
	FluxRect r
	  = c->spectrum_vis
	    ? (FluxRect) {bounds->x + FLUX_CP_PREVIEW_X, bounds->y + FLUX_CP_PAD, FLUX_CP_PREVIEW_W, FLUX_CP_SPECTRUM}
	    : (FluxRect) {bounds->x, bounds->y + FLUX_CP_PAD, FLUX_CP_CONTENT_W, FLUX_CP_PREVIEW_H};
	bool ok = cp_checkers(b, rc, &r, FLUX_CORNER_RADIUS);
	if (!c->has_previous_color) ok = ok && flux_rec_fillrounded(b, &r, FLUX_CORNER_RADIUS, c->color);
	else {
		FluxRect cur
		  = c->spectrum_vis ? (FluxRect) {r.x, r.y, r.w, r.h * 0.5f} : (FluxRect) {r.x, r.y, r.w * 0.5f, r.h};
		FluxRect prv = c->spectrum_vis ? (FluxRect) {r.x, r.y + r.h * 0.5f, r.w, r.h * 0.5f}
		                               : (FluxRect) {r.x + r.w * 0.5f, r.y, r.w * 0.5f, r.h};
		ok           = ok
		            && xent_dl_pushcliprrect(b, flux_rec_xrect(&r), FLUX_CORNER_RADIUS)
		            && flux_rec_fillrect(b, &cur, c->color)
		            && flux_rec_fillrect(b, &prv, c->previous_color)
		            && xent_dl_popclip(b);
	}
	return ok && cp_border(b, t, &r);
}

static FluxColor cp_third_stop(FluxColorPickerSnap const *c, int ch, float t) {
	float h = c->hue, s = c->saturation, v = c->value;
	if (ch == 0) h = flux_cp_lerp(( float ) c->min_hue, ( float ) c->max_hue, t), s = 1.0f, v = 1.0f;
	else if (ch == 1) s = flux_cp_lerp(( float ) c->min_sat, ( float ) c->max_sat, t) / 100.0f, v = 1.0f;
	else v = flux_cp_lerp(( float ) c->min_val, ( float ) c->max_val, t) / 100.0f;
	return cp_hsv(h, s, v);
}

static bool cp_third_track(XentDlBuilder *b, FluxColorPickerSnap const *c, FluxRect const *r) {
	if (!xent_dl_pushcliprrect(b, flux_rec_xrect(r), 6.0f)) return false;
	int const ch    = flux_cp_thirdchannel(c->spectrum);
	int const steps = ch == 0 ? 36 : 1;
	for (int i = 0; i < steps; ++i) {
		float    t0  = ( float ) i / ( float ) steps;
		float    t1  = ( float ) (i + 1) / ( float ) steps;
		FluxRect seg = {r->x + r->w * t0, r->y, r->w * (t1 - t0) + (i + 1 < steps ? 0.75f : 0.0f), r->h};
		if (!cp_hgrad(b, &seg, cp_third_stop(c, ch, t0), cp_third_stop(c, ch, t1))) return false;
	}
	return xent_dl_popclip(b);
}

static bool cp_alpha_track(XentDlBuilder *b, FluxRenderCtx const *rc, FluxColorPickerSnap const *c, FluxRect const *r) {
	if (!cp_checkers(b, rc, r, FLUX_CORNER_RADIUS)) return false;
	FluxColor clear = {c->color.rgba & 0xffffff00u}, opaque = {c->color.rgba | 255u};
	if (!xent_dl_pushcliprrect(b, flux_rec_xrect(r), 6.0f)) return false;
	return cp_hgrad(b, r, clear, opaque) && xent_dl_popclip(b);
}

static FluxColor cp_base(bool dark, uint8_t alpha) {
	return dark ? flux_color_rgba(255, 255, 255, alpha) : flux_color_rgba(0, 0, 0, alpha);
}

static FluxColor cp_more_ink(FluxThemeColors const *t, FluxColorPickerSnap const *c, bool enabled, bool dark) {
	if (t->contrast.active) {
		FluxColor fg = c->more_pressed || c->more_hover ? t->contrast.highlight : t->contrast.button_text;
		return enabled ? fg : t->contrast.gray_text;
	}
	return !enabled || c->more_pressed ? cp_base(dark, 0x66)
	     : c->more_hover               ? cp_base(dark, 0x99)
	                                   : cp_base(dark, 0xff);
}

static bool cp_more(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxColorPickerSnap const *c, FluxControlState const *state,
  FluxRect const *bounds
) {
	if (!c->more_button) return true;
	FluxThemeColors const *t    = flux_rec_theme(rc);
	FluxColorPickerGeom    g    = flux_colorpicker_geomof(c);
	bool                   dark = rc && rc->is_dark;
	FluxRect  r = {bounds->x + FLUX_CP_CONTENT_W - FLUX_CP_MORE_W, bounds->y + g.more_y, FLUX_CP_MORE_W, FLUX_CP_ROW_H};
	FluxColor fg       = cp_more_ink(t, c, state->enabled != 0, dark);
	FluxRect  content  = {r.x, r.y + 5.0f, r.w, r.h - 12.0f};
	FluxRect  glyph    = {content.x + content.w - 12.0f, content.y, 12.0f, content.h};
	FluxRect  label    = {content.x, content.y, content.w - 12.0f - 8.0f, content.h};
	XentTextStyle text = {.font_size = 14, .font_weight = 400, .h_align = 2, .v_align = 1};
	XentTextStyle icon = {
	  .font_size   = 12,
	  .font_weight = 400,
	  .h_align     = 1,
	  .v_align     = 1,
	  .flags       = XENT_DL_TEXT_ICON,
	  .font_family = flux_icon_fontfamily()};
	bool ok = !t->contrast.active || flux_rec_strokerounded(b, &r, FLUX_CORNER_RADIUS - 0.5f, fg, 1.0f);
	ok      = ok && flux_rec_textex(b, &label, c->opened ? "Less" : "More", &text, fg);
	ok      = ok && flux_rec_textex(b, &glyph, c->opened ? "\xEE\x9C\x8E" : "\xEE\x9C\x8D", &icon, fg);
	return ok && (!c->more_focus || !state->enabled || flux_rec_focusrect(b, t, &r, FLUX_CORNER_RADIUS));
}

static bool
cp_labels(XentDlBuilder *b, FluxThemeColors const *t, FluxColorPickerSnap const *c, FluxRect const *bounds) {
	FluxColorPickerGeom g = flux_colorpicker_geomof(c);
	if (!g.entries) return true;
	XentTextStyle style = {.font_size = 14, .font_weight = 400, .v_align = 1};
	if (g.channels_vis) {
		for (int row = 0; row < 3; ++row) {
			FluxRect r = {
			  bounds->x + FLUX_CP_LABEL_X, bounds->y + flux_colorpicker_rowy(&g, row),
			  FLUX_CP_CONTENT_W - FLUX_CP_LABEL_X, FLUX_CP_ROW_H};
			if (!flux_rec_textex(b, &r, flux_colorpicker_label(row, c->hsv), &style, t->text_primary)) return false;
		}
	}
	if (g.alpha_input_vis) {
		FluxRect r = {
		  bounds->x + FLUX_CP_LABEL_X, bounds->y + g.alpha_row_y, FLUX_CP_CONTENT_W - FLUX_CP_LABEL_X, FLUX_CP_ROW_H};
		if (!flux_rec_textex(b, &r, flux_colorpicker_label(3, c->hsv), &style, t->text_primary)) return false;
	}
	return true;
}

XentDl *flux_colorpicker_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds, FluxControlState const *state
) {
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	FluxColorPickerSnap const *c     = &snap->u.color_picker;
	FluxThemeColors const     *t     = flux_rec_theme(rc);
	FluxColorPickerGeom        g     = flux_colorpicker_geomof(c);
	FluxRect                   third = {bounds->x, bounds->y + g.third_y + 10.0f, FLUX_CP_CONTENT_W, FLUX_CP_TRACK_H};
	FluxRect                   alpha = {bounds->x, bounds->y + g.alpha_y + 10.0f, FLUX_CP_CONTENT_W, FLUX_CP_TRACK_H};
	bool                       ok    = cp_spectrum(b, t, snap, state, bounds);
	ok                               = ok && cp_preview(b, rc, t, c, bounds);
	ok                               = ok && (!g.third_vis || cp_third_track(b, c, &third));
	ok                               = ok && (!g.alpha_slider_vis || cp_alpha_track(b, rc, c, &alpha));
	ok                               = ok && cp_labels(b, t, c, bounds);
	ok                               = ok && cp_more(b, rc, c, state, bounds);
	return flux_rec_finish(b, ok);
}

static FluxColor cp_slider_inner_color(FluxThemeColors const *t, FluxControlState const *state, bool dark) {
	bool hot = state->hovered && !state->pressed;
	if (t->contrast.active) {
		FluxColor fg = hot ? t->contrast.highlight : t->contrast.button_text;
		return state->enabled ? fg : t->contrast.gray_text;
	}
	if (!state->enabled) return t->ctrl_strong_fill_disabled;
	if (!hot) return t->text_primary;
	return dark ? flux_color_rgb(0xf2, 0xf2, 0xf2) : flux_color_rgb(0x17, 0x17, 0x17);
}

bool flux_colorpicker_sliderrecord(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxControlState const *state
) {
	if (bounds->w <= 0.0f || bounds->h <= 0.0f) return true;
	FluxSliderSnap const  *s     = &snap->u.slider;
	FluxThemeColors const *t     = flux_rec_theme(rc);
	float                  value = s->thumb_held ? s->slider_intermediate : s->current_value;
	float                  frac  = (value - s->min_value) / fmaxf(1.0f, s->max_value - s->min_value);
	float                  cx    = bounds->x + FLUX_CP_THUMB * 0.5f + fmaxf(0.0f, bounds->w - FLUX_CP_THUMB) * frac;
	float                  cy    = bounds->y + bounds->h * 0.5f;
	FluxRect               outer = {cx - FLUX_CP_THUMB * 0.5f, cy - FLUX_CP_THUMB * 0.5f, FLUX_CP_THUMB, FLUX_CP_THUMB};
	FluxColor              inner = cp_slider_inner_color(t, state, rc && rc->is_dark);
	FluxColor              fill  = t->contrast.active ? t->contrast.button_text : t->ctrl_solid_fill_default;
	bool                   ok    = flux_rec_fillrounded(b, &outer, FLUX_CP_THUMB * 0.5f, fill);
	ok = ok && (t->contrast.active || flux_rec_elevationborder(b, rc, &outer, FLUX_CP_THUMB * 0.5f, false));
	ok = ok && flux_rec_fillcircle(b, cx, cy, 10.0f, inner);
	return ok && (!state->focused || flux_rec_focusrect(b, t, bounds, FLUX_CORNER_RADIUS));
}
