#include "gallery.h"

static char const *date_text(XtkUi *ui, int date) {
	if (date == 0) return "Nothing selected";
	return xtk_fmt(ui, "Selected: %04d-%02d-%02d", date / 10000, date / 100 % 100, date % 100);
}

static char const *mode_name(int mode) {
	static char const *const names [3] = {"Month", "Year", "Decade"};
	return mode >= 0 && mode < 3 ? names [mode] : "Month";
}

XtkEl *page_calendar(XtkUi *ui, Model const *m) {
	static int32_t const            blackout [2]  = {20260412, 20260418};
	static XtkCalendarDensity const densities [2] = {
	  {20260415, 3, {{0x3b82f6ffu}, {0x10b981ffu}, {0xf59e0bffu}}},
	  {20260420, 2, {{0xef4444ffu}, {0x8b5cf6ffu}}               },
	};
	return xtk_column(
	  ui, (XtkStackDesc) {.gap = 20, .align = XENT_FLEX_ALIGN_STRETCH},
	  xtk_kids(
		page_header(
		  ui, "CalendarView",
		  "A month grid that scrolls through MinDate..MaxDate. The header button zooms out to the year and decade "
		  "views, the arrows page by month, year or decade, and Ctrl+Up / Ctrl+Down switch views from the keyboard."
		),
		example(
		  ui, "A CalendarView with single selection (the default).",
		  demo_card(
			ui,
			xtk_calendar_view(
			  ui, (XtkCalendarDesc) {.date = m->cal_date, .mode = XTK_CALENDAR_SINGLE, .select = xtk_msg(MSG_CALENDAR)}
			),
			date_text(ui, m->cal_date), NULL
		  )
		),
		example(
		  ui, "SelectionMode Multiple with controlled SelectedDates.",
		  demo_card(
			ui,
			xtk_column(
			  ui, (XtkStackDesc) {.gap = 12},
			  xtk_kids(
				xtk_row(
				  ui, (XtkStackDesc) {.gap = 8},
				  xtk_kids(
					xtk_button(ui, "Select 3 dates", (XtkButtonDesc) {.click = xtk_msg(MSG_CAL_PRESET)}),
					xtk_button(ui, "Clear dates", (XtkButtonDesc) {.click = xtk_msg(MSG_CAL_CLEAR)})
				  )
				),
				xtk_calendar_view(
				  ui,
				  (XtkCalendarDesc) {
					.mode   = XTK_CALENDAR_MULTIPLE,
					.dates  = m->cal_multi,
					.ndate  = m->cal_multi_count,
					.select = xtk_msg(MSG_CALENDAR_MULTI)}
				)
			  )
			),
			xtk_fmt(ui, "%d date%s selected", m->cal_multi_count, m->cal_multi_count == 1 ? "" : "s"), NULL
		  )
		),
		example(
		  ui, "Controlled DisplayMode, 4 weeks in view, group labels, blackout dates, and density bars.",
		  demo_card(
			ui,
			xtk_column(
			  ui, (XtkStackDesc) {.gap = 12},
			  xtk_kids(
				xtk_row(
				  ui, (XtkStackDesc) {.gap = 8},
				  xtk_kids(
					xtk_button(ui, "Month", (XtkButtonDesc) {.click = xtk_msg_i(MSG_CAL_DISPLAY, 0)}),
					xtk_button(ui, "Year", (XtkButtonDesc) {.click = xtk_msg_i(MSG_CAL_DISPLAY, 1)}),
					xtk_button(ui, "Decade", (XtkButtonDesc) {.click = xtk_msg_i(MSG_CAL_DISPLAY, 2)})
				  )
				),
				xtk_calendar_view(
				  ui,
				  (XtkCalendarDesc) {
					.date               = xtk_date(2026, 4, 15),
					.mindate            = xtk_date(2026, 3, 10),
					.maxdate            = xtk_date(2026, 7, 20),
					.weeks_in_view      = 4,
					.group_label        = true,
					.day_of_week_format = "{dayofweek.abbreviated}",
					.display_mode       = ( XtkCalendarDisplayMode ) m->cal_display,
					.has_display_mode   = true,
					.display_changed    = xtk_msg(MSG_CAL_DISPLAY),
					.blackout_dates     = blackout,
					.nblackout          = 2,
					.densities          = densities,
					.ndensity           = 2}
				)
			  )
			),
			xtk_fmt(ui, "DisplayMode: %s", mode_name(m->cal_display)), NULL
		  )
		),
		example(
		  ui,
		  "The visible range is announced before it shows; the 5th, 15th and 25th are blacked out for that range only.",
		  demo_card(
			ui,
			xtk_calendar_view(
			  ui,
			  (XtkCalendarDesc) {
				.date           = xtk_date(2026, 4, 10),
				.blackout_dates = m->cal_load_off,
				.nblackout      = m->cal_load_count,
				.realize        = xtk_msg(MSG_CAL_LOAD)}
			),
			xtk_fmt(ui, "Loaded: %d to %d", m->cal_load_first, m->cal_load_last), NULL
		  )
		),
		example(
		  ui, "A disabled CalendarView.",
		  demo_card(ui, xtk_calendar_view(ui, (XtkCalendarDesc) {.disabled = true}), NULL, NULL)
		)
	  )
	);
}
