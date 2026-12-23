#include "controls/draw/flux_control_record_internal.h"
#include "controls/draw/flux_control_draw.h"
#include "controls/state/flux_settings_state.h"

typedef struct SettingsColors {
	FluxColor fill;
	FluxColor stroke;
	bool      elevation;
} SettingsColors;

static SettingsColors settings_contrast(FluxContrastColors const *c, FluxSettingsLook const *look) {
	if (!look->enabled) return (SettingsColors) {.fill = c->button_face};
	if (look->pressed) return (SettingsColors) {c->highlight_text, c->highlight_text, false};
	if (look->hovered) return (SettingsColors) {c->highlight_text, c->highlight, false};
	return (SettingsColors) {c->button_face, c->button_text, false};
}

static SettingsColors settings_colors(FluxThemeColors const *t, FluxSettingsLook const *look) {
	if (t->contrast.active) return settings_contrast(&t->contrast, look);
	if (look->pressed) return (SettingsColors) {t->ctrl_fill_tertiary, t->ctrl_stroke_default, false};
	if (look->hovered) return (SettingsColors) {t->ctrl_fill_secondary, (FluxColor) {0}, true};
	return (SettingsColors) {t->card_bg_default, t->card_stroke_default, false};
}

static bool settings_item_chrome(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxSettingsCardSnap const *s, FluxRect const *bounds, FluxColor fill,
  FluxColor stroke
) {
	FluxRect r = *bounds;
	if (!s->first) {
		r.y += FLUX_STROKE_WIDTH;
		r.h -= FLUX_STROKE_WIDTH;
	}
	if (!(s->last ? flux_rec_fillbot(b, &r, FLUX_CORNER_RADIUS - 1.0f, fill) : flux_rec_fillrect(b, &r, fill)))
		return false;
	return s->first
	    || flux_rec_linehs(b, rc, r.x, r.x + r.w, bounds->y + FLUX_STROKE_WIDTH * 0.5f, FLUX_STROKE_WIDTH, stroke);
}

bool flux_rec_settingschrome(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxSettingsLook const *look, bool open_bottom
) {
	SettingsColors colors = settings_colors(flux_rec_theme(rc), look);
	FluxColor      fill   = flux_rec_tweenfill(rc, snap, colors.fill);
	FluxRect       shape  = *bounds;
	if (open_bottom) {
		shape.h += FLUX_CORNER_RADIUS;
		if (!xent_dl_pushcliprect(b, flux_rec_xrect(bounds))) return false;
	}
	bool ok = flux_rec_innerborderrounded(b, &shape, FLUX_CORNER_RADIUS, FLUX_STROKE_WIDTH, fill, colors.stroke)
	       && (!colors.elevation || flux_rec_elevationborder(b, rc, &shape, FLUX_CORNER_RADIUS, false));
	if (!open_bottom) return ok;
	FluxColor line = colors.elevation ? flux_rec_theme(rc)->ctrl_stroke_default : colors.stroke;
	float     y    = bounds->y + bounds->h - FLUX_STROKE_WIDTH * 0.5f;
	ok             = ok && flux_rec_linehs(b, rc, bounds->x, bounds->x + bounds->w, y, FLUX_STROKE_WIDTH, line);
	return xent_dl_popclip(b) && ok;
}

XentDl *flux_settingscard_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds, FluxControlState const *state
) {
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	FluxSettingsCardSnap const *s    = &snap->u.settings_card;
	FluxSettingsLook            look = {s->hovered, s->pressed, s->enabled};
	FluxThemeColors const      *t    = flux_rec_theme(rc);
	bool                        ok;
	if (s->item) {
		SettingsColors colors = settings_colors(t, &look);
		FluxColor      line   = colors.elevation ? t->ctrl_stroke_default : colors.stroke;
		ok                    = settings_item_chrome(b, rc, s, bounds, flux_rec_tweenfill(rc, snap, colors.fill), line);
	}
	else ok = flux_rec_settingschrome(b, rc, snap, bounds, &look, false);
	if (ok && state->focused && look.enabled)
		ok = flux_rec_focusrect(b, t, bounds, s->item ? 0.0f : FLUX_CORNER_RADIUS);
	return flux_rec_finish(b, ok);
}

static FluxColor settings_part_color(FluxThemeColors const *t, FluxSettingsPartSnap const *s) {
	bool subtitle = s->kind == FLUX_SETTINGS_DESCRIPTION;
	if (t->contrast.active) {
		if (!s->enabled) return t->contrast.gray_text;
		if (s->pressed || (s->hovered && !subtitle)) return t->contrast.highlight;
		return subtitle ? t->contrast.window_text : t->contrast.button_text;
	}
	if (!s->enabled) return t->text_disabled;
	return s->pressed || subtitle ? t->text_secondary : t->text_primary;
}

XentDl *flux_settingspart_record(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds, FluxControlState const *state
) {
	( void ) state;
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	FluxSettingsPartSnap const *s = &snap->u.settings_part;
	if (!s->text || !s->text [0]) return flux_rec_finish(b, true);
	FluxColor color = settings_part_color(flux_rec_theme(rc), s);
	if (s->kind == FLUX_SETTINGS_TITLE || s->kind == FLUX_SETTINGS_DESCRIPTION) {
		XentTextStyle style = {
		  .font_size   = s->kind == FLUX_SETTINGS_TITLE ? 14.0f : 12.0f,
		  .font_weight = 400u,
		  .flags       = XENT_DL_TEXT_WRAP,
		  .locale      = snap->locale};
		return flux_rec_finish(b, flux_rec_textex(b, bounds, s->text, &style, color));
	}
	char          utf8 [8];
	char const   *glyph  = flux_fonticon_resolveglyph(s->text, NULL, utf8, sizeof(utf8));
	uint8_t       mirror = s->kind == FLUX_SETTINGS_ACTION ? XENT_DL_TEXT_MIRRORABLE : 0u;
	XentTextStyle style  = {
	  .font_size   = bounds->w,
	  .font_weight = 400u,
	  .h_align     = 1u,
	  .v_align     = 1u,
	  .flags       = ( uint8_t ) (XENT_DL_TEXT_ICON | mirror),
	  .font_family = flux_icon_fontfamily()};
	return flux_rec_finish(b, flux_rec_textex(b, bounds, glyph, &style, color));
}
