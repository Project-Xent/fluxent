#include "controls/flux_module.h"
#include "a11y/flux_uia_ids.h"
#include "controls/flux_control_uia.h"
#include "controls/behavior/flux_calendar.h"
#include "controls/factory/flux_factory.h"
#include "render/flux_calendar_geom.h"
#include "render/flux_anim.h"
#include "bridge/flux_internal.h"
#include "runtime/flux_date.h"
#include "runtime/flux_time.h"
#include <limits.h>
#include "runtime/flux_anim_driver.h"
#include <fluxent/flux_input.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAL_SCROLL_S     0.25
#define CAL_WHEEL_IDLE_S 0.12

static double             calendar_now(void) { return flux_perf_seconds(flux_perf_now()); }

static FluxCalendarState *calendar_data(FluxStore *store, XentNodeId node) {
	FluxNodeRec *nd = flux_store_find(store, node);
	if (!nd || nd->component_type != FLUX_CONTROL_CALENDAR_VIEW) return NULL;
	return nd->component_data;
}

static int calendar_coerce(FluxCalendarState const *d, int date) {
	return date < d->min_date ? d->min_date : (date > d->max_date ? d->max_date : date);
}

static int calendar_units(int view, int a, int b) {
	if (view == FLUX_CAL_MONTH) return flux_date_between(a, b);
	int months = (flux_date_year(b) - flux_date_year(a)) * 12 + flux_date_month(b) - flux_date_month(a);
	return view == FLUX_CAL_YEAR ? months : flux_date_year(b) - flux_date_year(a);
}

static int calendar_add_units(int view, int date, int n) {
	if (view == FLUX_CAL_MONTH) return flux_date_shift(date, n);
	return flux_date_shiftmonth(date, view == FLUX_CAL_YEAR ? n : 12 * n);
}

static int calendar_scope_first(int view, int date) {
	int y = flux_date_year(date);
	if (view == FLUX_CAL_MONTH) return flux_date_pack(y, flux_date_month(date), 1);
	return flux_date_pack(view == FLUX_CAL_YEAR ? y : y / 10 * 10, 1, 1);
}

static int calendar_scope_last(int view, int date) {
	int y = flux_date_year(date), m = flux_date_month(date);
	if (view == FLUX_CAL_MONTH) return flux_date_pack(y, m, flux_date_daysin(y, m));
	return flux_date_pack(view == FLUX_CAL_YEAR ? y : y / 10 * 10 + 9, 12, 31);
}

static int calendar_add_scopes(int view, int date, int n) {
	static int const months [3] = {1, 12, 120};
	return view == FLUX_CAL_MONTH ? flux_date_shiftmonth(date, n) : flux_date_shiftmonth(date, n * months [view]);
}

int flux_calendar_size(FluxCalendarState const *d, int view) {
	return calendar_units(view, d->min_date, d->max_date) + 1;
}

int flux_calendar_start(FluxCalendarState const *d, int view) {
	return view == FLUX_CAL_MONTH ? (flux_date_weekday(d->min_date) - d->first_day + 7) % 7 : 0;
}

int flux_calendar_dateat(FluxCalendarState const *d, int view, int index) {
	return calendar_add_units(view, d->min_date, index);
}

int flux_calendar_indexof(FluxCalendarState const *d, int view, int date) {
	return calendar_units(view, d->min_date, date);
}

static void calendar_dims(FluxCalendarState const *d, int view, int *cols, int *rows) {
	XentRect rect = {0};
	xent_layout_rect(d->ctx, d->node, &rect);
	FluxRect         bounds = {0.0f, 0.0f, rect.w, rect.h};
	FluxCalendarGeom g      = flux_calendar_layout(d, view, &bounds);
	*cols                   = g.cols;
	*rows                   = g.rows;
}

static int calendar_row_of(FluxCalendarState const *d, int view, int index) {
	int cols, rows;
	calendar_dims(d, view, &cols, &rows);
	return (index + flux_calendar_start(d, view)) / cols;
}

static float calendar_max_row(FluxCalendarState const *d, int view) {
	int cols, rows;
	calendar_dims(d, view, &cols, &rows);
	int total = (flux_calendar_size(d, view) + flux_calendar_start(d, view) + cols - 1) / cols;
	return total > rows ? ( float ) (total - rows) : 0.0f;
}

static float calendar_scroll_progress(FluxCalendarScroll const *s, double now) {
	if (s->start < 0.0) return 1.0f;
	double t = (now - s->start) / CAL_SCROLL_S;
	return t >= 1.0 ? 1.0f : flux_ease_outcubic(( float ) t);
}

float flux_calendar_rowpos(FluxCalendarState const *d, int view, double now) {
	if (view != d->view || d->scroll.start < 0.0) return d->row [view];
	float e = calendar_scroll_progress(&d->scroll, now);
	return d->scroll.from + (d->scroll.to - d->scroll.from) * e;
}

static void calendar_visible(FluxCalendarState const *d, int view, float rowpos, int *first, int *last) {
	int cols, rows;
	calendar_dims(d, view, &cols, &rows);
	int start = flux_calendar_start(d, view), size = flux_calendar_size(d, view);
	int r0 = ( int ) floorf(rowpos + 0.001f), r1 = ( int ) ceilf(rowpos + ( float ) rows - 0.001f) - 1;
	*first = r0 * cols - start;
	*last  = (r1 + 1) * cols - 1 - start;
	if (*first < 0) *first = 0;
	if (*last > size - 1) *last = size - 1;
}

static void calendar_scope_of(FluxCalendarState const *d, int view, int first, int last, int out [2]) {
	int a0 = calendar_scope_first(view, first), a1 = calendar_scope_last(view, first);
	int pick = first;
	if (last > a1) {
		int    b0     = calendar_add_units(view, a1, 1);
		int    b1     = calendar_scope_last(view, b0);
		int    seen2  = calendar_units(view, b0, last < b1 ? last : b1) + 1;
		double share1 = ( double ) (calendar_units(view, first, a1) + 1) / (calendar_units(view, a0, a1) + 1);
		double share2 = ( double ) seen2 / (calendar_units(view, b0, b1) + 1);
		if (share1 < share2) pick = b1;
	}
	out [0] = calendar_coerce(d, calendar_scope_first(view, pick));
	out [1] = calendar_coerce(d, calendar_scope_last(view, pick));
}

static void calendar_scope(FluxCalendarState const *d, int view, float rowpos, int out [2]) {
	int first, last;
	calendar_visible(d, view, rowpos, &first, &last);
	calendar_scope_of(d, view, flux_calendar_dateat(d, view, first), flux_calendar_dateat(d, view, last), out);
}

static void calendar_scroll_settle(FluxCalendarState *d, double now) {
	if (d->scroll.start < 0.0 || calendar_scroll_progress(&d->scroll, now) < 1.0f) return;
	d->row [d->view] = d->scroll.to;
	d->scroll.start  = -1.0;
}

static void calendar_scroll_to(FluxCalendarState *d, float row, bool animate) {
	double now    = calendar_now();
	d->wheel_free = false;
	calendar_scroll_settle(d, now);
	float max = calendar_max_row(d, d->view);
	float at  = flux_calendar_rowpos(d, d->view, now);
	row       = row < 0.0f ? 0.0f : (row > max ? max : row);
	if (!animate) {
		d->row [d->view] = row;
		d->scroll.start  = -1.0;
		return;
	}
	if (d->scroll.start < 0.0) {
		int scope [2];
		calendar_scope(d, d->view, at, scope);
		d->frozen = (FluxCalendarFrozen) {scope [0], scope [1], 0, -1};
		calendar_visible(d, d->view, at, &d->frozen.first, &d->frozen.last);
	}
	d->scroll = (FluxCalendarScroll) {at, row, now};
}

static void calendar_bring_into_view(FluxCalendarState *d) {
	int first = calendar_coerce(d, calendar_scope_first(d->view, d->displayed));
	calendar_scroll_to(d, ( float ) calendar_row_of(d, d->view, flux_calendar_indexof(d, d->view, first)), false);
}

bool flux_calendar_selected(FluxCalendarState const *d, int date) {
	for (size_t i = 0; i < d->selected_count; ++i)
		if (d->selected [i] == date) return true;
	return false;
}

bool flux_calendar_blackout(FluxCalendarState const *d, int date) {
	for (size_t i = 0; i < d->blackout_count; ++i)
		if (d->blackout [i] == date) return true;
	return false;
}

XtkCalendarDensity const *flux_calendar_density(FluxCalendarState const *d, int date) {
	for (size_t i = 0; i < d->density_count; ++i)
		if (d->densities [i].date == date) return &d->densities [i];
	return NULL;
}

bool flux_calendar_today(int view, int date) {
	int today = flux_date_today();
	if (view == FLUX_CAL_MONTH) return date == today;
	if (view == FLUX_CAL_YEAR) return date / 100 == today / 100;
	return flux_date_year(date) == flux_date_year(today);
}

bool flux_calendar_outofscope(FluxCalendarState const *d, int view, int index, double now) {
	if (!d->out_of_scope_enabled) return false;
	int  date   = flux_calendar_dateat(d, view, index);
	bool moving = d->wheel_free || (d->scroll.start >= 0.0 && calendar_scroll_progress(&d->scroll, now) < 1.0f);
	if (view == d->view && moving) {
		if (index < d->frozen.first || index > d->frozen.last) return false;
		return date < d->frozen.scope_min || date > d->frozen.scope_max;
	}
	int scope [2];
	calendar_scope(d, view, flux_calendar_rowpos(d, view, now), scope);
	return date < scope [0] || date > scope [1];
}

void flux_calendar_header(FluxCalendarState const *d, double now, char *out, size_t size) {
	int scope [2];
	calendar_scope(d, d->view, flux_calendar_rowpos(d, d->view, now), scope);
	if (d->view == FLUX_CAL_MONTH) flux_locale_formattemplate(scope [0], L"month year", out, size);
	else if (d->view == FLUX_CAL_YEAR) flux_locale_formattemplate(scope [1], L"year", out, size);
	else snprintf(out, size, "%d - %d", flux_date_year(scope [0]), flux_date_year(scope [1]));
}

void flux_calendar_nav(FluxCalendarState const *d, double now, bool *before, bool *after) {
	int first, last;
	calendar_visible(d, d->view, flux_calendar_rowpos(d, d->view, now), &first, &last);
	*before = first > 0;
	*after  = last + 1 < flux_calendar_size(d, d->view);
}

static int calendar_copy_date(FluxCalendarState const *d, int view, int source, int target) {
	if (view == FLUX_CAL_MONTH) return calendar_coerce(d, source);
	int y    = flux_date_year(source);
	int m    = view == FLUX_CAL_YEAR ? flux_date_month(source) : flux_date_month(target);
	int days = flux_date_daysin(y, m), day = flux_date_day(target);
	return calendar_coerce(d, flux_date_pack(y, m, day > days ? days : day));
}

static void calendar_update_displayed(FluxCalendarState *d, int view, double now) {
	int   first, last, scope [2];
	float rowpos = flux_calendar_rowpos(d, view, now);
	calendar_visible(d, view, rowpos, &first, &last);
	int first_date = flux_calendar_dateat(d, view, first), last_date = flux_calendar_dateat(d, view, last);
	if (calendar_units(view, first_date, d->displayed) >= 0 && calendar_units(view, d->displayed, last_date) >= 0)
		return;
	calendar_scope(d, view, rowpos, scope);
	int pick     = scope [0] < first_date ? first_date : scope [0];
	d->displayed = calendar_copy_date(d, view, pick, d->displayed);
}

static void calendar_change_view(FluxCalendarState *d, int view, bool keyboard, bool notify) {
	if (view == d->view || view < FLUX_CAL_MONTH || view > FLUX_CAL_DECADE) return;
	double now = calendar_now();
	calendar_scroll_settle(d, now);
	calendar_update_displayed(d, d->view, now);
	d->scroll.start = -1.0;
	d->old_view     = d->view;
	d->view         = view;
	d->view_since   = now;
	d->header_since = now;
	calendar_bring_into_view(d);
	d->focus        = d->focus >= 0 || keyboard ? flux_calendar_indexof(d, view, d->displayed) : d->focus;
	d->focus_visual = keyboard;
	if (!notify) return;
	flux_input_routeevent(
	  flux_store_host(d->store), d->node, XTK_EVENT_DISPLAY_CHANGED,
	  (XtkEventPayload) {.kind = XTK_EVENT_PAYLOAD_I32, .u.i32 = view}, XTK_EVENT_CAUSE_USER
	);
}

static void calendar_set_view(FluxCalendarState *d, int view, bool keyboard) {
	calendar_change_view(d, view, keyboard, true);
}

static void calendar_notify(FluxCalendarState *d, int date, bool selected) {
	flux_input_routeevent(
	  flux_store_host(d->store), d->node, XTK_EVENT_DATE_SELECT,
	  (XtkEventPayload) {
		.kind = XTK_EVENT_PAYLOAD_INDEX_BOOL, .u.index_bool = {date, selected}
    },
	  XTK_EVENT_CAUSE_USER
	);
}

static bool calendar_append(FluxCalendarState *d, int date) {
	if (d->selected_count == d->selected_capacity) {
		size_t capacity = d->selected_capacity ? d->selected_capacity * 2 : 8;
		int   *grown    = realloc(d->selected, capacity * sizeof(*grown));
		if (!grown) return false;
		d->selected          = grown;
		d->selected_capacity = capacity;
	}
	d->selected [d->selected_count++] = date;
	return true;
}

static void calendar_remove(FluxCalendarState *d, int date) {
	size_t kept = 0;
	for (size_t i = 0; i < d->selected_count; ++i)
		if (d->selected [i] != date) d->selected [kept++] = d->selected [i];
	d->selected_count = kept;
}

#define CAL_NO_DATE    INT_MIN
#define CAL_BULK_LIMIT 20

static void calendar_uia_event(FluxCalendarState *d, int date, int event) {
	int index = flux_calendar_indexof(d, d->view, date);
	if (index >= 0 && index < flux_calendar_size(d, d->view)) flux_uia_note(d->store, d->node, index, event);
}

static void calendar_uia_changed(FluxCalendarState *d, int added, int removed, int removed_count) {
	int changed = (added != CAL_NO_DATE) + removed_count;
	if (d->view != FLUX_CAL_MONTH || changed == 0) return;
	bool single = added != CAL_NO_DATE && d->selected_count == 1;
	if (!single && changed > CAL_BULK_LIMIT) {
		flux_uia_note(d->store, d->node, -1, FLUX_UIA_EVT_SEL_INVALID);
		return;
	}
	int event = single ? FLUX_UIA_EVT_SEL_ELEMENT : FLUX_UIA_EVT_SEL_ADDED;
	if (added != CAL_NO_DATE) calendar_uia_event(d, added, event);
	if (removed_count == 1) calendar_uia_event(d, removed, FLUX_UIA_EVT_SEL_REMOVED);
}

static void calendar_select_from(FluxCalendarState *d, int date, int removed, int removed_count) {
	if (d->mode == XTK_CALENDAR_NONE || flux_calendar_blackout(d, date)) return;
	if (flux_calendar_selected(d, date)) {
		calendar_remove(d, date);
		calendar_notify(d, date, false);
		calendar_uia_changed(d, CAL_NO_DATE, date, 1);
		return;
	}
	if (d->mode == XTK_CALENDAR_SINGLE && d->selected_count == 1) {
		removed           = d->selected [0];
		removed_count     = 1;
		d->selected_count = 0;
		calendar_notify(d, removed, false);
	}
	if (calendar_append(d, date)) calendar_notify(d, date, true);
	calendar_uia_changed(d, date, removed, removed_count);
}

static void calendar_select(FluxCalendarState *d, int date) { calendar_select_from(d, date, CAL_NO_DATE, 0); }

static void calendar_activate(FluxCalendarState *d, int index, bool keyboard) {
	int date = flux_calendar_dateat(d, d->view, index);
	if (d->view == FLUX_CAL_MONTH) {
		calendar_select(d, date);
		return;
	}
	d->displayed = calendar_copy_date(d, d->view, date, d->displayed);
	d->focus     = 0;
	calendar_set_view(d, d->view - 1, keyboard);
}

static void calendar_focus_index(FluxCalendarState *d, int index) {
	int size = flux_calendar_size(d, d->view);
	index    = index < 0 ? 0 : (index >= size ? size - 1 : index);
	calendar_scroll_settle(d, calendar_now());
	d->displayed    = flux_calendar_dateat(d, d->view, index);
	d->focus        = index;
	d->focus_visual = true;
	calendar_bring_into_view(d);
}

static bool calendar_full_scope(FluxCalendarState const *d, int view) {
	static int const longest [3] = {31, 12, 10};
	int              cols, rows;
	calendar_dims(d, view, &cols, &rows);
	return (rows - 1) * cols + 1 >= longest [view];
}

static int calendar_next_scope(FluxCalendarState const *d, float rowpos, int first_date, bool forward) {
	int scope [2];
	calendar_scope(d, d->view, rowpos, scope);
	int adjust = forward ? 1 : (scope [0] >= first_date ? -1 : 0);
	if (adjust == 0) return scope [0];
	return calendar_coerce(d, calendar_scope_first(d->view, calendar_add_scopes(d->view, scope [0], adjust)));
}

static void calendar_navigate(FluxCalendarState *d, bool forward) {
	double now    = calendar_now();
	float  rowpos = d->scroll.start >= 0.0 ? d->scroll.to : flux_calendar_rowpos(d, d->view, now);
	int    first, last, cols, rows;
	calendar_visible(d, d->view, rowpos, &first, &last);
	int target;
	if (calendar_full_scope(d, d->view)) {
		target = calendar_next_scope(d, rowpos, flux_calendar_dateat(d, d->view, first), forward);
	}
	else {
		calendar_dims(d, d->view, &cols, &rows);
		int index = first + (forward ? cols * rows : -cols * rows);
		int size  = flux_calendar_size(d, d->view);
		target    = flux_calendar_dateat(d, d->view, index < 0 ? 0 : (index >= size ? size - 1 : index));
	}
	calendar_scroll_to(d, ( float ) calendar_row_of(d, d->view, flux_calendar_indexof(d, d->view, target)), true);
}

static void calendar_nav_notify(FluxCalendarState const *d) {
	char text [96];
	flux_calendar_header(d, calendar_now(), text, sizeof(text));
	flux_uia_notify(
	  d->store, d->node, FLUX_UIA_NOTE_ACTION_COMPLETED, FLUX_UIA_PROC_MOST_RECENT, text,
	  "CalenderViewNavigationButtonCompleted"
	);
}

static void calendar_invoke(FluxCalendarState *d, int part, bool keyboard) {
	int head = part == FLUX_CAL_HEADER ? 0 : (part == FLUX_CAL_PREV ? 1 : (part == FLUX_CAL_NEXT ? 2 : -1));
	if (head >= 0) flux_uia_note(d->store, d->node, FLUX_UIA_SUB_HEAD + head, FLUX_UIA_EVT_INVOKED);
	if (part >= 0) {
		calendar_activate(d, part, keyboard);
		return;
	}
	if (part == FLUX_CAL_HEADER) calendar_set_view(d, d->view + 1, keyboard);
	if (part == FLUX_CAL_PREV || part == FLUX_CAL_NEXT) {
		calendar_navigate(d, part == FLUX_CAL_NEXT);
		calendar_nav_notify(d);
	}
}

static bool calendar_part_enabled(FluxCalendarState const *d, int part, double now) {
	bool before, after;
	flux_calendar_nav(d, now, &before, &after);
	if (part == FLUX_CAL_HEADER) return d->view != FLUX_CAL_DECADE;
	if (part == FLUX_CAL_PREV) return before;
	if (part == FLUX_CAL_NEXT) return after;
	if (part < 0) return false;
	return d->view != FLUX_CAL_MONTH || !flux_calendar_blackout(d, flux_calendar_dateat(d, FLUX_CAL_MONTH, part));
}

static int calendar_hit_item(FluxCalendarState const *d, FluxCalendarGeom const *g, float x, float y, double now) {
	if (!flux_rect_contains(&g->viewport, x, y)) return FLUX_CAL_NONE;
	float rowpos = flux_calendar_rowpos(d, d->view, now);
	int   row    = ( int ) floorf((y - g->viewport.y) / g->row_h + rowpos);
	int   col    = ( int ) ((x - g->viewport.x) / g->col_w);
	int   index  = row * g->cols + col - flux_calendar_start(d, d->view);
	return index >= 0 && index < flux_calendar_size(d, d->view) ? index : FLUX_CAL_NONE;
}

static int calendar_hit(FluxCalendarState const *d, float x, float y) {
	XentRect rect = {0};
	xent_layout_rect(d->ctx, d->node, &rect);
	FluxRect         bounds = {0.0f, 0.0f, rect.w, rect.h};
	FluxCalendarGeom g      = flux_calendar_layout(d, d->view, &bounds);
	double           now    = calendar_now();
	int              part   = calendar_hit_item(d, &g, x, y, now);
	if (flux_rect_contains(&g.header, x, y)) part = FLUX_CAL_HEADER;
	if (flux_rect_contains(&g.prev, x, y)) part = FLUX_CAL_PREV;
	if (flux_rect_contains(&g.next, x, y)) part = FLUX_CAL_NEXT;
	return part != FLUX_CAL_NONE && calendar_part_enabled(d, part, now) ? part : FLUX_CAL_NONE;
}

static bool calendar_touch(FluxCalendarState const *d) {
	FluxNodeRec const *nd = flux_store_find(d->store, d->node);
	return nd && nd->state.pointer_type == FLUX_POINTER_TOUCH;
}

static void calendar_pointer_move(void *ctx, float x, float y) {
	FluxCalendarState *d   = ctx;
	int                hit = calendar_hit(d, x, y);
	if (d->pressed != FLUX_CAL_NONE && d->pressed != hit) d->pressed = FLUX_CAL_NONE;
	d->hover = hit >= 0 && calendar_touch(d) ? FLUX_CAL_NONE : hit;
}

static void calendar_hover_changed(void *ctx, bool hovered) {
	FluxCalendarState *d = ctx;
	if (hovered) return;
	d->hover   = FLUX_CAL_NONE;
	d->pressed = FLUX_CAL_NONE;
}

static void calendar_press(void *ctx, float x, float y, int clicks) {
	( void ) clicks;
	FluxCalendarState *d = ctx;
	d->pressed           = calendar_hit(d, x, y);
	d->hover             = d->pressed >= 0 && calendar_touch(d) ? FLUX_CAL_NONE : d->pressed;
}

static int calendar_hit_pointer(FluxCalendarState const *d) {
	FluxNodeRec const *nd = flux_store_find(d->store, d->node);
	return nd && nd->hover_local_x >= 0.0f ? calendar_hit(d, nd->hover_local_x, nd->hover_local_y) : FLUX_CAL_NONE;
}

static void calendar_click(void *ctx) {
	FluxCalendarState *d    = ctx;
	int                part = d->pressed;
	d->pressed              = FLUX_CAL_NONE;
	if (!xent_sem_enabled(d->ctx, d->node) || part == FLUX_CAL_NONE || part != calendar_hit_pointer(d)) return;
	if (part >= 0) {
		d->displayed    = flux_calendar_dateat(d, d->view, part);
		d->focus        = part;
		d->focus_visual = false;
	}
	calendar_invoke(d, part, false);
}

static void calendar_cancel(void *ctx) { (( FluxCalendarState * ) ctx)->pressed = FLUX_CAL_NONE; }

static bool calendar_wheel_step(void *ctx, unsigned long now_ms) {
	( void ) now_ms;
	FluxCalendarState *d = ctx;
	if (!d->wheel_free) return false;
	double now = calendar_now();
	if (now - d->wheel_last < CAL_WHEEL_IDLE_S) return true;
	int scope [2];
	calendar_scope(d, d->view, d->row [d->view], scope);
	d->wheel_free = false;
	calendar_scroll_to(d, ( float ) calendar_row_of(d, d->view, flux_calendar_indexof(d, d->view, scope [0])), true);
	return false;
}

static void calendar_wheel_pan(FluxCalendarState *d, float wheel_y) {
	double now = calendar_now();
	calendar_scroll_settle(d, now);
	float at = flux_calendar_rowpos(d, d->view, now);
	if (!d->wheel_free) {
		int scope [2];
		calendar_scope(d, d->view, at, scope);
		d->frozen = (FluxCalendarFrozen) {scope [0], scope [1], 0, -1};
		calendar_visible(d, d->view, at, &d->frozen.first, &d->frozen.last);
	}
	XentRect rect = {0};
	xent_layout_rect(d->ctx, d->node, &rect);
	FluxRect         bounds = {0.0f, 0.0f, rect.w, rect.h};
	FluxCalendarGeom g      = flux_calendar_layout(d, d->view, &bounds);
	float            max    = calendar_max_row(d, d->view);
	float            row = at - wheel_y * FLUX_SCROLLBAR_SMALL_CHANGE / (g.row_h > 0.0f ? g.row_h : FLUX_CAL_DAY_CELL);
	d->row [d->view]     = row < 0.0f ? 0.0f : (row > max ? max : row);
	d->scroll.start      = -1.0;
	d->wheel_free        = true;
	d->wheel_last        = now;
	flux_anim_register(d, calendar_wheel_step);
}

static void calendar_day_window(FluxCalendarState const *d, bool ahead, int *first, int *last) {
	int   cols, rows, skip;
	float lo = flux_calendar_rowpos(d, FLUX_CAL_MONTH, calendar_now()), hi = lo;
	calendar_dims(d, FLUX_CAL_MONTH, &cols, &rows);
	if (d->scroll.start >= 0.0) {
		lo = fminf(lo, d->scroll.to);
		hi = fmaxf(hi, d->scroll.to);
	}
	float pad = ahead ? ( float ) rows : 0.0f;
	calendar_visible(d, FLUX_CAL_MONTH, lo - pad, first, &skip);
	calendar_visible(d, FLUX_CAL_MONTH, hi + pad, &skip, last);
	*first = flux_calendar_dateat(d, FLUX_CAL_MONTH, *first);
	*last  = flux_calendar_dateat(d, FLUX_CAL_MONTH, *last);
}

uint32_t flux_calendar_frame(XentCtx *ctx, FluxStore *store, XentNodeId node, FluxNodeRec *nd) {
	( void ) ctx;
	( void ) store;
	( void ) node;
	FluxCalendarState const *d = ( FluxCalendarState const * ) nd->component_data;
	if (d->view != FLUX_CAL_MONTH) return 0u;
	int first, last;
	calendar_day_window(d, false, &first, &last);
	return first < d->realized_first || last > d->realized_last ? FLUX_FRAME_NOTIFY : 0u;
}

void flux_calendar_report(FluxStore *store, XentNodeId node) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d) return;
	calendar_day_window(d, true, &d->realized_first, &d->realized_last);
	flux_input_routeevent(
	  flux_store_host(store), node, XTK_EVENT_REALIZE,
	  (XtkEventPayload) {
		.kind = XTK_EVENT_PAYLOAD_WINDOW, .u.window = {d->realized_first, d->realized_last, 7}
    },
	  XTK_EVENT_CAUSE_PROGRAM
	);
}

bool flux_calendar_handlewheel(FluxStore *store, XentNodeId node, float wheel_y) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d || wheel_y == 0.0f) return false;
	if (d->wheel_free || fabsf(wheel_y - roundf(wheel_y)) > 0.001f) {
		calendar_wheel_pan(d, wheel_y);
		return true;
	}
	double now = calendar_now();
	bool   before, after;
	flux_calendar_nav(d, now, &before, &after);
	if ((wheel_y > 0.0f && before) || (wheel_y < 0.0f && after)) calendar_navigate(d, wheel_y < 0.0f);
	return true;
}

static int calendar_arrow_target(FluxCalendarState const *d, int index, FluxKey key) {
	int cols, rows;
	calendar_dims(d, d->view, &cols, &rows);
	int step = 0;
	if (key == FLUX_KEY_LEFT) step = -1;
	if (key == FLUX_KEY_RIGHT) step = 1;
	if (key == FLUX_KEY_UP) step = -cols;
	if (key == FLUX_KEY_DOWN) step = cols;
	int to = index + step;
	return step != 0 && to >= 0 && to < flux_calendar_size(d, d->view) ? to : index;
}

static int calendar_nav_target(FluxCalendarState *d, FluxKey key) {
	int index = flux_calendar_indexof(d, d->view, d->displayed);
	int scope [2];
	if (key == FLUX_KEY_HOME || key == FLUX_KEY_END) {
		calendar_scope(d, d->view, flux_calendar_rowpos(d, d->view, calendar_now()), scope);
		return flux_calendar_indexof(d, d->view, scope [key == FLUX_KEY_END]);
	}
	if (key == FLUX_KEY_PAGE_UP || key == FLUX_KEY_PAGE_DOWN) {
		int date = calendar_add_scopes(d->view, d->displayed, key == FLUX_KEY_PAGE_UP ? -1 : 1);
		return flux_calendar_indexof(d, d->view, calendar_coerce(d, date));
	}
	return calendar_arrow_target(d, index, key);
}

static bool calendar_is_nav_key(FluxKey key) {
	return key == FLUX_KEY_HOME
	    || key == FLUX_KEY_END
	    || key == FLUX_KEY_PAGE_UP
	    || key == FLUX_KEY_PAGE_DOWN
	    || key == FLUX_KEY_LEFT
	    || key == FLUX_KEY_RIGHT
	    || key == FLUX_KEY_UP
	    || key == FLUX_KEY_DOWN;
}

static bool calendar_key_mode(FluxCalendarState *d, FluxKey key) {
	if (key != FLUX_KEY_UP && key != FLUX_KEY_DOWN) return false;
	int view = d->view + (key == FLUX_KEY_UP ? 1 : -1);
	if (view < FLUX_CAL_MONTH || view > FLUX_CAL_DECADE) return false;
	calendar_set_view(d, view, true);
	return true;
}

static bool calendar_key_items(FluxCalendarState *d, FluxKey key) {
	if (flux_key_held(FLUX_KEY_CONTROL)) return calendar_key_mode(d, key);
	if (key == FLUX_KEY_SPACE || key == FLUX_KEY_ENTER) {
		d->focus_visual = true;
		calendar_activate(d, flux_calendar_indexof(d, d->view, d->displayed), true);
		return true;
	}
	if (!calendar_is_nav_key(key) || flux_key_held(FLUX_KEY_SHIFT) || flux_key_held(FLUX_KEY_ALT)) return false;
	int to = calendar_nav_target(d, key);
	if (to != flux_calendar_indexof(d, d->view, d->displayed)) calendar_focus_index(d, to);
	return true;
}

static bool calendar_key(void *ctx, FluxKey key, bool down) {
	FluxCalendarState *d = ctx;
	if (!down) return false;
	bool handled = false;
	if (d->focus >= 0) handled = calendar_key_items(d, key);
	else if (key == FLUX_KEY_SPACE || key == FLUX_KEY_ENTER) {
		calendar_invoke(d, d->focus, true);
		handled = true;
	}
	return handled;
}

static int calendar_tab_stop(FluxCalendarState const *d, int slot) {
	static int const parts [3] = {FLUX_CAL_HEADER, FLUX_CAL_PREV, FLUX_CAL_NEXT};
	if (slot < 3) return parts [slot];
	return flux_calendar_indexof(d, d->view, d->displayed);
}

static int calendar_tab_slot(int part) {
	if (part >= 0) return 3;
	return part == FLUX_CAL_HEADER ? 0 : (part == FLUX_CAL_PREV ? 1 : 2);
}

static bool calendar_on_tab(void *ctx, bool shift, bool entering) {
	FluxCalendarState *d    = ctx;
	double             now  = calendar_now();
	int                slot = entering ? (shift ? 4 : -1) : calendar_tab_slot(d->focus);
	for (slot += shift ? -1 : 1; slot >= 0 && slot <= 3; slot += shift ? -1 : 1) {
		int part = calendar_tab_stop(d, slot);
		if (!calendar_part_enabled(d, part, now)) continue;
		d->focus        = part;
		d->focus_visual = true;
		return true;
	}
	return false;
}

static void calendar_on_blur(void *ctx) {
	FluxCalendarState *d = ctx;
	d->focus_visual      = false;
}

static float calendar_line(XentCtx *ctx, float size, uint16_t weight) {
	XentTextMeasureReq request
	  = {.text = "Ag", .font_size = size, .font_weight = weight, .max_lines = 1u, .width_mode = XENT_MEASURE_UNDEFINED};
	XentTextMetrics metrics = {0};
	return xent_text_measure(ctx, &request, &metrics) ? ceilf(metrics.height) : ceilf(size * 1.33f);
}

static void calendar_grow_item(XentSize *item, XentCtx *ctx, char const *text) {
	XentTextMeasureReq request
	  = {.text = text, .font_size = 14.0f, .font_weight = 400u, .max_lines = 1u, .width_mode = XENT_MEASURE_UNDEFINED};
	XentTextMetrics metrics = {0};
	if (!xent_text_measure(ctx, &request, &metrics)) return;
	item->w = fmaxf(item->w, ceilf(metrics.width) + 2.0f * FLUX_CAL_YD_MARGIN);
	item->h = fmaxf(item->h, ceilf(metrics.height) + 2.0f * FLUX_CAL_YD_MARGIN);
}

static void calendar_measure_items(FluxCalendarState *d) {
	char text [32];
	d->item [FLUX_CAL_YEAR] = d->item [FLUX_CAL_DECADE] = (XentSize) {0};
	for (int m = 1; m <= 12; ++m) {
		flux_locale_formatdate(flux_date_pack(2000, m, 1), L"MMM", text, sizeof(text));
		calendar_grow_item(&d->item [FLUX_CAL_YEAR], d->ctx, text);
	}
	snprintf(text, sizeof(text), "%d", flux_date_year(flux_date_today()));
	calendar_grow_item(&d->item [FLUX_CAL_DECADE], d->ctx, text);
}

static void calendar_format_weekday(FluxCalendarState *d, int i) {
	if (d->day_of_week_format [0]
	    && flux_locale_formatcontext(
		  flux_date_shift(flux_date_pack(2024, 1, 7), i), d->day_of_week_format, NULL, d->weekday [i],
		  sizeof(d->weekday [i])
		))
		return;
	flux_locale_shortestday(i, d->weekday [i], sizeof(d->weekday [i]));
}

static void calendar_measure(FluxCalendarState *d) {
	calendar_measure_items(d);
	d->header_line  = calendar_line(d->ctx, 14.0f, 600u);
	d->caption_line = calendar_line(d->ctx, 12.0f, 600u);
	d->nav_line     = calendar_line(d->ctx, FLUX_CAL_NAV_GLYPH, 400u);
	for (int i = 0; i < 7; ++i) calendar_format_weekday(d, i);
	XentSize size = flux_calendar_desired(d);
	xent_setsize(d->ctx, d->node, size);
}

static void calendar_destroy(void *ctx) {
	FluxCalendarState *d = ctx;
	flux_anim_unregister(d);
	free(d->selected);
	free(d->blackout);
	free(d->densities);
	free(d);
}

static void calendar_bind(FluxNodeRec *nd, FluxCalendarState *d) {
	nd->component_data                = d;
	nd->destroy_component_data        = calendar_destroy;
	nd->behavior.on_pointer_down      = calendar_press;
	nd->behavior.on_pointer_down_ctx  = d;
	nd->behavior.on_pointer_move      = calendar_pointer_move;
	nd->behavior.on_pointer_move_ctx  = d;
	nd->behavior.on_hover_changed     = calendar_hover_changed;
	nd->behavior.on_hover_changed_ctx = d;
	nd->behavior.on_click             = calendar_click;
	nd->behavior.on_click_ctx         = d;
	nd->behavior.on_cancel            = calendar_cancel;
	nd->behavior.on_cancel_ctx        = d;
	nd->behavior.on_key               = calendar_key;
	nd->behavior.on_key_ctx           = d;
	nd->behavior.on_tab               = calendar_on_tab;
	nd->behavior.on_tab_ctx           = d;
	nd->behavior.on_blur              = calendar_on_blur;
	nd->behavior.on_blur_ctx          = d;
}

static int calendar_default_min(void) { return flux_date_pack(flux_date_year(flux_date_today()) - 100, 1, 1); }

static int calendar_default_max(void) { return flux_date_pack(flux_date_year(flux_date_today()) + 100, 12, 31); }

XentNodeId flux_calendar_init(XentCtx *ctx, FluxStore *store) {
	XentNodeId node = flux_factory_createnode(ctx, store, XENT_NODE_INVALID, FLUX_CONTROL_CALENDAR_VIEW);
	if (node == XENT_NODE_INVALID) return node;
	FluxNodeRec       *nd = flux_store_find(store, node);
	FluxCalendarState *d  = calloc(1, sizeof(*d));
	if (!d || !nd) {
		free(d);
		return flux_factory_failnode(ctx, store, node);
	}
	*d = (FluxCalendarState) {
	  .ctx                  = ctx,
	  .store                = store,
	  .node                 = node,
	  .min_date             = calendar_default_min(),
	  .max_date             = calendar_default_max(),
	  .mode                 = XTK_CALENDAR_SINGLE,
	  .first_day            = flux_locale_firstday(),
	  .weeks_in_view        = FLUX_CAL_WEEKS,
	  .displayed            = flux_date_today(),
	  .out_of_scope_enabled = true,
	  .today_highlighted    = true,
	  .scroll               = {.start = -1.0},
	  .view_since           = -1.0,
	  .header_since         = -1.0,
	  .hover                = FLUX_CAL_NONE,
	  .pressed              = FLUX_CAL_NONE,
	  .focus                = FLUX_CAL_HEADER};
	calendar_bind(nd, d);
	xent_setfocusable(ctx, node, true);
	xent_setself(ctx, node, XENT_FLEX_ALIGN_START);
	xent_sem_setlabel(ctx, node, "calendar");
	xent_sem_setrole(ctx, node, XENT_SEM_ROLE_CONTAINER);
	calendar_measure(d);
	calendar_bring_into_view(d);
	return node;
}

void flux_calendar_retarget(XentCtx *ctx, FluxStore *store, XentNodeId node) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d) return;
	d->ctx   = ctx;
	d->store = store;
	d->node  = node;
}

static void calendar_range_changed(FluxCalendarState *d) {
	size_t kept = 0;
	for (size_t i = 0; i < d->selected_count; ++i)
		if (d->selected [i] >= d->min_date && d->selected [i] <= d->max_date) d->selected [kept++] = d->selected [i];
	d->selected_count = kept;
	d->displayed      = calendar_coerce(d, d->displayed);
	calendar_bring_into_view(d);
}

static void calendar_set_mode(FluxCalendarState *d, int mode) {
	d->mode = mode;
	if (mode == XTK_CALENDAR_NONE) d->selected_count = 0;
	if (mode == XTK_CALENDAR_SINGLE && d->selected_count > 1) d->selected_count = 1;
}

static bool calendar_valid_choice(FluxCalendarState const *d, int date) {
	return flux_date_valid(date) && date >= d->min_date && date <= d->max_date && !flux_calendar_blackout(d, date);
}

static void calendar_set_date(FluxCalendarState *d, int date) {
	d->selected_count = 0;
	if (d->mode == XTK_CALENDAR_NONE || !calendar_valid_choice(d, date)) return;
	if (!calendar_append(d, date)) return;
	d->displayed = date;
	calendar_bring_into_view(d);
}

static void calendar_set_dates(FluxCalendarState *d, uint8_t const *bytes, uint32_t len) {
	int32_t const *dates = ( int32_t const * ) bytes;
	size_t         n     = len / sizeof(int32_t);
	d->selected_count    = 0;
	if (d->mode == XTK_CALENDAR_NONE || !dates) return;
	for (size_t i = 0; i < n; ++i) {
		if (!calendar_valid_choice(d, dates [i]) || flux_calendar_selected(d, dates [i])) continue;
		if (!calendar_append(d, dates [i]) || d->mode == XTK_CALENDAR_SINGLE) break;
	}
}

static void calendar_set_blackout(FluxCalendarState *d, uint8_t const *bytes, uint32_t len) {
	size_t n = len / sizeof(int32_t);
	free(d->blackout);
	d->blackout       = n && bytes ? malloc(n * sizeof(int)) : NULL;
	d->blackout_count = d->blackout ? n : 0;
	if (d->blackout) memcpy(d->blackout, bytes, n * sizeof(int));
	size_t kept = 0;
	for (size_t i = 0; i < d->selected_count; ++i)
		if (!flux_calendar_blackout(d, d->selected [i])) d->selected [kept++] = d->selected [i];
	d->selected_count = kept;
}

static void calendar_set_densities(FluxCalendarState *d, uint8_t const *bytes, uint32_t len) {
	size_t n = len / sizeof(XtkCalendarDensity);
	free(d->densities);
	d->densities     = n && bytes ? malloc(n * sizeof(XtkCalendarDensity)) : NULL;
	d->density_count = d->densities ? n : 0;
	if (d->densities) memcpy(d->densities, bytes, n * sizeof(XtkCalendarDensity));
}

static void calendar_set_weeks(FluxCalendarState *d, int weeks) {
	int next = weeks <= 0 ? FLUX_CAL_WEEKS : (weeks < 2 ? 2 : (weeks > 8 ? 8 : weeks));
	if (d->weeks_in_view == next) return;
	d->weeks_in_view = next;
	calendar_measure(d);
	calendar_bring_into_view(d);
}

static void calendar_set_dow_format(FluxCalendarState *d, XtkValue const *value) {
	char const *fmt = value->u.string.data ? value->u.string.data : "";
	if (strcmp(d->day_of_week_format, fmt) == 0) return;
	snprintf(d->day_of_week_format, sizeof(d->day_of_week_format), "%s", fmt);
	calendar_measure(d);
}

static void calendar_set_range(FluxCalendarState *d, XtkPropertyId property, int value) {
	if (property == XTK_PROP_MIN_DATE) d->min_date = value ? value : calendar_default_min();
	if (property == XTK_PROP_MAX_DATE) d->max_date = value ? value : calendar_default_max();
	if (property == XTK_PROP_FIRST_DAY) d->first_day = value ? (value - 1) % 7 : flux_locale_firstday();
	calendar_range_changed(d);
}

bool flux_calendar_set(FluxStore *store, XentNodeId node, XtkPropertyId property, XtkValue const *value) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d) return false;
	switch (property) {
	case XTK_PROP_DATE           : calendar_set_date(d, value->u.i32); return true;
	case XTK_PROP_SELECTED_DATES : calendar_set_dates(d, value->u.bytes.data, value->u.bytes.len); return true;
	case XTK_PROP_BLACKOUT_DATES : calendar_set_blackout(d, value->u.bytes.data, value->u.bytes.len); return true;
	case XTK_PROP_DENSITY_BARS   : calendar_set_densities(d, value->u.bytes.data, value->u.bytes.len); return true;
	case XTK_PROP_MIN_DATE       :
	case XTK_PROP_MAX_DATE       :
	case XTK_PROP_FIRST_DAY      : calendar_set_range(d, property, value->u.i32); return true;
	case XTK_PROP_SELECTION_MODE : calendar_set_mode(d, ( int ) value->u.u32); return true;
	case XTK_PROP_DISPLAY_MODE   : calendar_change_view(d, ( int ) value->u.u32, false, false); return true;
	case XTK_PROP_WEEKS_IN_VIEW  : calendar_set_weeks(d, value->u.i32); return true;
	case XTK_PROP_OUT_OF_SCOPE_ENABLED : d->out_of_scope_enabled = value->u.b; return true;
	case XTK_PROP_TODAY_HIGHLIGHTED    : d->today_highlighted = value->u.b; return true;
	case XTK_PROP_GROUP_LABEL_VISIBLE  : d->group_label = value->u.b; return true;
	case XTK_PROP_DAY_OF_WEEK_FORMAT   : calendar_set_dow_format(d, value); return true;
	default                            : return false;
	}
}

void flux_calendar_snapshot(FluxCalendarSnap *out, FluxCalendarState const *data) { out->data = data; }

static FluxCalendarGeom calendar_geom_at(FluxCalendarState const *d, XentRect const *rect) {
	FluxRect bounds = {rect->x, rect->y, rect->w, rect->h};
	return flux_calendar_layout(d, d->view, &bounds);
}

#define CAL_BUTTONS 3

static int const kCalButtons [CAL_BUTTONS] = {FLUX_CAL_HEADER, FLUX_CAL_PREV, FLUX_CAL_NEXT};

static int       calendar_button_of(int sub) {
	int head = sub - FLUX_UIA_SUB_HEAD;
	return sub >= FLUX_UIA_SUB_HEAD && sub < FLUX_UIA_SUB_LONE && head < CAL_BUTTONS ? kCalButtons [head]
	                                                                                 : FLUX_CAL_NONE;
}

int flux_calendar_uiakind(FluxStore *store, XentNodeId node, int sub, unsigned *patterns) {
	FluxCalendarState *d     = calendar_data(store, node);
	bool               month = d && d->view == FLUX_CAL_MONTH;
	*patterns                = 0u;
	if (sub >= FLUX_UIA_SUB_LONE) return FLUX_UIA_CUSTOM;
	if (calendar_button_of(sub) != FLUX_CAL_NONE) *patterns = FLUX_UIA_P_INVOKE;
	if (calendar_button_of(sub) != FLUX_CAL_NONE) return FLUX_UIA_BUTTON;
	if (sub >= FLUX_UIA_SUB_HEAD) *patterns = FLUX_UIA_P_TEXT;
	if (sub >= FLUX_UIA_SUB_HEAD) return FLUX_UIA_TEXT;
	*patterns = (month ? FLUX_UIA_P_SELECTION_ITEM : FLUX_UIA_P_INVOKE)
	          | FLUX_UIA_P_TABLE_ITEM
	          | FLUX_UIA_P_GRID_ITEM
	          | FLUX_UIA_P_SCROLL_ITEM;
	return month ? FLUX_UIA_DATAITEM : FLUX_UIA_BUTTON;
}

bool flux_calendar_uiaspan(FluxStore *store, XentNodeId node, int *first, int *last) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d) return false;
	calendar_visible(d, d->view, flux_calendar_rowpos(d, d->view, calendar_now()), first, last);
	return true;
}

static bool calendar_button_rect(FluxCalendarState const *d, int part, XentRect *rect) {
	FluxCalendarGeom g = calendar_geom_at(d, rect);
	FluxRect         r = part == FLUX_CAL_HEADER ? g.header : (part == FLUX_CAL_PREV ? g.prev : g.next);
	*rect              = (XentRect) {r.x, r.y, r.w, r.h};
	return true;
}

static bool calendar_head_rect(FluxCalendarState const *d, int head, XentRect *rect) {
	FluxCalendarGeom g = calendar_geom_at(d, rect);
	float            w = g.weekdays.w / 7.0f;
	*rect              = (XentRect) {g.weekdays.x + ( float ) head * w, g.weekdays.y, w, g.weekdays.h};
	return true;
}

bool flux_calendar_uiarect(FluxStore *store, XentNodeId node, int sub, XentRect *rect) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d || sub >= FLUX_UIA_SUB_LONE) return false;
	if (calendar_button_of(sub) != FLUX_CAL_NONE) return calendar_button_rect(d, calendar_button_of(sub), rect);
	if (sub >= FLUX_UIA_SUB_HEAD) return calendar_head_rect(d, sub - FLUX_UIA_SUB_HEAD - CAL_BUTTONS, rect);
	FluxCalendarGeom g      = calendar_geom_at(d, rect);
	int              slot   = sub + flux_calendar_start(d, d->view);
	float            rowpos = flux_calendar_rowpos(d, d->view, calendar_now());
	float            y      = g.viewport.y + (( float ) (slot / g.cols) - rowpos) * g.row_h;
	*rect                   = (XentRect) {g.viewport.x + ( float ) (slot % g.cols) * g.col_w, y, g.col_w, g.row_h};
	return true;
}

bool flux_calendar_uiatext(FluxStore *store, XentNodeId node, int sub, FluxUiaTextView *out) {
	FluxCalendarState *d    = calendar_data(store, node);
	int                head = sub - FLUX_UIA_SUB_HEAD - CAL_BUTTONS;
	XentRect           r    = {0};
	if (!d || sub >= FLUX_UIA_SUB_LONE || head < 0 || head >= 7) return false;
	xent_layout_rect(flux_store_ctx(store), node, &r);
	calendar_head_rect(d, head, &r);
	*out = (FluxUiaTextView) {
	  .text     = d->weekday [(d->first_day + head) % 7],
	  .layout_w = r.w,
	  .clip     = {0.0f, 0.0f, r.w, r.h},
	  .readonly = true
    };
	out->style.font_size   = 12.0f;
	out->style.font_weight = FLUX_FONT_SEMI_BOLD;
	out->style.text_align  = FLUX_TEXT_CENTER;
	out->style.vert_align  = FLUX_TEXT_VCENTER;
	return true;
}

static void calendar_lone_name(int key, char *out, size_t size) {
	if (flux_date_month(key) == 0) flux_locale_formattemplate(key + 101, L"year", out, size);
	else flux_locale_formattemplate(key, L"month year", out, size);
}

static void calendar_uia_date_name(FluxCalendarState const *d, int sub, char *out, size_t size) {
	int date = flux_calendar_dateat(d, d->view, sub);
	if (d->view == FLUX_CAL_MONTH) snprintf(out, size, "%d", flux_date_day(date));
	else if (d->view == FLUX_CAL_YEAR) flux_locale_formatdate(date, L"MMMM", out, size);
	else snprintf(out, size, "%d", flux_date_year(date));
}

void flux_calendar_uianame(FluxStore *store, XentNodeId node, int sub, char *out, size_t size) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d) return;
	if (sub >= FLUX_UIA_SUB_LONE) {
		calendar_lone_name(sub - FLUX_UIA_SUB_LONE, out, size);
		return;
	}
	int part = calendar_button_of(sub);
	if (part == FLUX_CAL_HEADER) flux_calendar_header(d, calendar_now(), out, size);
	if (part == FLUX_CAL_PREV || part == FLUX_CAL_NEXT)
		snprintf(out, size, "%s", part == FLUX_CAL_PREV ? "Previous" : "Next");
	if (part != FLUX_CAL_NONE) return;
	if (sub >= FLUX_UIA_SUB_HEAD) {
		snprintf(out, size, "%s", d->weekday [(d->first_day + sub - FLUX_UIA_SUB_HEAD - CAL_BUTTONS) % 7]);
		return;
	}
	calendar_uia_date_name(d, sub, out, size);
}

bool flux_calendar_uiafocused(FluxStore *store, XentNodeId node, int sub) {
	FluxCalendarState *d    = calendar_data(store, node);
	int                part = calendar_button_of(sub);
	if (d && part != FLUX_CAL_NONE) return d->focus == part;
	return d && sub < FLUX_UIA_SUB_HEAD && d->focus == sub;
}

bool flux_calendar_uiaenabled(FluxStore *store, XentNodeId node, int sub) {
	FluxCalendarState *d    = calendar_data(store, node);
	int                part = calendar_button_of(sub);
	if (!d) return true;
	if (part != FLUX_CAL_NONE) return calendar_part_enabled(d, part, calendar_now());
	if (sub >= 0 && sub < FLUX_UIA_SUB_HEAD) return calendar_part_enabled(d, sub, calendar_now());
	return true;
}

void flux_calendar_uiafocus(FluxStore *store, XentNodeId node, int sub) {
	FluxCalendarState *d    = calendar_data(store, node);
	int                part = calendar_button_of(sub);
	if (d && part != FLUX_CAL_NONE && calendar_part_enabled(d, part, calendar_now())) {
		d->focus        = part;
		d->focus_visual = true;
		return;
	}
	if (d && sub >= 0 && sub < flux_calendar_size(d, d->view)) calendar_focus_index(d, sub);
}

bool flux_calendar_uiainvoke(FluxStore *store, XentNodeId node, int sub) {
	FluxCalendarState *d    = calendar_data(store, node);
	int                part = calendar_button_of(sub);
	if (d && part != FLUX_CAL_NONE) {
		if (!calendar_part_enabled(d, part, calendar_now())) return false;
		calendar_invoke(d, part, false);
		return true;
	}
	if (!d || d->view == FLUX_CAL_MONTH || sub < 0 || sub >= flux_calendar_size(d, d->view)) return false;
	calendar_activate(d, sub, false);
	return true;
}

bool flux_calendar_uiaselected(FluxStore *store, XentNodeId node, int sub) {
	FluxCalendarState *d = calendar_data(store, node);
	return d && d->view == FLUX_CAL_MONTH && flux_calendar_selected(d, flux_calendar_dateat(d, d->view, sub));
}

static void calendar_clear(FluxCalendarState *d) {
	while (d->selected_count > 0) {
		int date = d->selected [--d->selected_count];
		calendar_notify(d, date, false);
	}
}

bool flux_calendar_uiaselect(FluxStore *store, XentNodeId node, int sub, int op) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d || d->view != FLUX_CAL_MONTH || sub < 0 || sub >= flux_calendar_size(d, d->view)) return false;
	int  date    = flux_calendar_dateat(d, d->view, sub);
	bool want    = op != FLUX_UIA_SEL_REMOVE;
	int  removed = d->selected_count == 1 && d->selected [0] != date ? d->selected [0] : CAL_NO_DATE;
	int  count   = removed != CAL_NO_DATE ? 1 : 0;
	if (op == FLUX_UIA_SEL_SELECT && flux_calendar_selected(d, date) && d->selected_count == 1) return true;
	if (op == FLUX_UIA_SEL_SELECT) calendar_clear(d);
	if (flux_calendar_selected(d, date) != want) calendar_select_from(d, date, removed, count);
	return true;
}

unsigned flux_calendar_uiamode(FluxStore *store, XentNodeId node) {
	FluxCalendarState *d = calendar_data(store, node);
	return d && d->mode == XTK_CALENDAR_MULTIPLE ? FLUX_UIA_SEL_MULTIPLE : 0u;
}

int flux_calendar_uiaheads(FluxStore *store, XentNodeId node) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d) return 0;
	return CAL_BUTTONS + (d->view == FLUX_CAL_MONTH ? 7 : 0);
}

bool flux_calendar_uiagrid(FluxStore *store, XentNodeId node, int *rows, int *cols) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d) return false;
	calendar_dims(d, d->view, cols, rows);
	return true;
}

bool flux_calendar_uiacell(FluxStore *store, XentNodeId node, int sub, int *row, int *col) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d || sub < 0 || sub >= flux_calendar_size(d, d->view)) return false;
	int cols, rows;
	calendar_dims(d, d->view, &cols, &rows);
	if (cols <= 0) return false;
	int slot = sub + flux_calendar_start(d, d->view);
	int top  = ( int ) floorf(flux_calendar_rowpos(d, d->view, calendar_now()) + 0.001f);
	*col     = slot % cols;
	*row     = slot / cols - top;
	return *row >= 0;
}

int flux_calendar_uiarowhead(FluxStore *store, XentNodeId node, int sub) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d || d->view == FLUX_CAL_DECADE || sub < 0 || sub >= flux_calendar_size(d, d->view)) return -1;
	int date  = flux_calendar_dateat(d, d->view, sub);
	int month = d->view == FLUX_CAL_MONTH ? flux_date_month(date) : 0;
	return FLUX_UIA_SUB_LONE + flux_date_pack(flux_date_year(date), month, month ? 1 : 0);
}

void flux_calendar_uiascroll(FluxStore *store, XentNodeId node, int sub) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d || sub < 0 || sub >= flux_calendar_size(d, d->view)) return;
	d->displayed = flux_calendar_dateat(d, d->view, sub);
	calendar_bring_into_view(d);
}

char const *flux_calendar_uiavalue(FluxStore *store, XentNodeId node) {
	FluxCalendarState *d = calendar_data(store, node);
	if (!d) return NULL;
	if (d->selected_count == 1)
		flux_locale_formattemplate(d->selected [0], L"day month.full year", d->uia_value, sizeof(d->uia_value));
	else flux_calendar_header(d, calendar_now(), d->uia_value, sizeof(d->uia_value));
	return d->uia_value;
}
