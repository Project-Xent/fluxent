#include "a11y/flux_uia_app.h"
#include "a11y/flux_uia_ids.h"
#include "controls/flux_module.h"
#include "render/flux_icon.h"
#include "controls/factory/flux_factory.h"
#include "store/flux_node_rec.h"
#include "controls/draw/flux_control_draw.h"
#include "runtime/flux_str.h"

#include "controls/factory/flux_init_popup.h"
#include "fluxent/flux_host.h"
#include <xtk/xtk_catalog.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

#define IB_CLOSE_ZONE_W    43.0f
#define IB_MIN_HEIGHT      48.0f
#define IB_PAD_LEFT_TOTAL  46.0f
#define IB_PAD_RIGHT       16.0f
#define IB_CLOSE_COLUMN    48.0f
#define IB_TEXT_TOP        14.0f
#define IB_TEXT_FONT       14.0f
#define IB_VERTICAL_BOTTOM 18.0f
#define IB_ACTION_HEIGHT   32.0f
#define IB_FIT_SLACK       0.5f

typedef struct FluxInfoBarBinding {
	FluxStore *store;
	XentNodeId node;
	XentCtx   *ctx;
	bool       pressed_close;
	bool       pressed_action;
} FluxInfoBarBinding;

typedef struct FluxInfoBarRuntime {
	FluxInfoBarState   data;
	FluxInfoBarBinding binding;
} FluxInfoBarRuntime;

static FluxInfoBarState *info_bar_data(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_INFO_BAR) return NULL;
	return ( FluxInfoBarState * ) nd->component_data;
}

static uint32_t ib_route(FluxStore *store, XentNodeId node, XtkEventId id, XtkEventCause cause) {
	XtkHost *host = flux_store_host(store);
	if (!host) return 0u;
	XtkEvent event = {
	  .id             = id,
	  .target         = ( XtkCtrl ) node,
	  .source         = ( XtkCtrl ) node,
	  .current_target = ( XtkCtrl ) node,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = cause,
	};
	return flux_host_route(host, &event);
}

static float ib_pad_left(FluxInfoBarState const *d) { return d->icon_visible ? IB_PAD_LEFT_TOTAL : 16.0f; }

static float ib_pad_right(FluxInfoBarState const *d) {
	return IB_PAD_RIGHT + (d->is_closable ? IB_CLOSE_COLUMN : 0.0f);
}

static XentSize ib_text_size(XentCtx *ctx, char const *text, uint16_t weight, float avail) {
	XentTextMetrics m = {0};
	if (!text || !text [0] || avail <= 0.0f) return (XentSize) {0};
	XentTextMeasureReq req = {
	  .text              = text,
	  .font_size         = IB_TEXT_FONT,
	  .font_weight       = weight,
	  .width_constraint  = avail,
	  .line_break_policy = XENT_LINEBREAK_WORDWRAP,
	  .width_mode        = isfinite(avail) ? XENT_MEASURE_AT_MOST : XENT_MEASURE_UNDEFINED};
	if (!xent_text_measure(ctx, &req, &m)) return (XentSize) {0};
	return (XentSize) {fminf(ceilf(m.width), avail), ceilf(m.height)};
}

FluxInfoBarLayout flux_infobar_layout(FluxInfoBarState const *d, float bar_w) {
	static float const row_gap [3] = {0.0f, 12.0f, 16.0f};
	static float const row_top [3] = {IB_TEXT_TOP, IB_TEXT_TOP, 8.0f};
	static float const col_gap [3] = {0.0f, 4.0f, 12.0f};
	XentCtx           *ctx         = ( XentCtx * ) d->layout_ctx;
	FluxInfoBarLayout  l           = {0};
	XentRect          *rect [3]    = {&l.title, &l.message, &l.action};
	float              left        = ib_pad_left(d);
	float              avail       = fmaxf(bar_w - left - ib_pad_right(d), 1.0f);
	XentSize           size [3]    = {
	  ib_text_size(ctx, d->title, 600u, avail), ib_text_size(ctx, d->message, 400u, avail),
	  {fminf(d->action_w, avail), IB_ACTION_HEIGHT}
    };
	float total = 0.0f, widest = 0.0f, tallest = 0.0f;
	int   count = 0;
	for (int i = 0; i < 3; i++) {
		if (size [i].w <= 0.0f) continue;
		total   += size [i].w + (count++ ? row_gap [i] : 0.0f);
		widest   = fmaxf(widest, size [i].w);
		tallest  = fmaxf(tallest, size [i].h + row_top [i]);
	}
	bool  column = count == 1 || total > avail + IB_FIT_SLACK || tallest > IB_MIN_HEIGHT;
	float x = left, y = IB_TEXT_TOP;
	for (int i = 0, seen = 0; i < 3; i++) {
		if (size [i].w <= 0.0f) continue;
		if (seen++) *(column ? &y : &x) += column ? col_gap [i] : row_gap [i];
		*rect [i]            = (XentRect) {x, column ? y : row_top [i], size [i].w, size [i].h};
		*(column ? &y : &x) += column ? size [i].h : size [i].w;
	}
	l.width  = left + (column ? widest : total) + ib_pad_right(d);
	l.height = column ? fmaxf(y + IB_VERTICAL_BOTTOM, IB_MIN_HEIGHT) : IB_MIN_HEIGHT;
	return l;
}

static bool ib_measure(void *userdata, XentExtMeasureReq const *rq, XentSize *out) {
	bool              open = rq->width_mode == XENT_MEASURE_UNDEFINED || !isfinite(rq->available_w);
	FluxInfoBarLayout l = flux_infobar_layout(( FluxInfoBarState const * ) userdata, open ? INFINITY : rq->available_w);
	*out                = (XentSize) {l.width, l.height};
	return true;
}

static FluxInfoBarLayout ib_layout_of(XentCtx const *ctx, XentNodeId node, FluxInfoBarState const *d) {
	XentRect r = {0};
	xent_layout_rect(ctx, node, &r);
	return flux_infobar_layout(d, r.w > 0.0f ? r.w : INFINITY);
}

static bool info_bar_in_close_zone(FluxInfoBarBinding const *b, float local_x, float local_y) {
	FluxInfoBarState *d = info_bar_data(b->store, b->node);
	if (!d || !d->is_closable) return false;
	XentRect r = {0};
	xent_layout_rect(b->ctx, b->node, &r);
	return local_x >= r.w - IB_CLOSE_ZONE_W && local_y <= IB_MIN_HEIGHT;
}

static bool info_bar_in_action_zone(FluxInfoBarBinding const *b, float local_x, float local_y) {
	FluxInfoBarState *d = info_bar_data(b->store, b->node);
	if (!d || d->action_w <= 0.0f) return false;
	XentRect act = ib_layout_of(b->ctx, b->node, d).action;
	return local_x >= act.x && local_x < act.x + act.w && local_y >= act.y && local_y < act.y + act.h;
}

static void info_bar_do_action(FluxInfoBarBinding const *b) {
	( void ) ib_route(b->store, b->node, XTK_EVENT_INVOKE, XTK_EVENT_CAUSE_USER);
}

static void info_bar_destroy(void *component_data) {
	FluxInfoBarState *d = ( FluxInfoBarState * ) component_data;
	if (!d) return;
	flux_str_free(d->title);
	flux_str_free(d->message);
	flux_str_free(d->action_text);
	free(d);
}

static void ib_set_layout_text(XentCtx *ctx, XentNodeId node, char const *title, char const *message) {
	char        buf [512];
	char const *t = title && title [0] ? title : "";
	char const *m = message && message [0] ? message : "";
	if (t [0] && m [0]) snprintf(buf, sizeof(buf), "%s  %s", t, m);
	else snprintf(buf, sizeof(buf), "%s%s", t, m);
	xent_settext(ctx, node, buf);
}

static char const *ib_severity_name(FluxInfoBarSeverity severity) {
	switch (severity) {
	case FLUX_INFOBAR_SUCCESS : return "Info message, severity success";
	case FLUX_INFOBAR_WARNING : return "Info message, severity warning";
	case FLUX_INFOBAR_ERROR   : return "Info message, severity error";
	default                   : return "Info message, severity informational";
	}
}

static void ib_notify(FluxStore *store, XentNodeId id, FluxInfoBarState const *d, bool open) {
	char text [512];
	bool loud = d->severity == FLUX_INFOBAR_ERROR || d->severity == FLUX_INFOBAR_WARNING;
	int  proc = loud ? FLUX_UIA_PROC_IMPORTANT_ALL : FLUX_UIA_PROC_CURRENT_RECENT;
	snprintf(
	  text, sizeof(text), "%s %s %s", ib_severity_name(d->severity), d->title ? d->title : "",
	  d->message ? d->message : ""
	);
	if (open) flux_uia_notify(store, id, FLUX_UIA_NOTE_OTHER, proc, text, "InfoBarOpenedActivityId");
	else flux_uia_notify(store, id, FLUX_UIA_NOTE_OTHER, proc, "InfoBar dismissed", "InfoBarClosedActivityId");
}

void flux_infobar_relayout(FluxInfoBarState *d) {
	XentCtx   *ctx  = ( XentCtx * ) d->layout_ctx;
	XentNodeId node = d->layout_node;
	if (!ctx || node == XENT_NODE_INVALID) return;
	xent_setcollapsed(ctx, node, !d->is_open);
	if (!d->is_open) {
		xent_setfocusable(ctx, node, false);
		return;
	}
	bool has_children = xent_node_first(ctx, node) != XENT_NODE_INVALID;
	xent_setfocusable(ctx, node, d->is_closable || d->action_w > 0.0f);
	if (has_children) {
		bool has_hdr = (d->title && d->title [0]) || (d->message && d->message [0]) || d->action_w > 0.0f;
		xent_setproto(ctx, node, XENT_PROTOCOL_FLEX);
		xent_setflexdir(ctx, node, XENT_FLEX_COLUMN);
		xent_setitems(ctx, node, XENT_FLEX_ALIGN_STRETCH);
		xent_setfit(ctx, node, false, true);
		xent_settext(ctx, node, "");
		xent_node_clearmeasure(ctx, node);
		float top = has_hdr ? ib_layout_of(ctx, node, d).height : IB_TEXT_TOP;
		xent_setp(ctx, node, (XentInsets) {ib_pad_left(d), top, 16.0f, IB_TEXT_TOP});
		return;
	}
	xent_setp(ctx, node, (XentInsets) {ib_pad_left(d), IB_TEXT_TOP, ib_pad_right(d), IB_TEXT_TOP});
	ib_set_layout_text(ctx, node, d->title, d->message);
	if (!xent_node_hasmeasure(ctx, node)) xent_node_setmeasure(ctx, node, ib_measure, d);
}

static void ib_remeasure(FluxInfoBarState *d) {
	if (d->layout_ctx) xent_node_clearmeasure(( XentCtx * ) d->layout_ctx, d->layout_node);
	flux_infobar_relayout(d);
}

static void info_bar_close(FluxStore *store, XentNodeId node, XtkEventCause cause) {
	uint32_t          flags = ib_route(store, node, XTK_EVENT_CLOSING, cause);
	FluxInfoBarState *d     = info_bar_data(store, node);
	if (!d || !d->is_open || (flags & XTK_EVENT_PREVENT_DEFAULT) != 0u) return;
	d->is_open = false;
	ib_notify(store, node, d, false);
	flux_infobar_relayout(d);
	if (cause != XTK_EVENT_CAUSE_PROGRAM) ( void ) ib_route(store, node, XTK_EVENT_CLOSE, cause);
	( void ) ib_route(store, node, XTK_EVENT_CLOSED, cause);
	d = info_bar_data(store, node);
	if (d && d->on_close && cause != XTK_EVENT_CAUSE_PROGRAM) d->on_close(d->on_close_ctx);
}

static void info_bar_on_pointer_down(void *ctx, float local_x, float local_y, int click_count) {
	( void ) click_count;
	FluxInfoBarBinding *b = ( FluxInfoBarBinding * ) ctx;
	if (!b) return;
	b->pressed_close  = info_bar_in_close_zone(b, local_x, local_y);
	b->pressed_action = !b->pressed_close && info_bar_in_action_zone(b, local_x, local_y);
}

static void info_bar_on_click(void *ctx) {
	FluxInfoBarBinding *b = ( FluxInfoBarBinding * ) ctx;
	if (!b) return;
	if (b->pressed_close) info_bar_close(b->store, b->node, XTK_EVENT_CAUSE_USER);
	else if (b->pressed_action) info_bar_do_action(b);
}

static bool info_bar_on_key(void *ctx, FluxKey key, bool down) {
	FluxInfoBarBinding *b = ( FluxInfoBarBinding * ) ctx;
	if (!down || !b || (key != FLUX_KEY_ENTER && key != FLUX_KEY_SPACE)) return false;
	info_bar_close(b->store, b->node, XTK_EVENT_CAUSE_USER);
	return true;
}

XentNodeId flux_infobar_init(FluxInfoBarDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId node = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_INFO_BAR);
	if (node == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec        *nd = flux_store_find(info->store, node);
	FluxInfoBarRuntime *rt = nd ? ( FluxInfoBarRuntime * ) calloc(1, sizeof(*rt)) : NULL;
	if (!nd || !rt) {
		free(rt);
		return node;
	}
	FluxInfoBarState   *d            = &rt->data;
	FluxInfoBarBinding *b            = &rt->binding;
	d->severity                      = info->severity;
	d->title                         = flux_str_dup(info->title);
	d->message                       = flux_str_dup(info->message);
	d->is_open                       = info->is_open;
	d->is_closable                   = info->is_closable;
	d->icon_visible                  = info->icon_visible;
	d->on_close                      = info->on_close;
	d->on_close_ctx                  = info->userdata;
	d->layout_ctx                    = info->ctx;
	d->layout_node                   = node;

	b->store                         = info->store;
	b->node                          = node;
	b->ctx                           = info->ctx;

	nd->component_data               = d;
	nd->destroy_component_data       = info_bar_destroy;
	nd->behavior.on_pointer_down     = info_bar_on_pointer_down;
	nd->behavior.on_pointer_down_ctx = b;
	nd->behavior.on_click            = info_bar_on_click;
	nd->behavior.on_click_ctx        = b;
	nd->behavior.on_key              = info_bar_on_key;
	nd->behavior.on_key_ctx          = b;

	xent_setsize(info->ctx, node, (XentSize) {NAN, NAN});
	xent_setminsize(info->ctx, node, (XentSize) {0.0f, IB_MIN_HEIGHT});
	xent_setfontsize(info->ctx, node, IB_TEXT_FONT);
	xent_setlinebreak(info->ctx, node, XENT_LINEBREAK_WORDWRAP);
	xent_sem_setrole(info->ctx, node, XENT_SEM_ROLE_CONTAINER);
	flux_infobar_relayout(d);
	d->notify_open = d->is_open;
	return node;
}

void flux_infobar_frame(FluxStore *store, XentNodeId node) {
	FluxInfoBarState *d = info_bar_data(store, node);
	if (!d) return;
	flux_infobar_relayout(d);
	if (!d->notify_open) return;
	d->notify_open = false;
	if (d->is_open) ib_notify(store, node, d, true);
}

void flux_prop_infobarseverity(FluxStore *store, XentNodeId id, FluxInfoBarSeverity severity) {
	FluxInfoBarState *d = info_bar_data(store, id);
	if (!d) return;
	d->severity = severity;
}

void flux_prop_infobartitle(FluxStore *store, XentNodeId id, char const *title) {
	FluxInfoBarState *d = info_bar_data(store, id);
	if (!d) return;
	flux_str_replace(&d->title, title);
	ib_remeasure(d);
}

void flux_prop_infobarmessage(FluxStore *store, XentNodeId id, char const *message) {
	FluxInfoBarState *d = info_bar_data(store, id);
	if (!d) return;
	flux_str_replace(&d->message, message);
	ib_remeasure(d);
}

#define IB_UIA_PAD_LEFT     16.0f
#define IB_UIA_ICON_TOP     16.0f
#define IB_UIA_ICON_SIZE    16.0f
#define IB_UIA_CLOSE_SIZE   38.0f
#define IB_UIA_CLOSE_MARGIN 5.0f

enum
{
	IB_PART_ICON   = 0,
	IB_PART_TITLE  = 1,
	IB_PART_MSG    = 2,
	IB_PART_ACTION = 3,
	IB_PART_CLOSE  = 4,
};

static int ib_build_parts(FluxInfoBarState const *d, int parts [5]) {
	int n = 0;
	if (d->icon_visible) parts [n++] = IB_PART_ICON;
	parts [n++] = IB_PART_TITLE;
	parts [n++] = IB_PART_MSG;
	if (d->action_w > 0.0f) parts [n++] = IB_PART_ACTION;
	if (d->is_closable) parts [n++] = IB_PART_CLOSE;
	return n;
}

static int ib_part_of(FluxInfoBarState const *d, int sub) {
	int idx = sub - FLUX_UIA_SUB_HEAD;
	int parts [5];
	int n = ib_build_parts(d, parts);
	return (idx >= 0 && idx < n) ? parts [idx] : -1;
}

int flux_infobar_uiaheads(FluxStore *store, XentNodeId node) {
	FluxInfoBarState *d = info_bar_data(store, node);
	int               parts [5];
	return d ? ib_build_parts(d, parts) : 0;
}

int flux_infobar_uiabefore(FluxStore *store, XentNodeId node, XentNodeId child) {
	( void ) child;
	FluxInfoBarState *d = info_bar_data(store, node);
	int               parts [5];
	return d ? ib_build_parts(d, parts) - d->is_closable : 0;
}

int flux_infobar_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns) {
	FluxInfoBarState *d    = info_bar_data(store, node);
	int               part = d ? ib_part_of(d, sub) : -1;
	bool              btn  = part == IB_PART_ACTION || part == IB_PART_CLOSE;
	*patterns              = btn ? FLUX_UIA_P_INVOKE : FLUX_UIA_P_TEXT;
	return btn ? FLUX_UIA_BUTTON : FLUX_UIA_TEXT;
}

static XentRect ib_uia_text_rect(FluxInfoBarState const *d, XentRect r, bool message) {
	FluxInfoBarLayout l    = flux_infobar_layout(d, r.w);
	XentRect          part = message ? l.message : l.title;
	return (XentRect) {r.x + part.x, r.y + part.y, part.w, part.h};
}

bool flux_infobar_uiarect(FluxStore *store, XentNodeId node, int sub, XentRect *rect) {
	FluxInfoBarState *d = info_bar_data(store, node);
	XentRect          r = *rect;
	if (!d) return false;
	switch (ib_part_of(d, sub)) {
	case IB_PART_ICON :
		*rect = (XentRect) {r.x + IB_UIA_PAD_LEFT, r.y + IB_UIA_ICON_TOP, IB_UIA_ICON_SIZE, IB_UIA_ICON_SIZE};
		return true;
	case IB_PART_TITLE  : *rect = ib_uia_text_rect(d, r, false); return true;
	case IB_PART_MSG    : *rect = ib_uia_text_rect(d, r, true); return true;
	case IB_PART_ACTION : {
		XentRect act = flux_infobar_layout(d, r.w).action;
		*rect        = (XentRect) {r.x + act.x, r.y + act.y, act.w, act.h};
		return true;
	}
	case IB_PART_CLOSE :
		*rect = (XentRect) {
		  r.x + r.w - IB_UIA_CLOSE_MARGIN - IB_UIA_CLOSE_SIZE, r.y + IB_UIA_CLOSE_MARGIN, IB_UIA_CLOSE_SIZE,
		  IB_UIA_CLOSE_SIZE};
		return true;
	default : return false;
	}
}

static char const *ib_uia_glyph(FluxInfoBarSeverity severity) {
	static char const *const glyph [4] = {"\xEF\x84\xBF", "\xEF\x84\xBE", "\xEF\x84\xBC", "\xEF\x84\xBD"};
	return ( unsigned ) severity < 4u ? glyph [severity] : glyph [0];
}

static char const *ib_uia_text_content(FluxInfoBarState const *d, int part) {
	if (part == IB_PART_ICON) return ib_uia_glyph(d->severity);
	return part == IB_PART_TITLE ? d->title : d->message;
}

bool flux_infobar_uiatext(FluxStore *store, XentNodeId node, int sub, FluxUiaTextView *out) {
	FluxInfoBarState *d    = info_bar_data(store, node);
	int               part = d ? ib_part_of(d, sub) : -1;
	XentRect          r    = {0};
	if (!d || part < IB_PART_ICON || part > IB_PART_MSG) return false;
	xent_layout_rect(flux_store_ctx(store), node, &r);
	XentRect    box  = part != IB_PART_ICON ? ib_uia_text_rect(d, r, part == IB_PART_MSG)
	                                        : (XentRect) {0, 0, IB_UIA_ICON_SIZE, IB_UIA_ICON_SIZE};
	char const *text = ib_uia_text_content(d, part);
	*out             = (FluxUiaTextView) {
	  .text = text ? text : "", .layout_w = box.w + 1.0f, .clip = {0.0f, 0.0f, box.w + 1.0f, box.h},
                    .readonly = true
    };
	out->style.font_family = part == IB_PART_ICON ? flux_icon_fontfamily() : NULL;
	out->style.font_size   = part == IB_PART_ICON ? IB_UIA_ICON_SIZE : IB_TEXT_FONT;
	out->style.font_weight = part == IB_PART_TITLE ? FLUX_FONT_SEMI_BOLD : FLUX_FONT_REGULAR;
	out->style.word_wrap   = part != IB_PART_ICON;
	return true;
}

void flux_infobar_uianame(FluxStore *store, XentNodeId node, int sub, char *out, size_t size) {
	FluxInfoBarState *d = info_bar_data(store, node);
	if (!d) return;
	switch (ib_part_of(d, sub)) {
	case IB_PART_ICON   : snprintf(out, size, "%s", ib_severity_name(d->severity)); break;
	case IB_PART_TITLE  : snprintf(out, size, "%s", d->title ? d->title : ""); break;
	case IB_PART_MSG    : snprintf(out, size, "%s", d->message ? d->message : ""); break;
	case IB_PART_ACTION : snprintf(out, size, "%s", d->action_text ? d->action_text : ""); break;
	default             : snprintf(out, size, "Close"); break;
	}
}

bool flux_infobar_uiafocused(FluxStore *store, XentNodeId node, int sub) {
	FluxInfoBarState *d = info_bar_data(store, node);
	return d && d->is_closable && ib_part_of(d, sub) == IB_PART_CLOSE;
}

bool flux_infobar_uiainvoke(FluxStore *store, XentNodeId node, int sub) {
	XentCtx          *ctx  = flux_store_ctx(store);
	FluxInfoBarState *d    = info_bar_data(store, node);
	int               part = d ? ib_part_of(d, sub) : -1;
	if (part != IB_PART_ACTION && part != IB_PART_CLOSE) return false;
	flux_uia_note(store, node, sub, FLUX_UIA_EVT_INVOKED);
	FluxInfoBarBinding bind = {.store = store, .node = node, .ctx = ctx};
	if (part == IB_PART_ACTION) info_bar_do_action(&bind);
	else info_bar_close(store, node, XTK_EVENT_CAUSE_USER);
	return true;
}

bool flux_infobar_uiaconcealed(FluxStore *store, XentNodeId node) {
	FluxInfoBarState *d = info_bar_data(store, node);
	return d && !d->is_open;
}

void flux_prop_infobaropen(FluxStore *store, XentNodeId id, bool open) {
	FluxInfoBarState *d = info_bar_data(store, id);
	if (!d || d->is_open == open) return;
	if (!open) {
		info_bar_close(store, id, XTK_EVENT_CAUSE_PROGRAM);
		return;
	}
	d->is_open = true;
	ib_notify(store, id, d, true);
	flux_infobar_relayout(d);
	( void ) ib_route(store, id, XTK_EVENT_OPENED, XTK_EVENT_CAUSE_PROGRAM);
}

void flux_prop_infobarclosable(FluxStore *store, XentNodeId id, bool closable) {
	FluxInfoBarState *d = info_bar_data(store, id);
	if (!d || d->is_closable == closable) return;
	d->is_closable = closable;
	flux_infobar_relayout(d);
}

void flux_infobar_seticon(FluxStore *store, XentNodeId id, char const *icon) {
	FluxInfoBarState *d = info_bar_data(store, id);
	if (!d) return;
	wchar_t const *wc = icon && icon [0] ? flux_icon_lookup(icon) : NULL;
	d->icon_glyph     = wc ? ( uint32_t ) wc [0] : 0u;
}

void flux_infobar_seticonvisible(FluxStore *store, XentNodeId id, bool visible) {
	FluxInfoBarState *d = info_bar_data(store, id);
	if (!d || d->icon_visible == visible) return;
	d->icon_visible = visible;
	flux_infobar_relayout(d);
}

void flux_infobar_setaction(FluxStore *store, XentNodeId id, char const *action_text) {
	FluxInfoBarState *d = info_bar_data(store, id);
	if (!d) return;
	flux_str_replace(&d->action_text, action_text);
	if (!action_text || !action_text [0]) d->action_w = 0.0f;
	else {
		float tw    = ib_text_size(flux_store_ctx(store), action_text, 400u, 240.0f).w;
		d->action_w = tw + 24.0f < 64.0f ? 64.0f : tw + 24.0f;
	}
	flux_infobar_relayout(d);
}
