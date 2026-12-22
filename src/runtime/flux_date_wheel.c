#include "runtime/flux_date_wheel.h"

#include "runtime/flux_date.h"

#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include <cwinrt/Windows.Globalization.h>
#include <cwinrt/hstring.h>

#define WHEEL_EPOCH     16010101
#define WHEEL_DAY_TICKS 864000000000ll
#define WHEEL_MAX_YEARS 1200

struct FluxDateWheel {
	WGL_Calendar *calendar;
	int           first;
	int           last;
	int           count;
	FluxWheelRow  years [];
};

static bool wheel_seek(WGL_Calendar *cal, int date) {
	int64_t     days = flux_date_between(WHEEL_EPOCH, date);
	WF_DateTime when = {.UniversalTime = days * WHEEL_DAY_TICKS + WHEEL_DAY_TICKS / 2};
	return SUCCEEDED(wgl_calendar_set_date_time(cal, when));
}

static int wheel_date(WGL_Calendar *cal) {
	WF_DateTime when = {0};
	if (FAILED(wgl_calendar_get_date_time(cal, &when))) return 0;
	int64_t days = when.UniversalTime / WHEEL_DAY_TICKS;
	if (when.UniversalTime % WHEEL_DAY_TICKS < 0) days--;
	return flux_date_shift(WHEEL_EPOCH, ( int ) days);
}

static bool wheel_first_day(WGL_Calendar *cal) {
	int32_t day = 0;
	return SUCCEEDED(wgl_calendar_get__first_day_in_this_month(cal, &day))
	    && SUCCEEDED(wgl_calendar_put__day(cal, day));
}

static bool wheel_first_month(WGL_Calendar *cal) {
	int32_t month = 0;
	return SUCCEEDED(wgl_calendar_get__first_month_in_this_year(cal, &month))
	    && SUCCEEDED(wgl_calendar_put__month(cal, month));
}

static bool wheel_last_day(WGL_Calendar *cal) {
	int32_t month = 0, day = 0;
	return SUCCEEDED(wgl_calendar_get__last_month_in_this_year(cal, &month))
	    && SUCCEEDED(wgl_calendar_put__month(cal, month))
	    && SUCCEEDED(wgl_calendar_get__last_day_in_this_month(cal, &day))
	    && SUCCEEDED(wgl_calendar_put__day(cal, day));
}

static WGL_Calendar *wheel_calendar(char const *calendar_id) {
	wchar_t        name [64] = L"GregorianCalendar";
	cwinrt_hstring system = NULL, zone = NULL;
	WGL_Calendar  *cal = NULL;
	if (calendar_id && calendar_id [0] && MultiByteToWideChar(CP_UTF8, 0, calendar_id, -1, name, 64) <= 0) return NULL;
	bool ok = SUCCEEDED(wgl_calendar_new(&cal))
	       && SUCCEEDED(cwinrt_hstring_from(name, &system))
	       && SUCCEEDED(cwinrt_hstring_from(L"Etc/UTC", &zone))
	       && SUCCEEDED(wgl_calendar_change_calendar_system(cal, system))
	       && SUCCEEDED(wgl_calendar_change_time_zone(cal, zone));
	if (system) cwinrt_hstring_free(system);
	if (zone) cwinrt_hstring_free(zone);
	if (ok || !cal) return cal;
	(( IUnknown * ) cal)->lpVtbl->Release(( IUnknown * ) cal);
	return NULL;
}

static int  wheel_clamp(int date, int lo, int hi) { return date < lo ? lo : date > hi ? hi : date; }

static bool wheel_range(FluxDateWheel *w, int min_year, int max_year) {
	WGL_Calendar *cal = w->calendar;
	if (FAILED(wgl_calendar_set_to_min(cal))) return false;
	int lo = wheel_date(cal);
	if (FAILED(wgl_calendar_set_to_max(cal))) return false;
	int hi = wheel_date(cal);
	if (!wheel_seek(cal, wheel_clamp(flux_date_pack(min_year, 1, 1), lo, hi))) return false;
	if (!wheel_first_month(cal) || !wheel_first_day(cal)) return false;
	w->first = wheel_date(cal);
	if (!wheel_seek(cal, wheel_clamp(flux_date_pack(max_year, 12, 31), lo, hi)) || !wheel_last_day(cal)) return false;
	w->last = wheel_date(cal);
	return w->first > 0 && w->last >= w->first;
}

static void wheel_fill_years(FluxDateWheel *w) {
	WGL_Calendar *cal = w->calendar;
	for (int i = 0; i < WHEEL_MAX_YEARS; i++) {
		if (!wheel_seek(cal, w->first) || FAILED(wgl_calendar_add_years(cal, i))) return;
		if (!wheel_first_month(cal) || !wheel_first_day(cal)) return;
		FluxWheelRow row = {.date = wheel_date(cal)};
		if (row.date > w->last || (i > 0 && row.date <= w->years [i - 1].date)) return;
		if (FAILED(wgl_calendar_get__year(cal, &row.number))) return;
		w->years [w->count++] = row;
	}
}

FluxDateWheel *flux_datewheel_open(char const *calendar_id, int min_year, int max_year) {
	FluxDateWheel *w = calloc(1, sizeof(*w) + sizeof(w->years [0]) * WHEEL_MAX_YEARS);
	if (!w) return NULL;
	w->calendar = wheel_calendar(calendar_id);
	if (w->calendar && wheel_range(w, min_year, max_year)) wheel_fill_years(w);
	if (w->count > 0) return w;
	flux_datewheel_close(w);
	return NULL;
}

void flux_datewheel_close(FluxDateWheel *w) {
	if (!w) return;
	if (w->calendar) (( IUnknown * ) w->calendar)->lpVtbl->Release(( IUnknown * ) w->calendar);
	free(w);
}

int flux_datewheel_clamp(FluxDateWheel const *w, int date) { return w ? wheel_clamp(date, w->first, w->last) : date; }

int flux_datewheel_years(FluxDateWheel const *w, FluxWheelRow const **rows) {
	*rows = w ? w->years : NULL;
	return w ? w->count : 0;
}

int flux_datewheel_months(FluxDateWheel *w, int year, FluxWheelRow rows [FLUX_WHEEL_MONTHS]) {
	if (!w || year < 0 || year >= w->count) return 0;
	WGL_Calendar *cal   = w->calendar;
	int32_t       count = 0;
	if (!wheel_seek(cal, w->years [year].date) || FAILED(wgl_calendar_get__number_of_months_in_this_year(cal, &count)))
		return 0;
	if (count > FLUX_WHEEL_MONTHS) count = FLUX_WHEEL_MONTHS;
	for (int i = 0; i < count; i++) {
		if (!wheel_seek(cal, w->years [year].date) || FAILED(wgl_calendar_add_months(cal, i))) return i;
		if (!wheel_first_day(cal) || FAILED(wgl_calendar_get__month(cal, &rows [i].number))) return i;
		rows [i].date = wheel_date(cal);
	}
	return count;
}

int flux_datewheel_days(FluxDateWheel *w, int month_date, FluxWheelRow rows [FLUX_WHEEL_DAYS]) {
	int32_t count = 0, first = 0;
	if (!w || !wheel_seek(w->calendar, month_date)) return 0;
	if (FAILED(wgl_calendar_get__number_of_days_in_this_month(w->calendar, &count))) return 0;
	if (FAILED(wgl_calendar_get__first_day_in_this_month(w->calendar, &first))) return 0;
	if (count > FLUX_WHEEL_DAYS) count = FLUX_WHEEL_DAYS;
	for (int i = 0; i < count; i++)
		rows [i] = (FluxWheelRow) {.date = flux_date_shift(month_date, i), .number = first + i};
	return count;
}

int flux_datewheel_find(FluxWheelRow const *rows, int count, int date) {
	int at = 0;
	while (at + 1 < count && rows [at + 1].date <= date) at++;
	return at;
}

int flux_datewheel_findnumber(FluxWheelRow const *rows, int count, int32_t number) {
	for (int i = 0; i < count; i++)
		if (rows [i].number == number) return i;
	return count > 0 && number > rows [0].number ? count - 1 : 0;
}
