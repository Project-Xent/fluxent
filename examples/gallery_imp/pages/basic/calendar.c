#include "app.h"

static char const *date_text(GalleryApp *g, int date) {
	if (date == 0) return "Nothing selected";
	return gallery_fmt(g, "Selected: %04d-%02d-%02d", date / 10000, date / 100 % 100, date % 100);
}

static char const *multi_text(GalleryApp *g) {
	return gallery_fmt(g, "%d date%s selected", g->model.cal_multi_count, g->model.cal_multi_count == 1 ? "" : "s");
}

static char const *mode_name(int mode) {
	static char const *const names [3] = {"Month", "Year", "Decade"};
	return mode >= 0 && mode < 3 ? names [mode] : "Month";
}

static char const *load_text(GalleryApp *g) {
	return gallery_fmt(g, "Loaded: %d to %d", g->model.cal_load_first, g->model.cal_load_last);
}

static XtkValue dates_value(int const *dates, int count) {
	return (XtkValue) {
	  .kind = XTK_VALUE_BYTES, .u.bytes = {( uint8_t * ) ( uintptr_t ) dates, ( uint32_t ) count * 4u}
    };
}

static void calendar_sync(GalleryApp *g) {
	Model const *m = &g->model;
	if (g->live_control [MSG_CALENDAR_MULTI] != XTK_CTRL_INVALID)
		xtk_ctrl_set(
		  &g->scene, g->live_control [MSG_CALENDAR_MULTI], XTK_PROP_SELECTED_DATES,
		  dates_value(m->cal_multi, m->cal_multi_count), (XtkChangeStamp) {0}
		);
	if (g->live_control [MSG_CAL_LOAD] != XTK_CTRL_INVALID)
		xtk_ctrl_set(
		  &g->scene, g->live_control [MSG_CAL_LOAD], XTK_PROP_BLACKOUT_DATES,
		  dates_value(m->cal_load_off, m->cal_load_count), (XtkChangeStamp) {0}
		);
	gallery_settext(g, g->live_output [MSG_CAL_LOAD], load_text(g));
	if (g->live_control [MSG_CAL_DISPLAY] != XTK_CTRL_INVALID)
		xtk_calendar_setdisplay(
		  &g->scene, g->live_control [MSG_CAL_DISPLAY], ( XtkCalendarDisplayMode ) g->model.cal_display,
		  (XtkChangeStamp) {0}
		);
	gallery_settext(g, g->live_output [MSG_CALENDAR], date_text(g, g->model.cal_date));
	gallery_settext(g, g->live_output [MSG_CALENDAR_MULTI], multi_text(g));
	gallery_settext(
	  g, g->live_output [MSG_CAL_DISPLAY], gallery_fmt(g, "DisplayMode: %s", mode_name(g->model.cal_display))
	);
}

static XtkLocalId calendar(PageBuild *b, XtkNodeRef parent, XtkCalendarProps props) {
	props.set |= XTK_CALENDAR_DATE_MASK | XTK_CALENDAR_MODE_MASK;
	if (props.mindate) props.set |= XTK_CALENDAR_MINDATE_MASK | XTK_CALENDAR_MAXDATE_MASK;
	return xtk_calendar_create(b->txn, parent, &props);
}

static void calendar_example(PageBuild *b, XtkNodeRef parent, char const *caption, XtkCalendarProps props, int tag) {
	PageDemo   demo = page_demo(b, page_example(b, parent, caption));
	XtkLocalId cal  = calendar(b, demo.items, props);
	page_keep(b, tag, cal);
	xtk_calendar_ondate(b->txn, xtk_ref_local(cal), page_post, page_bind(b, tag));
	char const *out = tag == MSG_CALENDAR ? date_text(b->app, props.date) : multi_text(b->app);
	page_keepout(b, tag, page_output(b, demo.row, out));
}

bool page_calendar_build(PageBuild *b) {
	static int32_t const            blackout [2]  = {20260412, 20260418};
	static XtkCalendarDensity const densities [2] = {
	  {20260415, 3, {{0x3b82f6ffu}, {0x10b981ffu}, {0xf59e0bffu}}},
	  {20260420, 2, {{0xef4444ffu}, {0x8b5cf6ffu}}               },
	};
	page_sync(b, calendar_sync);
	XtkNodeRef parent = xtk_ref_local(b->content);
	page_header(
	  b, parent, "CalendarView",
	  "A month grid that scrolls through MinDate..MaxDate. The header button zooms out to the year and decade views, "
	  "the arrows page by month, year or decade, and Ctrl+Up / Ctrl+Down switch views from the keyboard."
	);
	calendar_example(
	  b, parent, "A CalendarView with single selection (the default).",
	  (XtkCalendarProps) {.date = b->app->model.cal_date, .mode = XTK_CALENDAR_SINGLE}, MSG_CALENDAR
	);
	{
		PageDemo demo  = page_demo(b, page_example(b, parent, "SelectionMode Multiple with controlled SelectedDates."));
		XtkLocalId col = ui_column(b->txn, demo.items, 12.0f, XENT_FLEX_ALIGN_START);
		XtkLocalId row = ui_row(b->txn, xtk_ref_local(col), 8.0f, true);
		page_button(b, xtk_ref_local(row), "Select 3 dates", MSG_CAL_PRESET, 0);
		page_button(b, xtk_ref_local(row), "Clear dates", MSG_CAL_CLEAR, 0);
		XtkLocalId cal = calendar(b, xtk_ref_local(col), (XtkCalendarProps) {.mode = XTK_CALENDAR_MULTIPLE});
		page_keep(b, MSG_CALENDAR_MULTI, cal);
		xtk_calendar_ondate(b->txn, xtk_ref_local(cal), page_post, page_bind(b, MSG_CALENDAR_MULTI));
		XtkValue sv = {
		  .kind = XTK_VALUE_BYTES,
		  .u.bytes
		  = {( uint8_t * ) ( uintptr_t ) b->app->model.cal_multi, ( uint32_t ) b->app->model.cal_multi_count * 4u}
        };
		xtk_txn_set(b->txn, xtk_ref_local(cal), XTK_PROP_SELECTED_DATES, sv, (XtkChangeStamp) {0});
		page_keepout(b, MSG_CALENDAR_MULTI, page_output(b, demo.row, multi_text(b->app)));
	}
	{
		PageDemo demo = page_demo(
		  b, page_example(
			   b, parent, "Controlled DisplayMode, 4 weeks in view, group labels, blackout dates, and density bars."
			 )
		);
		XtkLocalId col = ui_column(b->txn, demo.items, 12.0f, XENT_FLEX_ALIGN_START);
		XtkLocalId row = ui_row(b->txn, xtk_ref_local(col), 8.0f, true);
		page_button(b, xtk_ref_local(row), "Month", MSG_CAL_DISPLAY, 0);
		page_button(b, xtk_ref_local(row), "Year", MSG_CAL_DISPLAY, 1);
		page_button(b, xtk_ref_local(row), "Decade", MSG_CAL_DISPLAY, 2);
		XtkLocalId cal = xtk_calendar_create(
		  b->txn, xtk_ref_local(col),
		  &(XtkCalendarProps) {
			.set             = XTK_CALENDAR_DATE_MASK
		                     | XTK_CALENDAR_MINDATE_MASK
		                     | XTK_CALENDAR_MAXDATE_MASK
		                     | XTK_CALENDAR_WEEKS_MASK
		                     | XTK_CALENDAR_GROUPLABEL_MASK
		                     | XTK_CALENDAR_DAYOFWEEKFORMAT_MASK
		                     | XTK_CALENDAR_DISPLAY_MASK,
			.date            = 20260415,
			.mindate         = 20260310,
			.maxdate         = 20260720,
			.weeks           = 4,
			.grouplabel      = true,
			.dayofweekformat = "{dayofweek.abbreviated}",
			.display         = ( uint32_t ) b->app->model.cal_display}
		);
		page_keep(b, MSG_CAL_DISPLAY, cal);
		xtk_calendar_ondisplaychanged(b->txn, xtk_ref_local(cal), page_post, page_bind(b, MSG_CAL_DISPLAY));
		XtkValue bv = {
		  .kind = XTK_VALUE_BYTES, .u.bytes = {( uint8_t * ) ( uintptr_t ) blackout, sizeof(blackout)}
        };
		XtkValue dv = {
		  .kind = XTK_VALUE_BYTES, .u.bytes = {( uint8_t * ) ( uintptr_t ) densities, sizeof(densities)}
        };
		xtk_txn_set(b->txn, xtk_ref_local(cal), XTK_PROP_BLACKOUT_DATES, bv, (XtkChangeStamp) {0});
		xtk_txn_set(b->txn, xtk_ref_local(cal), XTK_PROP_DENSITY_BARS, dv, (XtkChangeStamp) {0});
		page_keepout(
		  b, MSG_CAL_DISPLAY,
		  page_output(b, demo.row, gallery_fmt(b->app, "DisplayMode: %s", mode_name(b->app->model.cal_display)))
		);
	}
	{
		PageDemo demo = page_demo(
		  b, page_example(
			   b, parent,
			   "The visible range is announced before it shows; the 5th, 15th and 25th are blacked out for that range "
			   "only."
			 )
		);
		XtkLocalId cal = calendar(b, demo.items, (XtkCalendarProps) {.date = 20260410});
		page_keep(b, MSG_CAL_LOAD, cal);
		xtk_calendar_onrealize(b->txn, xtk_ref_local(cal), page_post, page_bind(b, MSG_CAL_LOAD));
		page_keepout(b, MSG_CAL_LOAD, page_output(b, demo.row, load_text(b->app)));
	}
	{
		PageDemo demo = page_demo(b, page_example(b, parent, "A disabled CalendarView."));
		ui_enable(b->txn, calendar(b, demo.items, (XtkCalendarProps) {0}), false);
	}
	return true;
}
