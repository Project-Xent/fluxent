#include "controls/draw/flux_control_record_internal.h"

#define IB_PAD_LEFT      16.0f
#define IB_ICON_TOP      16.0f
#define IB_ICON_SIZE     16.0f
#define IB_TEXT_FONT     14.0f
#define IB_CLOSE_SIZE    38.0f
#define IB_CLOSE_MARGIN  5.0f
#define IB_CLOSE_FONT    16.0f
#define IB_ICON_BG_GLYPH L"\xF136"
#define IB_CLOSE_GLYPH   L"\xE711"

typedef struct {
	FluxColor      bg;
	FluxColor      icon_bg;
	FluxColor      icon_fg;
	wchar_t const *glyph;
} IbSeverity;

static IbSeverity ib_severity(int sev, bool dark, FluxThemeColors const *t) {
	static wchar_t const *const glyph [] = {L"\xF13F", L"\xF13E", L"\xF13C", L"\xF13D"};
	int s = (sev >= FLUX_INFOBAR_INFORMATIONAL && sev <= FLUX_INFOBAR_ERROR) ? sev : FLUX_INFOBAR_INFORMATIONAL;
	FluxContrastColors const *p = &t->contrast;
	if (p->active) return (IbSeverity) {p->window, p->highlight, p->highlight_text, glyph [s]};
	FluxColor bg [2][4] = {
	  {flux_color_rgba(0xf6, 0xf6, 0xf6, 0x80), flux_color_rgba(0xdf, 0xf6, 0xdd, 0xff),
	   flux_color_rgba(0xff, 0xf4, 0xce, 0xff), flux_color_rgba(0xfd, 0xe7, 0xe9, 0xff)},
	  {flux_color_rgba(255,  255,  255,  0x08), flux_color_rgba(0x39, 0x3d, 0x1b, 0xff),
	   flux_color_rgba(0x43, 0x35, 0x19, 0xff), flux_color_rgba(0x44, 0x27, 0x26, 0xff)},
	};
	FluxColor icon [2][4] = {
	  {{0}, flux_color_rgba(0x0f, 0x7b, 0x0f, 0xff), flux_color_rgba(0x9d, 0x5d, 0x00, 0xff),
	   flux_color_rgba(0xc4, 0x2b, 0x1c, 0xff)},
	  {{0}, flux_color_rgba(0x6c, 0xcb, 0x5f, 0xff), flux_color_rgba(0xfc, 0xe1, 0x00, 0xff),
	   flux_color_rgba(0xff, 0x99, 0xa4, 0xff)},
	};
	int       d       = dark ? 1 : 0;
	FluxColor inv     = dark ? flux_color_rgba(0, 0, 0, 0xe4) : flux_color_rgba(255, 255, 255, 0xff);
	FluxColor icon_bg = (s == FLUX_INFOBAR_INFORMATIONAL) ? t->accent_default : icon [d][s];
	return (IbSeverity) {bg [d][s], icon_bg, inv, glyph [s]};
}

static bool ib_draw_text(
  XentDlBuilder *b, FluxRect const *bounds, XentRect part, char const *text, uint16_t weight, FluxColor color
) {
	if (part.w <= 0.0f) return true;
	FluxRect      r     = {bounds->x + part.x, bounds->y + part.y, part.w, part.h};
	XentTextStyle style = {.font_size = IB_TEXT_FONT, .font_weight = weight, .flags = XENT_DL_TEXT_WRAP};
	return flux_rec_textex(b, &r, text, &style, color);
}

static bool ib_draw_close_contrast(
  XentDlBuilder *b, FluxRect const *box, FluxControlState const *state, bool over, FluxThemeColors const *t
) {
	FluxContrastColors const *p = &t->contrast;
	if (over && !flux_rec_fillrounded(b, box, FLUX_CORNER_RADIUS, p->highlight)) return false;
	FluxColor color = over ? p->highlight_text : state->enabled ? p->button_text : p->gray_text;
	if (!flux_rec_glyphwc(b, box, IB_CLOSE_GLYPH, IB_CLOSE_FONT, color)) return false;
	return !state->focused || !state->enabled || flux_rec_focusrect(b, t, box, FLUX_CORNER_RADIUS);
}

static bool ib_draw_close(
  XentDlBuilder *b, FluxRect const *sb, FluxControlState const *state, float hover_local_x, FluxThemeColors const *t
) {
	FluxRect box
	  = {sb->x + sb->w - IB_CLOSE_MARGIN - IB_CLOSE_SIZE, sb->y + IB_CLOSE_MARGIN, IB_CLOSE_SIZE, IB_CLOSE_SIZE};
	bool over = state->enabled && state->hovered && hover_local_x >= box.x - sb->x;
	if (t->contrast.active) return ib_draw_close_contrast(b, &box, state, over, t);
	bool ok = true;
	if (over && state->pressed) ok = flux_rec_fillrounded(b, &box, FLUX_CORNER_RADIUS, t->ctrl_alt_fill_tertiary);
	else if (over) ok = flux_rec_fillrounded(b, &box, FLUX_CORNER_RADIUS, t->ctrl_alt_fill_secondary);
	if (ok) ok = flux_rec_glyphwc(b, &box, IB_CLOSE_GLYPH, IB_CLOSE_FONT, t->text_primary);
	if (ok && state->focused && state->enabled) ok = flux_rec_focusrect(b, t, &box, FLUX_CORNER_RADIUS);
	return ok;
}

static bool
ib_draw_severity(XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds) {
	FluxThemeColors const *t         = flux_rec_theme(rc);
	IbSeverity             s         = ib_severity(( int ) snap->u.info_bar.severity, rc && rc->is_dark, t);
	float                  radius    = snap->corner_radius > 0.0f ? snap->corner_radius : FLUX_CORNER_RADIUS;
	FluxColor              border    = t->contrast.active ? t->contrast.button_text : t->card_stroke_default;
	float                  thickness = t->contrast.active ? 2.0f : FLUX_STROKE_WIDTH;
	if (!flux_rec_fillrounded(b, bounds, radius, s.bg) || !flux_rec_strokerounded(b, bounds, radius, border, thickness))
		return false;
	if (!snap->u.info_bar.icon_visible) return true;
	FluxRect icon = {bounds->x + IB_PAD_LEFT, bounds->y + IB_ICON_TOP, IB_ICON_SIZE, IB_ICON_SIZE};
	if (snap->u.info_bar.icon_glyph) {
		wchar_t custom [2] = {( wchar_t ) snap->u.info_bar.icon_glyph, 0};
		return flux_rec_glyphwc(b, &icon, custom, IB_ICON_SIZE, t->text_primary);
	}
	return flux_rec_glyphwc(b, &icon, IB_ICON_BG_GLYPH, IB_ICON_SIZE, s.icon_bg)
	    && flux_rec_glyphwc(b, &icon, s.glyph, IB_ICON_SIZE, s.icon_fg);
}

static bool ib_draw_action(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxControlState const *state, FluxThemeColors const *t
) {
	char const *txt  = snap->u.info_bar.action_text;
	XentRect    part = snap->u.info_bar.layout.action;
	if (!txt || !txt [0] || part.w <= 0.0f) return true;
	FluxRect      box  = {bounds->x + part.x, bounds->y + part.y, part.w, part.h};
	bool          hot  = state
	                  && state->enabled
	                  && state->hovered
	                  && snap->hover_local_x >= part.x
	                  && snap->hover_local_x < part.x + part.w
	                  && snap->hover_local_y >= part.y
	                  && snap->hover_local_y < part.y + part.h;
	FluxColor     fill = hot ? (state->pressed ? t->ctrl_fill_tertiary : t->ctrl_fill_secondary) : t->ctrl_fill_default;
	FluxColor     stroke = t->contrast.active ? t->contrast.button_text : t->ctrl_stroke_default;
	FluxColor     fg     = (state && !state->enabled) ? t->text_disabled : t->text_primary;
	XentTextStyle st     = {.font_size = IB_TEXT_FONT, .font_weight = 400u, .h_align = 1u, .v_align = 1u};
	return flux_rec_fillrounded(b, &box, FLUX_CORNER_RADIUS, fill)
	    && flux_rec_strokerounded(b, &box, FLUX_CORNER_RADIUS, stroke, FLUX_STROKE_WIDTH)
	    && flux_rec_textex(b, &box, txt, &st, fg);
}

bool flux_rec_infobar(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxControlState const *state
) {
	FluxThemeColors const *t = flux_rec_theme(rc);
	if (!ib_draw_severity(b, rc, snap, bounds)) return false;

	FluxInfoBarLayout const *l = &snap->u.info_bar.layout;
	if (!ib_draw_text(b, bounds, l->title, snap->u.info_bar.label, 600u, t->text_primary)
	    || !ib_draw_text(b, bounds, l->message, snap->u.info_bar.text_content, 400u, t->text_primary)
	    || !ib_draw_action(b, rc, snap, bounds, state, t))
		return false;
	return !snap->u.info_bar.is_closable || !state || ib_draw_close(b, bounds, state, snap->hover_local_x, t);
}
