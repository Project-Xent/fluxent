#include "runtime/flux_date.h"

#include <stdint.h>
#include <string.h>
#include <windows.h>
#include <winstring.h>
#include <stdbool.h>

#include <cwinrt/factory.h>
#include <cwinrt/hstring.h>
#include <cwinrt/Windows.Globalization.DateTimeFormatting.h>

static int date_leap(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int        flux_date_daysin(int year, int month) {
	static int const days [12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	if (month < 1 || month > 12) return 0;
	return days [month - 1] + (month == 2 && date_leap(year) ? 1 : 0);
}

bool flux_date_valid(int date) {
	int y = flux_date_year(date), m = flux_date_month(date), d = flux_date_day(date);
	return y >= 1 && m >= 1 && m <= 12 && d >= 1 && d <= flux_date_daysin(y, m);
}

static int64_t date_serial(int date) {
	int y = flux_date_year(date), m = flux_date_month(date), d = flux_date_day(date);
	int adj = y - (m <= 2 ? 1 : 0);
	int era = (adj >= 0 ? adj : adj - 399) / 400;
	int yoe = adj - era * 400;
	int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return ( int64_t ) era * 146097 + doe - 719468;
}

static int date_from_serial(int64_t serial) {
	int64_t z   = serial + 719468;
	int64_t era = (z >= 0 ? z : z - 146096) / 146097;
	int     doe = ( int ) (z - era * 146097);
	int     yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int     doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int     mp  = (5 * doy + 2) / 153;
	int     d   = doy - (153 * mp + 2) / 5 + 1;
	int     m   = mp + (mp < 10 ? 3 : -9);
	int     y   = yoe + ( int ) era * 400 + (m <= 2 ? 1 : 0);
	return flux_date_pack(y, m, d);
}

int flux_date_weekday(int date) {
	int64_t w = (date_serial(date) + 4) % 7;
	return ( int ) (w < 0 ? w + 7 : w);
}

int flux_date_shift(int date, int days) { return date_from_serial(date_serial(date) + days); }

int flux_date_between(int from, int to) { return ( int ) (date_serial(to) - date_serial(from)); }

int flux_date_shiftmonth(int date, int months) {
	int index = flux_date_year(date) * 12 + flux_date_month(date) - 1 + months;
	int year = index / 12, month = index % 12 + 1;
	int day  = flux_date_day(date);
	int last = flux_date_daysin(year, month);
	return flux_date_pack(year, month, day > last ? last : day);
}

int flux_date_today(void) {
	SYSTEMTIME st;
	GetLocalTime(&st);
	return flux_date_pack(st.wYear, st.wMonth, st.wDay);
}

int flux_date_now(void) {
	SYSTEMTIME st;
	GetLocalTime(&st);
	return st.wHour * 60 + st.wMinute;
}

static void locale_utf8(wchar_t const *wide, char *out, size_t size) {
	if (size == 0) return;
	int n = WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, ( int ) size, NULL, NULL);
	if (n <= 0) out [0] = '\0';
}

static int locale_info(LCTYPE type, wchar_t *buffer, int count) {
	return GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, type, buffer, count);
}

int flux_locale_firstday(void) {
	wchar_t text [8] = {0};
	if (locale_info(LOCALE_IFIRSTDAYOFWEEK, text, 8) <= 0) return 0;
	int monday_first = text [0] - L'0';
	return (monday_first + 1) % 7;
}

static void locale_wide(char const *utf8, wchar_t *out, int cap) {
	if (cap <= 0) return;
	out [0] = L'\0';
	if (!utf8 || !utf8 [0]) return;
	if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, cap) <= 0) out [0] = L'\0';
}

static IID const kIterableStringIid = {
  0xe2fcc7c1, 0x3bfc, 0x5a0b, {0xb2, 0xb0, 0x72, 0xe7, 0x69, 0xd1, 0xcb, 0x7e}
};

static WGLDA_DateTimeFormatter *locale_formatter_ctx(
  WGLDA_IDateTimeFormatterFactory *factory, WGLDA_DateTimeFormatter *base, cwinrt_hstring name, wchar_t const *calendar,
  wchar_t const *clock
) {
	WFOCO_IVectorView_HSTRING *langs = NULL;
	WFOCO_IIterable_HSTRING   *names = NULL;
	cwinrt_hstring             reg = NULL, cal = NULL, clk = NULL;
	WGLDA_DateTimeFormatter   *ctx_fmt = NULL;
	bool                       ok
	  = SUCCEEDED(wglda_date_time_formatter_get__languages(base, &langs))
	 && SUCCEEDED(
	   (( IUnknown * ) langs)->lpVtbl->QueryInterface(( IUnknown * ) langs, &kIterableStringIid, ( void ** ) &names)
	 )
	 && SUCCEEDED(wglda_date_time_formatter_get__geographic_region(base, &reg))
	 && (calendar ? SUCCEEDED(cwinrt_hstring_from(calendar, &cal)) : SUCCEEDED(wglda_date_time_formatter_get__calendar(base, &cal)))
	 && (clock ? SUCCEEDED(cwinrt_hstring_from(clock, &clk)) : SUCCEEDED(wglda_date_time_formatter_get__clock(base, &clk)));
	if (ok)
		( void ) wglda_date_time_formatter_factory_create_date_time_formatter_context(
		  factory, name, names, reg, cal, clk, &ctx_fmt
		);
	if (clk) cwinrt_hstring_free(clk);
	if (cal) cwinrt_hstring_free(cal);
	if (reg) cwinrt_hstring_free(reg);
	if (names) (( IUnknown * ) names)->lpVtbl->Release(( IUnknown * ) names);
	if (langs) (( IUnknown * ) langs)->lpVtbl->Release(( IUnknown * ) langs);
	return ctx_fmt;
}

static WGLDA_DateTimeFormatter *
locale_create_formatter(wchar_t const *tmpl, wchar_t const *calendar, wchar_t const *clock) {
	WGLDA_IDateTimeFormatterFactory *factory = NULL;
	WGLDA_DateTimeFormatter         *base    = NULL;
	cwinrt_hstring                   name    = NULL;
	if (FAILED(cwinrt_factory_get_statics(
		  L"Windows.Globalization.DateTimeFormatting.DateTimeFormatter", &CWINRT_IID_WGLDA_IDateTimeFormatterFactory,
		  ( void ** ) &factory
		)))
		return NULL;
	bool ok                      = SUCCEEDED(cwinrt_hstring_from(tmpl, &name))
	                            && SUCCEEDED(wglda_date_time_formatter_factory_create_date_time_formatter(factory, name, &base));
	WGLDA_DateTimeFormatter *out = base;
	if (ok && ((calendar && calendar [0]) || (clock && clock [0]))) {
		out = locale_formatter_ctx(factory, base, name, calendar && calendar [0] ? calendar : NULL, clock);
		(( IUnknown * ) base)->lpVtbl->Release(( IUnknown * ) base);
	}
	if (name) cwinrt_hstring_free(name);
	(( IUnknown * ) factory)->lpVtbl->Release(( IUnknown * ) factory);
	return out;
}

static bool
locale_pattern_ctx(wchar_t const *tmpl, wchar_t const *calendar, wchar_t const *clock, wchar_t *out, size_t cap) {
	WGLDA_DateTimeFormatter   *fmt   = locale_create_formatter(tmpl, calendar, clock);
	WFOCO_IVectorView_HSTRING *list  = NULL;
	cwinrt_hstring             first = NULL;
	if (!fmt) return false;
	bool ok = false;
	if (SUCCEEDED(wglda_date_time_formatter_get__patterns(fmt, &list))) {
		typedef HRESULT(STDMETHODCALLTYPE * GetAt)(void *, UINT32, HSTRING *);
		GetAt get_at = ( GetAt ) ((*( void *** ) list) [6]);
		ok           = SUCCEEDED(get_at(list, 0, ( HSTRING * ) &first)) && first;
	}
	if (ok) wcsncpy_s(out, cap, WindowsGetStringRawBuffer(( HSTRING ) first, NULL), _TRUNCATE);
	if (first) cwinrt_hstring_free(first);
	if (list) (( IUnknown * ) list)->lpVtbl->Release(( IUnknown * ) list);
	(( IUnknown * ) fmt)->lpVtbl->Release(( IUnknown * ) fmt);
	return ok;
}

static int locale_before(wchar_t const *const at [3], int k) {
	int n = 0;
	for (int j = 0; j < 3; ++j) n += j != k && (at [j] < at [k] || (at [j] == at [k] && j < k));
	return n;
}

static void locale_rank(wchar_t const *pattern, wchar_t const *const keys [3], int rank [3]) {
	wchar_t const *at [3];
	for (int k = 0; k < 3; ++k) at [k] = wcsstr(pattern, keys [k]);
	for (int k = 0; k < 3; ++k) rank [k] = locale_before(at, k);
}

static void locale_columns(int const rank [3], bool rtl, int order [3]) {
	for (int k = 0; k < 3; ++k) order [rtl ? 2 - rank [k] : rank [k]] = k;
}

#define LOCALE_RTL_MARK 8207

void flux_locale_dateorder_cal(char const *calendar_id, int order [3]) {
	static wchar_t const *const keys [3] = {L"{day", L"{month", L"{year"};
	wchar_t                     pattern [128], cal [64];
	int                         rank [3] = {1, 0, 2};
	bool                        rtl      = false;
	locale_wide(calendar_id, cal, 64);
	if (locale_pattern_ctx(L"day month.full year", cal [0] ? cal : NULL, NULL, pattern, 128)) {
		rtl = pattern [0] == LOCALE_RTL_MARK;
		locale_rank(pattern, keys, rank);
	}
	locale_columns(rank, rtl, order);
}

void flux_locale_dateorder(int order [3]) { flux_locale_dateorder_cal(NULL, order); }

void flux_locale_timeorder_clock(bool h12, int order [3]) {
	static wchar_t const *const keys [3] = {L"{hour", L"{minute", L"{period"};
	wchar_t                     pattern [128];
	int                         rank [3] = {0, 1, 2};
	bool                        rtl
	  = locale_pattern_ctx(L"month.full", L"GregorianCalendar", NULL, pattern, 128) && pattern [0] == LOCALE_RTL_MARK;
	if (locale_pattern_ctx(L"hour minute", NULL, h12 ? L"12HourClock" : L"24HourClock", pattern, 128))
		locale_rank(pattern, keys, rank);
	if (rtl) {
		int t    = rank [0];
		rank [0] = rank [1];
		rank [1] = t;
	}
	locale_columns(rank, rtl, order);
}

void flux_locale_timeorder(int order [3]) { flux_locale_timeorder_clock(!flux_locale_isclock24(), order); }

bool flux_locale_isclock24(void) {
	WGLDA_DateTimeFormatter *fmt   = locale_create_formatter(L"{hour.integer(1)}", NULL, NULL);
	cwinrt_hstring           clock = NULL;
	if (fmt) {
		bool ok  = SUCCEEDED(wglda_date_time_formatter_get__clock(fmt, &clock)) && clock;
		bool h24 = ok && wcscmp(WindowsGetStringRawBuffer(( HSTRING ) clock, NULL), L"12HourClock") != 0;
		if (clock) cwinrt_hstring_free(clock);
		(( IUnknown * ) fmt)->lpVtbl->Release(( IUnknown * ) fmt);
		if (ok) return h24;
	}
	wchar_t text [8] = {0};
	return locale_info(LOCALE_ITIME, text, 8) > 0 && text [0] == L'1';
}

void flux_locale_ampm(char *am, char *pm, size_t size) {
	wchar_t a [16] = {0}, p [16] = {0};
	locale_info(LOCALE_S1159, a, 16);
	locale_info(LOCALE_S2359, p, 16);
	locale_utf8(a [0] ? a : L"AM", am, size);
	locale_utf8(p [0] ? p : L"PM", pm, size);
}

void flux_locale_formatdate(int date, wchar_t const *picture, char *out, size_t size) {
	SYSTEMTIME st     = {0};
	st.wYear          = ( WORD ) flux_date_year(date);
	st.wMonth         = ( WORD ) flux_date_month(date);
	st.wDay           = ( WORD ) flux_date_day(date);
	wchar_t text [96] = {0};
	if (GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, picture, text, 96, NULL) <= 0) text [0] = L'\0';
	locale_utf8(text, out, size);
}

static bool locale_winrt_date(int date, WF_DateTime *out) {
	SYSTEMTIME local
	  = {( WORD ) flux_date_year(date), ( WORD ) flux_date_month(date), 0, ( WORD ) flux_date_day(date), 12};
	SYSTEMTIME utc;
	FILETIME   ft;
	if (!TzSpecificLocalTimeToSystemTime(NULL, &local, &utc) || !SystemTimeToFileTime(&utc, &ft)) return false;
	out->UniversalTime = ( INT64 ) ((( UINT64 ) ft.dwHighDateTime << 32) | ft.dwLowDateTime);
	return true;
}

static bool locale_format_one(WGLDA_DateTimeFormatter *fmt, int date, char *out, size_t size) {
	WF_DateTime    when = {0};
	cwinrt_hstring text = NULL;
	if (size) out [0] = '\0';
	if (!fmt || !locale_winrt_date(date, &when)) return false;
	bool ok = SUCCEEDED(wglda_date_time_formatter_format(fmt, when, &text)) && text;
	if (ok) locale_utf8(WindowsGetStringRawBuffer(( HSTRING ) text, NULL), out, size);
	if (text) cwinrt_hstring_free(text);
	return ok && out [0] != '\0';
}

void flux_locale_formattemplate(int date, wchar_t const *tmpl, char *out, size_t size) {
	if (size) out [0] = '\0';
	WGLDA_DateTimeFormatter *fmt = locale_create_formatter(tmpl, NULL, NULL);
	if (!fmt) return;
	( void ) locale_format_one(fmt, date, out, size);
	(( IUnknown * ) fmt)->lpVtbl->Release(( IUnknown * ) fmt);
}

bool flux_locale_formatcontext(int date, char const *tmpl_utf8, char const *calendar_utf8, char *out, size_t size) {
	wchar_t tmpl [96], cal [64];
	if (size) out [0] = '\0';
	locale_wide(tmpl_utf8, tmpl, 96);
	locale_wide(calendar_utf8, cal, 64);
	if (!tmpl [0]) return false;
	WGLDA_DateTimeFormatter *fmt = locale_create_formatter(tmpl, cal [0] ? cal : NULL, NULL);
	if (!fmt) return false;
	bool ok = locale_format_one(fmt, date, out, size);
	(( IUnknown * ) fmt)->lpVtbl->Release(( IUnknown * ) fmt);
	return ok;
}

bool flux_locale_formatseries(
  int const *dates, int count, char const *tmpl_utf8, char const *calendar_utf8, char (*out) [64]
) {
	wchar_t tmpl [96], cal [64];
	locale_wide(tmpl_utf8, tmpl, 96);
	locale_wide(calendar_utf8, cal, 64);
	if (!tmpl [0] || count <= 0) return false;
	WGLDA_DateTimeFormatter *fmt = locale_create_formatter(tmpl, cal [0] ? cal : NULL, NULL);
	if (!fmt) return false;
	bool ok = true;
	for (int i = 0; i < count; i++) ok = locale_format_one(fmt, dates [i], out [i], sizeof(out [i])) && ok;
	(( IUnknown * ) fmt)->lpVtbl->Release(( IUnknown * ) fmt);
	return ok;
}

void flux_locale_shortestday(int weekday, char *out, size_t size) {
	static LCTYPE const names [7] = {
	  LOCALE_SSHORTESTDAYNAME7, LOCALE_SSHORTESTDAYNAME1, LOCALE_SSHORTESTDAYNAME2, LOCALE_SSHORTESTDAYNAME3,
	  LOCALE_SSHORTESTDAYNAME4, LOCALE_SSHORTESTDAYNAME5, LOCALE_SSHORTESTDAYNAME6};
	wchar_t text [32] = {0};
	locale_info(names [weekday % 7], text, 32);
	locale_utf8(text, out, size);
}
