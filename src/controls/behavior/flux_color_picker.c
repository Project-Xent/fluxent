#include "controls/behavior/flux_color_picker.h"
#include "a11y/flux_uia_ids.h"
#include "controls/behavior/flux_uia_part.h"
#include "controls/flux_control_uia.h"
#include "controls/flux_module.h"
#include "controls/factory/flux_control_build.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_init_value.h"
#include "controls/factory/flux_init_textbox.h"
#include "controls/factory/flux_init_popup.h"
#include "controls/state/flux_slider_state.h"
#include "controls/state/flux_textbox_state.h"
#include "render/flux_color_picker_geom.h"
#include "render/flux_slider_geom.h"
#include "runtime/flux_color_name.h"
#include "host/flux_prop_apply.h"
#include "bridge/flux_internal.h"
#include <fluxent/flux_input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

enum
{
	CP_RED,
	CP_GREEN,
	CP_BLUE,
	CP_HUE,
	CP_SATURATION,
	CP_VALUE,
	CP_ALPHA,
	CP_HEX,
	CP_FIELDS,
};

#define CP_KEEP_RGB   (1u << CP_RED | 1u << CP_GREEN | 1u << CP_BLUE)
#define CP_KEEP_HSV   (1u << CP_HUE | 1u << CP_SATURATION | 1u << CP_VALUE)
#define CP_KEEP_THIRD (1u << CP_FIELDS)
#define CP_KEEP_ALPHA (1u << (CP_FIELDS + 1))

typedef struct ColorPickerData ColorPickerData;

typedef struct ColorField {
	ColorPickerData *owner;
	int              index;
	void             (*on_focus)(void *ctx);
	void            *on_focus_ctx;
	void             (*on_blur)(void *ctx);
	void            *on_blur_ctx;
} ColorField;

struct ColorPickerData {
	FluxColorPickerSnap visual;
	XentCtx            *ctx;
	FluxStore          *store;
	XentNodeId          node, third, alpha_slider, combo, more, spectrum, field [CP_FIELDS];
	char                uia_value [96];
	char                uia_third [48];
	char                tip [64];
	ColorField          binding [CP_FIELDS];
	bool                (*alpha_key)(void *ctx, FluxKey key, bool down);
	void               *alpha_key_ctx;
	bool                (*third_key)(void *ctx, FluxKey key, bool down);
	void               *third_key_ctx;
	char                previous [16];
	bool                valid, updating, dragging, dirty, layout_enabled;
};

static char const *const kLabels [CP_FIELDS] = {"Red", "Green", "Blue", "Hue", "Saturation", "Value", "Opacity", NULL};
static uint32_t const    kMaxLength [CP_FIELDS] = {3, 3, 3, 3, 3, 3, 4, 7};

static ColorPickerData  *cp_data(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->component_type != FLUX_CONTROL_COLOR_PICKER) return NULL;
	return nd->component_data;
}

void flux_colorpicker_snapshot(FluxColorPickerSnap *out, void const *data) {
	ColorPickerData const *d    = data;
	FluxNodeRec const     *more = flux_store_find(d->store, d->more);
	*out                        = d->visual;
	out->more_hover             = more && more->state.hovered;
	out->more_pressed           = more && more->state.pressed;
	out->more_focus             = more && more->state.focused && !more->state.suppress_focus;
}

char const *flux_colorpicker_label(int row, bool hsv) {
	if (row < 3) return kLabels [hsv ? CP_HUE + row : CP_RED + row];
	return kLabels [CP_ALPHA];
}

static FluxSliderState *cp_slider(ColorPickerData *d, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(d->store, node);
	return nd ? nd->component_data : NULL;
}

static FluxTextBoxState *cp_textbox(ColorPickerData *d, int index) {
	FluxNodeRec *nd = flux_store_find(d->store, d->field [index]);
	return nd ? nd->component_data : NULL;
}

static char const *cp_text(ColorPickerData *d, int index) {
	FluxTextBoxState *td = cp_textbox(d, index);
	return td && td->content ? td->content : "";
}

static float cp_alpha(ColorPickerData const *d) { return flux_color_af(d->visual.color); }

static void  cp_write(ColorPickerData *d, int index, char const *text) {
	if (strcmp(cp_text(d, index), text) == 0) return;
	d->updating = true;
	flux_prop_textboxcontent(d->store, d->field [index], text);
	d->updating = false;
}

static void cp_field_text(ColorPickerData const *d, int field, int const *values, char *text, size_t size) {
	uint32_t rgba = d->visual.color.rgba;
	if (field != CP_HEX) snprintf(text, size, field == CP_ALPHA ? "%d%%" : "%d", values [field]);
	else if (d->visual.alpha) snprintf(text, size, "#%02X%06X", rgba & 255u, rgba >> 8);
	else snprintf(text, size, "#%06X", rgba >> 8);
}

static void cp_write_fields(ColorPickerData *d, uint32_t keep) {
	uint32_t rgba                  = d->visual.color.rgba;
	int      values [CP_ALPHA + 1] = {
	  ( int ) (rgba >> 24), ( int ) (rgba >> 16 & 255u), ( int ) (rgba >> 8 & 255u), ( int ) lroundf(d->visual.hue),
	  ( int ) lroundf(d->visual.saturation * 100.0f), ( int ) lroundf(d->visual.value * 100.0f),
	  ( int ) lroundf(cp_alpha(d) * 100.0f)};
	char text [16];
	for (int i = 0; i < CP_FIELDS; ++i) {
		if (keep & (1u << i)) continue;
		cp_field_text(d, i, values, text, sizeof(text));
		cp_write(d, i, text);
	}
}

static void cp_sync_sliders(ColorPickerData *d, uint32_t keep) {
	FluxSliderState *third = cp_slider(d, d->third);
	FluxSliderState *alpha = cp_slider(d, d->alpha_slider);
	if (third && !(keep & CP_KEEP_THIRD)) {
		int   ch = flux_cp_thirdchannel(d->visual.spectrum);
		float lo = ( float ) (ch == 0 ? d->visual.min_hue : (ch == 1 ? d->visual.min_sat : d->visual.min_val));
		float hi = ( float ) (ch == 0 ? d->visual.max_hue : (ch == 1 ? d->visual.max_sat : d->visual.max_val));
		if (hi < lo) hi = lo;
		third->min_value = lo;
		third->max_value = hi;
		float v          = ch == 0 ? d->visual.hue : ch == 1 ? d->visual.saturation * 100.0f : d->visual.value * 100.0f;
		third->current_value = third->intermediate_value = fminf(hi, fmaxf(lo, v));
	}
	if (alpha && !(keep & CP_KEEP_ALPHA)) alpha->current_value = alpha->intermediate_value = cp_alpha(d) * 100.0f;
}

static float cp_clampf(float v, float lo, float hi) {
	float top = hi < lo ? lo : hi;
	return fminf(top, fmaxf(lo, v));
}

static void cp_clamp_hsv(ColorPickerData const *d, float *h, float *s, float *v) {
	*h = cp_clampf(*h, ( float ) d->visual.min_hue, ( float ) d->visual.max_hue);
	*s = cp_clampf(*s, ( float ) d->visual.min_sat / 100.0f, ( float ) d->visual.max_sat / 100.0f);
	*v = cp_clampf(*v, ( float ) d->visual.min_val / 100.0f, ( float ) d->visual.max_val / 100.0f);
}

static void cp_apply(ColorPickerData *d, FluxColor before, uint32_t keep, bool user) {
	cp_sync_sliders(d, keep);
	cp_write_fields(d, keep);
	if (!user || before.rgba == d->visual.color.rgba) return;
	flux_input_routeevent(
	  flux_store_host(d->store), d->node, XTK_EVENT_VALUE_CHANGED,
	  (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = ( int32_t ) d->visual.color.rgba}, XTK_EVENT_CAUSE_USER
	);
}

static void cp_set_hsv(ColorPickerData *d, float h, float s, float v, uint32_t keep) {
	FluxColor before = d->visual.color;
	cp_clamp_hsv(d, &h, &s, &v);
	d->visual.hue        = h;
	d->visual.saturation = s;
	d->visual.value      = v;
	d->visual.color      = flux_color_fromhsv(h, s, v, cp_alpha(d));
	cp_apply(d, before, keep, true);
}

static void cp_set_rgb(ColorPickerData *d, FluxColor rgb, uint32_t keep) {
	float h, s, v;
	flux_color_tohsv(rgb, &h, &s, &v);
	h = fminf(h, FLUX_CP_MAX_HUE);
	cp_set_hsv(d, h, s, v, keep);
}

static void cp_set_alpha(ColorPickerData *d, float alpha, uint32_t keep) {
	FluxColor before     = d->visual.color;
	d->visual.color.rgba = (before.rgba & 0xffffff00u) | ( uint32_t ) lroundf(alpha * 255.0f);
	cp_apply(d, before, keep, true);
}

static bool cp_parse(char const *text, int base, unsigned long *out) {
	if (!text [0]) return false;
	char *end = NULL;
	*out      = strtoul(text, &end, base);
	return *end == '\0';
}

static bool cp_field_valid(ColorPickerData const *d, int index, char const *text) {
	unsigned long v;
	if (!cp_parse(text, 10, &v)) return false;
	if (index < CP_HUE) return v <= 255u;
	int lo = index == CP_HUE ? d->visual.min_hue : (index == CP_SATURATION ? d->visual.min_sat : d->visual.min_val);
	int hi = index == CP_HUE ? d->visual.max_hue : (index == CP_SATURATION ? d->visual.max_sat : d->visual.max_val);
	if (hi < lo) hi = lo;
	return ( int ) v >= lo && ( int ) v <= hi;
}

static void cp_rgb_changed(ColorPickerData *d) {
	FluxColor rgb = flux_color_rgba(
	  ( uint8_t ) atoi(cp_text(d, CP_RED)), ( uint8_t ) atoi(cp_text(d, CP_GREEN)),
	  ( uint8_t ) atoi(cp_text(d, CP_BLUE)), 255
	);
	cp_set_rgb(d, rgb, CP_KEEP_RGB);
}

static void cp_hsv_changed(ColorPickerData *d) {
	cp_set_hsv(
	  d, ( float ) atoi(cp_text(d, CP_HUE)), atoi(cp_text(d, CP_SATURATION)) / 100.0f,
	  atoi(cp_text(d, CP_VALUE)) / 100.0f, CP_KEEP_HSV
	);
}

static void cp_alpha_text(ColorPickerData *d) {
	FluxTextBoxState *td = cp_textbox(d, CP_ALPHA);
	char              text [16];
	snprintf(text, sizeof(text), "%s", cp_text(d, CP_ALPHA));
	size_t n = strlen(text);
	if (!n || text [n - 1] != '%') {
		uint32_t caret = td ? td->cursor_position : 0;
		snprintf(text + n, sizeof(text) - n, "%%");
		cp_write(d, CP_ALPHA, text);
		if (td) td->cursor_position = td->selection_start = td->selection_end = caret;
		n = strlen(text);
	}
	text [n - 1] = '\0';
	unsigned long v;
	d->valid = cp_parse(text, 10, &v) && v <= 100u;
	if (d->valid) cp_set_alpha(d, v / 100.0f, 1u << CP_ALPHA);
}

static void cp_hex_text(ColorPickerData *d) {
	FluxTextBoxState *td = cp_textbox(d, CP_HEX);
	char              text [16];
	snprintf(text, sizeof(text), "%s", cp_text(d, CP_HEX));
	if (text [0] != '#') {
		char fixed [17];
		snprintf(fixed, sizeof(fixed), "#%s", text);
		cp_write(d, CP_HEX, fixed);
		snprintf(text, sizeof(text), "%s", fixed);
		if (td) td->cursor_position = td->selection_start = td->selection_end = ( uint32_t ) strlen(text);
	}
	unsigned long v;
	d->valid = cp_parse(text + 1, 16, &v);
	if (!d->valid) return;
	uint32_t hex = ( uint32_t ) v;
	cp_set_rgb(d, flux_color_rgba(hex >> 16 & 255u, hex >> 8 & 255u, hex & 255u, 255), 1u << CP_HEX);
	cp_set_alpha(d, d->visual.alpha ? (hex >> 24) / 255.0f : 1.0f, 1u << CP_HEX);
}

static void cp_field_changed(void *ctx, char const *text) {
	ColorField      *field = ctx;
	ColorPickerData *d     = field->owner;
	if (d->updating) return;
	if (field->index == CP_ALPHA) {
		cp_alpha_text(d);
		return;
	}
	if (field->index == CP_HEX) {
		cp_hex_text(d);
		return;
	}
	d->valid = cp_field_valid(d, field->index, text);
	if (!d->valid) return;
	if (field->index < CP_HUE) cp_rgb_changed(d);
	else cp_hsv_changed(d);
}

static void cp_field_focus(void *ctx) {
	ColorField      *field = ctx;
	ColorPickerData *d     = field->owner;
	if (field->on_focus) field->on_focus(field->on_focus_ctx);
	d->valid = true;
	snprintf(d->previous, sizeof(d->previous), "%s", cp_text(d, field->index));
}

static void cp_field_blur(void *ctx) {
	ColorField      *field = ctx;
	ColorPickerData *d     = field->owner;
	if (field->on_blur) field->on_blur(field->on_blur_ctx);
	if (!d->valid) cp_write(d, field->index, d->previous);
	d->valid = true;
	cp_sync_sliders(d, 0);
	cp_write_fields(d, 0);
}

static void cp_third_changed(void *ctx, float value) {
	ColorPickerData *d = ctx;
	if (d->updating) return;
	float h = d->visual.hue, s = d->visual.saturation, v = d->visual.value;
	int   c = flux_cp_thirdchannel(d->visual.spectrum);
	if (c == 0) h = value;
	else if (c == 1) s = value / 100.0f;
	else v = value / 100.0f;
	cp_set_hsv(d, h, s, v, CP_KEEP_THIRD);
}

static void cp_alpha_changed(void *ctx, float value) {
	ColorPickerData *d = ctx;
	if (!d->updating) cp_set_alpha(d, value / 100.0f, CP_KEEP_ALPHA);
}

static bool cp_alpha_key(void *ctx, FluxKey key, bool down) {
	ColorPickerData *d     = ctx;
	bool             lower = key == FLUX_KEY_LEFT || key == FLUX_KEY_DOWN;
	bool             arrow = lower || key == FLUX_KEY_RIGHT || key == FLUX_KEY_UP;
	if (!down || !arrow || !flux_key_held(FLUX_KEY_CONTROL))
		return d->alpha_key && d->alpha_key(d->alpha_key_ctx, key, down);
	float a = cp_alpha(d) * 100.0f;
	a       = lower ? ceilf((a - 10.0f) / 10.0f) * 10.0f : floorf((a + 10.0f) / 10.0f) * 10.0f;
	cp_set_alpha(d, fminf(100.0f, fmaxf(0.0f, a)) / 100.0f, 0);
	return true;
}

#define CP_TIP_LIFT 16.0f

static char const *cp_name(FluxColor color) {
	uint32_t v = color.rgba;
	return flux_color_name(( uint8_t ) (v >> 24), ( uint8_t ) (v >> 16 & 255u), ( uint8_t ) (v >> 8 & 255u));
}

static char const *cp_hsv_name(double const *hsv) {
	return cp_name(flux_color_fromhsv(( float ) hsv [0], ( float ) hsv [1], ( float ) hsv [2], 1.0f));
}

static void cp_named(double *hsv, int c, bool lower, bool wrap) {
	flux_color_nextnamed(hsv, c, lower, wrap, FLUX_CP_MAX_HUE);
}

static void cp_point(ColorPickerData *d, float x, float y) {
	float u, y_frac, h, s, v;
	if (d->visual.shape == XTK_SPECTRUM_RING) {
		float r   = FLUX_CP_SPECTRUM * 0.5f;
		float dx  = x - r;
		float dy  = (y - FLUX_CP_PAD) - r;
		float df  = fminf(1.0f, hypotf(dx, dy) / r);
		float ang = atan2f(dy, dx);
		if (ang < 0.0f) ang += 6.2831853f;
		u      = ang / 6.2831853f;
		y_frac = 1.0f - df;
	}
	else {
		float span = FLUX_CP_SPECTRUM - 1.0f;
		u          = fminf(span, fmaxf(0.0f, roundf(x))) / span;
		y_frac     = fminf(span, fmaxf(0.0f, roundf(y - FLUX_CP_PAD))) / span;
	}
	flux_cp_hsvfromuv(&d->visual, u, y_frac, &h, &s, &v);
	cp_set_hsv(d, h, s, v, 0);
}

static void cp_pointer(void *ctx, float x, float y) {
	ColorPickerData *d = ctx;
	if (d->dragging) cp_point(d, x, y);
}

static bool cp_hit_spectrum(ColorPickerData const *d, float x, float y) {
	if (!d->visual.spectrum_vis) return false;
	return x >= 0.0f && x < FLUX_CP_SPECTRUM && y >= FLUX_CP_PAD && y < FLUX_CP_PAD + FLUX_CP_SPECTRUM;
}

static void cp_press(void *ctx, float x, float y, int clicks) {
	( void ) clicks;
	ColorPickerData *d  = ctx;
	FluxNodeRec     *nd = flux_store_find(d->store, d->node);
	d->dragging         = cp_hit_spectrum(d, x, y);
	d->visual.large     = d->dragging && nd && nd->state.pointer_type != FLUX_POINTER_MOUSE;
	if (d->dragging) cp_point(d, x, y);
}

static void cp_release(void *ctx) {
	ColorPickerData *d = ctx;
	d->dragging        = false;
	d->visual.large    = false;
}

static float cp_step(float now, float step, bool lower, float lo, float hi) {
	if (hi <= lo) return lo;
	float next = now + (lower ? -step : step);
	if (next < lo) next = now <= lo ? hi : lo;
	if (next > hi) next = now >= hi ? lo : hi;
	return next;
}

static int cp_axis_channel(uint8_t spectrum, bool horizontal) {
	if (horizontal) {
		if (spectrum == XTK_SPECTRUM_HUE_SATURATION || spectrum == XTK_SPECTRUM_HUE_VALUE) return 0;
		if (spectrum == XTK_SPECTRUM_SATURATION_VALUE || spectrum == XTK_SPECTRUM_SATURATION_HUE) return 1;
		return 2;
	}
	if (spectrum == XTK_SPECTRUM_SATURATION_HUE || spectrum == XTK_SPECTRUM_VALUE_HUE) return 0;
	if (spectrum == XTK_SPECTRUM_HUE_SATURATION || spectrum == XTK_SPECTRUM_VALUE_SATURATION) return 1;
	return 2;
}

static bool cp_key_target(ColorPickerData const *d, FluxKey key, int *c, bool *lower) {
	if (!d->visual.spectrum_vis) return false;
	bool horizontal = key == FLUX_KEY_LEFT || key == FLUX_KEY_RIGHT;
	if (!horizontal && key != FLUX_KEY_UP && key != FLUX_KEY_DOWN) return false;
	*c     = cp_axis_channel(d->visual.spectrum, horizontal);
	*lower = *c == 0 ? (key == FLUX_KEY_LEFT || key == FLUX_KEY_UP) : (key == FLUX_KEY_RIGHT || key == FLUX_KEY_DOWN);
	if (horizontal && d->visual.spectrum == XTK_SPECTRUM_SATURATION_VALUE) *lower = !*lower;
	return true;
}

static bool cp_key(void *ctx, FluxKey key, bool down) {
	ColorPickerData *d     = ctx;
	int              c     = 0;
	bool             lower = false;
	if (!down || !cp_key_target(d, key, &c, &lower)) return false;
	double hsv [3] = {d->visual.hue, d->visual.saturation, d->visual.value};
	if (flux_key_held(FLUX_KEY_CONTROL)) {
		cp_named(hsv, c, lower, true);
		cp_set_hsv(d, ( float ) hsv [0], ( float ) hsv [1], ( float ) hsv [2], 0);
		return true;
	}
	float lo    = ( float ) (c == 0 ? d->visual.min_hue : (c == 1 ? d->visual.min_sat : d->visual.min_val));
	float hi    = ( float ) (c == 0 ? d->visual.max_hue : (c == 1 ? d->visual.max_sat : d->visual.max_val));
	float scale = c == 0 ? 1.0f : 100.0f;
	hsv [c]     = cp_step(( float ) hsv [c] * scale, 1.0f, lower, lo, hi < lo ? lo : hi) / scale;
	cp_set_hsv(d, ( float ) hsv [0], ( float ) hsv [1], ( float ) hsv [2], 0);
	return true;
}

static int  cp_third_channel(ColorPickerData const *d) { return flux_cp_thirdchannel(d->visual.spectrum); }

static bool cp_third_key(void *ctx, FluxKey key, bool down) {
	ColorPickerData *d     = ctx;
	bool             lower = key == FLUX_KEY_LEFT || key == FLUX_KEY_DOWN;
	bool             arrow = lower || key == FLUX_KEY_RIGHT || key == FLUX_KEY_UP;
	if (!down || !arrow || !flux_key_held(FLUX_KEY_CONTROL))
		return d->third_key && d->third_key(d->third_key_ctx, key, down);
	double hsv [3] = {d->visual.hue, d->visual.saturation, d->visual.value};
	cp_named(hsv, cp_third_channel(d), lower, false);
	cp_set_hsv(d, ( float ) hsv [0], ( float ) hsv [1], ( float ) hsv [2], 0);
	return true;
}

static FluxRect cp_thumb(ColorPickerData *d, XentNodeId node) {
	XentRect         r  = {0};
	FluxSliderState *sd = cp_slider(d, node);
	if (!sd) return (FluxRect) {0};
	xent_layout_rect(d->ctx, node, &r);
	float f  = (sd->current_value - sd->min_value) / fmaxf(sd->max_value - sd->min_value, 1e-6f);
	float cx = 9.0f + fmaxf(0.0f, r.w - 18.0f) * f, cy = r.h * 0.5f;
	return (FluxRect) {cx - 9.0f, cy - 9.0f, 18.0f, 18.0f};
}

static void cp_third_text(ColorPickerData *d, char *text, size_t cap) {
	static char const *const labels [3] = {"Hue", "Saturation", "Value"};
	FluxSliderState         *sd         = cp_slider(d, d->third);
	int                      c          = cp_third_channel(d);
	float                    value      = sd ? sd->current_value : 0.0f;
	double                   hsv [3]    = {d->visual.hue, d->visual.saturation, d->visual.value};
	hsv [c]                             = c == 0 ? value : value / 100.0;
	snprintf(text, cap, "%s %ld (%s)", labels [c], lroundf(value), cp_hsv_name(hsv));
}

static void cp_alpha_tip_text(ColorPickerData *d, char *text, size_t cap) {
	FluxSliderState *sd = cp_slider(d, d->alpha_slider);
	snprintf(text, cap, "%ld%% opacity", lroundf(sd ? sd->current_value : 0.0f));
}

static bool
cp_slider_tip(ColorPickerData *d, XentNodeId node, char *text, size_t cap, FluxRect *local, FluxPlacement *placement) {
	FluxRect thumb = cp_thumb(d, node);
	if (node == d->third) cp_third_text(d, text, cap);
	else cp_alpha_tip_text(d, text, cap);
	*local     = (FluxRect) {thumb.x, thumb.y - CP_TIP_LIFT, thumb.w, thumb.h + CP_TIP_LIFT};
	*placement = FLUX_PLACEMENT_TOP;
	return true;
}

static bool cp_third_tip(void *ctx, char *text, size_t cap, FluxRect *local, FluxPlacement *placement) {
	ColorPickerData *d = ctx;
	return cp_slider_tip(d, d->third, text, cap, local, placement);
}

static bool cp_alpha_tip(void *ctx, char *text, size_t cap, FluxRect *local, FluxPlacement *placement) {
	ColorPickerData *d = ctx;
	return cp_slider_tip(d, d->alpha_slider, text, cap, local, placement);
}

static char const *cp_hover_tip(ColorPickerData *d, XentNodeId node, float x, float y) {
	FluxRect thumb = cp_thumb(d, node);
	bool     over  = x >= thumb.x && x < thumb.x + thumb.w && y >= thumb.y && y < thumb.y + thumb.h;
	if (!over) return NULL;
	if (node == d->third) cp_third_text(d, d->tip, sizeof(d->tip));
	else cp_alpha_tip_text(d, d->tip, sizeof(d->tip));
	return d->tip;
}

static char const *cp_third_hover(void *ctx, float x, float y) {
	ColorPickerData *d = ctx;
	return cp_hover_tip(d, d->third, x, y);
}

static char const *cp_alpha_hover(void *ctx, float x, float y) {
	ColorPickerData *d = ctx;
	return cp_hover_tip(d, d->alpha_slider, x, y);
}

static bool cp_spectrum_tip(void *ctx, char *text, size_t cap, FluxRect *local, FluxPlacement *placement) {
	ColorPickerData *d = ctx;
	if (!d->visual.spectrum_vis) return false;
	float u, y_frac, px, py;
	flux_cp_uvfromhsv(&d->visual, &u, &y_frac);
	if (d->visual.shape == XTK_SPECTRUM_RING) {
		float r   = FLUX_CP_SPECTRUM * 0.5f;
		float ang = u * 6.2831853f;
		float df  = 1.0f - y_frac;
		px        = r + cosf(ang) * r * df;
		py        = FLUX_CP_PAD + r + sinf(ang) * r * df;
	}
	else {
		float span = FLUX_CP_SPECTRUM - 1.0f;
		px         = u * span;
		py         = FLUX_CP_PAD + y_frac * span;
	}
	snprintf(text, cap, "%s", cp_name(d->visual.color));
	*local     = (FluxRect) {px - 8.0f, py - 8.0f - CP_TIP_LIFT, 16.0f, 16.0f + CP_TIP_LIFT};
	*placement = FLUX_PLACEMENT_TOP;
	return true;
}

static void cp_representation(void *ctx, int index) {
	ColorPickerData *d = ctx;
	d->visual.hsv      = index == 1;
	d->dirty           = true;
}

static void cp_uia_range(FluxStore *store, XentNodeId node, double value) {
	flux_prop_slidervalue(store, node, ( float ) value);
}

static XentNodeId cp_slider_init(ColorPickerData *d, void (*on_change)(void *, float)) {
	XentNodeId       node = flux_slider_init(&(FluxSliderDesc) {
	  .ctx       = d->ctx,
	  .store     = d->store,
	  .parent    = d->node,
	  .max       = 100,
	  .value     = 100,
	  .on_change = on_change,
	  .userdata  = d});
	FluxSliderState *sd   = node == XENT_NODE_INVALID ? NULL : cp_slider(d, node);
	if (sd) sd->color_picker = true;
	return node;
}

static bool cp_field_init(ColorPickerData *d, FluxControlEnv const *env, int i) {
	d->binding [i] = (ColorField) {.owner = d, .index = i};
	d->field [i]
	  = env->app
	    ? flux_app_createtextbox(&(FluxAppTextBoxDesc) {env->app, d->node, NULL, cp_field_changed, &d->binding [i]})
	    : flux_textbox_init(&(FluxTextBoxDesc) {d->ctx, d->store, d->node, NULL, cp_field_changed, &d->binding [i]});
	FluxNodeRec *nd = d->field [i] == XENT_NODE_INVALID ? NULL : flux_store_find(d->store, d->field [i]);
	if (!nd) return false;
	(( FluxTextBoxState * ) nd->component_data)->max_length = kMaxLength [i];
	d->binding [i].on_focus                                 = nd->behavior.on_focus;
	d->binding [i].on_focus_ctx                             = nd->behavior.on_focus_ctx;
	d->binding [i].on_blur                                  = nd->behavior.on_blur;
	d->binding [i].on_blur_ctx                              = nd->behavior.on_blur_ctx;
	nd->behavior.on_focus                                   = cp_field_focus;
	nd->behavior.on_focus_ctx                               = &d->binding [i];
	nd->behavior.on_blur                                    = cp_field_blur;
	nd->behavior.on_blur_ctx                                = &d->binding [i];
	return true;
}

static void cp_more_toggle(void *ctx) {
	ColorPickerData *d = ctx;
	d->visual.opened   = !d->visual.opened;
	d->dirty           = true;
	xent_sem_setlabel(d->ctx, d->more, d->visual.opened ? "Less" : "More");
}

static ColorPickerData *cp_of_child(FluxStore *store, XentNodeId child) {
	return cp_data(store, xent_node_parent(flux_store_ctx(store), child));
}

static char const *cp_uia_spectrum_value(FluxStore *store, XentNodeId node) {
	ColorPickerData *d = cp_of_child(store, node);
	if (!d) return NULL;
	snprintf(
	  d->uia_value, sizeof(d->uia_value), "%s, Hue %ld, Saturation %ld, Value %ld", cp_name(d->visual.color),
	  lroundf(d->visual.hue), lroundf(d->visual.saturation * 100.0f), lroundf(d->visual.value * 100.0f)
	);
	return d->uia_value;
}

static void cp_uia_spectrum_set(FluxStore *store, XentNodeId node, char const *text) {
	ColorPickerData *d   = cp_of_child(store, node);
	char            *end = NULL;
	size_t           len = text ? strlen(text) : 0u;
	unsigned long    hex = len > 1 && text [0] == '#' ? strtoul(text + 1, &end, 16) : 0ul;
	if (!d || !end || *end || (len != 7 && len != 9)) return;
	uint32_t alpha = len == 9 ? ( uint32_t ) (hex >> 24) : 255u;
	cp_set_rgb(d, (FluxColor) {(( uint32_t ) hex & 0xffffffu) << 8 | 255u}, 0);
	cp_set_alpha(d, ( float ) alpha / 255.0f, 0);
}

static char const *cp_uia_third_value(FluxStore *store, XentNodeId node) {
	ColorPickerData *d  = cp_of_child(store, node);
	FluxSliderState *sd = d ? cp_slider(d, node) : NULL;
	if (!sd) return NULL;
	snprintf(d->uia_third, sizeof(d->uia_third), "%ld, %s", lroundf(sd->current_value), cp_name(d->visual.color));
	return d->uia_third;
}

static int cp_uia_more_state(FluxStore *store, XentNodeId node) {
	ColorPickerData *d = cp_of_child(store, node);
	return d && d->visual.opened ? 1 : 0;
}

static void cp_uia_more_toggle(FluxStore *store, XentNodeId node) {
	ColorPickerData *d = cp_of_child(store, node);
	if (d) cp_more_toggle(d);
}

static FluxUiaHooks const cp_uia_spectrum = {
  .role     = FLUX_UIA_SLIDER,
  .patterns = FLUX_UIA_P_VALUE,
  .klass    = L"Microsoft.UI.Xaml.Controls.Primitives.ColorSpectrum",
  .lctype   = L"2D slider",
  .help     = L"2D navigation with arrow keys",
  .text     = cp_uia_spectrum_value,
  .set_text = cp_uia_spectrum_set};
static FluxUiaHooks const cp_uia_more = {
  .role         = FLUX_UIA_BUTTON,
  .patterns     = FLUX_UIA_P_TOGGLE,
  .klass        = L"ToggleButton",
  .help         = L"Invoke to show or hide the text entry fields.",
  .toggle_state = cp_uia_more_state,
  .toggle       = cp_uia_more_toggle};

XentNodeId flux_colorpicker_uiadelegate(FluxStore *store, XentNodeId node) {
	ColorPickerData *d = cp_data(store, node);
	return d ? d->spectrum : XENT_NODE_INVALID;
}

static bool cp_more_key(void *ctx, FluxKey key, bool down) {
	if (!down || (key != FLUX_KEY_SPACE && key != FLUX_KEY_ENTER)) return false;
	cp_more_toggle(ctx);
	return true;
}

static bool cp_more_init(ColorPickerData *d) {
	d->more         = flux_factory_createnode(d->ctx, d->store, d->node, FLUX_CONTROL_CONTAINER);
	FluxNodeRec *nd = d->more == XENT_NODE_INVALID ? NULL : flux_store_find(d->store, d->more);
	if (!nd) return false;
	nd->behavior.on_click     = cp_more_toggle;
	nd->behavior.on_click_ctx = d;
	nd->behavior.on_key       = cp_more_key;
	nd->behavior.on_key_ctx   = d;
	xent_sem_setrole(d->ctx, d->more, XENT_SEM_ROLE_BUTTON);
	xent_sem_setlabel(d->ctx, d->more, "More");
	return true;
}

static void cp_uia_parts(ColorPickerData *d) {
	d->spectrum = flux_uia_part(d->ctx, d->store, d->node, d->node, 0);
	flux_uia_parthooks(d->store, d->spectrum, &cp_uia_spectrum);
	flux_uia_partlabel(d->ctx, d->spectrum, "Color picker", true);
	flux_uia_partplace(
	  d->ctx, d->spectrum, (XentRect) {0.0f, FLUX_CP_PAD, FLUX_CP_SPECTRUM, FLUX_CP_SPECTRUM}, (XentPoint) {0}
	);
	FluxNodeRec *more = flux_store_find(d->store, d->more);
	if (more) more->uia = &cp_uia_more;
	xent_sem_setlabel(d->ctx, d->combo, "Color model");
	if (d->spectrum && d->third) xent_node_move(d->ctx, d->node, d->spectrum, d->third);
}

static void cp_slider_hooks(
  ColorPickerData *d, XentNodeId node, bool (*tip)(void *, char *, size_t, FluxRect *, FluxPlacement *),
  char const *(*hover)( void *, float, float )
) {
	FluxNodeRec *nd = flux_store_find(d->store, node);
	if (!nd) return;
	nd->behavior.auto_tooltip     = tip;
	nd->behavior.auto_tooltip_ctx = d;
	nd->behavior.tooltip_at       = hover;
	nd->behavior.tooltip_at_ctx   = d;
}

static bool cp_children(ColorPickerData *d, FluxControlEnv const *env) {
	static char const *const choices [2] = {"RGB", "HSV"};
	d->third                             = cp_slider_init(d, cp_third_changed);
	d->alpha_slider                      = cp_slider_init(d, cp_alpha_changed);
	d->combo                             = flux_combo_init(&(FluxComboBoxDesc) {
	  .ctx            = d->ctx,
	  .store          = d->store,
	  .parent         = d->node,
	  .window         = env->window,
	  .text           = env->text,
	  .theme          = env->theme,
	  .app            = env->app,
	  .input          = env->input,
	  .items          = choices,
	  .item_count     = 2,
	  .selected_index = 0,
	  .on_select      = cp_representation,
	  .userdata       = d});
	if (d->third == XENT_NODE_INVALID
	    || d->alpha_slider == XENT_NODE_INVALID
	    || d->combo == XENT_NODE_INVALID
	    || !cp_more_init(d))
		return false;
	FluxNodeRec *alpha         = flux_store_find(d->store, d->alpha_slider);
	d->alpha_key               = alpha->behavior.on_key;
	d->alpha_key_ctx           = alpha->behavior.on_key_ctx;
	alpha->behavior.on_key     = cp_alpha_key;
	alpha->behavior.on_key_ctx = d;
	cp_slider_hooks(d, d->third, cp_third_tip, cp_third_hover);
	cp_slider_hooks(d, d->alpha_slider, cp_alpha_tip, cp_alpha_hover);
	FluxNodeRec *third         = flux_store_find(d->store, d->third);
	d->third_key               = third->behavior.on_key;
	d->third_key_ctx           = third->behavior.on_key_ctx;
	third->behavior.on_key     = cp_third_key;
	third->behavior.on_key_ctx = d;
	for (int i = 0; i < CP_FIELDS; ++i)
		if (!cp_field_init(d, env, i)) return false;
	cp_uia_parts(d);
	return true;
}

static void cp_destroy(void *component_data) { free(component_data); }

XentNodeId  flux_colorpicker_init(XentCtx *ctx, FluxStore *store, FluxControlEnv const *env) {
	XentNodeId node = flux_factory_createnode(ctx, store, XENT_NODE_INVALID, FLUX_CONTROL_COLOR_PICKER);
	if (node == XENT_NODE_INVALID) return node;
	FluxNodeRec     *nd = flux_store_find(store, node);
	ColorPickerData *d  = calloc(1, sizeof(*d));
	if (!d || !nd) {
		free(d);
		return flux_factory_failnode(ctx, store, node);
	}
	*d = (ColorPickerData) {
	  .ctx    = ctx,
	  .store  = store,
	  .node   = node,
	  .dirty  = true,
	  .valid  = true,
	  .visual = {
				 .color             = {0xffffffffu},
				 .value             = 1.0f,
				 .max_hue           = 359,
				 .max_sat           = 100,
				 .max_val           = 100,
				 .spectrum_vis      = true,
				 .preview_vis       = true,
				 .slider_vis        = true,
				 .alpha_slider_vis  = true,
				 .channel_input_vis = true,
				 .alpha_input_vis   = true,
				 .hex_input_vis     = true}
    };
	nd->component_data               = d;
	nd->destroy_component_data       = cp_destroy;
	nd->behavior.on_pointer_down     = cp_press;
	nd->behavior.on_pointer_down_ctx = d;
	nd->behavior.on_pointer_move     = cp_pointer;
	nd->behavior.on_pointer_move_ctx = d;
	nd->behavior.on_click            = cp_release;
	nd->behavior.on_click_ctx        = d;
	nd->behavior.on_cancel           = cp_release;
	nd->behavior.on_cancel_ctx       = d;
	nd->behavior.on_key              = cp_key;
	nd->behavior.on_key_ctx          = d;
	nd->behavior.auto_tooltip        = cp_spectrum_tip;
	nd->behavior.auto_tooltip_ctx    = d;
	xent_setproto(ctx, node, XENT_PROTOCOL_ABSOLUTE);
	xent_setsize(ctx, node, (XentSize) {FLUX_CP_CONTENT_W, flux_colorpicker_geomof(&d->visual).height});
	xent_setminsize(ctx, node, (XentSize) {FLUX_CP_CONTENT_W, 0});
	xent_setmaxsize(ctx, node, (XentSize) {392, NAN});
	xent_setfocusable(ctx, node, true);
	xent_sem_setlabel(ctx, node, "color spectrum");
	if (!cp_children(d, env)) return flux_factory_failnode(ctx, store, node);
	cp_apply(d, d->visual.color, 0, false);
	return node;
}

void flux_colorpicker_retarget(XentCtx *ctx, FluxStore *store, XentNodeId node) {
	ColorPickerData *d = cp_data(store, node);
	if (!d) return;
	d->ctx   = ctx;
	d->store = store;
	d->node  = node;
	d->dirty = true;
}

static void cp_place(ColorPickerData *d, XentNodeId node, FluxRect rect, bool visible, bool enabled) {
	xent_setcollapsed(d->ctx, node, !visible);
	xent_setminsize(d->ctx, node, (XentSize) {0, 0});
	xent_setpos(d->ctx, node, (XentPoint) {rect.x, rect.y});
	xent_setsize(d->ctx, node, (XentSize) {visible ? rect.w : 0, visible ? rect.h : 0});
	xent_setfocusable(d->ctx, node, visible && enabled);
	xent_sem_setenabled(d->ctx, node, enabled);
}

static FluxUiaHooks const cp_uia_third = {
  .role      = FLUX_UIA_SLIDER,
  .patterns  = FLUX_UIA_P_RANGE | FLUX_UIA_P_VALUE,
  .klass     = L"Slider",
  .text      = cp_uia_third_value,
  .set_range = cp_uia_range,
  .orient    = flux_slider_uiaorient,
  .steps     = flux_slider_uiasteps};
static FluxUiaHooks const cp_uia_alpha = {
  .role      = FLUX_UIA_SLIDER,
  .patterns  = FLUX_UIA_P_RANGE,
  .klass     = L"Slider",
  .set_range = cp_uia_range,
  .orient    = flux_slider_uiaorient,
  .steps     = flux_slider_uiasteps};

static void cp_uia_labels(ColorPickerData *d) {
	static char const *const names [CP_FIELDS]
	  = {"Red", "Green", "Blue", "Hue", "Saturation", "Value (Brightness)", "Opacity", NULL};
	static char const *const third [3] = {"Hue", "Saturation", "Value (Brightness)"};
	int                      channel   = flux_cp_thirdchannel(d->visual.spectrum);
	FluxNodeRec             *t = flux_store_find(d->store, d->third), *a = flux_store_find(d->store, d->alpha_slider);
	if (t) t->uia = &cp_uia_third;
	if (a) a->uia = &cp_uia_alpha;
	flux_uia_partlabel(d->ctx, d->third, third [channel], xent_sem_enabled(d->ctx, d->third));
	flux_uia_partlabel(d->ctx, d->alpha_slider, "Opacity", xent_sem_enabled(d->ctx, d->alpha_slider));
	for (int i = 0; i < CP_FIELDS; ++i) {
		char const *name = names [i] ? names [i] : (d->visual.hsv ? "HSV hex" : "RGB hex");
		flux_uia_partlabel(d->ctx, d->field [i], name, xent_sem_enabled(d->ctx, d->field [i]));
	}
}

void flux_colorpicker_sync(XentNodeId node, FluxNodeRec *nd) {
	ColorPickerData *d = nd->component_data;
	if (!d) return;
	bool enabled = xent_sem_enabled(d->ctx, node);
	if (!d->dirty && d->layout_enabled == enabled) return;
	d->dirty                  = false;
	d->layout_enabled         = enabled;
	bool                alpha = d->visual.alpha;
	FluxColorPickerGeom g     = flux_colorpicker_geomof(&d->visual);
	float               w     = FLUX_CP_CONTENT_W;
	float               sp    = d->visual.spectrum_vis ? FLUX_CP_SPECTRUM : 0.0f;
	xent_setfocusable(d->ctx, node, d->visual.spectrum_vis && enabled);
	xent_setcollapsed(d->ctx, d->spectrum, !d->visual.spectrum_vis);
	flux_uia_partplace(d->ctx, d->spectrum, (XentRect) {0.0f, FLUX_CP_PAD, sp, sp}, (XentPoint) {0});
	cp_place(d, d->third, (FluxRect) {0, g.third_y, w, FLUX_CP_SLIDER_H}, g.third_vis, enabled);
	cp_place(d, d->alpha_slider, (FluxRect) {0, g.alpha_y, w, FLUX_CP_SLIDER_H}, g.alpha_slider_vis, enabled);
	cp_place(d, d->more, (FluxRect) {w - FLUX_CP_MORE_W, g.more_y, FLUX_CP_MORE_W, FLUX_CP_ROW_H}, g.more_vis, enabled);
	cp_place(d, d->combo, (FluxRect) {0, g.entries_y, FLUX_CP_FIELD_W, FLUX_CP_ROW_H}, g.combo_vis, enabled);
	cp_place(d, d->field [CP_HEX], (FluxRect) {g.hex_x, g.entries_y, FLUX_CP_HEX_W, FLUX_CP_ROW_H}, g.hex_vis, enabled);
	for (int i = 0; i < 3; ++i) {
		FluxRect row = {0, flux_colorpicker_rowy(&g, i), FLUX_CP_FIELD_W, FLUX_CP_ROW_H};
		cp_place(d, d->field [CP_RED + i], row, g.channels_vis && !d->visual.hsv, enabled);
		cp_place(d, d->field [CP_HUE + i], row, g.channels_vis && d->visual.hsv, enabled);
	}
	cp_place(
	  d, d->field [CP_ALPHA], (FluxRect) {0, g.alpha_row_y, FLUX_CP_FIELD_W, FLUX_CP_ROW_H}, g.alpha_input_vis, enabled
	);
	FluxTextBoxState *hex = cp_textbox(d, CP_HEX);
	if (hex) hex->max_length = alpha ? 9u : 7u;
	cp_uia_labels(d);
	xent_seth(d->ctx, node, g.height);
}

static int16_t cp_clamp_i16(int32_t v, int32_t lo, int32_t hi) { return ( int16_t ) (v < lo ? lo : (v > hi ? hi : v)); }

static bool    cp_set_vis(ColorPickerData *d, XtkPropertyId property, bool b) {
	switch (property) {
	case XTK_PROP_ALPHA_ENABLED         : d->visual.alpha = b; return true;
	case XTK_PROP_MORE_BUTTON_VISIBLE   : d->visual.more_button = b; return true;
	case XTK_PROP_SPECTRUM_VISIBLE      : d->visual.spectrum_vis = b; return true;
	case XTK_PROP_COLOR_PREVIEW_VISIBLE : d->visual.preview_vis = b; return true;
	case XTK_PROP_COLOR_SLIDER_VISIBLE  : d->visual.slider_vis = b; return true;
	case XTK_PROP_ALPHA_SLIDER_VISIBLE  : d->visual.alpha_slider_vis = b; return true;
	case XTK_PROP_CHANNEL_INPUT_VISIBLE : d->visual.channel_input_vis = b; return true;
	case XTK_PROP_ALPHA_INPUT_VISIBLE   : d->visual.alpha_input_vis = b; return true;
	case XTK_PROP_HEX_INPUT_VISIBLE     : d->visual.hex_input_vis = b; return true;
	case XTK_PROP_HAS_PREV_COLOR        : d->visual.has_previous_color = b; return true;
	default                             : return false;
	}
}

static bool cp_set_bound(ColorPickerData *d, XtkPropertyId property, int32_t v) {
	switch (property) {
	case XTK_PROP_MIN_HUE        : d->visual.min_hue = cp_clamp_i16(v, 0, 359); break;
	case XTK_PROP_MAX_HUE        : d->visual.max_hue = cp_clamp_i16(v, 0, 359); break;
	case XTK_PROP_MIN_SATURATION : d->visual.min_sat = cp_clamp_i16(v, 0, 100); break;
	case XTK_PROP_MAX_SATURATION : d->visual.max_sat = cp_clamp_i16(v, 0, 100); break;
	case XTK_PROP_MIN_VALUE      : d->visual.min_val = cp_clamp_i16(v, 0, 100); break;
	case XTK_PROP_MAX_VALUE      : d->visual.max_val = cp_clamp_i16(v, 0, 100); break;
	default                      : return false;
	}
	cp_clamp_hsv(d, &d->visual.hue, &d->visual.saturation, &d->visual.value);
	d->visual.color = flux_color_fromhsv(d->visual.hue, d->visual.saturation, d->visual.value, cp_alpha(d));
	return true;
}

bool flux_colorpicker_set(FluxStore *store, XentNodeId node, XtkPropertyId property, XtkValue const *value) {
	ColorPickerData *d = cp_data(store, node);
	if (!d) return false;
	if (property == XTK_PROP_COLOR && d->visual.color.rgba == value->u.color.rgba) return true;
	if (value->kind == XTK_VALUE_BOOL && cp_set_vis(d, property, value->u.b)) {
		d->dirty = true;
		cp_apply(d, d->visual.color, 0, false);
		return true;
	}
	if (value->kind == XTK_VALUE_I32 && cp_set_bound(d, property, value->u.i32)) {
		d->dirty = true;
		cp_apply(d, d->visual.color, 0, false);
		return true;
	}
	switch (property) {
	case XTK_PROP_COLOR :
		d->visual.color.rgba = value->u.color.rgba;
		flux_color_tohsv(d->visual.color, &d->visual.hue, &d->visual.saturation, &d->visual.value);
		cp_clamp_hsv(d, &d->visual.hue, &d->visual.saturation, &d->visual.value);
		break;
	case XTK_PROP_PREV_COLOR     : d->visual.previous_color.rgba = value->u.color.rgba; break;
	case XTK_PROP_SPECTRUM       : d->visual.spectrum = ( uint8_t ) value->u.u32; break;
	case XTK_PROP_SPECTRUM_SHAPE : d->visual.shape = ( uint8_t ) value->u.u32; break;
	default                      : return false;
	}
	d->dirty = true;
	cp_apply(d, d->visual.color, 0, false);
	return true;
}
