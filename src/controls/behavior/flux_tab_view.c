#include "a11y/flux_uia_ids.h"
#include "controls/flux_module.h"
#include "controls/behavior/flux_uia_part.h"
#include "controls/factory/flux_factory.h"
#include "store/flux_node_rec.h"
#include "controls/draw/flux_control_draw.h"
#include "render/flux_fluent.h"
#include "runtime/flux_anim_driver.h"
#include "runtime/flux_str.h"

#include "controls/factory/flux_init_nav.h"
#include "fluxent/flux_host.h"
#include "input/flux_input_internal.h"
#include "fluxent/flux_window.h"
#include <xtk/xtk_catalog.h>
#include "controls/state/flux_scroll_state.h"
#include "controls/state/flux_tab_view_state.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define TAB_CLOSE_MS        166.0f
#define TAB_WIDTH_ANIM_MS   250.0f
#define TAB_SLIDE_MS        250.0f
#define TAB_SCROLL_ANIM_MS  250.0f
#define TAB_REPEAT_DELAY_MS 400
#define TAB_REPEAT_INTERVAL 100
#define TAB_CLOSE_BATCH     32
#define TAB_REFOCUS_FRAMES  3
#define TAB_SCROLL_RESERVE  (2.0f * (FLUX_TAB_SCROLL_W + FLUX_TAB_SCROLL_PAD_OUT + FLUX_TAB_SCROLL_PAD_IN))

static FluxTabViewState *tv_data(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->component_type != FLUX_CONTROL_TAB_VIEW) return NULL;
	return ( FluxTabViewState * ) nd->component_data;
}

static void tv_repaint(FluxTabViewState *tv) {
	HWND h = flux_window_hwnd(tv->window);
	if (h) InvalidateRect(h, NULL, FALSE);
}

static bool tv_host_owned(FluxTabViewState const *tv) {
	XtkHost *host = flux_store_host(tv->store);
	return host && host->vt && host->vt->type && host->vt->type(host, ( XtkCtrl ) tv->root) == XTK_CTRL_TABS;
}

static void tv_route(FluxTabViewState *tv, XtkEventId event_id, int index) {
	XtkHost *host = flux_store_host(tv->store);
	if (!host || !tv_host_owned(tv)) return;
	XtkEvent event = {
	  .id             = event_id,
	  .target         = ( XtkCtrl ) tv->root,
	  .source         = ( XtkCtrl ) tv->root,
	  .current_target = ( XtkCtrl ) tv->root,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = XTK_EVENT_CAUSE_USER,
	  .payload        = {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = index},
	};
	flux_host_route(host, &event);
}

static void tv_route_move(FluxTabViewState *tv, int from, int to) {
	XtkHost *host = flux_store_host(tv->store);
	if (!host || !tv_host_owned(tv)) return;
	XtkEvent event = {
	  .id             = XTK_EVENT_MOVE,
	  .target         = ( XtkCtrl ) tv->root,
	  .source         = ( XtkCtrl ) tv->root,
	  .current_target = ( XtkCtrl ) tv->root,
	  .phase          = XTK_EVENT_PHASE_TARGET,
	  .cause          = XTK_EVENT_CAUSE_USER,
	  .payload        = {.kind = XTK_EVENT_PAYLOAD_MOVE, .u.move = {.from = from, .to = to}},
	};
	flux_host_route(host, &event);
}

static bool tv_slot_open(FluxTabViewState const *tv, int slot) {
	return !tv->slots [slot]->tab.closed && tv->slots [slot]->tab.kind == FLUX_TAB_KIND_TAB;
}

static int tv_order_pos(FluxTabViewState const *tv, int slot) {
	for (int p = 0; p < tv->count; p++)
		if (tv->order [p] == slot) return p;
	return -1;
}

static int tv_open_count(FluxTabViewState const *tv) {
	int count = 0;
	for (int p = 0; p < tv->count; p++) count += tv_slot_open(tv, tv->order [p]);
	return count;
}

static int tv_model_index(FluxTabViewState const *tv, int slot) {
	int index = 0;
	for (int p = 0; p < tv->count; p++) {
		int at = tv->order [p];
		if (!tv_slot_open(tv, at)) continue;
		if (at == slot) return index;
		index++;
	}
	return -1;
}

static int tv_model_slot(FluxTabViewState const *tv, int index) {
	if (index < 0) return -1;
	for (int p = 0; p < tv->count; p++) {
		int slot = tv->order [p];
		if (!tv_slot_open(tv, slot)) continue;
		if (index-- == 0) return slot;
	}
	return -1;
}

static int tv_open_from(FluxTabViewState const *tv, int pos, int dir) {
	for (int p = pos + dir; p >= 0 && p < tv->count; p += dir)
		if (tv_slot_open(tv, tv->order [p])) return tv->order [p];
	return -1;
}

static FluxScrollState *tv_scroll(FluxTabViewState const *tv) {
	FluxNodeRec *nd = flux_store_find(tv->store, tv->tabs_host);
	return nd ? ( FluxScrollState * ) nd->component_data : NULL;
}

static void tv_attach_content(FluxTabViewState *tv, int idx, bool attach) {
	if (idx < 0 || idx >= tv->count) return;
	XentNodeId c = tv->slots [idx]->tab.content;
	if (c == XENT_NODE_INVALID) return;
	if (attach) xent_node_append(tv->ctx, tv->content, c);
	else xent_node_remove(tv->ctx, tv->content, c);
}

static void tv_update_widths(FluxTabViewState *tv, bool animate);
static void tv_sync_close(FluxTabViewState *tv, FluxTabViewItem *it);
static void tv_anim_start(FluxTabViewState *tv);
static void tv_scroll_to(FluxTabViewState *tv, float target);
static void tv_animate_width(FluxTabViewState *tv, FluxTabViewItem *it, bool animate);
static void tv_sync_scroll_enabled(FluxTabViewState *tv);
static void tv_restack_strip(FluxTabViewState *tv);

static void tv_scroll_into_view(FluxTabViewState *tv, int slot) {
	FluxScrollState *sd = tv_scroll(tv);
	XentRect         hr = {0};
	if (!sd || !tv->scroll_visible) return;
	if (!xent_layout_rect(tv->ctx, tv->tabs_host, &hr) || hr.w <= 0.0f) return;

	float x0 = FLUX_TAB_LIST_PAD;
	for (int p = 0; p < tv_order_pos(tv, slot); p++)
		if (tv_slot_open(tv, tv->order [p])) x0 += tv->slots [tv->order [p]]->tab.cur_w;
	float x1  = x0 + tv->slots [slot]->tab.cur_w;
	x0       -= FLUX_TAB_LIST_PAD;
	x1       += FLUX_TAB_LIST_PAD;
	if (x0 < sd->scroll_x) tv_scroll_to(tv, x0);
	else if (x1 > sd->scroll_x + hr.w) tv_scroll_to(tv, x1 - hr.w);
}

static bool tv_note_focus(FluxTabViewState *tv, XentNodeId scope, int tab) {
	XentNodeId focus = flux_input_focus(tv->input);
	if (focus == XENT_NODE_INVALID || !input_within(tv->ctx, focus, scope)) return false;
	FluxNodeRec const *nd  = flux_store_find(tv->store, focus);
	tv->refocus_frames     = TAB_REFOCUS_FRAMES;
	tv->refocus_suppressed = !nd || nd->state.suppress_focus;
	tv->refocus_tab        = tab;
	tv->refocus_from       = focus;
	return true;
}

static bool tv_focus_lost(FluxTabViewState const *tv) {
	XentNodeId focus = flux_input_focus(tv->input);
	if (focus == XENT_NODE_INVALID || !xent_node_valid(tv->ctx, focus)) return true;
	if (focus != tv->refocus_from) return false;
	XentNodeId top = tv->root;
	while (xent_node_parent(tv->ctx, top) != XENT_NODE_INVALID) top = xent_node_parent(tv->ctx, top);
	return !input_within(tv->ctx, focus, top);
}

static void tv_restore_focus(FluxTabViewState *tv) {
	if (!tv->refocus_frames) return;
	tv->refocus_frames--;
	if (!tv_focus_lost(tv)) return;
	int last = tv_open_count(tv) - 1;
	int tab  = tv->refocus_tab < last ? tv->refocus_tab : last;
	int slot = tv->refocus_tab < 0 ? tv->selected : tv_model_slot(tv, tab);
	if (slot < 0) {
		if (tv->add_visible && tv->add_node != XENT_NODE_INVALID)
			flux_input_setfocus(tv->input, tv->add_node, tv->refocus_suppressed);
		return;
	}
	if (tv->refocus_tab < 0 && flux_input_focuswithin(tv->input, tv->content, tv->refocus_suppressed)) return;
	flux_input_setfocus(tv->input, tv->slots [slot]->tab.tab_node, tv->refocus_suppressed);
}

static bool tv_select_apply(FluxTabViewState *tv, int idx) {
	if (idx < 0 || idx >= tv->count || !tv_slot_open(tv, idx)) return false;
	if (idx == tv->selected) return false;
	tv_note_focus(tv, tv->content, -1);
	if (tv->selected >= 0) tv_attach_content(tv, tv->selected, false);
	int prev     = tv->selected;
	tv->selected = idx;
	if (idx >= 0) tv->focus_node = tv->slots [idx]->tab.tab_node;
	tv_attach_content(tv, idx, true);
	if (prev >= 0) xent_sem_setselected(tv->ctx, tv->slots [prev]->tab.tab_node, false);
	xent_sem_setselected(tv->ctx, tv->slots [idx]->tab.tab_node, true);
	if (prev >= 0) tv_sync_close(tv, &tv->slots [prev]->tab);
	tv_sync_close(tv, &tv->slots [idx]->tab);
	if (tv->width_mode == FLUX_TAB_WIDTH_COMPACT) tv_update_widths(tv, true);
	tv_scroll_into_view(tv, idx);
	tv_repaint(tv);
	return true;
}

static void tv_select(FluxTabViewState *tv, int idx) {
	if (!tv_select_apply(tv, idx)) return;
	int index = tv_model_index(tv, idx);
	tv_route(tv, XTK_EVENT_SELECT, index);
	if (tv->on_selection_changed) tv->on_selection_changed(tv->selection_ctx, index);
}

static float tv_measure_width(FluxTabViewState *tv, char const *icon, char const *label, bool closable) {
	float w = FLUX_TAB_PAD_L
	        + (closable ? FLUX_TAB_CLOSE_MARGIN_L + FLUX_TAB_CLOSE_W + FLUX_TAB_PAD_R : FLUX_TAB_PAD_R_NOCLOSE);
	if (icon) w += FLUX_TAB_ICON + FLUX_TAB_ICON_GAP;
	if (label && tv->text) {
		FluxTextStyle ts  = {0};
		ts.font_size      = FLUX_TAB_FONT;
		ts.font_weight    = FLUX_FONT_SEMI_BOLD;
		w                += flux_text_measure(tv->text, label, &ts, FLT_MAX).w;
	}
	return flux_clampf(w, FLUX_TAB_MIN_W, FLUX_TAB_MAX_W);
}

static float tv_node_width(FluxTabViewState *tv, XentNodeId node) {
	XentRect r = {0};
	if (node == XENT_NODE_INVALID || !xent_layout_rect(tv->ctx, node, &r)) return 0.0f;
	return r.w;
}

static float tv_avail_base(FluxTabViewState *tv) {
	XentRect sr = {0};
	if (!xent_layout_rect(tv->ctx, tv->strip, &sr) || sr.w <= 0.0f) return -1.0f;
	float left = tv->strip_header == XENT_NODE_INVALID ? FLUX_TAB_STRIP_LEFT_MIN : tv_node_width(tv, tv->strip_header);
	float base = sr.w - left - tv_node_width(tv, tv->strip_footer);
	if (tv->add_visible) base -= FLUX_TAB_ADD_PAD_L + FLUX_TAB_ADD_W;
	return base;
}

static float tv_mode_width(FluxTabViewState const *tv, FluxTabViewItem const *it, float equal_w) {
	if (tv->width_mode == FLUX_TAB_WIDTH_EQUAL) return equal_w;
	if (tv->width_mode == FLUX_TAB_WIDTH_COMPACT && tv->selected != it->index)
		return it->close_shown ? FLUX_TAB_COMPACT_CLOSE_W : FLUX_TAB_COMPACT_W;
	return it->width;
}

static void tv_animate_width(FluxTabViewState *tv, FluxTabViewItem *it, bool animate) {
	if (!animate || fabsf(it->cur_w - it->disp_w) < 0.5f) {
		it->disp_w = it->cur_w;
		it->w_anim = false;
		xent_setsize(tv->ctx, it->tab_node, (XentSize) {it->disp_w, FLUX_TAB_MIN_H});
		return;
	}
	it->w_from  = it->disp_w;
	it->w_start = flux_anim_now();
	it->w_anim  = true;
	tv_anim_start(tv);
}

static bool tv_node_hot(FluxTabViewState *tv, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(tv->store, node);
	return nd && (nd->state.hovered || nd->state.pressed);
}

static void tv_sync_close(FluxTabViewState *tv, FluxTabViewItem *it) {
	if (it->close_node == XENT_NODE_INVALID) return;
	bool show = it->closable && !it->closing;
	if (show && tv->close_overlay == FLUX_TAB_CLOSE_OVERLAY_ON_HOVER)
		show = tv->selected == it->index || tv_node_hot(tv, it->tab_node) || tv_node_hot(tv, it->close_node);
	it->close_shown = show;
	xent_setsize(tv->ctx, it->close_node, (XentSize) {show ? FLUX_TAB_CLOSE_W : 0.0f, show ? FLUX_TAB_CLOSE_H : 0.0f});
}

static void tv_hover_changed(void *ctx, bool hovered) {
	( void ) hovered;
	FluxTabViewItem  *it    = ( FluxTabViewItem * ) ctx;
	FluxTabViewState *tv    = it->tv;
	bool              shown = it->close_shown;
	tv_sync_close(tv, it);
	if (it->close_shown != shown && tv->width_mode == FLUX_TAB_WIDTH_COMPACT && tv->selected != it->index) {
		it->disp_w = tv_mode_width(tv, it, 0.0f);
		tv_update_widths(tv, true);
	}
	tv_repaint(tv);
}

static void tv_sync_scroll_enabled(FluxTabViewState *tv) {
	if (!tv->scroll_visible) return;
	FluxScrollState *sd = tv_scroll(tv);
	if (!sd) return;
	float avail = tv_avail_base(tv) - TAB_SCROLL_RESERVE;
	float max_x = flux_maxf(0.0f, sd->content_w - avail);
	float at    = tv->scroll_anim ? tv->scroll_target : sd->scroll_x;
	xent_sem_setenabled(tv->ctx, tv->scroll_dec, at > 0.1f);
	xent_sem_setenabled(tv->ctx, tv->scroll_inc, at < max_x - 0.1f);
}

static XentInsets tv_scroll_btn_margin(bool show, float pad_start, float pad_end) {
	if (!show) return (XentInsets) {0};
	return (XentInsets) {pad_start, 0.0f, pad_end, FLUX_TAB_SCROLL_PAD_B};
}

static void tv_show_scroll_buttons(FluxTabViewState *tv, bool show) {
	if (tv->scroll_visible == show) return;
	tv->scroll_visible = show;
	float w            = show ? FLUX_TAB_SCROLL_W : 0.0f;
	float h            = show ? FLUX_TAB_SCROLL_H : 0.0f;
	xent_setsize(tv->ctx, tv->scroll_dec, (XentSize) {w, h});
	xent_setsize(tv->ctx, tv->scroll_inc, (XentSize) {w, h});
	xent_setm(tv->ctx, tv->scroll_dec, tv_scroll_btn_margin(show, FLUX_TAB_SCROLL_PAD_OUT, FLUX_TAB_SCROLL_PAD_IN));
	xent_setm(tv->ctx, tv->scroll_inc, tv_scroll_btn_margin(show, FLUX_TAB_SCROLL_PAD_IN, FLUX_TAB_SCROLL_PAD_OUT));
}

static float tv_equal_width(int n, float avail) {
	return flux_clampf((avail - FLUX_TAB_LIST_PAD * 2.0f) / ( float ) n, FLUX_TAB_MIN_W, FLUX_TAB_MAX_W);
}

static float tv_mode_total(FluxTabViewState *tv, int n, float avail) {
	float equal_w = tv_equal_width(n, avail);
	float total   = FLUX_TAB_LIST_PAD * 2.0f;
	for (int i = 0; i < tv->count; i++)
		if (tv_slot_open(tv, i)) total += tv_mode_width(tv, &tv->slots [i]->tab, equal_w);
	return total;
}

static float tv_apply_tab_widths(FluxTabViewState *tv, float equal_w, bool animate) {
	float total = FLUX_TAB_LIST_PAD * 2.0f;
	for (int i = 0; i < tv->count; i++) {
		FluxTabViewItem *it = &tv->slots [i]->tab;
		if (!tv_slot_open(tv, i)) continue;
		if (!it->closing) {
			it->cur_w = tv_mode_width(tv, it, equal_w);
			tv_animate_width(tv, it, animate);
		}
		total += it->cur_w;
	}
	return total;
}

static float tv_display_width(FluxTabViewState const *tv) {
	float width = FLUX_TAB_LIST_PAD * 2.0f;
	for (int i = 0; i < tv->count; i++)
		if (tv_slot_open(tv, i)) width += tv->slots [i]->tab.disp_w;
	return width;
}

static void tv_size_tabs_host(FluxTabViewState *tv, float avail) {
	float width = tv->scroll_visible ? avail : tv_display_width(tv);
	xent_setsize(tv->ctx, tv->tabs_host, (XentSize) {flux_maxf(0.0f, width), FLUX_TAB_MIN_H});
}

static void tv_clamp_scroll(FluxTabViewState *tv, float total, float avail) {
	FluxScrollState *sd = tv_scroll(tv);
	if (!sd) return;
	float max_x   = flux_maxf(0.0f, total - avail);
	sd->content_w = total;
	sd->content_h = FLUX_TAB_MIN_H;
	sd->scroll_x  = flux_clampf(sd->scroll_x, 0.0f, max_x);
	if (tv->scroll_anim) tv->scroll_target = flux_clampf(tv->scroll_target, 0.0f, max_x);
}

static void tv_update_widths(FluxTabViewState *tv, bool animate) {
	int n = 0;
	for (int i = 0; i < tv->count; i++)
		if (tv_slot_open(tv, i)) n++;
	if (n == 0) return;

	float base = tv_avail_base(tv);
	if (base <= 0.0f) {
		tv->widths_valid = false;
		tv_anim_start(tv);
		return;
	}
	tv->widths_valid = true;
	tv->layout_w     = base;
	bool  overflow   = tv_mode_total(tv, n, base) > base + 0.5f;
	float avail      = base - (overflow ? TAB_SCROLL_RESERVE : 0.0f);
	float equal_w    = tv_equal_width(n, avail);
	float total      = tv_apply_tab_widths(tv, equal_w, animate);

	tv_show_scroll_buttons(tv, overflow);
	tv_size_tabs_host(tv, avail);
	tv_clamp_scroll(tv, total, avail);
	tv_sync_scroll_enabled(tv);
}

static bool tv_pointer_in_strip(FluxTabViewState const *tv) {
	return tv->input && flux_input_pointerinside(tv->input, tv->strip);
}

static void tv_queue_width_update(FluxTabViewState *tv, bool defer) {
	if (tv->width_update_pending) defer = tv->width_update_deferred && defer;
	tv->width_update_pending  = true;
	tv->width_update_deferred = defer;
}

static void tv_anim_remove(FluxTabViewState *tv) {
	tv->anim_active = false;
	flux_anim_unregister(tv);
}

static bool tv_step(void *ctx, unsigned long now);

static void tv_anim_start(FluxTabViewState *tv) {
	tv->anim_active = true;
	flux_anim_register(tv, tv_step);
}

typedef struct TvCloseEvent {
	int closed;
	int selected;
} TvCloseEvent;

typedef struct TvCloseDispatch {
	FluxStore *store;
	XentNodeId root;
	void       (*closed)(void *, int);
	void      *closed_ctx;
	void       (*selected)(void *, int);
	void      *selected_ctx;
} TvCloseDispatch;

static TvCloseEvent tv_finalize_close(FluxTabViewState *tv, int idx) {
	FluxTabViewItem *it     = &tv->slots [idx]->tab;
	int              closed = tv_model_index(tv, idx);
	it->closing             = false;
	it->closed              = true;
	if (!tv_note_focus(tv, it->tab_node, closed)) tv_note_focus(tv, tv->content, -1);
	if (tv->selected == idx) {
		tv_attach_content(tv, idx, false);
		tv->selected = -1;
	}
	xent_node_remove(tv->ctx, tv->tabs_host, it->tab_node);
	xent_node_destroy(tv->ctx, it->tab_node);
	if (it->content != XENT_NODE_INVALID) xent_node_destroy(tv->ctx, it->content);
	it->tab_node = XENT_NODE_INVALID;
	it->content  = XENT_NODE_INVALID;
	flux_str_free(it->label);
	flux_str_free(it->icon_name);
	it->label     = NULL;
	it->icon_name = NULL;

	int next      = -1;
	if (tv->selected < 0) {
		int pos = tv_order_pos(tv, idx);
		next    = tv_open_from(tv, pos, +1);
		if (next < 0) next = tv_open_from(tv, pos, -1);
		if (next >= 0 && !tv_select_apply(tv, next)) next = -1;
	}
	tv_queue_width_update(tv, it->defer_width_update);

	return (TvCloseEvent) {
	  .closed   = closed,
	  .selected = next >= 0 ? tv_model_index(tv, next) : -1,
	};
}

static void tv_begin_close(FluxTabViewState *tv, int idx, bool pointer_close) {
	if (idx < 0 || idx >= tv->count || !tv_slot_open(tv, idx) || tv->slots [idx]->tab.closing) return;
	if (!tv->slots [idx]->tab.closable) return;
	FluxStore *store = tv->store;
	XentNodeId root  = tv->root;
	if (tv->on_close_requested) {
		bool close = tv->on_close_requested(tv->close_requested_ctx, idx);
		tv         = tv_data(store, root);
		if (!close || !tv || idx < 0 || idx >= tv->count || !tv_slot_open(tv, idx)) return;
	}
	XentRect r = {0};
	xent_layout_rect(tv->ctx, tv->slots [idx]->tab.tab_node, &r);
	tv->slots [idx]->tab.w_anim             = false;
	tv->slots [idx]->tab.close_w0           = r.w > 0.0f ? r.w : tv->slots [idx]->tab.disp_w;
	tv->slots [idx]->tab.close_start        = flux_anim_now();
	tv->slots [idx]->tab.closing            = true;
	bool last                               = tv_model_index(tv, idx) == tv_open_count(tv) - 1;
	tv->slots [idx]->tab.defer_width_update = pointer_close && !last && tv_pointer_in_strip(tv);
	tv_sync_close(tv, &tv->slots [idx]->tab);
	tv_anim_start(tv);
}

static void tv_scroll_to(FluxTabViewState *tv, float target) {
	FluxScrollState *sd = tv_scroll(tv);
	if (!sd) return;
	float avail       = tv_avail_base(tv) - (tv->scroll_visible ? TAB_SCROLL_RESERVE : 0.0f);
	tv->scroll_target = flux_clampf(target, 0.0f, flux_maxf(0.0f, sd->content_w - avail));
	tv->scroll_from   = sd->scroll_x;
	tv->scroll_start  = flux_anim_now();
	tv->scroll_anim   = true;
	tv_sync_scroll_enabled(tv);
	tv_anim_start(tv);
}

static void tv_scroll_by(FluxTabViewState *tv, float dx) {
	FluxScrollState *sd = tv_scroll(tv);
	if (!sd) return;
	tv_scroll_to(tv, (tv->scroll_anim ? tv->scroll_target : sd->scroll_x) + dx);
}

static void tv_scroll_btn_down(void *ctx, float x, float y, int clicks) {
	( void ) x;
	( void ) y;
	( void ) clicks;
	FluxTabViewItem  *it = ( FluxTabViewItem * ) ctx;
	FluxTabViewState *tv = it->tv;
	int               d  = (it->kind == FLUX_TAB_KIND_SCROLL_DEC) ? -1 : +1;
	tv_scroll_by(tv, ( float ) d * FLUX_TAB_SCROLL_AMOUNT);
	tv->scroll_held = d;
	tv->scroll_next = flux_anim_now() + TAB_REPEAT_DELAY_MS;
	tv_anim_start(tv);
}

static void tv_scroll_btn_release(void *ctx) {
	FluxTabViewItem *it = ( FluxTabViewItem * ) ctx;
	it->tv->scroll_held = 0;
}

static void tv_rebuild_tab_order(FluxTabViewState *tv) {
	for (int p = 0; p < tv->count; p++) {
		int slot = tv->order [p];
		if (tv->slots [slot]->tab.closed) continue;
		xent_node_remove(tv->ctx, tv->tabs_host, tv->slots [slot]->tab.tab_node);
	}
	for (int p = 0; p < tv->count; p++) {
		int slot = tv->order [p];
		if (tv->slots [slot]->tab.closed) continue;
		xent_node_append(tv->ctx, tv->tabs_host, tv->slots [slot]->tab.tab_node);
	}
}

static void tv_drag_swap(FluxTabViewState *tv, int pos_a, int pos_b) {
	int tmp           = tv->order [pos_a];
	tv->order [pos_a] = tv->order [pos_b];
	tv->order [pos_b] = tmp;
	tv_rebuild_tab_order(tv);
}

static float tv_drag_reorder_step(FluxTabViewState *tv, FluxTabViewItem *it, float dx) {
	for (;;) {
		int dir      = dx > 0.0f ? +1 : -1;
		int pos      = tv_order_pos(tv, it->index);
		int neighbor = tv_open_from(tv, pos, dir);
		if (neighbor < 0) return dx;
		float nw = tv->slots [neighbor]->tab.cur_w;
		if (fabsf(dx) <= nw * 0.5f) return dx;
		tv_drag_swap(tv, pos, tv_order_pos(tv, neighbor));
		FluxTabViewItem *nb  = &tv->slots [neighbor]->tab;
		nb->slide_x0         = (dx > 0.0f) ? it->disp_w : -it->disp_w;
		nb->slide_start      = flux_anim_now();
		nb->sliding          = true;
		tv->drag_press_x    += ( float ) ((dx > 0.0f) ? nw : -nw);
		dx                  -= ( float ) ((dx > 0.0f) ? nw : -nw);
	}
}

static void tv_drag_note(FluxTabViewState *tv, bool cancel) {
	XentNodeId tab = tv->slots [tv->drag_slot]->tab.tab_node;
	if (cancel) {
		flux_uia_note(tv->store, tab, -1, FLUX_UIA_EVT_DRAG_CANCEL);
		flux_uia_note(tv->store, tv->root, -1, FLUX_UIA_EVT_DRAG_LEAVE);
	}
	flux_uia_note(tv->store, tab, -1, FLUX_UIA_EVT_DRAG_COMPLETE);
	flux_uia_note(tv->store, tv->root, -1, FLUX_UIA_EVT_DROPPED);
}

static void tv_drag_end(FluxTabViewState *tv, bool cancel) {
	if (tv->drag_slot >= 0 && tv->drag_active) {
		tv_drag_note(tv, cancel);
		int to = tv_model_index(tv, tv->drag_slot);
		if (to >= 0 && to != tv->drag_from) tv_route_move(tv, tv->drag_from, to);
	}
	if (tv->drag_slot >= 0) {
		FluxNodeRec *nd = flux_store_find(tv->store, tv->slots [tv->drag_slot]->tab.tab_node);
		if (nd) nd->render_translate_x = 0.0f;
	}
	tv->drag_slot   = -1;
	tv->drag_active = false;
	tv_repaint(tv);
}

static void tv_item_move(void *ctx, float x, float y) {
	( void ) y;
	FluxTabViewItem  *it = ( FluxTabViewItem * ) ctx;
	FluxTabViewState *tv = it->tv;
	if (tv->drag_slot != it->index) return;

	float dx = x - tv->drag_press_x;
	if (!tv->drag_active) {
		if (fabsf(dx) < ( float ) GetSystemMetrics(SM_CXDRAG)) return;
		tv->drag_active = true;
		tv->drag_from   = tv_model_index(tv, it->index);
		flux_uia_note(tv->store, it->tab_node, -1, FLUX_UIA_EVT_DRAG_START);
		flux_uia_note(tv->store, tv->root, -1, FLUX_UIA_EVT_DRAG_ENTER);
	}
	dx              = tv_drag_reorder_step(tv, it, dx);
	FluxNodeRec *nd = flux_store_find(tv->store, it->tab_node);
	if (nd) nd->render_translate_x = dx;
	tv_repaint(tv);
}

static void tv_item_down(void *ctx, float x, float y, int clicks) {
	( void ) y;
	( void ) clicks;
	FluxTabViewItem  *it = ( FluxTabViewItem * ) ctx;
	FluxTabViewState *tv = it->tv;
	if (it->kind == FLUX_TAB_KIND_TAB && tv->can_reorder) {
		tv->drag_slot    = it->index;
		tv->drag_active  = false;
		tv->drag_press_x = x;
	}
}

static void tv_item_click(void *ctx) {
	FluxTabViewItem  *it = ( FluxTabViewItem * ) ctx;
	FluxTabViewState *tv = it->tv;
	if (it->kind == FLUX_TAB_KIND_ADD) {
		tv_route(tv, XTK_EVENT_INVOKE, -1);
		if (tv->on_add_tab) tv->on_add_tab(tv->add_tab_ctx);
		flux_uia_notify(
		  tv->store, tv->root, FLUX_UIA_NOTE_ITEM_ADDED, FLUX_UIA_PROC_MOST_RECENT, "New tab added.",
		  "TabViewNewTabAddedNotificationActivityId"
		);
		return;
	}
	bool dragged = tv->drag_active;
	tv_drag_end(tv, false);
	if (!dragged) tv_select(tv, it->index);
}

static void tv_item_cancel(void *ctx) {
	FluxTabViewItem *it = ( FluxTabViewItem * ) ctx;
	tv_drag_end(it->tv, true);
}

static void tv_item_middle_click(void *ctx) {
	FluxTabViewItem *it = ( FluxTabViewItem * ) ctx;
	if (it->kind == FLUX_TAB_KIND_TAB) tv_begin_close(it->tv, it->index, true);
}

static bool tv_key_edge(FluxTabViewState *tv, bool last) {
	int target = last ? tv_open_from(tv, tv->count, -1) : tv_open_from(tv, -1, +1);
	if (target >= 0 && tv->input) flux_input_setfocus(tv->input, tv->slots [target]->tab.tab_node, false);
	return true;
}

static bool tv_close_shown(FluxTabViewState const *tv, FluxTabViewItem const *it) {
	XentRect r = {0};
	if (it->closing || it->close_node == XENT_NODE_INVALID) return false;
	return xent_layout_rect(tv->ctx, it->close_node, &r) && r.w > 0.0f;
}

static XentNodeId tv_key_edge_stop(FluxTabViewState const *tv, int slot, int dir) {
	if (slot < 0) return XENT_NODE_INVALID;
	FluxTabViewItem const *it = &tv->slots [slot]->tab;
	return dir < 0 && tv_close_shown(tv, it) ? it->close_node : it->tab_node;
}

static XentNodeId tv_key_next_stop(FluxTabViewState const *tv, FluxTabViewItem const *from, int dir) {
	bool add = from->kind == FLUX_TAB_KIND_ADD;
	if (from->kind == FLUX_TAB_KIND_TAB && dir > 0 && tv_close_shown(tv, from)) return from->close_node;
	if (from->kind == FLUX_TAB_KIND_CLOSE && dir < 0) return tv->slots [from->index]->tab.tab_node;
	int pos  = add ? (dir > 0 ? -1 : tv->count) : tv_order_pos(tv, from->index);
	int slot = tv_open_from(tv, pos, dir);
	if (slot < 0 && !add && tv->add_visible && tv->add_node != XENT_NODE_INVALID) return tv->add_node;
	if (slot < 0) slot = tv_open_from(tv, dir > 0 ? -1 : tv->count, dir);
	return tv_key_edge_stop(tv, slot, dir);
}

static bool tv_key_step(FluxTabViewItem const *it, int dir) {
	FluxTabViewState *tv = it->tv;
	if (flux_key_held(FLUX_KEY_ALT) && flux_key_held(FLUX_KEY_SHIFT)) return true;
	XentNodeId next = tv_key_next_stop(tv, it, dir);
	if (next == XENT_NODE_INVALID || !tv->input) return true;
	xent_setfocusable(tv->ctx, next, true);
	flux_input_setfocus(tv->input, next, false);
	return true;
}

static bool tv_key_ctrl_tab(FluxTabViewState *tv) {
	int dir = flux_key_held(FLUX_KEY_SHIFT) ? -1 : +1;
	int n   = tv_open_from(tv, tv_order_pos(tv, tv->selected), dir);
	if (n < 0) n = tv_open_from(tv, dir > 0 ? -1 : tv->count, dir);
	if (n < 0 || n == tv->selected) return false;
	tv_select(tv, n);
	return true;
}

static bool tv_key_ctrl_f4(FluxTabViewState *tv) {
	if (tv->selected < 0 || !tv->slots [tv->selected]->tab.closable) return false;
	tv_begin_close(tv, tv->selected, false);
	return true;
}

bool flux_tabs_accelerator(FluxStore *store, XentNodeId tabview, FluxKey key) {
	FluxTabViewState *tv = tv_data(store, tabview);
	if (!tv) return false;
	if (key == FLUX_KEY_TAB) return tv_key_ctrl_tab(tv);
	return key == FLUX_KEY_F4 && !flux_key_held(FLUX_KEY_SHIFT) && tv_key_ctrl_f4(tv);
}

static bool tv_item_key(void *ctx, FluxKey key, bool down) {
	FluxTabViewItem *it = ( FluxTabViewItem * ) ctx;
	if (it->kind != FLUX_TAB_KIND_TAB && flux_input_keyactivate(it->tv->input, key, down)) return true;
	if (!down) return false;
	if (key == FLUX_KEY_LEFT) return tv_key_step(it, -1);
	if (key == FLUX_KEY_RIGHT) return tv_key_step(it, +1);
	if (it->kind == FLUX_TAB_KIND_ADD) return false;
	if (key == FLUX_KEY_HOME || key == FLUX_KEY_END) return tv_key_edge(it->tv, key == FLUX_KEY_END);
	return false;
}

static bool tv_close_tab(void *ctx, bool shift, bool entering) {
	( void ) shift;
	FluxTabViewItem *it = ( FluxTabViewItem * ) ctx;
	if (!entering && it->tv->input) flux_input_setfocus(it->tv->input, it->tv->slots [it->index]->tab.tab_node, false);
	return false;
}

static bool
tv_tick_close_anims(FluxTabViewState *tv, DWORD now, TvCloseEvent events [TAB_CLOSE_BATCH], int *event_count) {
	bool active = false;
	for (int i = 0; i < tv->count; i++) {
		FluxTabViewItem *it = &tv->slots [i]->tab;
		if (!it->closing) continue;
		float t = ( float ) (now - it->close_start) / TAB_CLOSE_MS;
		if (t >= 1.0f && *event_count < TAB_CLOSE_BATCH) {
			events [(*event_count)++] = tv_finalize_close(tv, i);
			continue;
		}
		it->disp_w = it->close_w0 * (1.0f - flux_ease_outcubic(fminf(t, 1.0f)));
		it->cur_w  = it->disp_w;
		xent_setsize(tv->ctx, it->tab_node, (XentSize) {it->disp_w, FLUX_TAB_MIN_H});
		active = true;
	}
	return active;
}

static bool tv_tick_width_anims(FluxTabViewState *tv, DWORD now) {
	bool active = false;
	for (int i = 0; i < tv->count; i++) {
		FluxTabViewItem *it = &tv->slots [i]->tab;
		if (!tv_slot_open(tv, i) || it->closing || !it->w_anim) continue;
		float t = ( float ) (now - it->w_start) / TAB_WIDTH_ANIM_MS;
		if (t >= 1.0f) {
			it->disp_w = it->cur_w;
			it->w_anim = false;
		}
		else {
			it->disp_w = it->w_from + (it->cur_w - it->w_from) * flux_ease_outcubic(t);
			active     = true;
		}
		xent_setsize(tv->ctx, it->tab_node, (XentSize) {it->disp_w, FLUX_TAB_MIN_H});
	}
	return active;
}

static bool tv_tick_slides(FluxTabViewState *tv, DWORD now) {
	bool active = false;
	for (int i = 0; i < tv->count; i++) {
		FluxTabViewItem *it = &tv->slots [i]->tab;
		if (!tv_slot_open(tv, i) || !it->sliding) continue;
		FluxNodeRec *nd = flux_store_find(tv->store, it->tab_node);
		float        t  = ( float ) (now - it->slide_start) / TAB_SLIDE_MS;
		if (t >= 1.0f || tv->drag_slot == i) it->sliding = false;
		if (nd && tv->drag_slot != i)
			nd->render_translate_x = it->sliding ? it->slide_x0 * (1.0f - flux_ease_outcubic(t)) : 0.0f;
		active |= it->sliding;
	}
	return active;
}

static bool tv_tick_scroll_anim(FluxTabViewState *tv, DWORD now) {
	if (!tv->scroll_anim) return false;
	FluxScrollState *sd = tv_scroll(tv);
	if (!sd) {
		tv->scroll_anim = false;
		return false;
	}
	float t = ( float ) (now - tv->scroll_start) / TAB_SCROLL_ANIM_MS;
	if (t >= 1.0f) {
		sd->scroll_x    = tv->scroll_target;
		tv->scroll_anim = false;
		return false;
	}
	sd->scroll_x = tv->scroll_from + (tv->scroll_target - tv->scroll_from) * flux_ease_outcubic(t);
	return true;
}

static bool tv_tick_scroll_repeat(FluxTabViewState *tv, DWORD now) {
	if (tv->scroll_held == 0) return false;
	if (now >= tv->scroll_next) {
		tv_scroll_by(tv, ( float ) tv->scroll_held * FLUX_TAB_SCROLL_AMOUNT);
		tv->scroll_next = now + TAB_REPEAT_INTERVAL;
	}
	return true;
}

static bool tv_tick_pending_widths(FluxTabViewState *tv) {
	if (!tv->widths_valid || tv->layout_sync_pending) {
		tv_update_widths(tv, false);
		if (tv->widths_valid) tv->layout_sync_pending = false;
	}
	if (!tv->width_update_pending) return !tv->widths_valid || tv->layout_sync_pending;
	if (tv->width_update_deferred && tv_pointer_in_strip(tv)) return true;
	tv_update_widths(tv, true);
	if (!tv->widths_valid) return true;
	tv->width_update_pending  = false;
	tv->width_update_deferred = false;
	return false;
}

static bool tv_tick_one(FluxTabViewState *tv, DWORD now, TvCloseEvent events [TAB_CLOSE_BATCH], int *event_count) {
	bool active  = tv_tick_close_anims(tv, now, events, event_count);
	active      |= tv_tick_pending_widths(tv);
	active      |= tv_tick_width_anims(tv, now);
	tv_size_tabs_host(tv, tv->layout_w - (tv->scroll_visible ? TAB_SCROLL_RESERVE : 0.0f));
	active |= tv_tick_slides(tv, now);
	active |= tv_tick_scroll_anim(tv, now);
	active |= tv_tick_scroll_repeat(tv, now);
	return active;
}

static FluxTabViewState *tv_dispatch_route(TvCloseDispatch const *dispatch, XtkEventId id, int index) {
	FluxTabViewState *tv = tv_data(dispatch->store, dispatch->root);
	if (!tv || !tv_host_owned(tv)) return tv;
	tv_route(tv, id, index);
	return tv_data(dispatch->store, dispatch->root);
}

static bool tv_emit_close_event(TvCloseDispatch const *dispatch, TvCloseEvent event) {
	if (!tv_dispatch_route(dispatch, XTK_EVENT_CLOSE, event.closed)) return false;
	if (dispatch->closed) {
		dispatch->closed(dispatch->closed_ctx, event.closed);
		if (!tv_data(dispatch->store, dispatch->root)) return false;
	}
	if (event.selected < 0) return true;
	if (!tv_dispatch_route(dispatch, XTK_EVENT_SELECT, event.selected)) return false;
	if (dispatch->selected) dispatch->selected(dispatch->selected_ctx, event.selected);
	return tv_data(dispatch->store, dispatch->root) != NULL;
}

static bool tv_step(void *ctx, unsigned long now) {
	FluxTabViewState *tv = ( FluxTabViewState * ) ctx;
	TvCloseEvent      events [TAB_CLOSE_BATCH];
	int               event_count = 0;
	bool              active      = tv_tick_one(tv, ( DWORD ) now, events, &event_count);
	tv_repaint(tv);
	if (!active) tv->anim_active = false;

	TvCloseDispatch dispatch = {
	  .store        = tv->store,
	  .root         = tv->root,
	  .closed       = tv->on_tab_closed,
	  .closed_ctx   = tv->tab_closed_ctx,
	  .selected     = tv->on_selection_changed,
	  .selected_ctx = tv->selection_ctx,
	};
	for (int i = 0; i < event_count; i++)
		if (!tv_emit_close_event(&dispatch, events [i])) return false;
	tv = tv_data(dispatch.store, dispatch.root);
	return tv && tv->anim_active;
}

static void tv_on_window_resize(void *ctx, int width_px, int height_px) {
	( void ) width_px;
	( void ) height_px;
	FluxTabViewState *tv = ( FluxTabViewState * ) ctx;
	tv_update_widths(tv, false);
	tv_anim_start(tv);
}

static void tv_destroy(void *component_data) {
	FluxTabViewState *tv = ( FluxTabViewState * ) component_data;
	if (!tv) return;
	tv_anim_remove(tv);
	flux_window_delresizeobs(tv->window, tv_on_window_resize, tv);
	for (int i = 0; i < tv->count; i++) {
		flux_str_free(tv->slots [i]->tab.label);
		flux_str_free(tv->slots [i]->tab.icon_name);
	}
	for (int i = 0; i < tv->cap; i++) free(tv->slots [i]);
	free(tv->slots);
	free(tv->order);
	free(tv->not_closable);
	free(tv);
}

static FluxUiaHooks const tv_uia_button
  = {.role = FLUX_UIA_BUTTON, .patterns = FLUX_UIA_P_INVOKE, .invoked = true, .klass = L"Button"};
static FluxUiaHooks const tv_uia_hidden = {.role = FLUX_UIA_HIDDEN};

static void               tv_set_uia(FluxTabViewState *tv, XentNodeId node, FluxUiaHooks const *uia, char const *name) {
	FluxNodeRec *nd = flux_store_find(tv->store, node);
	if (nd) nd->uia = uia;
	if (name) xent_sem_setlabel(tv->ctx, node, name);
}

bool flux_tabitem_uiasetinfo(FluxStore *store, XentNodeId node, int *pos, int *size, int *level) {
	( void ) level;
	FluxNodeRec const     *nd = flux_store_find(store, node);
	FluxTabViewItem const *it = nd ? ( FluxTabViewItem const * ) nd->component_data : NULL;
	if (!it || !it->tv || it->kind != FLUX_TAB_KIND_TAB || it->index < 0 || !tv_slot_open(it->tv, it->index))
		return false;
	*pos  = tv_model_index(it->tv, it->index) + 1;
	*size = tv_open_count(it->tv);
	return true;
}

static void tv_make_strip_item(FluxTabViewState *tv, FluxTabViewItem *slot, XentNodeId node, FluxTabKind kind) {
	*slot           = (FluxTabViewItem) {.tv = tv, .tab_node = node, .kind = kind, .index = -1};
	FluxNodeRec *nd = flux_store_find(tv->store, node);
	if (!nd) return;
	nd->component_data        = slot;
	nd->behavior.on_click     = tv_item_click;
	nd->behavior.on_click_ctx = slot;
}

static void tv_make_scroll_button(FluxTabViewState *tv, XentNodeId *out, FluxTabViewItem *slot, FluxTabKind kind) {
	*out = flux_factory_createnode(tv->ctx, tv->store, tv->strip, FLUX_CONTROL_TAB_VIEW_ITEM);
	xent_setsize(tv->ctx, *out, (XentSize) {0.0f, 0.0f});
	tv_make_strip_item(tv, slot, *out, kind);
	tv_set_uia(tv, *out, &tv_uia_hidden, NULL);
	FluxNodeRec *nd = flux_store_find(tv->store, *out);
	if (nd) {
		nd->behavior.on_pointer_down     = tv_scroll_btn_down;
		nd->behavior.on_pointer_down_ctx = slot;
		nd->behavior.on_click            = tv_scroll_btn_release;
		nd->behavior.on_click_ctx        = slot;
		nd->behavior.on_cancel           = tv_scroll_btn_release;
		nd->behavior.on_cancel_ctx       = slot;
	}
}

static XentNodeId tv_uia_item(FluxStore *store, XentNodeId host, int index) {
	XentCtx *ctx = flux_store_ctx(store);
	for (XentNodeId c = xent_node_first(ctx, host); c != XENT_NODE_INVALID; c = xent_node_next(ctx, c))
		if (!xent_collapsed(ctx, c) && index-- == 0) return c;
	return XENT_NODE_INVALID;
}

static int tv_uia_count(FluxStore *store, XentNodeId host) {
	int n = 0;
	while (tv_uia_item(store, host, n) != XENT_NODE_INVALID) n++;
	return n;
}

static int tv_uia_index(FluxStore *store, XentNodeId host, XentNodeId child) {
	for (int i = 0, n = tv_uia_count(store, host); i < n; i++)
		if (tv_uia_item(store, host, i) == child) return i;
	return -1;
}

static FluxUiaSub const   tv_uia_items = {.count = tv_uia_count, .realized = tv_uia_item, .index = tv_uia_index};

static FluxUiaHooks const tv_uia_list  = {
  .role          = FLUX_UIA_LIST,
  .patterns      = FLUX_UIA_P_SELECTION | FLUX_UIA_P_SCROLL | FLUX_UIA_P_DROP | FLUX_UIA_P_ITEMS,
  .klass         = L"TabViewListView",
  .sub           = &tv_uia_items,
  .select_shared = true};

static XentNodeId tv_tab_entry(void *ctx, XentNodeId group) {
	( void ) group;
	FluxTabViewState *tv = ( FluxTabViewState * ) ctx;
	for (int slot = tv_open_from(tv, -1, +1); slot >= 0; slot = tv_open_from(tv, tv_order_pos(tv, slot), +1))
		if (tv->slots [slot]->tab.tab_node == tv->focus_node) return tv->focus_node;
	return tv->selected >= 0 ? tv->slots [tv->selected]->tab.tab_node : XENT_NODE_INVALID;
}

static void tv_make_tabs_host(FluxTabViewState *tv) {
	tv->tabs_host = flux_factory_createnode(tv->ctx, tv->store, tv->strip, FLUX_CONTROL_SCROLL);
	flux_uia_parthooks(tv->store, tv->tabs_host, &tv_uia_list);
	xent_setproto(tv->ctx, tv->tabs_host, XENT_PROTOCOL_FLEX);
	xent_setflexdir(tv->ctx, tv->tabs_host, XENT_FLEX_ROW);
	xent_setitems(tv->ctx, tv->tabs_host, XENT_FLEX_ALIGN_END);
	xent_setsize(tv->ctx, tv->tabs_host, (XentSize) {NAN, FLUX_TAB_MIN_H});
	xent_setp(tv->ctx, tv->tabs_host, (XentInsets) {FLUX_TAB_LIST_PAD, 0.0f, FLUX_TAB_LIST_PAD, 0.0f});

	FluxNodeRec     *nd = flux_store_find(tv->store, tv->tabs_host);
	FluxScrollState *sd = ( FluxScrollState * ) calloc(1, sizeof(*sd));
	if (!nd || !sd) {
		free(sd);
		return;
	}
	sd->h_vis                  = FLUX_SCROLL_NEVER;
	sd->v_vis                  = FLUX_SCROLL_NEVER;
	sd->content_h              = FLUX_TAB_MIN_H;
	sd->content_manual         = 1;
	nd->component_type         = FLUX_CONTROL_SCROLL;
	nd->behavior.tab_entry     = tv_tab_entry;
	nd->behavior.tab_entry_ctx = tv;
	flux_store_trackframe(tv->store, tv->tabs_host, FLUX_CONTROL_SCROLL);
	nd->component_data         = sd;
	nd->destroy_component_data = free;
}

static void tv_make_add_button(FluxTabViewState *tv) {
	tv->add_node = flux_factory_createnode(tv->ctx, tv->store, tv->strip, FLUX_CONTROL_TAB_VIEW_ITEM);
	xent_setsize(tv->ctx, tv->add_node, (XentSize) {FLUX_TAB_ADD_W, FLUX_TAB_ADD_H});
	xent_setm(tv->ctx, tv->add_node, (XentInsets) {FLUX_TAB_ADD_PAD_L, 0.0f, 0.0f, FLUX_TAB_ADD_PAD_B});
	tv_make_strip_item(tv, &tv->add_item, tv->add_node, FLUX_TAB_KIND_ADD);
	tv_set_uia(tv, tv->add_node, &tv_uia_button, "Add New Tab");
	xent_setfocusable(tv->ctx, tv->add_node, true);
	FluxNodeRec *nd = flux_store_find(tv->store, tv->add_node);
	if (!nd) return;
	nd->behavior.on_key     = tv_item_key;
	nd->behavior.on_key_ctx = &tv->add_item;
}

static void tv_build_tree(FluxTabViewState *tv, XentNodeId root) {
	xent_setproto(tv->ctx, root, XENT_PROTOCOL_FLEX);
	xent_setflexdir(tv->ctx, root, XENT_FLEX_COLUMN);
	xent_setitems(tv->ctx, root, XENT_FLEX_ALIGN_STRETCH);

	tv->strip = flux_factory_createnode(tv->ctx, tv->store, root, FLUX_CONTROL_CONTAINER);
	xent_setproto(tv->ctx, tv->strip, XENT_PROTOCOL_FLEX);
	xent_setflexdir(tv->ctx, tv->strip, XENT_FLEX_ROW);
	xent_setitems(tv->ctx, tv->strip, XENT_FLEX_ALIGN_END);
	xent_setsize(tv->ctx, tv->strip, (XentSize) {NAN, FLUX_TAB_STRIP_H});
	xent_setp(tv->ctx, tv->strip, (XentInsets) {FLUX_TAB_STRIP_LEFT_MIN, FLUX_TAB_STRIP_TOP_PAD, 0.0f, 0.0f});

	tv_make_scroll_button(tv, &tv->scroll_dec, &tv->scroll_items [0], FLUX_TAB_KIND_SCROLL_DEC);
	tv_make_tabs_host(tv);
	tv_make_scroll_button(tv, &tv->scroll_inc, &tv->scroll_items [1], FLUX_TAB_KIND_SCROLL_INC);
	if (tv->on_add_tab) {
		tv_make_add_button(tv);
		tv->add_visible = true;
	}

	tv->content = flux_factory_createnode(tv->ctx, tv->store, root, FLUX_CONTROL_CONTAINER);
	xent_setgrow(tv->ctx, tv->content, 1.0f);
	xent_setproto(tv->ctx, tv->content, XENT_PROTOCOL_FLEX);
	xent_setflexdir(tv->ctx, tv->content, XENT_FLEX_COLUMN);
	xent_setitems(tv->ctx, tv->content, XENT_FLEX_ALIGN_STRETCH);
}

XentNodeId flux_tabs_init(FluxTabViewDesc const *info) {
	if (!info || !info->ctx || !info->store || !info->window) return XENT_NODE_INVALID;

	XentNodeId root = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_TAB_VIEW);
	if (root == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxNodeRec      *nd = flux_store_find(info->store, root);
	FluxTabViewState *tv = nd ? ( FluxTabViewState * ) calloc(1, sizeof(*tv)) : NULL;
	if (!nd || !tv) {
		free(tv);
		return flux_factory_failnode(info->ctx, info->store, root);
	}
	tv->ctx                    = info->ctx;
	tv->store                  = info->store;
	tv->window                 = info->window;
	tv->text                   = info->text;
	tv->input                  = info->input;
	tv->root                   = root;
	tv->selected               = -1;
	tv->drag_slot              = -1;
	tv->width_mode             = ( FluxTabWidthMode ) info->width_mode;
	tv->close_overlay          = ( FluxTabCloseOverlayMode ) info->close_overlay;
	tv->can_reorder            = !info->disable_reorder;
	tv->layout_sync_pending    = true;
	tv->layout_w               = -1.0f;
	tv->strip_header           = XENT_NODE_INVALID;
	tv->strip_footer           = XENT_NODE_INVALID;
	tv->on_selection_changed   = info->on_selection_changed;
	tv->selection_ctx          = info->selection_ctx;
	tv->on_close_requested     = info->on_close_requested;
	tv->close_requested_ctx    = info->close_requested_ctx;
	tv->on_tab_closed          = info->on_tab_closed;
	tv->tab_closed_ctx         = info->tab_closed_ctx;
	tv->on_add_tab             = info->on_add_tab;
	tv->add_tab_ctx            = info->add_tab_ctx;

	nd->component_data         = tv;
	nd->destroy_component_data = tv_destroy;

	tv_build_tree(tv, root);
	flux_window_addresizeobs(info->window, tv_on_window_resize, tv);
	return root;
}

static void tv_close_click(void *ctx) {
	FluxTabViewItem *it = ( FluxTabViewItem * ) ctx;
	tv_begin_close(it->tv, it->index, true);
}

static void tv_item_focus(void *ctx) {
	FluxTabViewItem   *it = ( FluxTabViewItem * ) ctx;
	FluxNodeRec const *nd = flux_store_find(it->tv->store, it->tab_node);
	if (it->kind == FLUX_TAB_KIND_TAB) it->tv->focus_node = it->tab_node;
	if (nd && nd->state.focused && !nd->state.suppress_focus) tv_scroll_into_view(it->tv, it->index);
}

static void tv_close_blur(void *ctx) {
	FluxTabViewItem *it = ( FluxTabViewItem * ) ctx;
	xent_setfocusable(it->tv->ctx, it->tab_node, false);
}

static void tv_make_close_button(FluxTabViewState *tv, FluxTabViewItem *slot) {
	slot->close_node = flux_factory_createnode(tv->ctx, tv->store, slot->tab_node, FLUX_CONTROL_TAB_VIEW_ITEM);
	xent_setsize(tv->ctx, slot->close_node, (XentSize) {0.0f, 0.0f});
	FluxNodeRec     *cn = flux_store_find(tv->store, slot->close_node);
	FluxTabViewItem *ci = &tv->slots [slot->index]->close;
	if (!cn) return;
	*ci = (FluxTabViewItem) {
	  .tv         = tv,
	  .tab_node   = slot->close_node,
	  .close_node = XENT_NODE_INVALID,
	  .kind       = FLUX_TAB_KIND_CLOSE,
	  .index      = slot->index};
	cn->component_data = ci;
	tv_set_uia(tv, slot->close_node, &tv_uia_button, "Close Tab");
	cn->behavior.on_click             = tv_close_click;
	cn->behavior.on_click_ctx         = ci;
	cn->behavior.on_hover_changed     = tv_hover_changed;
	cn->behavior.on_hover_changed_ctx = slot;
	cn->behavior.on_key               = tv_item_key;
	cn->behavior.on_key_ctx           = ci;
	cn->behavior.on_tab               = tv_close_tab;
	cn->behavior.on_tab_ctx           = ci;
	cn->behavior.on_focus             = tv_item_focus;
	cn->behavior.on_focus_ctx         = ci;
	cn->behavior.on_blur              = tv_close_blur;
	cn->behavior.on_blur_ctx          = ci;
}

static void tv_bind_tab_node(FluxTabViewState *tv, FluxTabViewItem *slot, XentNodeId tab, char const *label) {
	FluxNodeRec *tn = flux_store_find(tv->store, tab);
	if (tn) {
		tn->component_data                = slot;
		tn->behavior.on_click             = tv_item_click;
		tn->behavior.on_click_ctx         = slot;
		tn->behavior.on_pointer_down      = tv_item_down;
		tn->behavior.on_pointer_down_ctx  = slot;
		tn->behavior.on_pointer_move      = tv_item_move;
		tn->behavior.on_pointer_move_ctx  = slot;
		tn->behavior.on_cancel            = tv_item_cancel;
		tn->behavior.on_cancel_ctx        = slot;
		tn->behavior.on_middle_click      = tv_item_middle_click;
		tn->behavior.on_middle_click_ctx  = slot;
		tn->behavior.on_hover_changed     = tv_hover_changed;
		tn->behavior.on_hover_changed_ctx = slot;
		tn->behavior.on_key               = tv_item_key;
		tn->behavior.on_key_ctx           = slot;
		tn->behavior.on_focus             = tv_item_focus;
		tn->behavior.on_focus_ctx         = slot;
	}
	xent_setfocusable(tv->ctx, tab, true);
	xent_sem_setrole(tv->ctx, tab, XENT_SEM_ROLE_BUTTON);
	if (label) xent_sem_setlabel(tv->ctx, tab, label);
}

static bool tv_reserve(FluxTabViewState *tv) {
	if (tv->count < tv->cap) return true;
	int  cap   = tv->cap ? tv->cap * 2 : 8;
	int *order = ( int * ) realloc(tv->order, sizeof(*order) * ( size_t ) cap);
	if (order) tv->order = order;
	FluxTabSlot **slots = order ? ( FluxTabSlot ** ) realloc(tv->slots, sizeof(*slots) * ( size_t ) cap) : NULL;
	if (!slots) return false;
	tv->slots = slots;
	while (tv->cap < cap) {
		slots [tv->cap] = ( FluxTabSlot * ) calloc(1, sizeof(FluxTabSlot));
		if (!slots [tv->cap]) break;
		tv->cap++;
	}
	return tv->count < tv->cap;
}

static int tv_alloc_slot(FluxTabViewState *tv) {
	for (int slot = 0; slot < tv->count; slot++) {
		if (!tv->slots [slot]->tab.closed) continue;
		int pos = tv_order_pos(tv, slot);
		for (int p = pos; p + 1 < tv->count; p++) tv->order [p] = tv->order [p + 1];
		tv->order [tv->count - 1] = slot;
		return slot;
	}
	if (!tv_reserve(tv)) return -1;
	int slot         = tv->count++;
	tv->order [slot] = slot;
	return slot;
}

static bool tv_make_content(FluxTabViewState *tv, bool requested, XentNodeId *content) {
	*content = XENT_NODE_INVALID;
	if (!requested) return true;
	*content = flux_factory_createnode(tv->ctx, tv->store, XENT_NODE_INVALID, FLUX_CONTROL_CONTAINER);
	if (*content == XENT_NODE_INVALID) return false;
	xent_setgrow(tv->ctx, *content, 1.0f);
	return true;
}

static void tv_layout_tab(FluxTabViewState *tv, FluxTabViewItem *slot) {
	XentNodeId tab = slot->tab_node;
	xent_setsize(tv->ctx, tab, (XentSize) {slot->disp_w, FLUX_TAB_MIN_H});
	xent_setshrink(tv->ctx, tab, 0.0f);
	xent_setproto(tv->ctx, tab, XENT_PROTOCOL_FLEX);
	xent_setflexdir(tv->ctx, tab, XENT_FLEX_ROW);
	xent_setjustify(tv->ctx, tab, XENT_FLEX_JUSTIFY_END);
	xent_setitems(tv->ctx, tab, XENT_FLEX_ALIGN_CENTER);
	xent_setp(tv->ctx, tab, (XentInsets) {0.0f, 0.0f, FLUX_TAB_PAD_R, 0.0f});
}

int flux_tabs_addtab(
  FluxStore *store, XentNodeId tabview, char const *icon_name, char const *label, XentNodeId *out_content
) {
	FluxTabViewState *tv = tv_data(store, tabview);
	if (!tv) return -1;
	int idx = tv_alloc_slot(tv);
	if (idx < 0) return -1;

	XentNodeId tab = flux_factory_createnode(tv->ctx, tv->store, tv->tabs_host, FLUX_CONTROL_TAB_VIEW_ITEM);
	if (tab == XENT_NODE_INVALID) {
		tv->slots [idx]->tab.closed = true;
		return -1;
	}

	XentNodeId content;
	if (!tv_make_content(tv, out_content != NULL, &content)) {
		flux_tree_drop(tv->store, tab);
		tv->slots [idx]->tab.closed = true;
		return -1;
	}

	FluxTabViewItem *slot = &tv->slots [idx]->tab;
	*slot                 = (FluxTabViewItem) {
	  .tv        = tv,
	  .tab_node  = tab,
	  .content   = content,
	  .label     = flux_str_dup(label),
	  .icon_name = flux_str_dup(icon_name),
	  .kind      = FLUX_TAB_KIND_TAB,
	  .index     = idx,
	  .closable  = true};
	slot->close_node = XENT_NODE_INVALID;
	slot->width      = tv_measure_width(tv, icon_name, label, true);
	slot->cur_w      = slot->width;
	slot->disp_w     = tv->layout_sync_pending ? slot->width : 0.0f;
	tv_layout_tab(tv, slot);

	tv_bind_tab_node(tv, slot, tab, label);
	tv_make_close_button(tv, slot);
	tv_sync_close(tv, slot);
	tv_update_widths(tv, true);
	tv_anim_start(tv);

	if (out_content) *out_content = content;
	if (tv->selected < 0) tv_select(tv, idx);
	return idx;
}

static void tv_clear_tabs(FluxTabViewState *tv) {
	tv_anim_remove(tv);
	for (int i = 0; i < tv->count; i++) {
		FluxTabViewItem *it = &tv->slots [i]->tab;
		if (it->tab_node != XENT_NODE_INVALID) flux_tree_drop(tv->store, it->tab_node);
		if (it->content != XENT_NODE_INVALID) flux_tree_drop(tv->store, it->content);
		flux_str_free(it->label);
		flux_str_free(it->icon_name);
	}
	for (int i = 0; i < tv->count; i++) *tv->slots [i] = (FluxTabSlot) {0};
	tv->count               = 0;
	tv->selected            = -1;
	tv->widths_valid        = false;
	tv->layout_sync_pending = true;
	tv->layout_w            = -1.0f;
	tv_show_scroll_buttons(tv, false);
	FluxScrollState *scroll = tv_scroll(tv);
	if (scroll) {
		scroll->scroll_x  = 0.0f;
		scroll->content_w = 0.0f;
	}
	xent_setsize(tv->ctx, tv->tabs_host, (XentSize) {FLUX_TAB_LIST_PAD * 2.0f, FLUX_TAB_MIN_H});
}

static bool tv_string_equal(char const *a, char const *b) {
	if (!a || !b) return a == b;
	return strcmp(a, b) == 0;
}

static char const *tv_pair_icon(char const *const *pairs, int index) {
	char const *icon = pairs [index * 2];
	return icon && icon [0] ? icon : NULL;
}

static bool tv_items_match(FluxTabViewState const *tv, char const *const *pairs, int count) {
	for (int i = 0; i < count; i++) {
		int slot = tv_model_slot(tv, i);
		if (slot < 0
		    || !tv_string_equal(tv->slots [slot]->tab.icon_name, tv_pair_icon(pairs, i))
		    || !tv_string_equal(tv->slots [slot]->tab.label, pairs [i * 2 + 1]))
			return false;
	}
	return true;
}

static void tv_apply_closable(FluxTabViewState *tv) {
	bool changed = false;
	for (int i = 0;; i++) {
		int slot = tv_model_slot(tv, i);
		if (slot < 0) break;
		bool             closable = i >= tv->not_closable_count || !tv->not_closable [i];
		FluxTabViewItem *it       = &tv->slots [slot]->tab;
		if (it->closable == closable) continue;
		it->closable = closable;
		it->width    = tv_measure_width(tv, it->icon_name, it->label, closable);
		tv_sync_close(tv, it);
		changed = true;
	}
	if (!changed) return;
	tv->widths_valid = false;
	tv_update_widths(tv, true);
	tv_repaint(tv);
}

bool flux_tabs_setitems(FluxStore *store, XentNodeId tabview, char const *const *pairs, int count) {
	FluxTabViewState *tv = tv_data(store, tabview);
	if (!tv || count < 0) return false;
	int  open   = tv_open_count(tv);
	bool append = open <= count && open + 1 >= count && tv_items_match(tv, pairs, open);
	if (append && open == count) return true;
	if (!append) {
		tv_clear_tabs(tv);
		open = 0;
	}
	for (int i = open; i < count; i++)
		if (flux_tabs_addtab(store, tabview, tv_pair_icon(pairs, i), pairs [i * 2 + 1], NULL) < 0) return false;
	tv_apply_closable(tv);
	return true;
}

XentNodeId flux_tabs_contentnode(FluxStore *store, XentNodeId tabview) {
	FluxTabViewState *tv = tv_data(store, tabview);
	return tv ? tv->content : XENT_NODE_INVALID;
}

void flux_tabs_synclayout(FluxStore *store, XentNodeId tabview) {
	FluxTabViewState *tv = tv_data(store, tabview);
	if (!tv) return;
	tv_restore_focus(tv);
	float base = tv_avail_base(tv);
	if (base <= 0.0f) return;
	if (!tv->layout_sync_pending && tv->widths_valid && fabsf(base - tv->layout_w) < 0.5f) return;
	tv_update_widths(tv, false);
	tv->layout_sync_pending = !tv->widths_valid;
}

void flux_tabs_select(FluxStore *store, XentNodeId tabview, int index) {
	FluxTabViewState *tv   = tv_data(store, tabview);
	int               slot = tv ? tv_model_slot(tv, index) : -1;
	if (slot >= 0) tv_select(tv, slot);
}

void flux_tabs_setaddvisible(FluxStore *store, XentNodeId tabview, bool visible) {
	FluxTabViewState *tv = tv_data(store, tabview);
	if (!tv || (tv->add_visible == visible && tv->add_node != XENT_NODE_INVALID)) return;
	if (visible && tv->add_node == XENT_NODE_INVALID) {
		tv_make_add_button(tv);
		tv_restack_strip(tv);
	}
	tv->add_visible = visible;
	if (tv->add_node == XENT_NODE_INVALID) return;
	xent_setsize(tv->ctx, tv->add_node, (XentSize) {visible ? FLUX_TAB_ADD_W : 0.0f, visible ? FLUX_TAB_ADD_H : 0.0f});
	xent_setm(
	  tv->ctx, tv->add_node,
	  (XentInsets) {visible ? FLUX_TAB_ADD_PAD_L : 0.0f, 0.0f, 0.0f, visible ? FLUX_TAB_ADD_PAD_B : 0.0f}
	);
	xent_setfocusable(tv->ctx, tv->add_node, visible);
	tv->layout_sync_pending = true;
	tv_anim_start(tv);
	tv_repaint(tv);
}

void flux_tabs_setwidthmode(FluxStore *store, XentNodeId tabview, int mode) {
	FluxTabViewState *tv = tv_data(store, tabview);
	if (!tv || tv->width_mode == ( FluxTabWidthMode ) mode) return;
	tv->width_mode          = ( FluxTabWidthMode ) mode;
	tv->layout_sync_pending = true;
	tv->widths_valid        = false;
	tv_update_widths(tv, true);
	tv_repaint(tv);
}

void flux_tabs_setcloseoverlay(FluxStore *store, XentNodeId tabview, int overlay) {
	FluxTabViewState *tv = tv_data(store, tabview);
	if (!tv || tv->close_overlay == ( FluxTabCloseOverlayMode ) overlay) return;
	tv->close_overlay = ( FluxTabCloseOverlayMode ) overlay;
	for (int i = 0; i < tv->count; i++)
		if (tv_slot_open(tv, i)) tv_sync_close(tv, &tv->slots [i]->tab);
	if (tv->width_mode == FLUX_TAB_WIDTH_COMPACT) tv_update_widths(tv, true);
	tv_repaint(tv);
}

void flux_tabs_setclosable(FluxStore *store, XentNodeId tabview, uint8_t const *not_closable, uint32_t count) {
	FluxTabViewState *tv = tv_data(store, tabview);
	if (!tv || count > INT_MAX) return;
	uint8_t *copy = count && not_closable ? ( uint8_t * ) malloc(count) : NULL;
	if (count && !copy) return;
	if (copy) memcpy(copy, not_closable, count);
	free(tv->not_closable);
	tv->not_closable       = copy;
	tv->not_closable_count = ( int ) count;
	tv_apply_closable(tv);
}

void flux_tabs_setcanreorder(FluxStore *store, XentNodeId tabview, bool can_reorder) {
	FluxTabViewState *tv = tv_data(store, tabview);
	if (tv) tv->can_reorder = can_reorder;
}

bool flux_tabs_mountitems(
  FluxStore *store, XentNodeId tabview, char const *const *pairs, int count, int selected, bool add_visible
) {
	if (!flux_tabs_setitems(store, tabview, pairs, count)) return false;
	FluxTabViewState *tv = tv_data(store, tabview);
	if (!tv) return false;
	int slot = tv_model_slot(tv, selected);
	if (slot >= 0) ( void ) tv_select_apply(tv, slot);
	else if (selected < 0 && tv->selected >= 0) {
		tv_attach_content(tv, tv->selected, false);
		xent_sem_setselected(tv->ctx, tv->slots [tv->selected]->tab.tab_node, false);
		tv->selected = -1;
	}
	flux_tabs_setaddvisible(store, tabview, add_visible);
	tv_anim_remove(tv);
	for (int i = 0; i < tv->count; i++) {
		FluxTabViewItem *item = &tv->slots [i]->tab;
		if (!tv_slot_open(tv, i)) continue;
		item->w_anim = false;
		item->cur_w  = item->width;
		item->disp_w = item->width;
		tv_layout_tab(tv, item);
	}
	tv->width_update_pending  = false;
	tv->width_update_deferred = false;
	return true;
}

static void tv_restack_strip(FluxTabViewState *tv) {
	XentNodeId seq [6]
	  = {tv->strip_header, tv->scroll_dec, tv->tabs_host, tv->scroll_inc, tv->add_node, tv->strip_footer};
	for (int i = 0; i < 6; i++)
		if (seq [i] != XENT_NODE_INVALID) xent_node_remove(tv->ctx, tv->strip, seq [i]);
	for (int i = 0; i < 6; i++)
		if (seq [i] != XENT_NODE_INVALID) xent_node_append(tv->ctx, tv->strip, seq [i]);
}
