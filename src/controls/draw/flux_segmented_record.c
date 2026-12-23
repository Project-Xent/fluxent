#include "controls/draw/flux_control_record_internal.h"
#include "controls/draw/flux_control_draw.h"
#include "controls/state/flux_segmented_state.h"
#include "render/flux_anim.h"

#define SEG_PRESSED_SCALE 0.96f

typedef struct SegmentedAnim {
	float selected;
	float pill;
	float pill_opacity;
	float press;
} SegmentedAnim;

typedef struct SegmentedColors {
	FluxColor fill;
	FluxColor text;
	FluxColor pill;
} SegmentedColors;

static float segmented_ease(float t) { return flux_cubic_bezier(t, 0.0f, 0.0f, 0.0f, 1.0f); }

static float segmented_tween(FluxRenderCtx const *rc, FluxTween *tween, float target, double duration, bool spline) {
	float value = target;
	if (spline) tween->easing = segmented_ease;
	flux_rec_noteanimating(rc, flux_tween_update(tween, target, duration, rc->now, &value));
	return value;
}

static SegmentedAnim segmented_anim(FluxRenderCtx const *rc, FluxRenderSnap const *snap, bool pressed) {
	FluxSegmentedItemSnap const *s      = &snap->u.segmented;
	SegmentedAnim                target = {
	  s->selected ? 1.0f : 0.0f, s->selected ? (pressed ? 2.0f : 4.0f) : 1.0f, s->selected ? 1.0f : 0.0f,
	  pressed && !s->selected ? SEG_PRESSED_SCALE : 1.0f};
	FluxCacheEntry *ce = rc && rc->cache ? flux_rcache_ensure(rc->cache, snap->id) : NULL;
	if (!ce) return target;
	return (SegmentedAnim) {
	  segmented_tween(rc, &ce->check_anim, target.selected, FLUX_ANIM_DURATION_FAST, false),
	  segmented_tween(rc, &ce->slider_anim, target.pill, FLUX_ANIM_DURATION_NORMAL, true),
	  segmented_tween(rc, &ce->progress_anim, target.pill_opacity, FLUX_ANIM_DURATION_NORMAL, true),
	  segmented_tween(rc, &ce->press_anim, target.press, FLUX_ANIM_DURATION_NORMAL, true)};
}

static SegmentedColors
segmented_contrast(FluxContrastColors const *c, FluxSegmentedItemSnap const *s, FluxControlState const *state) {
	bool            hot    = state->hovered || state->pressed;
	SegmentedColors colors = {.pill = state->enabled ? c->highlight : c->gray_text};
	if (s->style != XTK_SEGMENTED_BUTTON) {
		bool lit    = hot || s->selected;
		colors.fill = lit ? c->highlight : c->button_face;
		colors.text = lit ? c->highlight_text : c->button_text;
		if (s->selected) colors.pill = state->enabled ? c->highlight_text : c->gray_text;
	}
	else if (!s->selected) {
		if (hot) colors.fill = c->highlight_text;
		colors.text = hot ? c->highlight : c->button_text;
	}
	else {
		colors.fill = state->pressed ? c->highlight_text : state->hovered ? c->button_text : c->highlight;
		colors.text = state->pressed ? c->highlight : state->hovered ? c->button_face : c->highlight_text;
	}
	if (!state->enabled) {
		colors.fill = (FluxColor) {0};
		colors.text = c->gray_text;
	}
	return colors;
}

static FluxColor
segmented_text(FluxThemeColors const *t, FluxSegmentedItemSnap const *s, FluxControlState const *state) {
	if (!state->enabled) return t->text_disabled;
	if (s->style == XTK_SEGMENTED_PIVOT)
		return state->pressed ? t->text_tertiary : state->hovered ? t->text_secondary : t->text_primary;
	if (s->style == XTK_SEGMENTED_BUTTON && s->selected)
		return state->pressed ? t->text_on_accent_secondary : t->text_on_accent_primary;
	return state->pressed ? t->text_secondary : t->text_primary;
}

static FluxColor
segmented_fill(FluxThemeColors const *t, FluxSegmentedItemSnap const *s, FluxControlState const *state) {
	if (s->style == XTK_SEGMENTED_PIVOT) return (FluxColor) {0};
	if (s->selected) {
		if (s->style == XTK_SEGMENTED_DEFAULT) return state->enabled ? t->ctrl_fill_default : t->ctrl_fill_disabled;
		if (!state->enabled) return t->accent_disabled;
		return state->pressed ? t->accent_tertiary : state->hovered ? t->accent_secondary : t->accent_default;
	}
	if (!state->enabled) return s->style == XTK_SEGMENTED_DEFAULT ? t->ctrl_fill_disabled : (FluxColor) {0};
	if (state->pressed) return t->subtle_fill_tertiary;
	return state->hovered ? t->subtle_fill_secondary : (FluxColor) {0};
}

static SegmentedColors
segmented_colors(FluxThemeColors const *t, FluxSegmentedItemSnap const *s, FluxControlState const *state) {
	if (t->contrast.active) return segmented_contrast(&t->contrast, s, state);
	FluxColor pill = t->accent_default;
	if (!state->enabled) pill = t->accent_disabled;
	else if (s->style == XTK_SEGMENTED_DEFAULT && state->pressed) pill = t->accent_tertiary;
	else if (s->style == XTK_SEGMENTED_DEFAULT && state->hovered) pill = t->accent_secondary;
	return (SegmentedColors) {segmented_fill(t, s, state), segmented_text(t, s, state), pill};
}

static FluxColor segmented_fade(FluxColor color, float opacity) {
	return (FluxColor) {(color.rgba & 0xffffff00u) | ( uint32_t ) (( float ) (color.rgba & 0xffu) * opacity)};
}

static bool
segmented_hover(XentDlBuilder *b, FluxSegmentedItemSnap const *s, FluxRect const *bounds, FluxColor fill, float scale) {
	bool     top   = s->layout == FLUX_SEGMENTED_ICON_TOP;
	float    left  = !top && s->first ? 4.0f : 2.0f;
	float    right = !top && s->last && !s->first ? 4.0f : 2.0f;
	float    w = bounds->w - left - right, h = bounds->h - 8.0f;
	FluxRect r = {
	  bounds->x + left + w * (1.0f - scale) * 0.5f, bounds->y + 4.0f + h * (1.0f - scale) * 0.5f, w * scale, h * scale};
	return flux_rec_fillrounded(b, &r, FLUX_CORNER_RADIUS, fill);
}

static bool segmented_chrome(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxControlState const *state, SegmentedAnim const *anim, FluxColor fill
) {
	FluxSegmentedItemSnap const *s = &snap->u.segmented;
	if (s->style != XTK_SEGMENTED_DEFAULT)
		return flux_rec_fillrounded(b, bounds, FLUX_CORNER_RADIUS, flux_rec_tweenfill(rc, snap, fill));
	if (!s->selected) {
		FluxColor hover = flux_rec_tweenfill(rc, snap, fill);
		return segmented_hover(b, s, bounds, hover, anim->press);
	}
	if (!flux_rec_fillrounded(b, bounds, FLUX_CORNER_RADIUS, segmented_fade(fill, anim->selected))) return false;
	return !state->enabled || flux_rec_elevationborder(b, rc, bounds, FLUX_CORNER_RADIUS, false);
}

static bool segmented_icon(XentDlBuilder *b, FluxRect const *r, char const *icon, FluxColor color) {
	char          utf8 [8];
	char const   *glyph = flux_fonticon_resolveglyph(icon, NULL, utf8, sizeof(utf8));
	XentTextStyle style = {
	  .font_size   = r->w,
	  .font_weight = 400u,
	  .h_align     = 1u,
	  .v_align     = 1u,
	  .flags       = XENT_DL_TEXT_ICON,
	  .font_family = flux_icon_fontfamily()};
	return flux_rec_textex(b, r, glyph, &style, color);
}

static bool
segmented_content(XentDlBuilder *b, FluxSegmentedItemSnap const *s, FluxRect const *bounds, FluxColor color) {
	bool     icon = s->icon && s->icon [0], text = s->text && s->text [0];
	float    cx = bounds->x + bounds->w * 0.5f, side = s->layout == FLUX_SEGMENTED_ICON_TOP ? 20.0f : 16.0f;
	FluxRect ir = {cx - side * 0.5f, bounds->y + (bounds->h - side) * 0.5f, side, side};
	FluxRect tr = {cx - s->text_w * 0.5f, bounds->y, s->text_w, bounds->h};
	if (s->layout == FLUX_SEGMENTED_ICON_TOP) {
		ir.y = bounds->y + 12.0f;
		tr   = (FluxRect) {cx - flux_minf(s->text_w, 48.0f) * 0.5f, ir.y + side + 1.0f, flux_minf(s->text_w, 48.0f), 0};
		tr.h = bounds->y + bounds->h - 6.0f - tr.y;
	}
	else if (s->layout == FLUX_SEGMENTED_STACK) {
		ir.y = bounds->y + 11.0f;
		tr.y = bounds->y + 55.0f;
		tr.h = bounds->y + bounds->h - 10.0f - tr.y;
	}
	else {
		bool  button = s->style == XTK_SEGMENTED_BUTTON;
		float lead   = (icon ? side : 0.0f) + (button || (icon && text) ? 8.0f : 0.0f);
		ir.x         = cx - (lead + (text ? s->text_w : 0.0f)) * 0.5f;
		tr.x         = ir.x + lead;
		if (!button) tr.h -= 1.0f;
	}
	if (icon && !segmented_icon(b, &ir, s->icon, color)) return false;
	if (!text) return true;
	XentTextStyle style = {.font_size = 14.0f, .font_weight = 400u, .h_align = 0u, .v_align = 1u};
	if (s->text_w <= tr.w) return flux_rec_textex(b, &tr, s->text, &style, color);
	if (!xent_dl_pushcliprect(b, flux_rec_xrect(&tr))) return false;
	bool ok = flux_rec_textex(b, &tr, s->text, &style, color);
	return xent_dl_popclip(b) && ok;
}

static bool segmented_pill(
  XentDlBuilder *b, FluxSegmentedItemSnap const *s, FluxRect const *bounds, SegmentedAnim const *anim, FluxColor color
) {
	if (s->style == XTK_SEGMENTED_BUTTON || anim->pill_opacity <= 0.001f) return true;
	bool     pivot  = s->style == XTK_SEGMENTED_PIVOT;
	float    length = 4.0f * anim->pill;
	FluxRect r = {bounds->x + (bounds->w - length) * 0.5f, bounds->y + bounds->h - (pivot ? 3.0f : 4.0f), length, 3.0f};
	if (s->vertical)
		r = (FluxRect) {bounds->x + (pivot ? 2.0f : 1.5f), bounds->y + (bounds->h - length) * 0.5f, 3.0f, length};
	return flux_rec_fillrounded(b, &r, 1.0f, segmented_fade(color, anim->pill_opacity));
}

XentDl *flux_segitem_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds, FluxControlState const *state
) {
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	FluxThemeColors const *t      = flux_rec_theme(rc);
	SegmentedColors        colors = segmented_colors(t, &snap->u.segmented, state);
	SegmentedAnim          anim   = segmented_anim(rc, snap, state->enabled && state->pressed);
	bool                   ok     = segmented_chrome(b, rc, snap, bounds, state, &anim, colors.fill)
	                             && segmented_content(b, &snap->u.segmented, bounds, colors.text)
	                             && segmented_pill(b, &snap->u.segmented, bounds, &anim, colors.pill);
	if (ok && state->focused && state->enabled) ok = flux_rec_focusrect(b, t, bounds, FLUX_CORNER_RADIUS);
	return flux_rec_finish(b, ok);
}

XentDl *flux_segmented_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds, FluxControlState const *state
) {
	( void ) state;
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	FluxThemeColors const *t = flux_rec_theme(rc);
	if (snap->u.segmented.style != XTK_SEGMENTED_DEFAULT) return flux_rec_finish(b, true);
	FluxColor fill   = t->contrast.active ? t->contrast.button_face : t->ctrl_alt_fill_secondary;
	FluxColor stroke = t->contrast.active ? t->contrast.highlight : t->ctrl_stroke_default;
	return flux_rec_finish(
	  b, flux_rec_innerborderrounded(b, bounds, FLUX_CORNER_RADIUS, FLUX_STROKE_WIDTH, fill, stroke)
	);
}
