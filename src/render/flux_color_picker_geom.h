#ifndef FLUX_COLOR_PICKER_GEOM_H
#define FLUX_COLOR_PICKER_GEOM_H
#include "controls/behavior/flux_color_picker.h"
#include <math.h>

#define FLUX_CP_PAD       4.0f
#define FLUX_CP_SPECTRUM  256.0f
#define FLUX_CP_PREVIEW_X 268.0f
#define FLUX_CP_PREVIEW_W 44.0f
#define FLUX_CP_PREVIEW_H 44.0f
#define FLUX_CP_CONTENT_W 312.0f
#define FLUX_CP_SLIDER_H  32.0f
#define FLUX_CP_TRACK_H   12.0f
#define FLUX_CP_FIELD_W   120.0f
#define FLUX_CP_HEX_W     132.0f
#define FLUX_CP_ROW_H     32.0f
#define FLUX_CP_ROW_GAP   12.0f
#define FLUX_CP_LABEL_X   128.0f
#define FLUX_CP_THUMB     18.0f
#define FLUX_CP_MAX_HUE   359.0f
#define FLUX_CP_MORE_W    120.0f

typedef struct FluxColorPickerGeom {
	float third_y, alpha_y, more_y, entries_y, channel_y, alpha_row_y, hex_x, height;
	bool  entries, third_vis, alpha_slider_vis, more_vis, combo_vis, hex_vis, channels_vis, alpha_input_vis;
} FluxColorPickerGeom;

static FluxColorPickerGeom inline flux_colorpicker_geomof(FluxColorPickerSnap const *c) {
	FluxColorPickerGeom g   = {0};
	float               top = c->spectrum_vis ? FLUX_CP_SPECTRUM : (c->preview_vis ? FLUX_CP_PREVIEW_H : 0.0f);
	float               y   = FLUX_CP_PAD + (top > 0.0f ? top + 16.0f : 0.0f);
	g.third_vis             = c->slider_vis;
	g.alpha_slider_vis      = c->alpha && c->alpha_slider_vis;
	g.third_y               = y;
	if (g.third_vis) y += FLUX_CP_SLIDER_H + 6.0f;
	g.alpha_y = y;
	if (g.alpha_slider_vis) y += FLUX_CP_SLIDER_H + 16.0f;
	bool any_entry = c->channel_input_vis || c->hex_input_vis || (c->alpha && c->alpha_input_vis);
	g.more_vis     = c->more_button;
	g.more_y       = y;
	if (g.more_vis) y += FLUX_CP_ROW_H;
	g.entries   = (!c->more_button || c->opened) && any_entry;
	g.entries_y = y;
	g.combo_vis = g.entries && c->channel_input_vis;
	g.hex_vis   = g.entries && c->hex_input_vis;
	g.hex_x     = c->channel_input_vis ? (FLUX_CP_CONTENT_W - FLUX_CP_HEX_W) : 0.0f;
	bool top_r  = g.combo_vis || g.hex_vis;
	if (top_r) y += FLUX_CP_ROW_H;
	g.channels_vis = g.entries && c->channel_input_vis;
	g.channel_y    = top_r ? y + FLUX_CP_ROW_GAP : y;
	if (g.channels_vis) y = g.channel_y + 3.0f * FLUX_CP_ROW_H + 2.0f * FLUX_CP_ROW_GAP;
	g.alpha_input_vis = g.entries && c->alpha && c->alpha_input_vis;
	g.alpha_row_y     = (top_r || g.channels_vis) ? y + FLUX_CP_ROW_GAP : y;
	if (g.alpha_input_vis) y = g.alpha_row_y + FLUX_CP_ROW_H;
	if (g.more_vis || g.entries) y += 12.0f;
	g.height = fmaxf(FLUX_CP_PAD * 2.0f, y + FLUX_CP_PAD);
	return g;
}

static float inline flux_colorpicker_rowy(FluxColorPickerGeom const *g, int row) {
	if (row == 3) return g->alpha_row_y;
	return g->channel_y + ( float ) row * (FLUX_CP_ROW_GAP + FLUX_CP_ROW_H);
}

static int inline flux_cp_thirdchannel(uint8_t spectrum) {
	if (spectrum == XTK_SPECTRUM_SATURATION_VALUE || spectrum == XTK_SPECTRUM_VALUE_SATURATION) return 0;
	if (spectrum == XTK_SPECTRUM_HUE_VALUE || spectrum == XTK_SPECTRUM_VALUE_HUE) return 1;
	return 2;
}

static float inline flux_cp_norm(float v, float lo, float hi) {
	return hi > lo ? fminf(1.0f, fmaxf(0.0f, (v - lo) / (hi - lo))) : 0.0f;
}

static float inline flux_cp_lerp(float lo, float hi, float t) {
	return hi > lo ? lo + fminf(1.0f, fmaxf(0.0f, t)) * (hi - lo) : lo;
}

static void inline flux_cp_uvfromhsv(FluxColorPickerSnap const *c, float *u, float *y_frac) {
	float hp = flux_cp_norm(c->hue, ( float ) c->min_hue, ( float ) c->max_hue);
	float sp = flux_cp_norm(c->saturation * 100.0f, ( float ) c->min_sat, ( float ) c->max_sat);
	float vp = flux_cp_norm(c->value * 100.0f, ( float ) c->min_val, ( float ) c->max_val);
	switch (c->spectrum) {
	case XTK_SPECTRUM_HUE_VALUE        : *u = hp, *y_frac = 1.0f - vp; break;
	case XTK_SPECTRUM_SATURATION_VALUE : *u = sp, *y_frac = 1.0f - vp; break;
	case XTK_SPECTRUM_VALUE_HUE        : *u = 1.0f - vp, *y_frac = hp; break;
	case XTK_SPECTRUM_SATURATION_HUE   : *u = 1.0f - sp, *y_frac = hp; break;
	case XTK_SPECTRUM_VALUE_SATURATION : *u = 1.0f - vp, *y_frac = sp; break;
	default                            : *u = hp, *y_frac = 1.0f - sp; break;
	}
}

static void inline flux_cp_hsvfromuv(
  FluxColorPickerSnap const *c, float u, float y_frac, float *out_h, float *out_s, float *out_v
) {
	float h = c->hue, s = c->saturation, v = c->value;
	float h_u = flux_cp_lerp(( float ) c->min_hue, ( float ) c->max_hue, u);
	float h_y = flux_cp_lerp(( float ) c->min_hue, ( float ) c->max_hue, y_frac);
	float s_u = flux_cp_lerp(( float ) c->min_sat, ( float ) c->max_sat, u) / 100.0f;
	float s_i = flux_cp_lerp(( float ) c->min_sat, ( float ) c->max_sat, 1.0f - u) / 100.0f;
	float s_y = flux_cp_lerp(( float ) c->min_sat, ( float ) c->max_sat, y_frac) / 100.0f;
	float s_r = flux_cp_lerp(( float ) c->min_sat, ( float ) c->max_sat, 1.0f - y_frac) / 100.0f;
	float v_i = flux_cp_lerp(( float ) c->min_val, ( float ) c->max_val, 1.0f - u) / 100.0f;
	float v_r = flux_cp_lerp(( float ) c->min_val, ( float ) c->max_val, 1.0f - y_frac) / 100.0f;
	switch (c->spectrum) {
	case XTK_SPECTRUM_HUE_VALUE        : h = h_u, v = v_r; break;
	case XTK_SPECTRUM_SATURATION_VALUE : s = s_u, v = v_r; break;
	case XTK_SPECTRUM_VALUE_HUE        : v = v_i, h = h_y; break;
	case XTK_SPECTRUM_SATURATION_HUE   : s = s_i, h = h_y; break;
	case XTK_SPECTRUM_VALUE_SATURATION : v = v_i, s = s_y; break;
	default                            : h = h_u, s = s_r; break;
	}
	*out_h = h;
	*out_s = s;
	*out_v = v;
}
#endif
