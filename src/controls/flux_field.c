#include "flux_field.h"

#include "controls/draw/flux_control_record_internal.h"
#include "render/flux_fluent.h"
#include "render/flux_render_internal.h"
#include "runtime/flux_str.h"

#include <xent/xent_text.h>

#include <math.h>
#include <stdlib.h>

enum
{
	FIELD_TONE_BASE = 0,
	FIELD_TONE_TEXT = 1,
};

typedef struct FieldStyle {
	float   gap;
	float   line_h;
	uint8_t tone;
} FieldStyle;

struct FluxField {
	char      *header;
	char      *desc;
	float      header_h;
	float      desc_h;
	float      width;
	XentInsets user;
	FieldStyle style;
};

static FieldStyle field_style(FluxControlType type) {
	switch (type) {
	case FLUX_CONTROL_COMBO_BOX : return (FieldStyle) {8.0f, 20.0f, FIELD_TONE_TEXT};
	case FLUX_CONTROL_SLIDER    :
	case FLUX_CONTROL_SWITCH    : return (FieldStyle) {4.0f, 0.0f, FIELD_TONE_TEXT};
	default                     : return (FieldStyle) {8.0f, 0.0f, FIELD_TONE_BASE};
	}
}

static FluxField *field_get(FluxStore *store, XentNodeId node, bool create) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd) return NULL;
	if (nd->field || !create) return nd->field;
	FluxField *f = ( FluxField * ) calloc(1, sizeof(*f));
	if (!f) return NULL;
	f->style  = field_style(nd->component_type);
	f->width  = -1.0f;
	nd->field = f;
	flux_store_trackfield(store, node, true);
	return f;
}

static float field_text_h(XentCtx *ctx, char const *text, float width, float line_h, bool wrap) {
	if (!text || !text [0]) return 0.0f;
	XentTextMeasureReq req = {
	  .text             = text,
	  .font_size        = FLUX_FONT_SIZE_DEFAULT,
	  .font_weight      = 400u,
	  .width_constraint = wrap && width > 0.0f ? width : 0.0f,
	  .width_mode       = wrap && width > 0.0f ? XENT_MEASURE_AT_MOST : XENT_MEASURE_UNDEFINED};
	XentTextMetrics m = {0};
	if (!xent_text_measure(ctx, &req, &m)) return 20.0f;
	if (line_h > 0.0f) return line_h * ( float ) (m.line_count ? m.line_count : 1u);
	return ceilf(m.height);
}

static void field_apply(FluxField *f, XentCtx *ctx, XentNodeId node) {
	XentRect r = {0};
	xent_layout_rect(ctx, node, &r);
	f->width      = r.w;
	f->header_h   = field_text_h(ctx, f->header, r.w, f->style.line_h, true);
	f->desc_h     = field_text_h(ctx, f->desc, r.w, 0.0f, false);
	XentInsets m  = f->user;
	m.top        += f->header_h > 0.0f ? f->header_h + f->style.gap : 0.0f;
	m.bottom     += f->desc_h;
	( void ) xent_setm(ctx, node, m);
}

static bool field_settext(FluxStore *store, XentCtx *ctx, XentNodeId node, char const *text, bool header) {
	bool       empty = !text || !text [0];
	FluxField *f     = field_get(store, node, !empty);
	if (!f) return empty;
	char **slot = header ? &f->header : &f->desc;
	free(*slot);
	*slot = empty ? NULL : flux_str_dup(text);
	field_apply(f, ctx, node);
	return true;
}

bool flux_field_setheader(FluxStore *store, XentCtx *ctx, XentNodeId node, char const *text) {
	return field_settext(store, ctx, node, text, true);
}

bool flux_field_setdesc(FluxStore *store, XentCtx *ctx, XentNodeId node, char const *text) {
	return field_settext(store, ctx, node, text, false);
}

bool flux_field_setmargin(FluxStore *store, XentCtx *ctx, XentNodeId node, XentInsets user) {
	FluxField *f = field_get(store, node, false);
	if (!f) return xent_setm(ctx, node, user);
	f->user = user;
	field_apply(f, ctx, node);
	return true;
}

void flux_field_free(FluxField *field) {
	if (!field) return;
	free(field->header);
	free(field->desc);
	free(field);
}

void flux_field_syncall(FluxStore *store, XentCtx *ctx) {
	uint32_t n = flux_store_nfield(store);
	for (uint32_t i = 0u; i < n; i++) {
		XentNodeId node = flux_store_field(store, i);
		FluxField *f    = field_get(store, node, false);
		XentRect   r    = {0};
		if (!f || !xent_node_valid(ctx, node)) continue;
		xent_layout_rect(ctx, node, &r);
		if (r.w != f->width) field_apply(f, ctx, node);
	}
}

char const *flux_field_header(FluxStore *store, XentNodeId node) {
	FluxField *f = field_get(store, node, false);
	return f ? f->header : NULL;
}

char const *flux_field_desc(FluxStore *store, XentNodeId node) {
	FluxField *f = field_get(store, node, false);
	return f ? f->desc : NULL;
}

void flux_field_snap(FluxFieldSnap *out, FluxNodeRec const *nd) {
	*out = (FluxFieldSnap) {0};
	if (!nd || !nd->field) return;
	FluxField const *f = nd->field;
	*out               = (FluxFieldSnap) {
	  .header   = f->header,
	  .desc     = f->desc,
	  .header_h = f->header ? f->header_h : 0.0f,
	  .desc_h   = f->desc ? f->desc_h : 0.0f,
	  .gap      = f->style.gap,
	  .line_h   = f->style.line_h,
	  .tone     = f->style.tone};
}

FluxRect flux_field_visual(FluxFieldSnap const *snap, FluxRect bounds) {
	float top = snap->header_h > 0.0f ? snap->header_h + snap->gap : 0.0f;
	return (FluxRect) {bounds.x, bounds.y - top, bounds.w, bounds.h + top + snap->desc_h};
}

static FluxColor field_header_color(FluxThemeColors const *t, uint8_t tone, bool enabled) {
	if (tone == FIELD_TONE_TEXT) return enabled ? t->text_primary : t->text_disabled;
	return enabled ? t->base_high : t->base_medium_low;
}

XentDl *
flux_field_record(FluxRenderCtx const *rc, FluxFieldSnap const *snap, float w, float h, bool enabled, bool rtl) {
	if (snap->header_h <= 0.0f && snap->desc_h <= 0.0f) return NULL;
	XentDlBuilder *b = xent_dl_begin();
	if (!b) return NULL;
	FluxThemeColors const *t = flux_rec_theme(rc);
	XentTextStyle style      = {.font_size = FLUX_FONT_SIZE_DEFAULT, .font_weight = 400u, .flags = XENT_DL_TEXT_WRAP};
	bool          ok         = true;
	if (snap->header_h > 0.0f) {
		FluxRect head = {0.0f, -(snap->header_h + snap->gap), w, snap->header_h};
		ok            = flux_rec_textex(b, &head, snap->header, &style, field_header_color(t, snap->tone, enabled));
	}
	if (ok && snap->desc_h > 0.0f) {
		FluxRect desc = {0.0f, h, w, snap->desc_h};
		style.flags   = 0u;
		ok            = flux_rec_textex(b, &desc, snap->desc, &style, t->base_medium);
	}
	XentDl *list = flux_rec_finish(b, ok);
	if (list && rtl) xent_dl_mirror(list, w);
	return list;
}
