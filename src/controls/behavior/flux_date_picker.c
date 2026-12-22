#include "controls/behavior/flux_picker_internal.h"
#include "controls/factory/flux_factory.h"
#include "controls/factory/flux_init_picker.h"
#include "runtime/flux_date.h"
#include "runtime/flux_str.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	COL_DAY   = 0,
	COL_MONTH = 1,
	COL_YEAR  = 2,
};

#define DATE_WEEK_DAY_WEIGHT   78.0f
#define DATE_WEEK_MONTH_WEIGHT 132.0f
#define DATE_MAX_YEARS         1000
#define DATE_CENTURY           100

static FluxDatePickerState *date_data(FluxStore *store, XentNodeId id) {
	FluxNodeRec *nd = flux_store_find(store, id);
	if (!nd || nd->component_type != FLUX_CONTROL_DATE_PICKER) return NULL;
	return ( FluxDatePickerState * ) nd->component_data;
}

static float date_weight(int kind) { return kind == COL_MONTH ? DATE_WEEK_MONTH_WEIGHT : DATE_WEEK_DAY_WEIGHT; }

static void  date_resolve_order(FluxDatePickerState *dd) {
	flux_locale_dateorder_cal(dd->calendar_id [0] ? dd->calendar_id : NULL, dd->order);
	dd->col_count = 0;
	for (int i = 0; i < FLUX_PICKER_COLUMNS; i++) {
		int kind = dd->order [i];
		if (dd->visible [kind]) dd->cols [dd->col_count++] = kind;
	}
}

static int date_position(FluxDatePickerState const *dd, int kind) {
	for (int i = 0; i < dd->col_count; i++)
		if (dd->cols [i] == kind) return i;
	return -1;
}

static char const *date_default_tmpl(int kind) {
	static char const *const tmpls [3] = {"day", "{month.full}", "year.full"};
	return tmpls [kind];
}

static void date_kind_text(FluxDatePickerState const *dd, int kind, int date, char *out, size_t size) {
	static wchar_t const *const picture [3] = {L"d", L"MMMM", L"yyyy"};
	char const                 *fmt         = dd->format [kind][0] ? dd->format [kind] : NULL;
	char const                 *cal         = dd->calendar_id [0] ? dd->calendar_id : NULL;
	if ((fmt || cal) && flux_locale_formatcontext(date, fmt ? fmt : date_default_tmpl(kind), cal, out, size)) return;
	flux_locale_formatdate(date, picture [kind], out, size);
}

static void date_face(FluxPickerState *pd) {
	FluxDatePickerState     *dd        = ( FluxDatePickerState * ) pd;
	static char const *const label [3] = {"day", "month", "year"};

	pd->has_value                      = flux_date_valid(dd->date);
	if (pd->has_value) dd->date = flux_datewheel_clamp(dd->wheel, dd->date);
	pd->value   = dd->date;
	pd->columns = dd->col_count;
	for (int i = 0; i < dd->col_count; i++) {
		int kind       = dd->cols [i];
		pd->weight [i] = date_weight(kind);
		pd->left [i]   = kind == COL_MONTH;
		if (pd->has_value) date_kind_text(dd, kind, dd->date, pd->text [i], sizeof(pd->text [i]));
		else snprintf(pd->text [i], sizeof(pd->text [i]), "%s", label [kind]);
	}
}

static bool date_items_text(FluxDatePickerState const *dd, int kind, int const *dates, int count, char (*text) [64]) {
	char const *fmt = dd->format [kind][0] ? dd->format [kind] : NULL;
	char const *cal = dd->calendar_id [0] ? dd->calendar_id : NULL;
	return (fmt || cal) && flux_locale_formatseries(dates, count, fmt ? fmt : date_default_tmpl(kind), cal, text);
}

static void date_set_wheel(FluxDatePickerState *dd, int kind, FluxWheelRow const *rows, int count, int selected) {
	int pos = date_position(dd, kind);
	if (pos < 0 || count <= 0) return;
	char         (*text) [64] = malloc(sizeof(*text) * ( size_t ) count);
	char const **view         = malloc(sizeof(*view) * ( size_t ) count);
	int         *dates        = malloc(sizeof(*dates) * ( size_t ) count);
	if (text && view && dates) {
		for (int i = 0; i < count; i++) {
			view [i]  = text [i];
			dates [i] = rows [i].date;
		}
		bool formatted = date_items_text(dd, kind, dates, count, text);
		for (int i = 0; i < count && !formatted; i++)
			if (kind == COL_MONTH) flux_locale_formatdate(dates [i], L"MMMM", text [i], sizeof(text [i]));
			else snprintf(text [i], sizeof(text [i]), "%d", ( int ) rows [i].number);
		flux_pflyout_setcolumn(dd->base.flyout, pos, view, count, selected);
	}
	free(dates);
	free(view);
	free(text);
}

static void date_load_days(FluxDatePickerState *dd) {
	dd->day_count = flux_datewheel_days(dd->wheel, dd->months [dd->month].date, dd->days);
}

static void date_load(FluxPickerState *pd) {
	FluxDatePickerState *dd    = ( FluxDatePickerState * ) pd;
	int                  d     = flux_date_valid(dd->date) ? dd->date : flux_date_today();
	FluxWheelRow const  *years = NULL;
	int                  count = flux_datewheel_years(dd->wheel, &years);
	d                          = flux_datewheel_clamp(dd->wheel, d);

	dd->year                   = flux_datewheel_find(years, count, d);
	dd->month_count            = flux_datewheel_months(dd->wheel, dd->year, dd->months);
	dd->month                  = flux_datewheel_find(dd->months, dd->month_count, d);
	date_load_days(dd);
	dd->day     = flux_datewheel_find(dd->days, dd->day_count, d);

	dd->loading = true;
	date_set_wheel(dd, COL_YEAR, years, count, dd->year);
	date_set_wheel(dd, COL_MONTH, dd->months, dd->month_count, dd->month);
	date_set_wheel(dd, COL_DAY, dd->days, dd->day_count, dd->day);
	dd->loading = false;
}

static void date_select(FluxPickerState *pd, int column, int index) {
	FluxDatePickerState *dd = ( FluxDatePickerState * ) pd;
	if (dd->loading || column < 0 || column >= dd->col_count) return;

	int kind = dd->cols [column];
	if (kind == COL_DAY) {
		dd->day = index;
		return;
	}
	int32_t month = dd->months [dd->month].number;
	int32_t day   = dd->days [dd->day].number;
	dd->loading   = true;
	if (kind == COL_MONTH) dd->month = index;
	else {
		dd->year        = index;
		dd->month_count = flux_datewheel_months(dd->wheel, dd->year, dd->months);
		dd->month       = flux_datewheel_findnumber(dd->months, dd->month_count, month);
		date_set_wheel(dd, COL_MONTH, dd->months, dd->month_count, dd->month);
	}
	date_load_days(dd);
	dd->day = flux_datewheel_findnumber(dd->days, dd->day_count, day);
	date_set_wheel(dd, COL_DAY, dd->days, dd->day_count, dd->day);
	dd->loading = false;
}

static int date_accept(FluxPickerState *pd) {
	FluxDatePickerState *dd = ( FluxDatePickerState * ) pd;
	if (dd->day_count > 0) dd->date = dd->days [dd->day].date;
	date_face(pd);
	return dd->date;
}

static void date_fill(FluxPickerState *pd, FluxPickerFlyout *fly) {
	static char const *const names [3] = {"day", "month", "year"};
	static char const *const ids [3]   = {"DayLoopingSelector", "MonthLoopingSelector", "YearLoopingSelector"};
	FluxDatePickerState     *dd        = ( FluxDatePickerState * ) pd;
	for (int i = 0; i < dd->col_count; i++) {
		int kind = dd->cols [i];
		flux_pflyout_addcolumn(
		  fly, &(FluxPickerColumnSpec) {
				 .weight        = date_weight(kind),
				 .loop          = kind != COL_YEAR,
				 .left          = kind == COL_MONTH,
				 .name          = names [kind],
				 .automation_id = ids [kind]}
		);
	}
}

static void date_spoken(FluxPickerState const *pd, char *out, size_t size) {
	FluxDatePickerState const *dd = ( FluxDatePickerState const * ) pd;
	if (dd->calendar_id [0] && flux_locale_formatcontext(pd->value, "day month.full year", dd->calendar_id, out, size))
		return;
	flux_locale_formattemplate(pd->value, L"day month.full year", out, size);
}

static FluxPickerOps const date_ops = {
  .spoken = date_spoken,
  .kind   = "date picker",
  .width  = FLUX_DATE_PICKER_W,
  .face   = date_face,
  .fill   = date_fill,
  .load   = date_load,
  .select = date_select,
  .accept = date_accept,
};

static void date_open_wheel(FluxDatePickerState *dd) {
	flux_datewheel_close(dd->wheel);
	dd->wheel = flux_datewheel_open(dd->calendar_id, dd->min_year, dd->max_year);
}

static void date_destroy(void *component_data) {
	FluxDatePickerState *dd = ( FluxDatePickerState * ) component_data;
	if (dd) flux_datewheel_close(dd->wheel);
	flux_picker_destroy(component_data);
}

XentNodeId flux_datepicker_init(FluxDatePickerDesc const *info) {
	if (!info || !info->ctx || !info->store) return XENT_NODE_INVALID;

	XentNodeId root = flux_factory_createnode(info->ctx, info->store, info->parent, FLUX_CONTROL_DATE_PICKER);
	if (root == XENT_NODE_INVALID) return XENT_NODE_INVALID;

	FluxDatePickerState *dd = ( FluxDatePickerState * ) calloc(1, sizeof(*dd));
	if (!dd) return flux_factory_failnode(info->ctx, info->store, root);
	if (!flux_picker_setup(&dd->base, info->ctx, info->store, root, FLUX_CONTROL_DATE_PICKER, FLUX_DATE_PICKER_W)) {
		free(dd);
		return flux_factory_failnode(info->ctx, info->store, root);
	}

	int year               = flux_date_year(flux_date_today());
	dd->base.ops           = &date_ops;
	dd->base.input         = info->input;
	dd->base.window        = info->window;
	dd->base.overlay       = info->overlay;
	dd->base.header        = flux_str_dup(info->header && info->header [0] ? info->header : NULL);
	dd->base.on_change     = info->on_change;
	dd->base.on_change_ctx = info->userdata;
	dd->min_year           = info->min_year > 0 ? info->min_year : year - DATE_CENTURY;
	dd->max_year           = info->max_year >= dd->min_year ? info->max_year : dd->min_year + 2 * DATE_CENTURY;
	if (dd->max_year - dd->min_year >= DATE_MAX_YEARS) dd->max_year = dd->min_year + DATE_MAX_YEARS - 1;
	dd->date        = info->date;
	dd->visible [0] = dd->visible [1] = dd->visible [2]        = true;
	flux_store_find(info->store, root)->destroy_component_data = date_destroy;
	date_open_wheel(dd);
	date_resolve_order(dd);

	date_face(&dd->base);
	flux_picker_refresh(&dd->base);
	return root;
}

static void date_reset_flyout(FluxDatePickerState *dd) {
	flux_picker_close(dd->base.store, dd->base.root);
	flux_pflyout_destroy(dd->base.flyout);
	dd->base.flyout = NULL;
	date_resolve_order(dd);
	date_face(&dd->base);
	flux_picker_refresh(&dd->base);
}

void flux_datepicker_setdate(FluxStore *store, XentNodeId id, int date) {
	FluxDatePickerState *dd = date_data(store, id);
	if (!dd || dd->date == date) return;
	dd->date = date;
	date_face(&dd->base);
	flux_picker_refresh(&dd->base);
}

static void date_set_years(FluxDatePickerState *dd, int min_year, int max_year) {
	if (max_year < min_year || max_year - min_year >= DATE_MAX_YEARS) return;
	dd->min_year = min_year;
	dd->max_year = max_year;
	date_open_wheel(dd);
	date_face(&dd->base);
	flux_picker_refresh(&dd->base);
}

void flux_datepicker_setminyear(FluxStore *store, XentNodeId id, int year) {
	FluxDatePickerState *dd = date_data(store, id);
	if (dd && year > 0) date_set_years(dd, year, dd->max_year < year ? year : dd->max_year);
}

void flux_datepicker_setmaxyear(FluxStore *store, XentNodeId id, int year) {
	FluxDatePickerState *dd = date_data(store, id);
	if (dd && year > 0) date_set_years(dd, dd->min_year > year ? year : dd->min_year, year);
}

void flux_datepicker_setvisible(FluxStore *store, XentNodeId id, int kind, bool visible) {
	FluxDatePickerState *dd = date_data(store, id);
	if (!dd || kind < 0 || kind >= FLUX_PICKER_COLUMNS || dd->visible [kind] == visible) return;
	dd->visible [kind] = visible;
	date_reset_flyout(dd);
}

void flux_datepicker_setformat(FluxStore *store, XentNodeId id, int kind, char const *fmt) {
	FluxDatePickerState *dd = date_data(store, id);
	if (!dd || kind < 0 || kind >= FLUX_PICKER_COLUMNS) return;
	char const *next = fmt ? fmt : "";
	if (strcmp(dd->format [kind], next) == 0) return;
	snprintf(dd->format [kind], sizeof(dd->format [kind]), "%s", next);
	date_face(&dd->base);
	flux_picker_refresh(&dd->base);
}

void flux_datepicker_setcalendar(FluxStore *store, XentNodeId id, char const *calendar_id) {
	FluxDatePickerState *dd = date_data(store, id);
	if (!dd) return;
	char const *next = calendar_id ? calendar_id : "";
	if (strcmp(dd->calendar_id, next) == 0) return;
	snprintf(dd->calendar_id, sizeof(dd->calendar_id), "%s", next);
	date_open_wheel(dd);
	date_reset_flyout(dd);
}
