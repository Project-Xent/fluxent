#include "controls/draw/flux_control_record_internal.h"
#include "controls/textbox/tb_internal.h"
#include "controls/textbox/tb_metrics.h"
#include "fluxent/flux_text.h"
#include "render/flux_render_cache.h"
#include "render/flux_resource_intern.h"
#include "text/flux_text_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

typedef struct TextboxComposedContent {
	char const *content;
	char        stack [512];
	char       *heap;
	int         composition_start_u16;
	bool        has_composition;
	bool        has_text;
} TextboxComposedContent;

typedef struct TextboxTextDraw {
	FluxRect const               *area;
	FluxRect                      bounds;
	XentTextStyle                 style;
	TextboxComposedContent const *content;
} TextboxTextDraw;

static uint32_t utf8_bytes_to_utf16_count(char const *s, uint32_t byte_count) {
	if (!s || byte_count == 0) return 0;
	return ( uint32_t ) MultiByteToWideChar(CP_UTF8, 0, s, ( int ) byte_count, NULL, 0);
}

static char *tb_composed_buffer(TextboxComposedContent *out, int u8len) {
	if (u8len + 1 <= ( int ) sizeof(out->stack)) return out->stack;
	out->heap = ( char * ) malloc(( size_t ) u8len + 1);
	return out->heap;
}

static bool tb_set_utf8_from_wide(TextboxComposedContent *out, wchar_t const *text, int len) {
	int u8len = WideCharToMultiByte(CP_UTF8, 0, text, len, NULL, 0, NULL, NULL);
	if (u8len <= 0) return false;
	char *dst = tb_composed_buffer(out, u8len);
	if (!dst) return false;
	WideCharToMultiByte(CP_UTF8, 0, text, len, dst, u8len, NULL, NULL);
	dst [u8len]  = 0;
	out->content = dst;
	return true;
}

static bool tb_compose_with_existing(TextboxComposedContent *out, FluxRenderSnap const *snap) {
	int wlen = MultiByteToWideChar(CP_UTF8, 0, snap->u.textbox.text_content, -1, NULL, 0);
	if (wlen <= 0) return false;

	wchar_t *wtmp = ( wchar_t * ) malloc(( size_t ) wlen * sizeof(wchar_t));
	if (!wtmp) return false;
	MultiByteToWideChar(CP_UTF8, 0, snap->u.textbox.text_content, -1, wtmp, wlen);

	int orig_wlen = wlen - 1;
	int start = ( int ) utf8_bytes_to_utf16_count(snap->u.textbox.text_content, snap->u.textbox.edit.cursor_position);
	if (start > orig_wlen) start = orig_wlen;

	int      result_wlen = orig_wlen + ( int ) snap->u.textbox.edit.composition_length;
	wchar_t *wresult     = ( wchar_t * ) malloc((( size_t ) result_wlen + 1) * sizeof(wchar_t));
	if (!wresult) {
		free(wtmp);
		return false;
	}

	memcpy(wresult, wtmp, ( size_t ) start * sizeof(wchar_t));
	memcpy(
	  wresult + start, snap->u.textbox.edit.composition_text,
	  ( size_t ) snap->u.textbox.edit.composition_length * sizeof(wchar_t)
	);
	memcpy(
	  wresult + start + snap->u.textbox.edit.composition_length, wtmp + start,
	  ( size_t ) (orig_wlen - start) * sizeof(wchar_t)
	);
	wresult [result_wlen]      = 0;

	bool ok                    = tb_set_utf8_from_wide(out, wresult, result_wlen);
	out->composition_start_u16 = ok ? start : 0;
	free(wresult);
	free(wtmp);
	return ok;
}

static bool tb_compose_from_composition(TextboxComposedContent *out, FluxRenderSnap const *snap) {
	out->composition_start_u16 = 0;
	return tb_set_utf8_from_wide(
	  out, snap->u.textbox.edit.composition_text, ( int ) snap->u.textbox.edit.composition_length
	);
}

static void tb_prepare_content(TextboxComposedContent *out, FluxRenderSnap const *snap) {
	memset(out, 0, sizeof(*out));
	out->content         = snap->u.textbox.text_content;
	out->has_composition = snap->u.textbox.edit.composition_text && snap->u.textbox.edit.composition_length > 0;
	if (!out->has_composition) {
		out->has_text = out->content && out->content [0];
		return;
	}

	bool ok = (snap->u.textbox.text_content && snap->u.textbox.text_content [0])
	          ? tb_compose_with_existing(out, snap)
	          : tb_compose_from_composition(out, snap);
	if (!ok) out->content = snap->u.textbox.text_content;
	out->has_text = out->content && out->content [0];
}

static void  tb_free_content(TextboxComposedContent *content) { free(content->heap); }

static float snap_layout_w(FluxRenderSnap const *snap, FluxRect const *text_area) {
	return text_area->w + snap->u.textbox.edit.scroll_offset_x;
}

static float snap_text_x(FluxRenderSnap const *snap, FluxRect const *text_area, float x, float w) {
	float origin = text_area->x - snap->u.textbox.edit.scroll_offset_x;
	return snap->rtl ? origin + snap_layout_w(snap, text_area) - x - w : origin + x;
}

static FluxTextStyle tb_hit_style(FluxRenderSnap const *snap) {
	FluxTextStyle hit;
	memset(&hit, 0, sizeof(hit));
	hit.font_family = snap->u.textbox.font_family;
	hit.locale      = snap->locale;
	hit.font_size   = snap->font_size > 0.0f ? snap->font_size : FLUX_FONT_SIZE_DEFAULT;
	hit.vert_align  = FLUX_TEXT_TOP;
	hit.text_align  = ( FluxTextAlign ) snap->u.textbox.edit.text_align;
	hit.word_wrap   = snap->u.textbox.edit.multiline;
	hit.rtl         = snap->rtl;
	return hit;
}

static bool tb_elevation_border(XentDlBuilder *b, FluxRenderCtx const *rc, FluxRect const *bounds, float radius) {
	FluxThemeColors const *t        = flux_rec_theme(rc);
	float                  y0       = bounds->y + bounds->h;
	float                  y1       = bounds->y + bounds->h - 2.0f;
	FluxRect               centre   = {bounds->x + 0.5f, bounds->y + 0.5f, bounds->w - 1.0f, bounds->h - 1.0f};
	float                  centre_r = radius > 0.5f ? radius - 0.5f : 0.0f;
	XentLinearGrad         grad     = {
	  0.0f, y0, 0.0f, y1, 0.5f, 1.0f, flux_rec_xcolor(t->ctrl_strong_stroke_default),
	  flux_rec_xcolor(t->ctrl_stroke_default)};
	return xent_dl_strokerrectgrad(b, flux_rec_xrect(&centre), centre_r, 1.0f, &grad);
}

static float tb_clamp0(float v) { return v > 0.0f ? v : 0.0f; }

static void  tb_path_shape(XentDlBuilder *b, FluxRect const *r, float top, float bx, float by) {
	float x0 = r->x, y0 = r->y, x1 = r->x + r->w, y1 = r->y + r->h;
	xent_dl_pathmove(b, x0 + top, y0);
	xent_dl_pathline(b, x1 - top, y0);
	xent_dl_patharc(b, top, top, 0.0f, false, true, x1, y0 + top);
	xent_dl_pathline(b, x1, y1 - by);
	xent_dl_patharc(b, bx, by, 0.0f, false, true, x1 - bx, y1);
	xent_dl_pathline(b, x0 + bx, y1);
	xent_dl_patharc(b, bx, by, 0.0f, false, true, x0, y1 - by);
	xent_dl_pathline(b, x0, y0 + top);
	xent_dl_patharc(b, top, top, 0.0f, false, true, x0 + top, y0);
	xent_dl_pathclose(b);
}

static FluxRect tb_focused_inner(FluxRect const *bounds) {
	return (FluxRect) {bounds->x + 1.0f, bounds->y + 1.0f, tb_clamp0(bounds->w - 2.0f), tb_clamp0(bounds->h - 3.0f)};
}

static bool tb_focus_surface(XentDlBuilder *b, FluxRect const *bounds, float radius, FluxColor fill) {
	if (flux_color_af(fill) <= 0.0f) return true;
	FluxRect inner = tb_focused_inner(bounds);
	uint32_t path  = xent_dl_pathbegin(b);
	tb_path_shape(b, &inner, tb_clamp0(radius - 1.0f), tb_clamp0(radius - 1.0f), tb_clamp0(radius - 2.0f));
	return xent_dl_fillpath(b, path, XENT_FILL_EVENODD, flux_rec_xcolor(fill));
}

static bool tb_focus_ring(XentDlBuilder *b, FluxThemeColors const *t, FluxRect const *bounds, float radius) {
	FluxRect inner = tb_focused_inner(bounds);
	uint32_t path  = xent_dl_pathbegin(b);
	tb_path_shape(b, bounds, radius, radius, radius);
	tb_path_shape(b, &inner, tb_clamp0(radius - 1.0f), tb_clamp0(radius - 1.0f), tb_clamp0(radius - 2.0f));
	float          y0   = bounds->y + bounds->h;
	XentLinearGrad grad = {
	  0.0f, y0, 0.0f, y0 - 2.0f, 1.0f, 1.0f, flux_rec_xcolor(t->accent_default),
	  flux_rec_xcolor(t->ctrl_stroke_default)};
	return xent_dl_fillpathgrad(b, path, XENT_FILL_EVENODD, &grad);
}

static FluxColor tb_contrast_border(FluxContrastColors const *p, FluxControlState const *state) {
	if (!state->enabled) return p->gray_text;
	return state->focused || state->hovered ? p->highlight : p->button_text;
}

static bool tb_draw_frame(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRect const *bounds, FluxControlState const *state, float radius
) {
	FluxThemeColors const *t = flux_rec_theme(rc);
	if (t->contrast.active) {
		float width = state->enabled && state->focused ? 2.0f : 1.0f;
		return flux_rec_strokerounded(b, bounds, radius, tb_contrast_border(&t->contrast, state), width);
	}
	if (!state->enabled) return flux_rec_strokerounded(b, bounds, radius, t->ctrl_stroke_default, 1.0f);
	if (state->focused) return tb_focus_ring(b, t, bounds, radius);
	return tb_elevation_border(b, rc, bounds, radius);
}

static void
tb_selection_range(FluxTextSelectionQuery *q, FluxRenderSnap const *snap, TextboxComposedContent const *content) {
	uint32_t    a         = snap->u.textbox.edit.selection_start;
	uint32_t    e         = snap->u.textbox.edit.selection_end;
	char const *committed = snap->u.textbox.text_content;
	q->start              = ( int ) utf8_bytes_to_utf16_count(committed, a <= e ? a : e);
	q->end                = ( int ) utf8_bytes_to_utf16_count(committed, a <= e ? e : a);
	if (!content->has_composition) return;
	int pos = content->composition_start_u16;
	int len = ( int ) snap->u.textbox.edit.composition_length;
	if (q->start >= pos) q->start += len;
	if (q->end > pos) q->end += len;
}

static FluxColor tb_selection_fill(FluxThemeColors const *t, FluxRenderSnap const *snap) {
	if (t->contrast.active) return t->contrast.highlight;
	FluxColor sel = snap->u.textbox.edit.selection_color;
	if (flux_color_af(sel) <= 0.0f) sel = t->accent_default;
	sel.rgba = (sel.rgba & 0xffffff00u) | 0x66u;
	return sel;
}

static bool tb_draw_selected_rect(
  XentDlBuilder *b, TextboxTextDraw const *draw, FluxRect const *r, FluxColor fill, FluxContrastColors const *p
) {
	if (!flux_rec_fillrect(b, r, fill)) return false;
	if (!p->active) return true;
	if (!xent_dl_pushcliprect(b, flux_rec_xrect(r))) return false;
	bool ok = flux_rec_textex(b, &draw->bounds, draw->content->content, &draw->style, p->highlight_text);
	return xent_dl_popclip(b) && ok;
}

static int tb_compare_selection_rects(void const *a, void const *b) {
	FluxRect const *left  = a;
	FluxRect const *right = b;
	if (left->y < right->y) return -1;
	if (left->y > right->y) return 1;
	return (left->x > right->x) - (left->x < right->x);
}

static bool tb_selection_rects_touch(FluxRect const *a, FluxRect const *b) {
	return a->y == b->y && a->h == b->h && b->x <= a->x + a->w + 0.001f;
}

static uint32_t tb_merge_selection_rects(FluxRect *rects, uint32_t count) {
	if (count < 2) return count;
	qsort(rects, count, sizeof(*rects), tb_compare_selection_rects);
	uint32_t merged = 0;
	for (uint32_t i = 1; i < count; i++) {
		FluxRect *previous = &rects [merged];
		FluxRect  next     = rects [i];
		if (tb_selection_rects_touch(previous, &next))
			previous->w = flux_maxf(previous->w, next.x + next.w - previous->x);
		else rects [++merged] = next;
	}
	return merged + 1;
}

static bool tb_draw_selection_rects(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, TextboxTextDraw const *draw, FluxRect *rects,
  uint32_t n
) {
	FluxThemeColors const *t    = flux_rec_theme(rc);
	FluxColor              fill = tb_selection_fill(t, snap);
	n                           = tb_merge_selection_rects(rects, n);
	for (uint32_t i = 0; i < n; i++) {
		float    x       = snap_text_x(snap, draw->area, rects [i].x, rects [i].w);
		float    y       = draw->bounds.y + rects [i].y;
		float    left    = flux_maxf(x, draw->area->x);
		float    top     = flux_maxf(y, draw->area->y);
		float    right   = flux_minf(x + rects [i].w, draw->area->x + draw->area->w);
		float    bottom  = flux_minf(y + rects [i].h, draw->area->y + draw->area->h);
		FluxRect visible = {left, top, right - left, bottom - top};
		if (visible.w > 0.0f && visible.h > 0.0f && !tb_draw_selected_rect(b, draw, &visible, fill, &t->contrast))
			return false;
	}
	return true;
}

static bool tb_draw_selected_newlines(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, TextboxTextDraw const *draw,
  FluxTextSelectionQuery const *q
) {
	if (!snap->u.textbox.edit.multiline) return true;
	FluxTextLine  stack [16];
	uint32_t      total = flux_text_lines(&q->layout, stack, 16);
	FluxTextLine *lines = total > 16 ? calloc(total, sizeof(*lines)) : NULL;
	if (lines) flux_text_lines(&q->layout, lines, total);
	else if (total > 16) total = 16;
	FluxTextLine const *line  = lines ? lines : stack;
	float               width = flux_text_measure(rc->text, " ", q->layout.style, 0.0f).w;
	bool                ok    = true;
	for (uint32_t i = 0; ok && i < total; i++) {
		int end = ( int ) (line [i].start + line [i].length - line [i].newline);
		if (!line [i].newline || end < q->start || end >= q->end) continue;
		FluxRect rect = flux_text_caret(&(FluxTextCaretQuery) {q->layout, end});
		rect.w        = width;
		if (snap->rtl) rect.x -= width;
		ok = tb_draw_selection_rects(b, rc, snap, draw, &rect, 1);
	}
	free(lines);
	return ok;
}

static bool tb_draw_selection(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, TextboxTextDraw const *draw,
  FluxControlState const *state
) {
	if (!state->focused || !rc || !rc->text) return true;
	if (snap->u.textbox.edit.selection_start == snap->u.textbox.edit.selection_end) return true;
	FluxTextStyle hit = tb_hit_style(snap);
	hit.vert_align    = ( FluxTextVAlign ) draw->style.v_align;
	FluxRect               stack [16];
	FluxTextSelectionQuery q = {
	  {rc->text, draw->content->content, &hit, draw->bounds.w},
      0, 0, stack, 16
    };
	tb_selection_range(&q, snap, draw->content);

	if (!tb_draw_selected_newlines(b, rc, snap, draw, &q)) return false;

	uint32_t total;
	uint32_t count = flux_text_selectionforheight(&q, draw->bounds.h, &total);
	if (count == total) return tb_draw_selection_rects(b, rc, snap, draw, stack, count);
	FluxRect *rects = calloc(total, sizeof(*rects));
	if (!rects) return tb_draw_selection_rects(b, rc, snap, draw, stack, count);
	q.out_rects = rects;
	q.max_rects = total;
	count       = flux_text_selectionforheight(&q, draw->bounds.h, &total);
	bool ok     = tb_draw_selection_rects(b, rc, snap, draw, rects, count);
	free(rects);
	return ok;
}

static bool tb_draw_composition_underline(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, TextboxTextDraw const *draw,
  FluxColor foreground
) {
	TextboxComposedContent const *content = draw->content;
	if (!content->has_composition || !content->has_text || !rc || !rc->text) return true;

	int           comp_end = content->composition_start_u16 + ( int ) snap->u.textbox.edit.composition_length;
	FluxTextStyle hit      = tb_hit_style(snap);
	hit.vert_align         = ( FluxTextVAlign ) draw->style.v_align;
	FluxRect               rects [16];
	FluxTextSelectionQuery q = {
	  {rc->text, content->content, &hit, draw->bounds.w},
      content->composition_start_u16, comp_end, rects, 16
    };
	uint32_t total;
	uint32_t n = flux_text_selectionforheight(&q, draw->bounds.h, &total);
	for (uint32_t i = 0; i < n; i++) {
		float lx0 = snap_text_x(snap, draw->area, rects [i].x, rects [i].w);
		float ly  = draw->bounds.y + rects [i].y + rects [i].h;
		float lx1 = lx0 + rects [i].w;
		if (!flux_rec_lineh(b, lx0, lx1, ly - 0.5f, 1.0f, foreground)) return false;
	}
	return true;
}

static XentTextStyle tb_content_style(FluxRenderSnap const *snap) {
	float size      = snap->font_size > 0.0f ? snap->font_size : FLUX_FONT_SIZE_DEFAULT;
	bool  multiline = snap->u.textbox.edit.multiline;
	return (XentTextStyle) {
	  .font_size   = size,
	  .font_weight = 400u,
	  .h_align     = snap->u.textbox.edit.text_align,
	  .v_align     = 0u,
	  .flags       = multiline ? XENT_DL_TEXT_WRAP : 0u,
	  .font_family = snap->u.textbox.font_family,
	  .locale      = snap->locale,
	};
}

static bool tb_caret_visible(FluxRenderCtx const *rc, FluxRenderSnap const *snap, int caret_u16) {
	FluxCacheEntry *ce = rc->cache ? flux_rcache_ensure(rc->cache, snap->id) : NULL;
	if (!ce) return true;

	float cur = ( float ) caret_u16;
	if (!ce->caret_blink_initialized || ce->caret_blink_index != cur) {
		ce->caret_blink_epoch       = rc->now;
		ce->caret_blink_index       = cur;
		ce->caret_blink_initialized = true;
	}
	double elapsed = rc->now - ce->caret_blink_epoch;
	int    phase   = ( int ) (elapsed / 0.5);
	if (rc->next_redraw) {
		double delay = (phase + 1) * 0.5 - elapsed;
		if (*rc->next_redraw <= 0.0 || delay < *rc->next_redraw) *rc->next_redraw = delay;
	}
	else if (rc->animations_active) *rc->animations_active = true;
	return (phase % 2) == 0;
}

static void tb_reset_caret_blink(FluxRenderCtx const *rc, FluxRenderSnap const *snap) {
	if (!rc || !rc->cache) return;
	FluxCacheEntry *ce = flux_rcache_get(rc->cache, snap->id);
	if (ce) ce->caret_blink_initialized = false;
}

static int tb_caret_index(FluxRenderSnap const *snap, TextboxComposedContent const *content) {
	if (content->has_composition)
		return content->composition_start_u16 + ( int ) snap->u.textbox.edit.composition_cursor;
	return ( int ) utf8_bytes_to_utf16_count(snap->u.textbox.text_content, snap->u.textbox.edit.cursor_position);
}

static float tb_clamp_caret_x(FluxRect const *text_area, float x) {
	float min_x = text_area->x;
	float max_x = text_area->x + text_area->w - 1.0f;
	if (max_x < min_x) max_x = min_x;
	if (x < min_x) return min_x;
	if (x > max_x) return max_x;
	return x;
}

static FluxRect tb_measure_caret(
  FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *text_area, TextboxComposedContent const *content,
  int caret_u16
) {
	float              font_size       = snap->font_size > 0.0f ? snap->font_size : FLUX_FONT_SIZE_DEFAULT;
	float              fallback_height = font_size * 1.2f;
	FluxTextStyle      hit             = tb_hit_style(snap);
	FluxTextCaretQuery query           = {
	  {rc->text, content->content, &hit, snap_layout_w(snap, text_area)},
      caret_u16
    };
	FluxRect caret = flux_text_caret(&query);
	caret.h        = caret.h > 0.0f ? caret.h : fallback_height;
	return caret;
}

static bool tb_draw_caret(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *text_area,
  FluxControlState const *state, TextboxComposedContent const *content
) {
	if (!state->focused || snap->u.textbox.edit.readonly || !rc || !rc->text) return true;
	if (!content->has_composition && snap->u.textbox.edit.selection_start != snap->u.textbox.edit.selection_end)
		return true;

	int caret_u16 = tb_caret_index(snap, content);
	if (!tb_caret_visible(rc, snap, caret_u16)) return true;

	FluxRect               caret   = tb_measure_caret(rc, snap, text_area, content, caret_u16);
	float                  caret_h = caret.h;
	float                  caret_y = text_area->y + caret.y - snap->u.textbox.edit.scroll_offset_y;
	float                  caret_x = tb_clamp_caret_x(text_area, snap_text_x(snap, text_area, caret.x, 1.0f));
	FluxThemeColors const *t       = flux_rec_theme(rc);
	FluxRect               caret_r = {caret_x, caret_y, 1.0f, caret_h};
	return flux_rec_fillrect(b, &caret_r, t->text_primary);
}

static FluxColor tb_content_disabled(FluxRenderCtx const *rc) {
	return rc && rc->is_dark ? flux_color_rgba(0xfe, 0xfe, 0xfe, 0x5d) : flux_color_rgba(0x01, 0x01, 0x01, 0x5c);
}

static FluxColor
tb_text_foreground(FluxRenderCtx const *rc, FluxThemeColors const *t, FluxRenderSnap const *snap, bool enabled) {
	if (t->contrast.active) return enabled ? t->contrast.window_text : t->contrast.gray_text;
	if (!enabled) return tb_content_disabled(rc);
	if (flux_color_af(snap->u.textbox.text_color) > 0.0f) return snap->u.textbox.text_color;
	return t->text_primary;
}

static bool tb_draw_edit_text(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, TextboxTextDraw const *draw,
  FluxControlState const *state
) {
	FluxThemeColors const *t  = flux_rec_theme(rc);
	FluxColor              fg = tb_text_foreground(rc, t, snap, state->enabled);
	if (!t->contrast.active && !tb_draw_selection(b, rc, snap, draw, state)) return false;
	if (!flux_rec_textex(b, &draw->bounds, draw->content->content, &draw->style, fg)) return false;
	if (t->contrast.active && !tb_draw_selection(b, rc, snap, draw, state)) return false;
	return tb_draw_composition_underline(b, rc, snap, draw, fg);
}

static bool tb_draw_text_or_placeholder(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, TextboxTextDraw const *draw,
  FluxControlState const *state
) {
	if (draw->content->has_text) return tb_draw_edit_text(b, rc, snap, draw, state);
	FluxThemeColors const *t  = flux_rec_theme(rc);
	FluxColor              ph = state->enabled ? t->text_secondary : t->text_disabled;
	return flux_rec_textex(b, draw->area, snap->u.textbox.placeholder, &draw->style, ph);
}

static bool tb_draw_content(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *text_area,
  FluxControlState const *state
) {
	if (!xent_dl_pushcliprect(b, flux_rec_xrect(text_area))) return false;

	TextboxComposedContent content;
	tb_prepare_content(&content, snap);

	TextboxTextDraw draw = {
	  .area = text_area,
	  .bounds = {
		  text_area->x - snap->u.textbox.edit.scroll_offset_x, text_area->y - snap->u.textbox.edit.scroll_offset_y,
		  snap_layout_w(snap, text_area), text_area->h + snap->u.textbox.edit.scroll_offset_y},
	  .style = tb_content_style(snap),
	  .content = &content,
	};
	bool ok = tb_draw_text_or_placeholder(b, rc, snap, &draw, state);
	if (ok) ok = tb_draw_caret(b, rc, snap, text_area, state, &content);
	if (!state->focused) tb_reset_caret_blink(rc, snap);

	tb_free_content(&content);
	return xent_dl_popclip(b) && ok;
}

static bool tb_draw_chrome(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRect const *bounds, FluxControlState const *state, float radius,
  bool hovered
) {
	FluxThemeColors const *t       = flux_rec_theme(rc);
	bool                   focused = state->enabled && state->focused;
	float                  side    = t->contrast.active && focused ? 2.0f : 1.0f;
	float                  bottom  = focused ? 2.0f : 1.0f;
	FluxColor              fill
	  = t->contrast.active ? t->contrast.window : flux_input_fillcolor(t, state->enabled, state->focused, hovered);
	FluxRect surface = {
	  bounds->x + side, bounds->y + side, flux_maxf(0.0f, bounds->w - side * 2.0f),
	  flux_maxf(0.0f, bounds->h - side - bottom)};
	bool ring = focused && !t->contrast.active;
	bool ok   = ring ? tb_focus_surface(b, bounds, radius, fill)
	                 : flux_rec_fillsink(b, rc, &surface, flux_maxf(0.0f, radius - side), fill);
	if (!ok) return false;
	return tb_draw_frame(b, rc, bounds, state, radius);
}

static FluxColor tb_helper_foreground(FluxThemeColors const *t, bool hovered, bool pressed) {
	FluxContrastColors const *p = &t->contrast;
	if (!p->active) return pressed ? t->text_tertiary : t->text_secondary;
	if (pressed) return p->highlight_text;
	return hovered ? p->highlight : p->button_text;
}

static bool tb_draw_helper_fill(
  XentDlBuilder *b, FluxRect const *btn, float radius, FluxThemeColors const *t, bool hovered, bool pressed
) {
	if (t->contrast.active) return !pressed || flux_rec_fillrounded(b, btn, radius, t->contrast.highlight);
	if (pressed) return flux_rec_fillrounded(b, btn, radius, t->subtle_fill_tertiary);
	return !hovered || flux_rec_fillrounded(b, btn, radius, t->subtle_fill_secondary);
}

static bool tb_draw_helper_button(
  XentDlBuilder *b, FluxRect const *btn, float radius, FluxThemeColors const *t, bool hovered, bool pressed
) {
	FluxRect inner = {btn->x + 1.0f, btn->y + 1.0f, flux_maxf(0.0f, btn->w - 2.0f), flux_maxf(0.0f, btn->h - 2.0f)};
	return tb_draw_helper_fill(b, &inner, flux_maxf(0.0f, radius - 1.0f), t, hovered, pressed);
}

static bool tb_draw_delete(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxControlState const *state, float radius, float col0_w, float col1_w
) {
	float    right_inset = snap->u.textbox.suggest_editor ? 0.0f : 4.0f;
	FluxRect btn         = {bounds->x + col0_w, bounds->y + 4.0f, col1_w - right_inset, bounds->h - 8.0f};
	if (btn.w < 0.0f) btn.w = 0.0f;
	if (btn.h < 0.0f) btn.h = 0.0f;
	bool hovered             = state->hovered && snap->hover_local_x >= col0_w && snap->hover_local_x < col0_w + col1_w;
	bool pressed             = hovered && state->pressed;
	FluxThemeColors const *t = flux_rec_theme(rc);
	bool                   ok = tb_draw_helper_button(b, &btn, radius, t, hovered, pressed);
	char const            *x  = "\xEE\xA2\x94";
	FluxColor              ic = tb_helper_foreground(t, hovered, pressed);
	if (ok)
		ok = flux_rec_textex(
		  b, &btn, x,
		  &(XentTextStyle) {
			.font_size   = 12.0f,
			.font_weight = 400u,
			.h_align     = 1u,
			.v_align     = 1u,
			.flags       = XENT_DL_TEXT_ICON,
			.font_family = flux_icon_fontfamily(),
		  },
		  ic
		);
	return ok;
}

static bool tb_draw_combo_overlay(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxControlState const *state
) {
	bool in_zone = snap->hover_local_x >= bounds->w - FLUX_COMBO_GLYPH_COL;
	if (in_zone && !flux_rec_combooverlay(b, flux_rec_theme(rc), bounds, state)) return false;
	FluxRect         glyph       = {bounds->x + bounds->w - 26.0f, bounds->y, 12.0f, bounds->h};
	FluxControlState glyph_state = *state;
	glyph_state.pressed          = false;
	return flux_rec_combochevron(b, rc, snap->u.textbox.combo_owner, &glyph, &glyph_state);
}

static bool tb_combo_bare(FluxRenderSnap const *snap, FluxRect const *bounds, FluxControlState const *state) {
	bool text_hover = state->hovered && snap->hover_local_x < bounds->w - FLUX_COMBO_GLYPH_COL;
	return snap->u.textbox.combo_editor && state->enabled && !state->focused && !text_hover;
}

static bool tb_show_delete(FluxRenderSnap const *snap, FluxControlState const *state, bool has_text) {
	if (snap->type != FLUX_CONTROL_TEXT_INPUT || snap->u.textbox.combo_editor || snap->u.textbox.edit.multiline)
		return false;
	return has_text && state->focused && state->enabled && !snap->u.textbox.edit.readonly;
}

bool flux_rec_textboxframe(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxControlState const *state
) {
	if (bounds->w <= 0.0f || bounds->h <= 0.0f) return true;
	float    radius   = snap->corner_radius > 0.0f ? snap->corner_radius : FLUX_CORNER_RADIUS;
	bool     has_text = snap->u.textbox.text_content && snap->u.textbox.text_content [0];
	bool     combo    = snap->u.textbox.combo_editor;
	bool     show_del = tb_show_delete(snap, state, has_text);
	float    col1_w   = combo    ? FLUX_COMBO_EDITOR_RESERVE
	                  : show_del ? tb_clear_button_width(snap->u.textbox.suggest_editor)
	                             : 0.0f;
	float    col0_w   = flux_maxf(0.0f, bounds->w - col1_w - snap->u.textbox.query_reserve);

	bool     bare     = tb_combo_bare(snap, bounds, state);
	bool     ok       = bare || tb_draw_chrome(b, rc, bounds, state, radius, state->hovered);

	FluxRect tb       = {
	  bounds->x + FLUX_TEXTBOX_PAD_L, bounds->y + FLUX_TEXTBOX_PAD_T,
	  flux_maxf(0.0f, col0_w - FLUX_TEXTBOX_PAD_L - FLUX_TEXTBOX_PAD_R),
	  flux_maxf(0.0f, bounds->h - FLUX_TEXTBOX_PAD_T - FLUX_TEXTBOX_PAD_B)};
	if (ok) ok = tb_draw_content(b, rc, snap, &tb, state);
	if (ok && show_del) ok = tb_draw_delete(b, rc, snap, bounds, state, radius, col0_w, col1_w);
	if (ok && combo) ok = tb_draw_combo_overlay(b, rc, snap, bounds, state);
	return ok;
}

static FluxRenderSnap
pb_masked_snapshot(FluxRenderSnap const *snap, bool has_text, bool revealed, char *mask_buf, size_t mask_cap) {
	FluxRenderSnap masked = *snap;
	if (!has_text || revealed) return masked;

	uint32_t text_len = ( uint32_t ) strlen(snap->u.textbox.text_content);
	PbGlyph  g        = pb_glyph(snap->u.textbox.mask_char);
	pb_build_mask(snap->u.textbox.text_content, text_len, mask_buf, ( uint32_t ) mask_cap, g);
	masked.u.textbox.text_content = mask_buf;
	masked.u.textbox.edit.cursor_position
	  = pb_original_offset_to_mask(snap->u.textbox.text_content, text_len, snap->u.textbox.edit.cursor_position, g);
	masked.u.textbox.edit.selection_start
	  = pb_original_offset_to_mask(snap->u.textbox.text_content, text_len, snap->u.textbox.edit.selection_start, g);
	masked.u.textbox.edit.selection_end
	  = pb_original_offset_to_mask(snap->u.textbox.text_content, text_len, snap->u.textbox.edit.selection_end, g);
	masked.u.textbox.edit.composition_text   = NULL;
	masked.u.textbox.edit.composition_length = 0;
	masked.u.textbox.edit.composition_cursor = 0;
	return masked;
}

static bool password_record_reveal(
  XentDlBuilder *b, FluxRenderSnap const *snap, FluxRect const *bounds, FluxControlState const *state,
  FluxThemeColors const *t, float radius, float text_width
) {
	FluxRect btn     = {bounds->x + text_width, bounds->y + 4.0f, FLUX_PASSWORD_REVEAL_BTN_W - 4.0f, bounds->h - 8.0f};
	bool     hovered = state->hovered && snap->hover_local_x >= text_width;
	bool     pressed = hovered && state->pressed;
	if (t->contrast.active && snap->u.textbox.is_checked) pressed = true;
	if (!tb_draw_helper_button(b, &btn, radius, t, hovered, pressed)) return false;

	XentTextStyle style = {
	  .font_size   = 12.0f,
	  .font_weight = 400u,
	  .h_align     = 1u,
	  .v_align     = 1u,
	  .flags       = XENT_DL_TEXT_ICON,
	  .font_family = flux_icon_fontfamily(),
	};
	FluxColor color = tb_helper_foreground(t, hovered, pressed);
	return flux_rec_textex(b, &btn, "\xEF\x9E\x8D", &style, color);
}

bool flux_rec_password(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxControlState const *state
) {
	float                  radius      = snap->corner_radius > 0.0f ? snap->corner_radius : FLUX_CORNER_RADIUS;
	bool                   has_text    = snap->u.textbox.text_content && snap->u.textbox.text_content [0];
	bool                   show_reveal = snap->u.textbox.reveal == FLUX_REVEAL_PEEK;
	bool                   revealed    = snap->u.textbox.is_checked;
	float                  col1_w      = show_reveal ? FLUX_PASSWORD_REVEAL_BTN_W : 0.0f;
	float                  col0_w      = flux_maxf(0.0f, bounds->w - col1_w);

	FluxThemeColors const *t           = flux_rec_theme(rc);
	bool                   ok          = tb_draw_chrome(b, rc, bounds, state, radius, state->hovered);

	char                   mask_buf [2048];
	FluxRenderSnap         masked = pb_masked_snapshot(snap, has_text, revealed, mask_buf, sizeof(mask_buf));

	FluxRect               tb     = {
	  bounds->x + FLUX_TEXTBOX_PAD_L, bounds->y + FLUX_TEXTBOX_PAD_T,
	  flux_maxf(0.0f, col0_w - FLUX_TEXTBOX_PAD_L - FLUX_TEXTBOX_PAD_R),
	  flux_maxf(0.0f, bounds->h - FLUX_TEXTBOX_PAD_T - FLUX_TEXTBOX_PAD_B)};
	if (ok) ok = tb_draw_content(b, rc, &masked, &tb, state);

	if (ok && show_reveal) ok = password_record_reveal(b, snap, bounds, state, t, radius, col0_w);
	return ok;
}

#define NB_ZONE_NONE     (-1)
#define NB_ZONE_TEXT     0
#define NB_ZONE_SPIN_UP  1
#define NB_ZONE_SPIN_DN  2
#define NB_ZONE_SPIN_GAP 3
#define NB_ZONE_DELETE   4

typedef struct NbMargins {
	float l, t, r, b;
} NbMargins;

static NbMargins const NB_UP_M
  = {FLUX_NUMBER_BOX_UP_MARGIN, FLUX_NUMBER_BOX_UP_MARGIN, FLUX_NUMBER_BOX_UP_MARGIN, FLUX_NUMBER_BOX_UP_MARGIN};
static NbMargins const NB_DN_M = {
  FLUX_NUMBER_BOX_DN_MARGIN_L, FLUX_NUMBER_BOX_DN_MARGIN_T, FLUX_NUMBER_BOX_DN_MARGIN_R, FLUX_NUMBER_BOX_DN_MARGIN_B};
static NbMargins const NB_INNER_M = {0.0f, 4.0f, 4.0f, 4.0f};

static FluxRect        nb_inner(FluxRect const *outer, NbMargins m) {
	return (FluxRect) {outer->x + m.l, outer->y + m.t, outer->w - m.l - m.r, outer->h - m.t - m.b};
}

static int
nb_hover_zone(FluxRenderSnap const *snap, FluxRect const *bounds, bool show_delete, float trail_w, bool spin_visible) {
	float lx       = snap->hover_local_x;
	float bounds_w = bounds->w;
	if (lx < 0.0f) return NB_ZONE_NONE;
	float spin_start = bounds_w - trail_w;
	float del_start  = show_delete ? spin_start - FLUX_NUMBER_BOX_DELETE_BTN_W : spin_start;
	if (lx < del_start) return NB_ZONE_TEXT;
	if (lx < spin_start) return NB_ZONE_DELETE;
	if (!spin_visible) return NB_ZONE_TEXT;
	static int const spin_zones [] = {NB_ZONE_SPIN_DN, NB_ZONE_SPIN_GAP, NB_ZONE_SPIN_UP};
	int              spin          = nb_inline_spin_at(lx, snap->hover_local_y, bounds_w, bounds->h);
	return spin_zones [spin + 1];
}

static FluxColor nb_action_icon_color(bool enabled, bool hovered, bool pressed, FluxThemeColors const *t) {
	if (!enabled) return t->text_disabled;
	return tb_helper_foreground(t, hovered, pressed);
}

static bool nb_draw_inner_button(
  XentDlBuilder *b, FluxRect const *outer, NbMargins margin, float radius, FluxControlState const *state,
  FluxThemeColors const *t
) {
	FluxRect r = nb_inner(outer, margin);
	if (r.w <= 0.0f || r.h <= 0.0f) return true;
	if (!t->contrast.active) return tb_draw_helper_fill(b, &r, radius, t, state->hovered, state->pressed);
	if (state->enabled && !state->pressed) return true;
	r              = nb_inner(&r, (NbMargins) {0.0f, 1.0f, 1.0f, 1.0f});
	FluxColor fill = state->enabled ? t->contrast.highlight : t->contrast.button_face;
	if (r.w <= 0.0f || r.h <= 0.0f) return true;
	return flux_rec_fillrounded(b, &r, fmaxf(0.0f, radius - 1.0f), fill);
}

static bool nb_draw_icon(
  XentDlBuilder *b, FluxRect const *outer, NbMargins margin, char const *icon_utf8, float font_size, FluxColor color
) {
	FluxRect r = nb_inner(outer, margin);
	if (r.w <= 0.0f || r.h <= 0.0f) return true;
	return flux_rec_textex(
	  b, &r, icon_utf8,
	  &(XentTextStyle) {
		.font_size   = font_size,
		.font_weight = 400u,
		.h_align     = 1u,
		.v_align     = 1u,
		.flags       = XENT_DL_TEXT_ICON,
		.font_family = flux_icon_fontfamily(),
	  },
	  color
	);
}

static bool nb_draw_delete(
  XentDlBuilder *b, FluxRect const *bounds, float text_col_w, float radius, int zone, bool pressed,
  FluxThemeColors const *t
) {
	FluxRect del_outer = {bounds->x + text_col_w, bounds->y, FLUX_NUMBER_BOX_DELETE_BTN_W, bounds->h};
	FluxRect btn       = nb_inner(&del_outer, NB_INNER_M);
	if (btn.w <= 0.0f || btn.h <= 0.0f) return true;
	bool hot   = zone == NB_ZONE_DELETE;
	bool press = hot && pressed;
	bool ok    = tb_draw_helper_fill(b, &btn, radius, t, hot, press);
	return ok && nb_draw_icon(b, &del_outer, NB_INNER_M, "\xEE\xA2\x94", 12.0f, tb_helper_foreground(t, hot, press));
}

static bool nb_draw_spin_button(
  XentDlBuilder *b, FluxRect const *box, float radius, FluxControlState state, float font_size,
  FluxThemeColors const *theme, bool up
) {
	NbMargins   margin = up ? NB_UP_M : NB_DN_M;
	char const *glyph  = up ? "\xEE\x9C\x8E" : "\xEE\x9C\x8D";
	FluxColor   color  = nb_action_icon_color(state.enabled, state.hovered, state.pressed, theme);
	return nb_draw_inner_button(b, box, margin, radius, &state, theme)
	    && nb_draw_icon(b, box, margin, glyph, font_size, color);
}

static FluxControlState nb_spin_state(bool enabled, bool hovered, bool pressed) {
	bool hot = enabled && hovered;
	return (FluxControlState) {.enabled = enabled, .hovered = hot, .pressed = hot && pressed};
}

static bool nb_draw_spin(
  XentDlBuilder *b, FluxRect const *bounds, float radius, int zone, FluxControlState const *state,
  FluxRenderSnap const *snap, FluxThemeColors const *t
) {
	float            x       = bounds->x + bounds->w - FLUX_NUMBER_BOX_SPIN_W;
	FluxRect         up      = {x, bounds->y, FLUX_NUMBER_BOX_COL_UP_W, bounds->h};
	FluxRect         down    = {x + up.w, bounds->y, FLUX_NUMBER_BOX_COL_DN_W, bounds->h};
	int              pressed = state->pressed ? snap->u.textbox.nb_spin_direction : 0;
	FluxControlState us
	  = nb_spin_state(state->enabled && snap->u.textbox.nb_up_enabled, zone == NB_ZONE_SPIN_UP, pressed > 0);
	FluxControlState ds
	  = nb_spin_state(state->enabled && snap->u.textbox.nb_down_enabled, zone == NB_ZONE_SPIN_DN, pressed < 0);
	float icon_fs = snap->font_size > 0.0f ? snap->font_size : FLUX_FONT_SIZE_DEFAULT;
	return nb_draw_spin_button(b, &up, radius, us, icon_fs, t, true)
	    && nb_draw_spin_button(b, &down, radius, ds, icon_fs, t, false);
}

static bool nb_draw_popup_indicator(XentDlBuilder *b, FluxRect const *bounds, FluxThemeColors const *t) {
	FluxRect      r     = {bounds->x + bounds->w - FLUX_NUMBER_BOX_POPUP_IND_W, bounds->y, 12.0f, bounds->h};
	XentTextStyle style = {
	  .font_size   = 12.0f,
	  .font_weight = 400u,
	  .h_align     = 1u,
	  .v_align     = 1u,
	  .flags       = XENT_DL_TEXT_ICON,
	  .font_family = flux_icon_fontfamily(),
	};
	return flux_rec_textex(b, &r, "\xEE\xB2\x8F", &style, t->contrast.active ? t->base_medium : t->text_secondary);
}

bool flux_rec_number(
  XentDlBuilder *b, FluxRenderCtx const *rc, FluxRenderSnap const *snap, FluxRect const *bounds,
  FluxControlState const *state
) {
	bool  spin_visible = snap->u.textbox.nb_spin_placement == FLUX_NB_SPIN_INLINE;
	bool  compact      = snap->u.textbox.nb_spin_placement == FLUX_NB_SPIN_COMPACT;
	bool  has_text     = snap->u.textbox.text_content && snap->u.textbox.text_content [0];
	bool  show_del     = has_text && state->focused && !snap->u.textbox.edit.readonly && state->enabled;
	float spin_w       = spin_visible ? FLUX_NUMBER_BOX_SPIN_W : compact ? FLUX_NUMBER_BOX_POPUP_IND_W : 0.0f;
	float del_w        = show_del ? FLUX_NUMBER_BOX_DELETE_BTN_W : 0.0f;
	float text_col_w   = flux_maxf(0.0f, bounds->w - del_w - spin_w);
	float radius       = snap->corner_radius > 0.0f ? snap->corner_radius : FLUX_CORNER_RADIUS;

	int   zone         = NB_ZONE_NONE;
	if (state->hovered) zone = nb_hover_zone(snap, bounds, show_del, spin_w, spin_visible);

	FluxThemeColors const *t          = flux_rec_theme(rc);
	bool                   chrome_hov = zone == NB_ZONE_TEXT;
	bool                   ok         = tb_draw_chrome(b, rc, bounds, state, radius, chrome_hov);

	FluxRect               tb         = {
	  bounds->x + FLUX_TEXTBOX_PAD_L, bounds->y + FLUX_TEXTBOX_PAD_T,
	  flux_maxf(0.0f, text_col_w - FLUX_TEXTBOX_PAD_L - FLUX_TEXTBOX_PAD_R),
	  flux_maxf(0.0f, bounds->h - FLUX_TEXTBOX_PAD_T - FLUX_TEXTBOX_PAD_B)};
	if (!ok || !tb_draw_content(b, rc, snap, &tb, state)) return false;
	if (show_del && !nb_draw_delete(b, bounds, text_col_w, radius, zone, state->pressed, t)) return false;
	if (compact) return nb_draw_popup_indicator(b, bounds, t);
	return !spin_visible || nb_draw_spin(b, bounds, radius, zone, state, snap, t);
}
